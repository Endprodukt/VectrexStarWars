/* menu.c - options menu and calibration screens.
 *
 * Opening: buttons 3+4 together for half a second (at any time; the game stands still
 * meanwhile). Stick up/down selects a line, left/right changes it, button 1 opens a
 * page or executes a line, button 4 goes back (on the main page: save and continue
 * playing).
 *
 * Pages:
 *   MAIN      profile (ARCADE / BALANCED / SMOOTH), the sub-pages, SAVE AND EXIT
 *   GRAPHICS  every saving individually (changing makes the profile CUSTOM),
 *             brightness, refresh rate, game speed
 *   CONTROLS  invert Y, sensitivity, relearn the calibration; shows the stick raw
 *             and calibrated
 *   SCREEN    picture size and position, position and size of the HUD, with a test
 *             pattern (edge of the arcade frame, centre, circle, sample HUD)
 *   GAME      the game's options from its NOVRAM (shields, difficulty, bonus
 *             shields, music in attract mode); there are no coins (FREE PLAY)
 *
 * Drawn in the arcade font (render.c, vx_text), few lines per page: every line of
 * text costs strokes, and the menu should stand as steady as the game.
 */
#include "vx.h"

#include <string.h>

#include "game/game.h"

enum { P_MAIN, P_GRAPHICS, P_CONTROLS, P_SCREEN, P_GAME, P_N };

enum {
    L_NONE,
    /* MAIN */
    L_PROFILE, L_ORIENT, L_GO_GRAPHICS, L_GO_CONTROLS, L_GO_SCREEN, L_GO_GAME, L_EXIT,
    /* GRAPHICS */
    L_STARS, L_PLANE, L_SHIELD, L_ATTRACT, L_HINTS, L_TRENCH, L_OCCL, L_DEPTH, L_BUDGET, L_BRIGHT, L_HZ, L_PACE,
    /* CONTROLS */
    L_INVERT, L_SENS, L_RECAL, L_ENTRY,
    /* SCREEN */
    L_SIZE_X, L_SIZE_Y, L_OFF_X, L_OFF_Y, L_WIN_X, L_HUD_SX, L_HUD_SY, L_HUD_X, L_HUD_Y, L_TRENCH_W, L_BEAM, L_SCREEN_RESET,
    /* GAME */
    L_OPT_BONUS, L_OPT_SHIELDS, L_OPT_DIFF, L_OPT_BSHIELDS, L_OPT_MUSIC, L_SOUND, L_VOLUME, L_HITBOX,
    L_BACK
};

typedef struct page { const char *title; uint8_t lines[13]; } page;

static const page PAGES[P_N] = {
    { "OPTIONS",  { L_PROFILE, L_ORIENT, L_GO_GRAPHICS, L_GO_CONTROLS, L_GO_SCREEN, L_GO_GAME, L_EXIT } },
    { "GRAPHICS", { L_STARS, L_PLANE, L_SHIELD, L_ATTRACT, L_HINTS, L_TRENCH, L_OCCL, L_DEPTH, L_BUDGET, L_BRIGHT, L_HZ, L_PACE, L_BACK } },
    { "CONTROLS", { L_INVERT, L_SENS, L_ENTRY, L_RECAL, L_BACK } },
    /* SCREEN: only what fits the picture to the glass (owner 2026-10-15: "far too crowded, duplicate
     * options"); VISIBLE WIDTH and the HUD scale stay in the file (win_x, hud_sx/sy), without a line */
    { "SCREEN",   { L_SIZE_X, L_SIZE_Y, L_OFF_X, L_OFF_Y, L_HUD_X, L_HUD_Y, L_TRENCH_W, L_BEAM, L_SCREEN_RESET, L_BACK } },
    { "GAME",     { L_SOUND, L_VOLUME, L_HITBOX, L_OPT_SHIELDS, L_OPT_DIFF, L_OPT_BSHIELDS, L_OPT_BONUS, L_OPT_MUSIC, L_BACK } },
};

