/* settings.c - settings and NOVRAM on the SD card.
 *
 *   config/STARWARS.CFG   settings of this port, text "name value" per line
 *   config/STARWARS.NV    the arcade NOVRAM (256 bytes, 4 bits each): game options,
 *                         bookkeeping, the best three scores
 *
 * A missing entry takes the default; unknown entries are skipped.
 * The console's beam calibration (config/uvm2.cfg, buttons 2+3 at start-up) is the
 * kit's business and does not live here.
 */
#include "vx.h"

#include <string.h>

#include "game/game.h"

vx_settings vx_set;

#define CFG_PATH "config/STARWARS.CFG"
#define NV_PATH  "config/STARWARS.NV"

void vx_settings_apply_profile(vx_settings *s, int profile)
{
    switch (profile) {
    case VX_PROF_ARCADE:        /* everything as on the arcade machine: flickers where the picture is full */
        s->stars = VX_STARS_ALL; s->plane = VX_PLANE_ALL; s->shield = VX_SHIELD_GAUGE;
        s->attract = VX_ATTRACT_FULL; s->budget = 0; s->trench = VX_TRENCH_FULL; s->occl = 0; s->depth = 0;
        s->hints = 1;
        break;
    case VX_PROF_BALANCED:      /* the default: what is hardly missed is dropped; nose and guns stay, as
                                 * outlines (owner 2026-10-15: "the guns are missing" - they belong to the
                                 * picture; the full ones cost 11000 cycles, the outlines 5500) */
        s->stars = VX_STARS_QUARTER; s->plane = VX_PLANE_SIMPLE; s->shield = VX_SHIELD_BARS;
        s->attract = VX_ATTRACT_SHORT; s->budget = 1; s->trench = VX_TRENCH_SIMPLE; s->occl = 1; s->depth = VX_DEPTH_FULL;
        s->hints = 0;           /* owner 2026-10-15: "unnecessary texts that cost a lot" */
        break;
    case VX_PROF_SMOOTH:        /* as steady as possible */
        s->stars = VX_STARS_QUARTER; s->plane = VX_PLANE_SIMPLE; s->shield = VX_SHIELD_BARS;
        s->attract = VX_ATTRACT_SHORT; s->budget = 1; s->trench = VX_TRENCH_SIMPLE; s->occl = 1; s->depth = VX_DEPTH_FULL;
        s->hints = 0;
        break;
    default:
        return;
    }
    s->profile = profile;
}

void vx_settings_defaults(vx_settings *s)
{
    memset(s, 0, sizeof *s);
    vx_settings_apply_profile(s, VX_PROF_BALANCED);
    s->bright = 72;         /* a normal stroke well below the maximum, so the fireballs can be brighter (render.c) */
    s->hz = 50;
    /* Picture size: 0 = from the console's calibrated window (the kit's WIN X / WIN Y, set in
     * its wizard with buttons 2+3 at start-up; render.c vx_pic_size). VERTICAL (owner's
     * requirement 2026-10-15: the whole tube, nothing cut off, the sight always on the glass)
     * fills the window, the objects keep the arcade proportions; HORIZONTAL: rotated, the plain
     * 4:3 picture along the long axis. */
    s->cfgver = 8;
    s->orient = VX_ORIENT_VERTICAL;
    s->pic[VX_ORIENT_VERTICAL].win_x = 0;
    s->pic[VX_ORIENT_VERTICAL].hud_sx = 1000;
    s->pic[VX_ORIENT_VERTICAL].hud_sy = 1000;
    s->pic[VX_ORIENT_VERTICAL].hud_y = 0;
    s->pic[VX_ORIENT_VERTICAL].trench_w = 1000;
    s->pic[VX_ORIENT_HORIZONTAL].trench_w = 1150;   /* owner 2026-10-15: "the trench looks a little narrow in horizontal" */
    s->pic[VX_ORIENT_HORIZONTAL].hud_sx = 1000;
    s->pic[VX_ORIENT_HORIZONTAL].hud_sy = 1000;
    s->invert_y = 0;
    s->entry_steer = 0;     /* the arcade's sight centres when released (owner 2026-10-26) */
    s->sens = 1000;
    s->pace = 1;
    s->hitbox = 1;          /* owner 2026-10-15: "the enemies' hit box a little larger, not much" */
    s->sound = 1;
    s->volume = 192;
}

