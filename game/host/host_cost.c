/* host_cost.c - Kostenmessung ohne Fenster: das Spiel laeuft wie im Simulator, aber jeder Strich
 * geht durch den ECHTEN Strichgenerator des SDK (uvm2_draw.c, Rust-Strahlmodell) auf einen
 * simulierten Bus. Ergebnis: Buszyklen und Befehle je Bild gegen das Budget eines 50-Hz-Bildes
 * (30000 Zyklen zu 667 ns), dazu je Phase des Spiels Hoechstwert, Mittel und Bilder ueber Budget.
 * Nach dem Vorbild von F:\VectrexDeepSeaHorror\game\host\host_cost.c.
 *
 *   mingw32-make cost < /dev/null
 *   SW_LAST=3000 SW_IN='...' build/sw_cost.exe
 *
 * Eingabe wie im Simulator (SW_IN, SW_LAST, SW_SD). SW_CSV=1: eine Zeile je Bild.
 * Das Ergebnis gilt fuer den Strichgenerator und das Zeitmodell des Kits; Flackern entscheidet
 * am Ende die Roehre.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vectrex/vectrexInterface.h>
#include "uvm2_bus.h"
#include "uvm2_draw.h"

uint8_t currentButtonState;
int8_t  currentJoy1X, currentJoy1Y;
int8_t  currentJoy2X, currentJoy2Y;
void v_readJoystick2Analog(void) {}
uvm2_stats_t uvm2_stats;

/* ── simulierter Bus ───────────────────────────────────────────────────── */
static int s_regdump;            /* SW_REGDUMP=bild: Befehle und Zyklen je VIA-Register dieses Bildes */
uint32_t uvm2_exec(const uint8_t *cmds, uint32_t count)
{
    uint32_t cycles = 0, n[16] = { 0 }, c[16] = { 0 }, big[16] = { 0 };
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t v = (uint32_t)cmds[i * 3] | ((uint32_t)cmds[i * 3 + 1] << 8) | ((uint32_t)cmds[i * 3 + 2] << 16);
        const uint32_t d = v >> 12, reg = (v >> 8) & 15;
        cycles += 1 + d;
        n[reg]++; c[reg] += 1 + d;
        if (d > 100) big[reg]++;
    }
    if (s_regdump) {
        static const char *const R[16] = { "PORTB", "PORTA", "DDRB", "DDRA", "T1CL", "T1CH", "T1LL", "T1LH",
                                           "T2CL", "T2CH", "SR", "ACR", "PCR", "IFR", "IER", "PORTA2" };
        for (int r = 0; r < 16; r++) if (n[r]) printf("  %-6s %5u cmds %6u cycles  (%u waits > 100)\n", R[r], n[r], c[r], big[r]);
        s_regdump = 0;
    }
    return cycles;
}
void uvm2_bus_delay(uint32_t c) { (void)c; }
void uvm2_via_write(uint32_t r, uint32_t d) { (void)r; (void)d; }
uint8_t uvm2_via_read(uint32_t r) { (void)r; return 0; }

/* Was uvm2_draw.c sonst noch erwartet und hier keine Rolle spielt. */
int uvm2_config_load(void) { return 0; }
volatile int uvm2_have_calibration;
void uvm2_hud_frame(void) {}
uint32_t uvm2_now_us(void) { return 0; }
int uvm2_smp_due(uint32_t cycles, uint8_t *value) { (void)cycles; (void)value; return 0; }
int uvm2_smp_needs_latch(void) { return 0; }
uint8_t uvm2_smp_mixer(void) { return 0; }
void uvm2_smp_frame(uint32_t cycles) { (void)cycles; }
uint32_t uvm2_smp_injected;
unsigned uvm2_smp_s_active;
void rust_eh_personality(void) {}