static const char *const PROFILE_NAME[VX_PROF_N] = { "ARCADE", "BALANCED", "SMOOTH", "CUSTOM" };
static const char *const STARS_NAME[VX_STARS_N] = { "ALL", "HALF", "QUARTER", "OFF" };
static const char *const PLANE_NAME[VX_PLANE_N] = { "ON", "GUNS ONLY", "NOSE ONLY", "OFF", "SIMPLE" };
static const char *const SHIELD_NAME[VX_SHIELD_N] = { "GAUGE", "NUMBER", "BARS" };
static const char *const ATTRACT_NAME[VX_ATTRACT_N] = { "FULL", "SHORT" };
static const char *const TRENCH_NAME[VX_TRENCH_N] = { "FULL", "SIMPLE" };
/* dim tubes (user request 2026-10-26: towers hardly visible at full strength, flat without it) */
static const char *const DEPTH_NAME[VX_DEPTH_N] = { "OFF", "LOW", "MEDIUM", "HIGH", "FULL" };
static const char *const PACE_NAME[3] = { "LIKE 6809", "ARCADE", "20 FPS" };
static const char *const OFFON[2] = { "OFF", "ON" };
static const char *const ORIENT_NAME[VX_ORIENT_N] = { "VERTICAL", "HORIZONTAL" };

/* Game options: number in the NOVRAM (sw_option_get/set, T.OPT) and their values, like the
 * arcade's option page (Star Wars Enhanced src/platform/menu.c). */
static const char *const BONUS_VALUE[8] = { "NONE", "2 GIVES 1", "4 GIVES 1", "4 GIVES 2", "5 GIVES 1", "3 GIVES 1", "NONE", "NONE" };
static const char *const SHIELDS_VALUE[4] = { "6", "7", "8", "9" };
static const char *const DIFF_VALUE[4] = { "EASY", "MODERATE", "HARD", "HARDEST" };
static const char *const BSHIELDS_VALUE[4] = { "0", "1", "2", "3" };
static const char *const MUSIC_VALUE[2] = { "YES", "NO" };

static int s_active, s_page, s_sel, s_rep, s_repdir, s_fresh;   /* s_fresh: the frame in which the menu opened (its button does not count) */
static vx_settings s_before;     /* to detect whether saving is needed */

int vx_menu_active(void) { return s_active; }

void vx_menu_open(sw_machine *m)
{
    (void)m;
    s_active = 1;
    s_page = P_MAIN;
    s_sel = 0;
    s_rep = 0;
    s_before = vx_set;
    s_fresh = 1;
}

static int nlines(int p)
{
    int n = 0;
    while (n < 13 && PAGES[p].lines[n]) n++;
    return n;
}

static int step(int v, int d, int lo, int hi, int wrap)
{
    v += d;
    if (v < lo) v = wrap ? hi : lo;
    if (v > hi) v = wrap ? lo : hi;
    return v;
}

static void custom(void) { vx_set.profile = VX_PROF_CUSTOM; }
static void beam_pattern(void);