/* ── Text file ───────────────────────────────────────────────────────────── */
typedef struct field { const char *name; int32_t *v; int32_t lo, hi; } field;

static int fields(vx_settings *s, field *f)
{
    int n = 0;
#define F(nm, var, l, h) f[n].name = nm; f[n].v = &s->var; f[n].lo = l; f[n].hi = h; n++
    F("cfgver", cfgver, 0, 99);
    F("profile", profile, 0, VX_PROF_N - 1);
    F("stars", stars, 0, VX_STARS_N - 1);
    F("plane", plane, 0, VX_PLANE_N - 1);
    F("shield", shield, 0, VX_SHIELD_N - 1);
    F("attract", attract, 0, VX_ATTRACT_N - 1);
    F("trench", trench, 0, VX_TRENCH_N - 1);
    F("occl", occl, 0, 1);
    F("depth", depth, 0, VX_DEPTH_FULL);
    F("budget", budget, 0, 1);
    F("hints", hints, 0, 1);
    F("bright", bright, 20, 127);
    F("hz", hz, 50, 60);
    F("orient", orient, 0, VX_ORIENT_N - 1);
    F("size_x", pic[0].size_x, 0, 32000);
    F("size_y", pic[0].size_y, 0, 24000);
    F("off_x", pic[0].off_x, -8000, 8000);
    F("off_y", pic[0].off_y, -8000, 8000);
    F("hsize_x", pic[1].size_x, 0, 32000);
    F("hsize_y", pic[1].size_y, 0, 24000);
    F("hoff_x", pic[1].off_x, -8000, 8000);
    F("hoff_y", pic[1].off_y, -8000, 8000);
    F("win_x", pic[0].win_x, 0, 24000);
    F("hud_sx", pic[0].hud_sx, 300, 1200);
    F("hud_sy", pic[0].hud_sy, 300, 1200);
    F("hud_x", pic[0].hud_x, -8000, 8000);
    F("hud_y", pic[0].hud_y, -8000, 8000);
    F("hwin_x", pic[1].win_x, 0, 24000);
    F("hhud_sx", pic[1].hud_sx, 300, 1200);
    F("hhud_sy", pic[1].hud_sy, 300, 1200);
    F("hhud_x", pic[1].hud_x, -8000, 8000);
    F("hhud_y", pic[1].hud_y, -8000, 8000);
    F("trench_w", pic[0].trench_w, 0, 2000);
    F("htrench_w", pic[1].trench_w, 0, 2000);
    F("invert_y", invert_y, 0, 1);
    F("entry_steer", entry_steer, 0, 1);
    F("sens", sens, 500, 2000);
    F("pace", pace, 0, 2);
    F("hitbox", hitbox, 0, 1);
    F("sound", sound, 0, 1);
    F("volume", volume, 0, 256);
    F("cal_known", cal_known, 0, 1);
    F("cal_cx", cal_cx, -64, 64);
    F("cal_cy", cal_cy, -64, 64);
    F("cal_minx", cal_minx, -128, 0);
    F("cal_maxx", cal_maxx, 0, 127);
    F("cal_miny", cal_miny, -128, 0);
    F("cal_maxy", cal_maxy, 0, 127);
#undef F
    return n;
}

static uint8_t s_buf[1024];

int vx_settings_load(void) { return vx_settings_load_from(CFG_PATH); }