/* ── Vertrag ───────────────────────────────────────────────────────────── */
#define VPY_SCALE 127
#define VS_Q4(v) ((int)(((v) < 0 ? (long)(v) * 16 - VPY_SCALE / 2 : (long)(v) * 16 + VPY_SCALE / 2) / VPY_SCALE))
#define BUDGET 30000u

static int s_frame, s_in_frame, s_strokes, s_last = 3000, s_hz = 50;
static int s_chained, s_bchg;              /* Striche, die am Ende des vorigen anfangen; Helligkeitswechsel */
static uint32_t s_dropped_frames, s_max_cmd; /* Bilder mit verworfenen Befehlen (Liste voll); groesste Liste */
static int32_t s_px = 1 << 30, s_py, s_pb = -1;

/* Je Phase des Spiels (RAM PHASE, von main.c gemeldet) */
uint8_t vx_dbg_phase;
static struct { uint32_t frames, sum, max, over, max_strokes; } s_ph[64];

void vectrexinit(int m) { (void)m; }
void v_init(void)
{
    if (getenv("SW_LAST")) s_last = atoi(getenv("SW_LAST"));
    uvm2_draw_init();
    uvm2_pacer_cycles = 0;          /* kein Fuellmaterial bis zur Bildperiode: gemessen wird nur, was das Spiel zeichnet */
}
void v_setRefresh(int hz) { if (hz > 0) s_hz = hz; }
void v_setColour(uint32_t rgb) { (void)rgb; }
void v_setAnalog(int on) { (void)on; }
void v_beamNewStroke(void) {}

static void emit_stroke(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t b)
{
    if (!s_in_frame) { uvm2_frame_begin(); s_in_frame = 1; }
    s_strokes++;
    if (x0 == s_px && y0 == s_py) s_chained++;
    if (b != s_pb) s_bchg++;
    s_px = x1; s_py = y1; s_pb = b;
    uvm2_draw_intensity((int)b);
    uvm2_draw_move_abs_q4(VS_Q4(x0), VS_Q4(y0));
    uvm2_draw_delta_q4(VS_Q4(x1) - VS_Q4(x0), VS_Q4(y1) - VS_Q4(y0));
}

/* VERSUCH (SW_SORT=1): die Striche eines Bildes sammeln, zu Zuegen (Strich beginnt am Ende des
 * vorigen) zusammenfassen und die Zuege gierig nach dem naechsten Anfang oder Ende ordnen (ein Zug
 * darf rueckwaerts gezeichnet werden). Misst, was eine Sortierung im Renderer braechte: das SDK
 * zentriert den Strahl nach jedem Sprung ueber 24 Einheiten neu (~211 Zyklen, docs/08 des Kits),
 * kurze Spruenge sparen das. Vorbild Vectorblade: Zeichnen in Nachbarschaften statt quer. */
#define SB_MAX 2048
static struct { int32_t x0, y0, x1, y1; uint8_t b; } s_buf[SB_MAX];
static int s_nbuf, s_sort = -1;

void v_directDraw32(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t b)
{
    if (b == 0) return;
    if (s_sort < 0) s_sort = getenv("SW_SORT") ? atoi(getenv("SW_SORT")) : 0;
    if (!s_sort || s_nbuf >= SB_MAX) { emit_stroke(x0, y0, x1, y1, b); return; }
    s_buf[s_nbuf].x0 = x0; s_buf[s_nbuf].y0 = y0; s_buf[s_nbuf].x1 = x1; s_buf[s_nbuf].y1 = y1; s_buf[s_nbuf].b = b; s_nbuf++;
}