/* Change a line (d = -1/+1) or execute it (d = 0, button 1). */
static void change(sw_machine *m, int line, int d)
{
    int max = 0;
    switch (line) {
    case L_PROFILE:
        if (d) {
            int p = step(vx_set.profile, d, 0, VX_PROF_N - 2, 1);   /* CUSTOM is not chosen */
            vx_settings_apply_profile(&vx_set, p);
        }
        break;
    case L_GO_GRAPHICS: if (!d) { s_page = P_GRAPHICS; s_sel = 0; } break;
    case L_GO_CONTROLS: if (!d) { s_page = P_CONTROLS; s_sel = 0; } break;
    case L_GO_SCREEN:   if (!d) { s_page = P_SCREEN; s_sel = 0; } break;
    case L_GO_GAME:     if (!d) { s_page = P_GAME; s_sel = 0; } break;
    case L_EXIT:        if (!d) s_active = 0; break;
    case L_ORIENT:      vx_set.orient = step(vx_set.orient, d ? d : 1, 0, VX_ORIENT_N - 1, 1); break;
    case L_BACK:        if (!d) { s_page = P_MAIN; s_sel = 0; } break;
    case L_STARS:   if (d) { vx_set.stars = step(vx_set.stars, d, 0, VX_STARS_N - 1, 1); custom(); } break;
    case L_PLANE:   if (d) { vx_set.plane = step(vx_set.plane, d, 0, VX_PLANE_N - 1, 1); custom(); } break;
    case L_SHIELD:  if (d) { vx_set.shield = step(vx_set.shield, d, 0, VX_SHIELD_N - 1, 1); custom(); } break;
    case L_ATTRACT: if (d) { vx_set.attract = step(vx_set.attract, d, 0, VX_ATTRACT_N - 1, 1); custom(); } break;
    case L_HINTS:   if (d) { vx_set.hints = !vx_set.hints; custom(); } break;
    case L_TRENCH:  if (d) { vx_set.trench = step(vx_set.trench, d, 0, VX_TRENCH_N - 1, 1); custom(); } break;
    case L_OCCL:    if (d) { vx_set.occl = !vx_set.occl; custom(); } break;
    case L_DEPTH:   if (d) { vx_set.depth = step(vx_set.depth, d, 0, VX_DEPTH_N - 1, 1); custom(); } break;
    case L_BUDGET:  if (d) { vx_set.budget = !vx_set.budget; custom(); } break;
    case L_BRIGHT:  vx_set.bright = step(vx_set.bright, d * 4, 40, 127, 0); break;
    case L_HZ:      if (d) vx_set.hz = vx_set.hz == 50 ? 60 : 50; break;
    case L_PACE:
        if (d) {
            /* shown in the order 0 (like the 6809), 1 (arcade), 2 (20/s) */
            vx_set.pace = step(vx_set.pace, d, 0, 2, 1);
            m->steady = (uint8_t)vx_set.pace;
        }
        break;
    case L_INVERT:  if (d) vx_set.invert_y = !vx_set.invert_y; break;
    case L_ENTRY:   if (d) vx_set.entry_steer = !vx_set.entry_steer; break;
    case L_SENS:    vx_set.sens = step(vx_set.sens, d * 50, 500, 2000, 0); break;
    case L_RECAL:   if (!d) vx_input_reset_cal(); break;
    case L_SOUND:   if (d) vx_set.sound = !vx_set.sound; break;
    case L_HITBOX:  if (d) { vx_set.hitbox = !vx_set.hitbox; m->hit_fudge = vx_set.hitbox ? SW_HIT_FUDGE : 0; } break;
    case L_VOLUME:  vx_set.volume = step(vx_set.volume, d * 16, 0, 256, 0); break;
    case L_SIZE_X: case L_SIZE_Y: {
        /* 0 in the settings = the console's window; stepping starts from the effective value */
        int32_t sx, sy;
        vx_pic_size(vx_set.orient, &sx, &sy);
        if (line == L_SIZE_X) vx_cur_pic()->size_x = step(sx, d * 100, 4000, 32000, 0);
        else vx_cur_pic()->size_y = step(sy, d * 100, 3000, 24000, 0);
        break;
    }
    case L_OFF_X:   vx_cur_pic()->off_x = step(vx_cur_pic()->off_x, d * 100, -8000, 8000, 0); break;
    case L_OFF_Y:   vx_cur_pic()->off_y = step(vx_cur_pic()->off_y, d * 100, -8000, 8000, 0); break;
    case L_WIN_X:   vx_cur_pic()->win_x = step(vx_cur_pic()->win_x, d * 100, 0, 24000, 0); break;
    case L_HUD_SX:  vx_cur_pic()->hud_sx = step(vx_cur_pic()->hud_sx, d * 10, 300, 1200, 0); break;
    case L_HUD_SY:  vx_cur_pic()->hud_sy = step(vx_cur_pic()->hud_sy, d * 10, 300, 1200, 0); break;
    case L_HUD_X:   vx_cur_pic()->hud_x = step(vx_cur_pic()->hud_x, d * 100, -8000, 8000, 0); break;
    case L_HUD_Y:   vx_cur_pic()->hud_y = step(vx_cur_pic()->hud_y, d * 100, -8000, 8000, 0); break;
    case L_TRENCH_W: vx_cur_pic()->trench_w = step(vx_cur_pic()->trench_w ? vx_cur_pic()->trench_w : 1000, d * 50, 700, 1600, 0); break;
    case L_BEAM:
        /* the kit's calibration screen (uvm2_config_wizard): ZERO straightens text that leans,
         * TAIL closes shapes, SCALE sets the size; it saves config/uvm2.cfg for every game.
         * Without this line it only opened with buttons 2+3 held at start-up (user feedback
         * 2026-10-26: "no option to straighten the text") */
        if (!d) { vx_beam_wizard(beam_pattern); vx_input_hold(); }
        break;
    case L_SCREEN_RESET:
        if (!d) {
            vx_settings def;
            vx_settings_defaults(&def);
            *vx_cur_pic() = def.pic[vx_set.orient == VX_ORIENT_HORIZONTAL];   /* only the selected orientation */
        }
        break;
    case L_OPT_BONUS: case L_OPT_SHIELDS: case L_OPT_DIFF: case L_OPT_BSHIELDS: case L_OPT_MUSIC:
        if (d) {
            int i = line == L_OPT_BONUS ? 3 : line == L_OPT_SHIELDS ? 4 : line == L_OPT_DIFF ? 5 : line == L_OPT_BSHIELDS ? 6 : 7;
            sw_option_set(m, i, step(sw_option_get(m, i, &max), d, 0, max, 1));
        }
        break;
    default:
        break;
    }
}

