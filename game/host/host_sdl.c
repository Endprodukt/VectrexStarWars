/* host_sdl.c - Simulator am PC: der vectrexInterface-Vertrag des Kits (v_directDraw32 & Co.)
 * mit SDL2. Dasselbe Spiel (src/) laeuft damit am PC und auf der UVMC2. Nach dem Vorbild von
 * F:\VectrexDeepSeaHorror\game\host\host_sdl.c.
 *
 * DER SIMULATOR ERSETZT DIE ROEHRE NICHT: Helligkeit und Flackern entscheidet die Vectrex.
 * Die Zahl im Fenstertitel ("est") ist eine grobe Schaetzung der Buszyklen; genau misst
 * build/sw_cost.exe mit dem Strichgenerator des SDK (host_cost.c).
 *
 * Tasten:  Pfeile / WASD = Knueppel;  Y, Z, Leertaste = Knopf 1;  X = Knopf 2;  C = Knopf 3;  V = Knopf 4;
 *          M = Knoepfe 3+4 (Menue);  F1 = Zahlen im Titel;  F2 = Foto;  F3 = Nachleuchten;  Esc = Ende
 * Umgebung (Test ohne Fenster):
 *   SW_HEADLESS=1        kein Fenster, volle Geschwindigkeit, Zeit = Bilder / 50 Hz
 *   SW_IN='0-5:b=1; 10-200:jy=100,b=2'   Eingabeskript: Bereiche erster-letzter Bild, jx/jy -127..127, b = Knopfmaske
 *   SW_FRAMES=60,120     in diesen Bildern ein Foto (SW_OUT=praefix -> praefix_<bild>.png)
 *   SW_EVERY=n           jedes n-te Bild ein Foto
 *   SW_LAST=n            nach Bild n beenden
 *   SW_SD=ordner         die "SD-Karte" (Standard ../sdcard)
 *   SW_STATS=1           je 50 Bilder eine Zeile mit Strichen und Schaetzung
 */
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vectrex/vectrexInterface.h>

uint8_t currentButtonState;
int8_t  currentJoy1X, currentJoy1Y;
int8_t  currentJoy2X, currentJoy2Y;

#define WIN_W 720
#define WIN_H 900
#define DEFL_X 18000.0f     /* halbe sichtbare Breite / Hoehe der Roehre in Ablenkeinheiten */
#define DEFL_Y 22500.0f

static SDL_Window *s_win;
static SDL_Renderer *s_ren;
static SDL_Texture *s_tex;
static int s_headless, s_phosphor = 1, s_stats = 1, s_hz = 50;
static int s_frame, s_last = -1, s_strokes, s_jumps, s_peak;
static uint32_t s_t0, s_next, s_est, s_est_peak;
static int32_t s_px, s_py;

/* ── PNG (unkomprimiert, ohne Fremdbibliothek) ───────────────────────────── */
static uint32_t crc_table[256];
static void crc_init(void)
{
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[n] = c;
    }
}
static uint32_t crc_upd(uint32_t c, const uint8_t *b, size_t n)
{
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ b[i]) & 255] ^ (c >> 8);
    return c;
}
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    uint8_t h[8];
    put32(h, n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    uint32_t c = crc_upd(0xFFFFFFFFu, (const uint8_t *)type, 4);
    if (n) c = crc_upd(c, data, n);
    uint8_t t[4];
    put32(t, ~c);
    fwrite(t, 1, 4, f);
}
static void write_png(const char *path, const uint8_t *rgb, int w, int h)
{
    crc_init();
    FILE *f = fopen(path, "wb");
    if (!f) return;
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13];
    put32(ihdr, (uint32_t)w); put32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    const size_t row = (size_t)w * 3 + 1, raw = row * (size_t)h;
    uint8_t *z = (uint8_t *)malloc(raw + raw / 65535 * 5 + 16);
    size_t zi = 0;
    z[zi++] = 0x78; z[zi++] = 0x01;
    uint32_t a = 1, b = 0;
    size_t pos = 0;
    while (pos < raw) {
        const size_t n = raw - pos > 65535 ? 65535 : raw - pos;
        z[zi++] = (pos + n == raw);
        z[zi++] = (uint8_t)(n & 255); z[zi++] = (uint8_t)(n >> 8);
        z[zi++] = (uint8_t)(~n & 255); z[zi++] = (uint8_t)((~n >> 8) & 255);
        for (size_t i = 0; i < n; i++) {
            const size_t q = pos + i;
            const uint8_t v = (q % row == 0) ? 0 : rgb[(q / row) * (size_t)w * 3 + (q % row) - 1];
            z[zi++] = v;
            a = (a + v) % 65521; b = (b + a) % 65521;
        }
        pos += n;
    }
    put32(z + zi, (b << 16) | a); zi += 4;
    chunk(f, "IDAT", z, (uint32_t)zi);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(z);
}