static void flush_sorted(void)
{
    static int start[SB_MAX], len[SB_MAX];
    static unsigned char used[SB_MAX];
    int nz = 0;
    for (int i = 0; i < s_nbuf; ) {             /* Zuege */
        int j = i + 1;
        while (j < s_nbuf && s_buf[j].x0 == s_buf[j - 1].x1 && s_buf[j].y0 == s_buf[j - 1].y1 && s_buf[j].b == s_buf[j - 1].b) j++;
        start[nz] = i; len[nz] = j - i; nz++;
        i = j;
    }
    if (s_sort == 5) {
        /* SW_SORT=5: gierig wie 1, aber billig: die Enden der Zuege liegen in Zellen (SW_CELL
         * Einheiten), gesucht wird erst in der Zelle des Stifts und ihren Nachbarn, dann in
         * weiteren Ringen; der naechste Zug ist fast immer nebenan. Was die Cartridge rechnen
         * kann (render.c). */
        static int head[64 * 64], nxt[SB_MAX * 2];        /* je Zelle eine Liste von Enden: Index 2z (Anfang) oder 2z+1 (Ende) */
        static unsigned char used[SB_MAX];
        const int32_t cs = getenv("SW_CELL") ? atoi(getenv("SW_CELL")) : 2048;
        const int nc = (int)(32768 / cs) + 1;
        for (int c = 0; c < nc * nc; c++) head[c] = -1;
        memset(used, 0, (size_t)nz);
#define CELLX(x) ({ int cx_ = (int)(((x) + 16384) / cs); cx_ < 0 ? 0 : (cx_ >= nc ? nc - 1 : cx_); })
        for (int z = nz - 1; z >= 0; z--) {
            const int a = start[z], e = start[z] + len[z] - 1;
            int c = CELLX(s_buf[a].y0) * nc + CELLX(s_buf[a].x0);
            nxt[2 * z] = head[c]; head[c] = 2 * z;
            c = CELLX(s_buf[e].y1) * nc + CELLX(s_buf[e].x1);
            nxt[2 * z + 1] = head[c]; head[c] = 2 * z + 1;
        }
        int32_t px = 0, py = 0;
        for (int n = 0; n < nz; n++) {
            int best = -1, rev = 0;
            int64_t bd = -1;
            const int pcx = CELLX(px), pcy = CELLX(py);
            for (int ring = 0; ring < nc && best < 0; ring++) {
                for (int cy = pcy - ring; cy <= pcy + ring; cy++) {
                    if (cy < 0 || cy >= nc) continue;
                    for (int cx = pcx - ring; cx <= pcx + ring; cx++) {
                        if (cx < 0 || cx >= nc) continue;
                        if (cy != pcy - ring && cy != pcy + ring && cx != pcx - ring && cx != pcx + ring) continue;
                        for (int h = head[cy * nc + cx]; h >= 0; h = nxt[h]) {
                            const int z = h >> 1;
                            if (used[z]) continue;
                            const int a = start[z], e = start[z] + len[z] - 1;
                            const int32_t x = (h & 1) ? s_buf[e].x1 : s_buf[a].x0, y = (h & 1) ? s_buf[e].y1 : s_buf[a].y0;
                            const int64_t d = (int64_t)(x - px) * (x - px) + (int64_t)(y - py) * (y - py);
                            if (bd < 0 || d < bd) { bd = d; best = z; rev = h & 1; }
                        }
                    }
                }
                /* ein Treffer im Ring r kann weiter weg sein als einer im Ring r+1: einen Ring nachsehen */
                if (best >= 0 && ring + 1 < nc) {
                    const int r2 = ring + 1;
                    for (int cy = pcy - r2; cy <= pcy + r2; cy++) {
                        if (cy < 0 || cy >= nc) continue;
                        for (int cx = pcx - r2; cx <= pcx + r2; cx++) {
                            if (cx < 0 || cx >= nc) continue;
                            if (cy != pcy - r2 && cy != pcy + r2 && cx != pcx - r2 && cx != pcx + r2) continue;
                            for (int h = head[cy * nc + cx]; h >= 0; h = nxt[h]) {
                                const int z = h >> 1;
                                if (used[z]) continue;
                                const int a = start[z], e = start[z] + len[z] - 1;
                                const int32_t x = (h & 1) ? s_buf[e].x1 : s_buf[a].x0, y = (h & 1) ? s_buf[e].y1 : s_buf[a].y0;
                                const int64_t d = (int64_t)(x - px) * (x - px) + (int64_t)(y - py) * (y - py);
                                if (d < bd) { bd = d; best = z; rev = h & 1; }
                            }
                        }
                    }
                }
            }
            used[best] = 1;
            const int a = start[best], e = start[best] + len[best] - 1;
            if (!rev) { for (int k = a; k <= e; k++) emit_stroke(s_buf[k].x0, s_buf[k].y0, s_buf[k].x1, s_buf[k].y1, s_buf[k].b); px = s_buf[e].x1; py = s_buf[e].y1; }
            else      { for (int k = e; k >= a; k--) emit_stroke(s_buf[k].x1, s_buf[k].y1, s_buf[k].x0, s_buf[k].y0, s_buf[k].b); px = s_buf[a].x0; py = s_buf[a].y0; }
        }
#undef CELLX
        s_nbuf = 0;
        return;
    }
    if (s_sort == 4) {
        /* SW_SORT=4: Zickzack in Baendern: die Zuege nach dem Band ihres Anfangs (SW_CELL
         * Einheiten hoch) und darin nach x, in jedem zweiten Band rueckwaerts; wie eine
         * Textseite gelesen wird, Zeile hin, Zeile zurueck. Sortierung O(n log n). */
        static int order[SB_MAX];
        static int64_t key[SB_MAX];
        const int32_t band = getenv("SW_CELL") ? atoi(getenv("SW_CELL")) : 1500;
        for (int z = 0; z < nz; z++) {
            const int a = start[z];
            const int32_t by = (s_buf[a].y0 + 16384) / band;
            const int32_t x = (by & 1) ? -s_buf[a].x0 : s_buf[a].x0;
            key[z] = ((int64_t)(-by) << 20) + (x + 32768);     /* von oben nach unten */
            order[z] = z;
        }
        for (int gap = nz / 2; gap > 0; gap /= 2)
            for (int i = gap; i < nz; i++) {
                const int t = order[i];
                int j = i;
                while (j >= gap && key[order[j - gap]] > key[t]) { order[j] = order[j - gap]; j -= gap; }
                order[j] = t;
            }
        int32_t px = 0, py = 0;
        for (int n = 0; n < nz; n++) {
            const int z = order[n], a = start[z], e = start[z] + len[z] - 1;
            const int64_t d0 = (int64_t)(s_buf[a].x0 - px) * (s_buf[a].x0 - px) + (int64_t)(s_buf[a].y0 - py) * (s_buf[a].y0 - py);
            const int64_t d1 = (int64_t)(s_buf[e].x1 - px) * (s_buf[e].x1 - px) + (int64_t)(s_buf[e].y1 - py) * (s_buf[e].y1 - py);
            if (d0 <= d1) { for (int k = a; k <= e; k++) emit_stroke(s_buf[k].x0, s_buf[k].y0, s_buf[k].x1, s_buf[k].y1, s_buf[k].b); px = s_buf[e].x1; py = s_buf[e].y1; }
            else          { for (int k = e; k >= a; k--) emit_stroke(s_buf[k].x1, s_buf[k].y1, s_buf[k].x0, s_buf[k].y0, s_buf[k].b); px = s_buf[a].x0; py = s_buf[a].y0; }
        }
        s_nbuf = 0;
        return;
    }
    if (s_sort == 2) {
        /* SW_SORT=2: billig statt gierig (fuer die Cartridge): die Zuege nach dem Feld ihres
         * Anfangs geordnet (Zellen von SW_CELL Einheiten, zeilenweise im Zickzack), in der Zelle
         * die Reihenfolge des Spiels; ein Zug wird umgedreht, wenn sein Ende naeher am Stift
         * liegt. Zaehlsortierung, O(n). */
        static int cell_of[SB_MAX], order[SB_MAX], count[1024];
        const int32_t cs = getenv("SW_CELL") ? atoi(getenv("SW_CELL")) : 3000;
        const int nc = (int)(32768 / cs) + 1;
        memset(count, 0, sizeof count);
        for (int z = 0; z < nz; z++) {
            const int a = start[z];
            int cx = (int)((s_buf[a].x0 + 16384) / cs), cy = (int)((s_buf[a].y0 + 16384) / cs);
            if (cx < 0) cx = 0; if (cx >= nc) cx = nc - 1;
            if (cy < 0) cy = 0; if (cy >= nc) cy = nc - 1;
            if (cy & 1) cx = nc - 1 - cx;
            cell_of[z] = cy * nc + cx;
            count[cell_of[z]]++;
        }
        int sum = 0;
        for (int c = 0; c < nc * nc; c++) { const int k = count[c]; count[c] = sum; sum += k; }
        for (int z = 0; z < nz; z++) order[count[cell_of[z]]++] = z;
        int32_t px = 0, py = 0;
        for (int n = 0; n < nz; n++) {
            const int z = order[n], a = start[z], e = start[z] + len[z] - 1;
            const int64_t d0 = (int64_t)(s_buf[a].x0 - px) * (s_buf[a].x0 - px) + (int64_t)(s_buf[a].y0 - py) * (s_buf[a].y0 - py);
            const int64_t d1 = (int64_t)(s_buf[e].x1 - px) * (s_buf[e].x1 - px) + (int64_t)(s_buf[e].y1 - py) * (s_buf[e].y1 - py);
            if (d0 <= d1) { for (int k = a; k <= e; k++) emit_stroke(s_buf[k].x0, s_buf[k].y0, s_buf[k].x1, s_buf[k].y1, s_buf[k].b); px = s_buf[e].x1; py = s_buf[e].y1; }
            else          { for (int k = e; k >= a; k--) emit_stroke(s_buf[k].x1, s_buf[k].y1, s_buf[k].x0, s_buf[k].y0, s_buf[k].b); px = s_buf[a].x0; py = s_buf[a].y0; }
        }
        s_nbuf = 0;
        return;
    }
    memset(used, 0, (size_t)nz);
    int32_t px = 0, py = 0;
    for (int n = 0; n < nz; n++) {
        int best = -1, rev = 0;
        int64_t bd = -1;
        for (int z = 0; z < nz; z++) {
            if (used[z]) continue;
            const int a = start[z], e = start[z] + len[z] - 1;
            const int64_t d0 = (int64_t)(s_buf[a].x0 - px) * (s_buf[a].x0 - px) + (int64_t)(s_buf[a].y0 - py) * (s_buf[a].y0 - py);
            const int64_t d1 = (int64_t)(s_buf[e].x1 - px) * (s_buf[e].x1 - px) + (int64_t)(s_buf[e].y1 - py) * (s_buf[e].y1 - py);
            if (bd < 0 || d0 < bd) { bd = d0; best = z; rev = 0; }
            if (d1 < bd) { bd = d1; best = z; rev = 1; }
            if (bd == 0) break;
        }
        used[best] = 1;
        const int a = start[best], e = start[best] + len[best] - 1;
        if (!rev) { for (int k = a; k <= e; k++) emit_stroke(s_buf[k].x0, s_buf[k].y0, s_buf[k].x1, s_buf[k].y1, s_buf[k].b); px = s_buf[e].x1; py = s_buf[e].y1; }
        else      { for (int k = e; k >= a; k--) emit_stroke(s_buf[k].x1, s_buf[k].y1, s_buf[k].x0, s_buf[k].y0, s_buf[k].b); px = s_buf[a].x0; py = s_buf[a].y0; }
    }
    s_nbuf = 0;
}