static int is_number_line(int line)
{
    return line == L_BRIGHT || line == L_SENS || line == L_VOLUME || (line >= L_SIZE_X && line <= L_TRENCH_W);
}

/* Label and value of a line. */
static const char *label_of(const sw_machine *m, int line, char *val)
{
    int max, v;
    val[0] = 0;
    switch (line) {
    case L_PROFILE:     strcpy(val, PROFILE_NAME[vx_set.profile]); return "PROFILE";
    case L_GO_GRAPHICS: return "GRAPHICS";
    case L_GO_CONTROLS: return "CONTROLS";
    case L_GO_SCREEN:   return "SCREEN CALIBRATION";
    case L_GO_GAME:     return "GAME OPTIONS";
    case L_EXIT:        return "SAVE AND EXIT";
    case L_ORIENT:      strcpy(val, ORIENT_NAME[vx_set.orient]); return "PICTURE";
    case L_BACK:        return "BACK";
    case L_STARS:       strcpy(val, STARS_NAME[vx_set.stars]); return "STARS";
    case L_PLANE:       strcpy(val, PLANE_NAME[vx_set.plane]); return "NOSE AND GUNS";
    case L_SHIELD:      strcpy(val, SHIELD_NAME[vx_set.shield]); return "SHIELD";
    case L_ATTRACT:     strcpy(val, ATTRACT_NAME[vx_set.attract]); return "ATTRACT TEXT";
    case L_HINTS:       strcpy(val, OFFON[vx_set.hints != 0]); return "HINT TEXTS";
    case L_TRENCH:      strcpy(val, TRENCH_NAME[vx_set.trench]); return "TRENCH DETAIL";
    case L_OCCL:        strcpy(val, OFFON[vx_set.occl != 0]); return "SOLID BARRIERS";
    case L_DEPTH:       strcpy(val, DEPTH_NAME[vx_set.depth]); return "DEPTH SHADING";
    case L_BUDGET:      strcpy(val, OFFON[vx_set.budget != 0]); return "BUDGET LIMIT";
    case L_BRIGHT:      return "BRIGHTNESS";
    case L_HZ:          strcpy(val, vx_set.hz == 60 ? "60" : "50"); return "REFRESH";
    case L_PACE:        strcpy(val, PACE_NAME[vx_set.pace]); return "GAME SPEED";
    case L_INVERT:      strcpy(val, OFFON[vx_set.invert_y != 0]); return "INVERT Y";
    case L_ENTRY:       strcpy(val, vx_set.entry_steer ? "STAYS" : "CENTERS"); return "INITIALS SIGHT";
    case L_SENS:        return "SENSITIVITY";
    case L_RECAL:       return "RELEARN STICK";
    case L_SOUND:       strcpy(val, OFFON[vx_set.sound != 0]); return "SOUND";
    case L_HITBOX:      strcpy(val, vx_set.hitbox ? "WIDER" : "ARCADE"); return "HIT BOX";
    case L_VOLUME:      return "VOLUME";
    case L_SIZE_X:      return "SIZE X";
    case L_SIZE_Y:      return "SIZE Y";
    case L_OFF_X:       return "POSITION X";
    case L_OFF_Y:       return "POSITION Y";
    case L_WIN_X:       return "VISIBLE WIDTH";
    case L_HUD_SX:      return "HUD WIDTH";
    case L_HUD_SY:      return "HUD HEIGHT";
    case L_HUD_X:       return "HUD X";
    case L_HUD_Y:       return "HUD Y";
    case L_TRENCH_W:    return "TRENCH WIDTH";
    case L_BEAM:        return "BEAM CALIBRATION";
    case L_SCREEN_RESET: return "DEFAULTS";
    case L_OPT_BONUS:    v = sw_option_get(m, 3, &max); strcpy(val, BONUS_VALUE[v & 7]); return "BONUS ADDER";
    case L_OPT_SHIELDS:  v = sw_option_get(m, 4, &max); strcpy(val, SHIELDS_VALUE[v & 3]); return "SHIELDS";
    case L_OPT_DIFF:     v = sw_option_get(m, 5, &max); strcpy(val, DIFF_VALUE[v & 3]); return "DIFFICULTY";
    case L_OPT_BSHIELDS: v = sw_option_get(m, 6, &max); strcpy(val, BSHIELDS_VALUE[v & 3]); return "BONUS SHIELDS";
    case L_OPT_MUSIC:    v = sw_option_get(m, 7, &max); strcpy(val, MUSIC_VALUE[v & 1]); return "ATTRACT MUSIC";
    default:            return "";
    }
}