static void shot(const char *path)
{
    uint8_t *px = (uint8_t *)malloc((size_t)WIN_W * WIN_H * 4);
    uint8_t *rgb = (uint8_t *)malloc((size_t)WIN_W * WIN_H * 3);
    SDL_SetRenderTarget(s_ren, s_tex);
    SDL_RenderReadPixels(s_ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, WIN_W * 4);
    for (int i = 0; i < WIN_W * WIN_H; i++) { rgb[i * 3] = px[i * 4]; rgb[i * 3 + 1] = px[i * 4 + 1]; rgb[i * 3 + 2] = px[i * 4 + 2]; }
    write_png(path, rgb, WIN_W, WIN_H);
    free(px); free(rgb);
    printf("foto %s\n", path);
}

/* ── Eingabe ───────────────────────────────────────────────────────────── */
static int s_key_jx, s_key_jy, s_key_b;

static int script(int fr, int *jx, int *jy, int *b)
{
    const char *s = getenv("SW_IN");
    *jx = *jy = *b = 0;
    if (!s) return 0;
    char buf[4096];
    strncpy(buf, s, sizeof buf - 1); buf[sizeof buf - 1] = 0;
    char *save1;
    for (char *e = strtok_r(buf, ";", &save1); e; e = strtok_r(NULL, ";", &save1)) {
        int a, z;
        char *colon = strchr(e, ':');
        if (!colon) continue;
        if (sscanf(e, " %d-%d", &a, &z) != 2) { if (sscanf(e, " %d", &a) != 1) continue; z = a; }
        if (fr < a || fr > z) continue;
        char *save2;
        for (char *kv = strtok_r(colon + 1, ",", &save2); kv; kv = strtok_r(NULL, ",", &save2)) {
            while (*kv == ' ') kv++;
            if (!strncmp(kv, "jx=", 3)) *jx = atoi(kv + 3);
            else if (!strncmp(kv, "jy=", 3)) *jy = atoi(kv + 3);
            else if (!strncmp(kv, "b=", 2)) *b = atoi(kv + 2);
        }
    }
    return 1;
}

static int wanted(int fr)
{
    const char *ev = getenv("SW_EVERY");
    if (ev && atoi(ev) > 0 && fr % atoi(ev) == 0) return 1;
    const char *s = getenv("SW_FRAMES");
    if (!s) return 0;
    char buf[1024];
    strncpy(buf, s, sizeof buf - 1); buf[sizeof buf - 1] = 0;
    for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) if (atoi(t) == fr) return 1;
    return 0;
}

/* ── Vertrag ───────────────────────────────────────────────────────────── */
void vectrexinit(int mode) { (void)mode; }

void v_init(void)
{
    s_headless = getenv("SW_HEADLESS") != NULL;
    if (getenv("SW_PHOSPHOR")) s_phosphor = atoi(getenv("SW_PHOSPHOR"));
    if (getenv("SW_LAST")) s_last = atoi(getenv("SW_LAST"));
    if (s_headless) SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); exit(1); }
    s_win = SDL_CreateWindow("Star Wars (Vectrex-Simulator)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, WIN_W, WIN_H,
                             s_headless ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    s_ren = SDL_CreateRenderer(s_win, -1, s_headless ? SDL_RENDERER_SOFTWARE : SDL_RENDERER_ACCELERATED);
    if (!s_ren) s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_SOFTWARE);
    s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, WIN_W, WIN_H);
    SDL_SetRenderTarget(s_ren, s_tex);
    SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 255);
    SDL_RenderClear(s_ren);
    s_t0 = SDL_GetTicks();
    s_next = s_t0;
}

void v_setRefresh(int hz) { if (hz > 0) s_hz = hz; }
void v_setAnalog(int on) { (void)on; }
void v_beamNewStroke(void) {}

static int s_in_frame;