uint32_t vx_list_cycles(void) { return s_in_frame ? uvm2_list_cycles() : 0; }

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

static void report(void)
{
    printf("\nphase  frames   mean    max  over50Hz  maxstrokes\n");
    uint32_t tot = 0, over = 0, mx = 0;
    for (int p = 0; p < 64; p++) {
        if (!s_ph[p].frames) continue;
        printf("  %02X  %6u  %6u %6u  %6u    %5u\n", p, s_ph[p].frames, s_ph[p].sum / s_ph[p].frames, s_ph[p].max,
               s_ph[p].over, s_ph[p].max_strokes);
        tot += s_ph[p].frames; over += s_ph[p].over;
        if (s_ph[p].max > mx) mx = s_ph[p].max;
    }
    printf("all: %u frames, %u over the 50 Hz budget (%u%%), max %u cycles (%u%%), max %u commands, %u frames with DROPPED commands\n",
           tot, over, tot ? over * 100 / tot : 0, mx, mx * 100 / BUDGET, s_max_cmd, s_dropped_frames);
}

void v_WaitRecal(void)
{
    if (s_nbuf) flush_sorted();
    if (!s_in_frame) { uvm2_frame_begin(); s_in_frame = 1; }
    if (getenv("SW_REGDUMP") && atoi(getenv("SW_REGDUMP")) == s_frame) { s_regdump = 1; printf("frame %d by VIA register:\n", s_frame); }
    uvm2_frame_end();
    const int empty = s_strokes == 0;
    const uint32_t cyc = empty ? 0 : uvm2_stats.bus_cycles, cmd = empty ? 0 : uvm2_stats.commands;
    if (getenv("SW_CSV"))
        printf("csv,%d,%02X,%d,%u,%u,%u,chained %d,bchg %d,ramps %u,dropped %u\n", s_frame, vx_dbg_phase, s_strokes, empty ? 0 : uvm2_stats.moves, cmd, cyc,
               s_chained, s_bchg, empty ? 0 : uvm2_stats.ramp_cycles, uvm2_stats.dropped);
    if (uvm2_stats.dropped) s_dropped_frames++;
    if (cmd > s_max_cmd) s_max_cmd = cmd;
    if (s_frame >= 25) {
        unsigned p = vx_dbg_phase & 63;
        s_ph[p].frames++;
        s_ph[p].sum += cyc;
        if (cyc > s_ph[p].max) s_ph[p].max = cyc;
        if (cyc > BUDGET) s_ph[p].over++;
        if ((uint32_t)s_strokes > s_ph[p].max_strokes) s_ph[p].max_strokes = (uint32_t)s_strokes;
    }
    if (getenv("SW_VERBOSE") && s_frame % 50 == 0)
        printf("frame %5d phase %02X: %4d strokes %5u commands %6u cycles (%3u%%)\n", s_frame, vx_dbg_phase, s_strokes, cmd, cyc, cyc * 100 / BUDGET);
    s_strokes = 0;
    s_chained = s_bchg = 0;
    s_px = 1 << 30; s_pb = -1;
    s_in_frame = 0;
    if (s_frame >= s_last) { report(); exit(0); }
    s_frame++;
}

uint8_t v_readButtons(void)
{
    int jx, jy, b;
    script(s_frame, &jx, &jy, &b);
    currentButtonState = (uint8_t)b;
    return currentButtonState;
}
void v_readJoystick1Analog(void)
{
    int jx, jy, b;
    script(s_frame, &jx, &jy, &b);
    currentJoy1X = (int8_t)jx; currentJoy1Y = (int8_t)jy;
}
uint32_t v_millis(void) { return (uint32_t)((uint64_t)s_frame * 1000u / (uint32_t)s_hz); }
void v_setSoundAY(uint8_t r, uint8_t v) { (void)r; (void)v; }
void v_writePSG(uint8_t r, uint8_t v) { (void)r; (void)v; }
void v_playSample(int a, int b, int c) { (void)a; (void)b; (void)c; }
void v_stopSample(int v) { (void)v; }
int  v_samplePlaying(int v) { (void)v; return 0; }
void v_playMusic(const unsigned char *m) { (void)m; }
void v_stopMusic(void) {}