int vx_settings_load_from(const char *path)
{
    uint32_t n = vx_file_read(path, s_buf, sizeof s_buf - 1);
    if (!n) return 0;
    s_buf[n] = 0;
    static field f[56];      /* static: FatFs still runs below this, core 0 has 4 KB of stack */
    int nf = fields(&vx_set, f);
    char *p = (char *)s_buf;
    while (*p) {
        char *name = p;
        while (*p && *p != ' ' && *p != '\n' && *p != '\r') p++;
        int nlen = (int)(p - name);
        while (*p == ' ') p++;
        int neg = 0;
        int32_t v = 0;
        int digits = 0;
        if (*p == '-') { neg = 1; p++; }
        while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; digits++; }
        if (neg) v = -v;
        while (*p && *p != '\n') p++;
        if (*p == '\n') p++;
        if (!digits) continue;
        for (int i = 0; i < nf; i++) {
            if ((int)strlen(f[i].name) == nlen && !memcmp(f[i].name, name, (size_t)nlen)) {
                if (v < f[i].lo) v = f[i].lo;
                if (v > f[i].hi) v = f[i].hi;
                *f[i].v = v;
            }
        }
    }
    /* A file from before the picture size came from the console's window (cfgver < 4; < 2:
     * cropped picture, 25333 wide; 2: the 4:3 picture on the width only; 3: fixed 16500 x 19500):
     * both placements to the new defaults, the rest stays. */
    if (vx_set.cfgver < 4) {
        vx_settings def;
        vx_settings_defaults(&def);
        vx_set.pic[VX_ORIENT_VERTICAL] = def.pic[VX_ORIENT_VERTICAL];
        vx_set.pic[VX_ORIENT_HORIZONTAL] = def.pic[VX_ORIENT_HORIZONTAL];
        /* the number was the default of the first builds and survived in a CUSTOM profile
         * (owner 2026-10-15: "still a number instead of the bars") */
        if (vx_set.shield == VX_SHIELD_NUMBER) vx_set.shield = VX_SHIELD_BARS;
    }
    /* cfgver < 5: the old default brightness 96 left no room for brighter fireballs */
    if (vx_set.cfgver < 5) {
        if (vx_set.bright == 96) vx_set.bright = 72;
    }
    /* cfgver < 6: the trench width is new */
    if (vx_set.cfgver < 6) {
        vx_set.pic[VX_ORIENT_VERTICAL].trench_w = 1000;
        vx_set.pic[VX_ORIENT_HORIZONTAL].trench_w = 1150;
        vx_set.cfgver = 6;
    }
    /* cfgver < 7: depth was on/off, 1 meant the full levels */
    if (vx_set.cfgver < 7) {
        if (vx_set.depth) vx_set.depth = VX_DEPTH_FULL;
        vx_set.cfgver = 7;
    }
    /* cfgver < 8: INITIALS SIGHT came with STAYS as the default for a day; it centres again */
    if (vx_set.cfgver < 8) {
        vx_set.entry_steer = 0;
        vx_set.cfgver = 8;
    }
    /* A chosen profile determines the savings; only CUSTOM takes them individually. */
    if (vx_set.profile != VX_PROF_CUSTOM) vx_settings_apply_profile(&vx_set, vx_set.profile);
    return 1;
}

static int put_int(char *d, int32_t v)
{
    char t[12];
    int n = 0, k = 0;
    uint32_t u = v < 0 ? (uint32_t)-v : (uint32_t)v;
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) d[k++] = '-';
    while (n) d[k++] = t[--n];
    return k;
}

int vx_settings_save(void)
{
    static field f[56];      /* static: FatFs still runs below this, core 0 has 4 KB of stack */
    int nf = fields(&vx_set, f);
    int p = 0;
    for (int i = 0; i < nf && p < (int)sizeof s_buf - 40; i++) {
        for (const char *c = f[i].name; *c; c++) s_buf[p++] = (uint8_t)*c;
        s_buf[p++] = ' ';
        p += put_int((char *)s_buf + p, *f[i].v);
        s_buf[p++] = '\n';
    }
    return vx_file_write(CFG_PATH, s_buf, (uint32_t)p);
}

/* ── NOVRAM ──────────────────────────────────────────────────────────────── */
static uint32_t s_nv_saved;

void vx_nvram_load(sw_machine *m)
{
    uint8_t nv[256];
    if (vx_file_read(NV_PATH, nv, sizeof nv) == sizeof nv) memcpy(m->nvstore, nv, sizeof nv);
    s_nv_saved = m->nv_stores;
}

void vx_nvram_save_if_changed(sw_machine *m)
{
    if (m->nv_stores == s_nv_saved) return;
    s_nv_saved = m->nv_stores;
    vx_file_write(NV_PATH, m->nvstore, sizeof m->nvstore);
}