static int number_of(int line)
{
    switch (line) {
    case L_BRIGHT: return vx_set.bright;
    case L_SENS: return vx_set.sens;
    case L_VOLUME: return vx_set.volume;
    case L_SIZE_X: case L_SIZE_Y: {
        int32_t sx, sy;
        vx_pic_size(vx_set.orient, &sx, &sy);
        return line == L_SIZE_X ? sx : sy;
    }
    case L_OFF_X: return vx_cur_pic()->off_x;
    case L_OFF_Y: return vx_cur_pic()->off_y;
    case L_WIN_X: return vx_cur_pic()->win_x;
    case L_HUD_SX: return vx_cur_pic()->hud_sx;
    case L_HUD_SY: return vx_cur_pic()->hud_sy;
    case L_HUD_X: return vx_cur_pic()->hud_x;
    case L_HUD_Y: return vx_cur_pic()->hud_y;
    case L_TRENCH_W: return vx_cur_pic()->trench_w ? vx_cur_pic()->trench_w : 1000;
    default: return 0;
    }
}

static void itoa_s(int v, char *d)
{
    char t[12];
    int n = 0, k = 0;
    unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) d[k++] = '-';
    while (n) d[k++] = t[--n];
    d[k] = 0;
}

/* ── Test pattern of the picture calibration ─────────────────────────────── */
/* TRENCH WIDTH: a trench instead of the circle, stretched across like the game's (render.c
 * sb_map: trench lines about the picture centre by trench_w / 1000), so the width can be judged
 * from the menu (owner 2026-10-26: "pointless if you cannot see a trench"). Walls and floor as
 * open sections receding to the vanishing point (VANISH_Y in render.c), joined by the long lines. */
