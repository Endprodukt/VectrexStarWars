/* host_plat.c - plat.c fuer den PC (Simulator und Kostenmessung).
 *
 * Die SD-Karte ist ein Ordner: $SW_SD, sonst ../sdcard (vom Ordner game/ aus). Dort
 * gehoeren roms/starwars.zip und config/ hin, wie auf der Karte.
 */
#include "vx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vectrex/vectrexInterface.h>

uint32_t vx_now_ms(void) { return v_millis(); }

static void sd_path(const char *path, char *out, size_t n)
{
    const char *root = getenv("SW_SD");
    snprintf(out, n, "%s/%s", root ? root : "../sdcard", path);
}

uint32_t vx_file_read(const char *path, uint8_t *dst, uint32_t max)
{
    char p[512];
    sd_path(path, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    size_t n = fread(dst, 1, max, f);
    fclose(f);
    return (uint32_t)n;
}

int vx_file_write(const char *path, const uint8_t *src, uint32_t n)
{
    if (getenv("SW_NOSAVE")) return 1;
    char p[512];
    sd_path(path, p, sizeof p);
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    size_t w = fwrite(src, 1, n, f);
    fclose(f);
    return w == n;
}

/* Ton am PC: SW_WAV=datei.wav schreibt alles mit (auch ohne Fenster), so laesst er sich ohne
 * Lautsprecher pruefen. Der Simulator spielt ausserdem ueber SDL (host_sdl.c, sw_host_audio_*);
 * die Kostenmessung hat keinen Ausgang. */
static FILE *s_wav;
static uint32_t s_wav_n;
static void wav_close(void)
{
    if (!s_wav) return;
    const uint32_t bytes = s_wav_n * 2u, rate = 32000u, br = rate * 2u;
    uint8_t h[44] = { 'R','I','F','F', 0,0,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0, 1,0, 1,0, 0,0,0,0, 0,0,0,0, 2,0, 16,0, 'd','a','t','a', 0,0,0,0 };
    const uint32_t riff = 36u + bytes;
    memcpy(h + 4, &riff, 4); memcpy(h + 24, &rate, 4); memcpy(h + 28, &br, 4); memcpy(h + 40, &bytes, 4);
    fseek(s_wav, 0, SEEK_SET);
    fwrite(h, 1, 44, s_wav);
    fclose(s_wav);
    s_wav = NULL;
}

__attribute__((weak)) int sw_host_audio_open(void) { return 0; }
__attribute__((weak)) int sw_host_audio_space(void) { return 0; }
__attribute__((weak)) void sw_host_audio_write(const int16_t *s, int n) { (void)s; (void)n; }

int vx_audio_init(void)
{
    if (getenv("SW_WAV")) {
        s_wav = fopen(getenv("SW_WAV"), "wb");
        if (s_wav) { uint8_t z[44] = { 0 }; fwrite(z, 1, 44, s_wav); atexit(wav_close); }
    }
    return sw_host_audio_open() || s_wav;
}

int vx_audio_space(void)
{
    /* mit WAV ohne Fenster: im Takt des Spiels, 640 Samples je 50-Hz-Bild */
    int sp = sw_host_audio_space();
    return s_wav && sp == 0 ? 640 : sp;
}

void vx_audio_write(const int16_t *s, int n)
{
    if (s_wav) { fwrite(s, 2, (size_t)n, s_wav); s_wav_n += (uint32_t)n; }
    sw_host_audio_write(s, n);
}

uint8_t *vx_big_buffer(uint32_t bytes)
{
    static uint8_t *b;
    if (!b) b = (uint8_t *)malloc(0x100000);
    return bytes <= 0x100000 ? b : 0;
}

/* Je Bild aus main.c: Phase fuer die Kostenmessung (vx_dbg_phase, host_cost.c/host_sdl.c),
 * SW_TAGDUMP=bild,bild,...: Striche je Tag in diesen Bildern (render.c),
 * SW_RCDUMP=spielrunde: einmal den Routinen-Cache. */
extern uint8_t vx_dbg_phase;
void vx_tag_dump(void);
void vx_rc_dump(void);

static int listed(const char *env, uint32_t n)
{
    const char *s = getenv(env);
    if (!s) return 0;
    while (*s) {
        if ((uint32_t)atoi(s) == n) return 1;
        while (*s && *s != ',') s++;
        if (*s == ',') s++;
    }
    return 0;
}

void vx_host_frame(const sw_machine *m, int menu)
{
    static uint32_t frame;
    static int rc_done;
    vx_dbg_phase = menu ? 0x3f : RAM8((sw_machine *)m, SW_PHASE);
    if (listed("SW_TAGDUMP", frame)) {
        printf("=== frame %u phase %02X\n", frame, vx_dbg_phase);
        vx_tag_dump();
    }
    if (!rc_done && getenv("SW_RCDUMP") && m->frames > (uint32_t)atoi(getenv("SW_RCDUMP"))) { rc_done = 1; vx_rc_dump(); }
    /* SW_FORCEPHASE=bild,phase: in diesem Bild die Phase des Spiels setzen (Test der Explosion
     * des Todessterns: 0x11 im Flug, phidx1 richtet sie ein) */
    if (getenv("SW_FORCEPHASE")) {
        const char *s = getenv("SW_FORCEPHASE");
        uint32_t fr = (uint32_t)strtoul(s, (char **)&s, 0);
        if (*s == ',' && fr == frame) ((sw_machine *)m)->ram[SW_PHASE - 0x4800] = (uint8_t)strtoul(s + 1, NULL, 0);
    }
    /* SW_FORCERAM=bild,adresse,wert: ein Byte im RAM des Spiels setzen (Test: GM_WAV 4B15 = 4
     * vor dem Graben, dann kommen Kraftfelder) */
    if (getenv("SW_FORCERAM")) {
        const char *s = getenv("SW_FORCERAM");
        uint32_t fr = (uint32_t)strtoul(s, (char **)&s, 0);
        if (*s == ',' && fr == frame) {
            uint32_t addr = (uint32_t)strtoul(s + 1, (char **)&s, 0);
            if (*s == ',') ((sw_machine *)m)->ram[(addr - 0x4800) & 0x7ff] = (uint8_t)strtoul(s + 1, NULL, 0);
        }
    }
    /* SW_MODELDUMP=id,id,...: Punkte und Kanten der Objektmodelle des Spiels (einmal) */
    static int models_done;
    if (!models_done && getenv("SW_MODELDUMP") && m->rom) {
        models_done = 1;
        extern int sw_obj_model(const sw_machine *m, unsigned id, int16_t (*pts)[3], int max_pts, uint8_t (*edges)[2], int max_edges, int *n_edges);
        const char *s = getenv("SW_MODELDUMP");
        while (*s) {
            unsigned id = (unsigned)strtoul(s, (char **)&s, 0);
            static int16_t pts[64][3];
            static uint8_t edges[128][2];
            int ne = 0, np = sw_obj_model(m, id, pts, 64, edges, 128, &ne);
            printf("model %u: %d points, %d edges\n", id, np, ne);
            for (int i = 0; i < np; i++) printf("  p%d %d %d %d\n", i, pts[i][0], pts[i][1], pts[i][2]);
            for (int i = 0; i < ne; i++) printf("  e %d-%d\n", edges[i][0], edges[i][1]);
            while (*s == ',') s++;
        }
    }
    frame++;
}

/* SW_SET="profile 0,stars 3": Einstellungen fuer Messungen am PC, wie Zeilen der
 * Einstellungsdatei (Komma statt Zeilenende). Nach dem Laden der Datei angewandt. */
void vx_host_overrides(void)
{
    const char *s = getenv("SW_SET");
    if (!s) return;
    char path[] = "config/_SW_SET.CFG";
    char buf[1024];
    int n = 0;
    for (; *s && n < (int)sizeof buf - 2; s++) buf[n++] = *s == ',' ? '\n' : *s;
    buf[n++] = '\n';
    /* ueber die Datei-Schnittstelle einlesen: dieselbe Pruefung der Grenzen */
    char p[512];
    sd_path(path, p, sizeof p);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fwrite(buf, 1, (size_t)n, f);
    fclose(f);
    extern int vx_settings_load_from(const char *path);
    vx_settings_load_from(path);
    remove(p);
}

uint32_t vx_list_room(void) { return 1u << 20; }   /* am PC ist die Liste nie voll (host_cost.c: 65536 Befehle) */