static void begin_frame(void)
{
    SDL_SetRenderTarget(s_ren, s_tex);
    if (s_phosphor) {                                   /* Nachleuchten: das alte Bild nur abdunkeln */
        SDL_SetRenderDrawBlendMode(s_ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 190);
        SDL_RenderFillRect(s_ren, NULL);
    } else {
        SDL_SetRenderDrawBlendMode(s_ren, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 255);
        SDL_RenderClear(s_ren);
    }
    SDL_SetRenderDrawBlendMode(s_ren, SDL_BLENDMODE_ADD);
    s_px = s_py = 0;
}

/* Grobe Kosten eines Strichs in Buszyklen (an host_cost.c angeglichen: je Rampe rund 46, die Laenge
 * zaehlt kaum; ein Sprung ist eine weitere Rampe).
 * Nur zur Orientierung; genau misst host_cost.c. */
static uint32_t isqrt64(uint64_t v) { uint64_t r = 0, bit = 1ull << 62; while (bit > v) bit >>= 2; while (bit) { if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; } return (uint32_t)r; }

void v_directDraw32(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t br)
{
    if (br == 0) return;
    if (!s_in_frame) { begin_frame(); s_in_frame = 1; }
    s_strokes++;
    const int64_t dx = x1 - x0, dy = y1 - y0;
    s_est += 40 + isqrt64((uint64_t)(dx * dx + dy * dy)) * 2 / 1000;   /* gemessen mit host_cost.c: rund 46 Zyklen je Rampe, Laenge kaum */
    if (x0 != s_px || y0 != s_py) {
        const int64_t jx = x0 - s_px, jy = y0 - s_py;
        s_jumps++;
        s_est += 46 + isqrt64((uint64_t)(jx * jx + jy * jy)) / 1000;
    }
    s_px = x1; s_py = y1;
    const float sx = WIN_W / (2.0f * DEFL_X), sy = WIN_H / (2.0f * DEFL_Y);
    const int ax = (int)(WIN_W / 2 + x0 * sx), ay = (int)(WIN_H / 2 - y0 * sy);
    const int bx = (int)(WIN_W / 2 + x1 * sx), by = (int)(WIN_H / 2 - y1 * sy);
    const float v = br / 127.0f;
    const int core = (int)(230 * v * v * 0.5f + 230 * v * 0.5f);
    SDL_SetRenderDrawColor(s_ren, (uint8_t)(core / 4), (uint8_t)(core / 4), (uint8_t)(core / 3), 255);   /* Hof */
    SDL_RenderDrawLine(s_ren, ax - 1, ay, bx - 1, by);
    SDL_RenderDrawLine(s_ren, ax + 1, ay, bx + 1, by);
    SDL_RenderDrawLine(s_ren, ax, ay - 1, bx, by - 1);
    SDL_RenderDrawLine(s_ren, ax, ay + 1, bx, by + 1);
    SDL_SetRenderDrawColor(s_ren, (uint8_t)(core * 9 / 10), (uint8_t)(core * 9 / 10), (uint8_t)core, 255);
    SDL_RenderDrawLine(s_ren, ax, ay, bx, by);
}

void v_setColour(uint32_t rgb) { (void)rgb; }

/* Ton ueber SDL (32 kHz mono); ohne Fenster nichts (dann nur SW_WAV, host_plat.c). */
static SDL_AudioDeviceID s_adev;
int sw_host_audio_open(void)
{
    if (s_headless || getenv("SW_MUTE")) return 0;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return 0;
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = 32000; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 512;
    s_adev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!s_adev) return 0;
    SDL_PauseAudioDevice(s_adev, 0);
    return 1;
}
int sw_host_audio_space(void)
{
    if (!s_adev) return 0;
    const int queued = (int)(SDL_GetQueuedAudioSize(s_adev) / 2);
    return queued < 1600 ? 1600 - queued : 0;       /* 50 ms vorhalten, wie der Treiber der Buchse */
}
void sw_host_audio_write(const int16_t *s, int n)
{
    if (s_adev) SDL_QueueAudio(s_adev, s, (Uint32)n * 2u);
}

uint32_t vx_list_cycles(void) { return s_est; }
uint8_t vx_dbg_phase;