static void trench_pattern(void)
{
    const vx_pic *p = vx_cur_pic();
    const int32_t tw = p->trench_w ? p->trench_w : 1000, ox = p->off_x;
    const int32_t vy = -26 * 256, hw = 14000, fy = -39000, ty = 38400;     /* x256: vanishing point, half width, floor, top */
    static const int16_t F[5] = { 256, 150, 88, 52, 30 };                   /* 1/256: depth of each section */
    int32_t px[4] = { 0 }, py[4] = { 0 }, qx[4], qy[4];
    for (int i = 0; i < 5; i++) {
        const int32_t ax[4] = { -hw, -hw, hw, hw }, ay[4] = { ty, fy, fy, ty };
        for (int k = 0; k < 4; k++) {
            int32_t x = ax[k] * F[i] / 256, y = vy + (ay[k] - vy) * F[i] / 256;
            vx_map(x, y, 0, &qx[k], &qy[k]);
            qx[k] = ox + (int32_t)((int64_t)(qx[k] - ox) * tw / 1000);
        }
        const int b = 100 - i * 14;
        vx_line(qx[0], qy[0], qx[1], qy[1], b);
        vx_line(qx[1], qy[1], qx[2], qy[2], b);
        vx_line(qx[2], qy[2], qx[3], qy[3], b);
        if (i) for (int k = 0; k < 4; k++) vx_line(px[k], py[k], qx[k], qy[k], 70);
        for (int k = 0; k < 4; k++) { px[k] = qx[k]; py[k] = qy[k]; }
    }
}

/* BEAM CALIBRATION: the reference to judge ZERO by (owner 2026-10-26: "a line or two of text
 * with a straight line above, to know what it must lie against"). Rows of the arcade font drawn
 * exactly like the game's text, under one long line and beside another: a long line is one ramp
 * and barely carries a wrong zero, a row of text is many short ones and leans. Right when every
 * row runs parallel to the top line and the columns stand parallel to the left one. Also the
 * figure the kit's wizard shows for its other fields (its ZERO page has its own, the same idea
 * in the SDK's font). Device units, upper half: the wizard's list is in the lower half. */
static void beam_pattern(void)
{
    static const char *const ROWS[] = { "HIGH SCORES", "1. OBI   1,285,353", "2. WAN   1,110,936", "3. HAN   1,024,650" };
    const int32_t left = -12600, top = 13600, x = -12000, size = 760, step = 1700;
    int32_t y = top - 400 - size;
    vx_line(left, top, -left, top, 110);                                  /* the top line */
    vx_line(left, top, left, y - 3 * step - 900, 110);                    /* the left line */
    for (unsigned r = 0; r < sizeof ROWS / sizeof ROWS[0]; r++, y -= step) vx_text(x, y, size, 100, ROWS[r]);
}

static void screen_pattern(int line)
{
    /* Edge of the arcade frame (where the positions reach), centre cross, circle: as the
     * arcade machine would show them, in the mapping of the flight and with the values
     * being adjusted right now */
    vx_map_mode(0);
    int32_t xl, yb, xr, yt;
    vx_map(-32640, -39168, 0, &xl, &yb);
    vx_map(32640, 38400, 0, &xr, &yt);
    vx_line(xl, yb, xr, yb, 60);
    vx_line(xr, yb, xr, yt, 60);
    vx_line(xr, yt, xl, yt, 60);
    vx_line(xl, yt, xl, yb, 60);
    /* the visible window across (VISIBLE WIDTH): drawing goes up to there */
    const vx_pic *p = vx_cur_pic();
    if (p->win_x > 0) {
        vx_line(-p->win_x, yb, -p->win_x, yt, 100);
        vx_line(p->win_x, yb, p->win_x, yt, 100);
    }
    if (line == L_TRENCH_W) { trench_pattern(); return; }
    if (line == L_BEAM) { beam_pattern(); return; }
    int32_t cx, cy, ex, ey;
    vx_map(0, 0, 0, &cx, &cy);
    /* Radius 64 x units; equally long on the glass are 64 * 303 / 255 * 4 / 3 y units (the arcade
     * frame is 4:3 wide but 255 x 303 units large). The circle is an object around the centre
     * (shape mapping, render.c): round when the picture size is right. */
    vx_map_obj(64 * 256, 64 * 256 * 303 * 4 / (255 * 3), 0, 0, 0, &ex, &ey);
    int32_t rx = ex - cx, ry = ey - cy;
    /* circle of 16 strokes (sine in 1/1024, 22.5 degree steps) */
    static const int16_t S16[17] = { 0, 392, 724, 946, 1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392, 0 };
    for (int i = 0; i < 16; i++) {
        int c0 = S16[(i + 4) % 16], s0 = S16[i], c1 = S16[(i + 5) % 16], s1 = S16[i + 1];
        vx_line(cx + rx * c0 / 1024, cy + ry * s0 / 1024, cx + rx * c1 / 1024, cy + ry * s1 / 1024, 50);
    }
    vx_line(cx - 600, cy, cx + 600, cy, 80);
    vx_line(cx, cy - 600, cx, cy + 600, 80);
    /* sample HUD in the places of the real one (score top left and right, shield at the top) */
    int32_t hx, hy;
    vx_map(-28000, 34000, 1, &hx, &hy);
    vx_text(hx, hy, 700, 90, "000000");
    vx_map(12000, 34000, 1, &hx, &hy);
    vx_text(hx, hy, 700, 90, "000000");
    vx_map(-2000, 36000, 1, &hx, &hy);
    vx_text(hx, hy, 700, 90, "III");           /* the shield bars */
}

static void controls_view(void)
{
    /* stick: square = full travel, dot = calibrated deflection, cross = raw */
    const int32_t cx = 9000, cy = -12000, r = 3500;
    vx_line(cx - r, cy - r, cx + r, cy - r, 50);
    vx_line(cx + r, cy - r, cx + r, cy + r, 50);
    vx_line(cx + r, cy + r, cx - r, cy + r, 50);
    vx_line(cx - r, cy + r, cx - r, cy - r, 50);
    int32_t px = cx + vx_in.ax * r / 1024, py = cy + vx_in.ay * r / 1024;
    vx_line(px - 250, py, px + 250, py, 120);
    vx_line(px, py - 250, px, py + 250, 120);
    int32_t qx = cx + vx_in.jx * r / 128, qy = cy + vx_in.jy * r / 128;
    vx_line(qx - 150, qy - 150, qx + 150, qy + 150, 60);
    vx_line(qx - 150, qy + 150, qx + 150, qy - 150, 60);
    /* what has been learned, and the pass of RELEARN STICK */
    char t[64], n[12];
    int k = 0;
    const char *s = "CENTER ";
    while (*s) t[k++] = *s++;
    itoa_s(vx_set.cal_cx, n); for (const char *c = n; *c; c++) t[k++] = *c; t[k++] = ' ';
    itoa_s(vx_set.cal_cy, n); for (const char *c = n; *c; c++) t[k++] = *c;
    s = "  RANGE "; while (*s) t[k++] = *s++;
    itoa_s(vx_set.cal_minx, n); for (const char *c = n; *c; c++) t[k++] = *c; t[k++] = ' ';
    itoa_s(vx_set.cal_maxx, n); for (const char *c = n; *c; c++) t[k++] = *c; t[k++] = ' ';
    itoa_s(vx_set.cal_miny, n); for (const char *c = n; *c; c++) t[k++] = *c; t[k++] = ' ';
    itoa_s(vx_set.cal_maxy, n); for (const char *c = n; *c; c++) t[k++] = *c;
    t[k] = 0;
    vx_text(-14500, -17000, 520, 55, t);
    if (vx_in.relearn) {
        vx_text(-14500, -8500, 650, 120, "MOVE STICK ALL WAYS");
        vx_text(-14500, -10300, 650, 120, "THEN LET IT GO");
        itoa_s((vx_in.relearn + 49) / 50, n);
        vx_text(-14500, -12100, 650, 120, n);
    }
}