void v_WaitRecal(void)
{
    if (!s_in_frame) { begin_frame(); s_in_frame = 1; }
    if (s_strokes > s_peak) s_peak = s_strokes;
    if (s_est > s_est_peak) s_est_peak = s_est;

    if (!s_headless) {
        SDL_SetRenderTarget(s_ren, NULL);
        SDL_SetRenderDrawBlendMode(s_ren, SDL_BLENDMODE_NONE);
        SDL_RenderCopy(s_ren, s_tex, NULL, NULL);
        if (s_stats) {
            char t[128];
            snprintf(t, sizeof t, "Star Wars Vectrex - frame %d  strokes %d  jumps %d  est %u (%u%%)  peak %d",
                     s_frame, s_strokes, s_jumps, s_est, s_est * 100u / 30000u, s_peak);
            SDL_SetWindowTitle(s_win, t);
        }
        SDL_RenderPresent(s_ren);
    }
    if (wanted(s_frame)) {
        char p[256];
        snprintf(p, sizeof p, "%s_%d.png", getenv("SW_OUT") ? getenv("SW_OUT") : "shot", s_frame);
        shot(p);
        printf("frame %d: %d strokes, %d jumps, est %u cycles (%u%% of 50 Hz)\n", s_frame, s_strokes, s_jumps, s_est, s_est * 100u / 30000u);
    }
    if (getenv("SW_STATS") && s_frame % 50 == 0)
        printf("frame %d: %d strokes, %d jumps, est %u (%u%%)\n", s_frame, s_strokes, s_jumps, s_est, s_est * 100u / 30000u);
    s_strokes = s_jumps = 0;
    s_est = 0;
    s_in_frame = 0;

    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) exit(0);
        if (e.type == SDL_KEYDOWN) {
            switch (e.key.keysym.sym) {
            case SDLK_ESCAPE: exit(0); break;
            case SDLK_F1: s_stats = !s_stats; break;
            case SDLK_F2: { char p[64]; snprintf(p, sizeof p, "shot_%d.png", s_frame); shot(p); } break;
            case SDLK_F3: s_phosphor = !s_phosphor; break;
            default: break;
            }
        }
    }
    const uint8_t *k = SDL_GetKeyboardState(NULL);
    s_key_jx = (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D] ? 127 : 0) - (k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A] ? 127 : 0);
    s_key_jy = (k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W] ? 127 : 0) - (k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S] ? 127 : 0);
    s_key_b = (k[SDL_SCANCODE_Y] || k[SDL_SCANCODE_Z] || k[SDL_SCANCODE_SPACE] ? 1 : 0) | (k[SDL_SCANCODE_X] ? 2 : 0)
            | (k[SDL_SCANCODE_C] ? 4 : 0) | (k[SDL_SCANCODE_V] ? 8 : 0) | (k[SDL_SCANCODE_M] ? 12 : 0);

    if (s_last >= 0 && s_frame >= s_last) { printf("max %d strokes, max est %u cycles (%u%%)\n", s_peak, s_est_peak, s_est_peak * 100u / 30000u); exit(0); }
    s_frame++;
    if (!s_headless) {
        s_next += 1000u / (uint32_t)s_hz;
        const uint32_t now = SDL_GetTicks();
        if (s_next > now) SDL_Delay(s_next - now); else s_next = now;
    }
}

uint8_t v_readButtons(void)
{
    int jx, jy, b;
    if (script(s_frame, &jx, &jy, &b)) currentButtonState = (uint8_t)b;
    else currentButtonState = (uint8_t)s_key_b;
    return currentButtonState;
}

void v_readJoystick1Analog(void)
{
    int jx, jy, b;
    if (script(s_frame, &jx, &jy, &b)) { currentJoy1X = (int8_t)jx; currentJoy1Y = (int8_t)jy; }
    else { currentJoy1X = (int8_t)s_key_jx; currentJoy1Y = (int8_t)s_key_jy; }
}
void v_readJoystick2Analog(void) {}

uint32_t v_millis(void)
{
    if (s_headless) return (uint32_t)((uint64_t)s_frame * 1000u / (uint32_t)s_hz);
    return SDL_GetTicks() - s_t0;
}
void v_setSoundAY(uint8_t r, uint8_t v) { (void)r; (void)v; }
void v_writePSG(uint8_t r, uint8_t v) { (void)r; (void)v; }
void v_playSample(int a, int b, int c) { (void)a; (void)b; (void)c; }
void v_stopSample(int v) { (void)v; }
int  v_samplePlaying(int v) { (void)v; return 0; }
void v_playMusic(const unsigned char *m) { (void)m; }
void v_stopMusic(void) {}