void vx_menu_frame(sw_machine *m)
{
    const int n = nlines(s_page);
    if (s_sel >= n) s_sel = n - 1;
    /* stick with repeat: at once, then every 3 frames after 12 */
    int dir = 0;
    if (vx_in.jy > 64) dir = 1; else if (vx_in.jy < -64) dir = 2;
    else if (vx_in.jx > 64) dir = 3; else if (vx_in.jx < -64) dir = 4;
    int fire = 0;
    if (dir != s_repdir) { s_repdir = dir; s_rep = 0; fire = dir != 0; }
    else if (dir) { s_rep++; if (s_rep > 12 && (s_rep % 3) == 0) fire = 1; }
    const int line = PAGES[s_page].lines[s_sel];
    if (fire) {
        if (dir == 1) s_sel = (s_sel + n - 1) % n;
        else if (dir == 2) s_sel = (s_sel + 1) % n;
        else change(m, line, dir == 3 ? 1 : -1);
    }
    const uint8_t pressed = s_fresh ? 0 : vx_in.pressed;
    s_fresh = 0;
    if (pressed & 1) change(m, line, 0);
    if (pressed & 8) {
        if (s_page == P_MAIN) s_active = 0;
        else { s_page = P_MAIN; s_sel = 0; }
    }
    if (vx_input_menu_combo()) s_active = 0;

    if (!s_active) {
        if (memcmp(&s_before, &vx_set, sizeof vx_set) != 0) vx_settings_save();
        return;
    }

    /* draw */
    const int32_t size = 820, lh = 1850, x0 = -14500;
    int32_t y = 15000;
    const char *t = PAGES[s_page].title;
    if (s_page == P_SCREEN) {
        /* The test pattern needs the room: only the selected line, below the picture. */
        char val[24];
        const char *lab = label_of(m, line, val);
        if (is_number_line(line)) itoa_s(number_of(line), val);
        screen_pattern(line);
        int32_t w = vx_text_width(size, lab);
        vx_text(-w / 2, 3600, size, 120, lab);
        if (val[0]) vx_text(-vx_text_width(size, val) / 2, 1800, size, 120, val);
        vx_text(-vx_text_width(size, t) / 2, -3000, size, 70, t);
        {   /* what the pattern is for */
            const char *h = line == L_TRENCH_W ? "WIDEN THE TRENCH TO TASTE" :
                            line == L_BEAM ? "ROWS PARALLEL TO THE TOP LINE" : "FIT THE FRAME TO THE GLASS";
            vx_text(-vx_text_width(520, h) / 2, -4800, 520, 45, h);
            if (line == L_BEAM) {
                const char *h2 = "IF NOT: BUTTON 1, ADJUST ZERO";
                vx_text(-vx_text_width(520, h2) / 2, -6000, 520, 45, h2);
            }
        }
        return;
    }
    vx_text(-vx_text_width(1150, t) / 2, y, 1150, 110, t);
    y -= 2900;
    for (int i = 0; i < n; i++) {
        char val[24];
        int l = PAGES[s_page].lines[i];
        const char *lab = label_of(m, l, val);
        if (is_number_line(l)) itoa_s(number_of(l), val);
        int b = i == s_sel ? 120 : 55;
        vx_text(x0, y, size, b, lab);
        if (val[0]) vx_text(x0 + 15500, y, size, b, val);
        if (i == s_sel) vx_line(x0 - 1200, y + size / 2, x0 - 500, y + size / 2, 120);
        y -= lh;
    }
    if (s_page == P_CONTROLS) controls_view();
    /* the build's date and time at the bottom of the main page: which image is on the card */
    if (s_page == P_MAIN) vx_text(x0, -16500, 520, 45, "BUILD " __DATE__ " " __TIME__);
}
