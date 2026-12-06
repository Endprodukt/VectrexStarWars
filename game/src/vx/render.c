/* render.c - the game's AVG display list as strokes on the Vectrex.
 *
 * The arcade machine draws from VG RAM: at address 0 the list jumps into the buffer
 * the game last completed. Here the same list is interpreted in integers (instruction
 * set in sw/avg/avg.h) and every bright vector is output as v_directDraw32.
 * Positions in 1/256 AVG unit ("x256").
 *
 * What the Vectrex cannot manage is saved here, not in the game: every word of VG RAM
 * carries a tag (sw/core/tags.h) saying which routine wrote it. The settings (vx.h)
 * then decide:
 *   - stars: every 2nd, 4th or none (SW_TAG_STAR, key = star number);
 *   - nose and guns of the X-wing (SW_TAG_PLANE 0 nose, 1-4 guns);
 *   - shield as a number: title and bar (SW_TAG_SCORE 3) are dropped, the digit (4)
 *     and SHIELDS GONE (5) stay;
 *   - text FAST: routines of the vector ROM that only draw vectors (letters, digits,
 *     shapes) are read once and stored as the fewest possible connected polylines
 *     (same geometry, fewer jumps and strokes). ARCADE draws them in ROM order.
 * Invisible strokes (darker than BR_MIN) and everything outside the arcade frame
 * (VGEDG*) cost nothing: clipping happens here, the SDK does not clip.
 *
 * LAYOUT (owner's requirement 2026-10-15: "as if we had ported the game to the Vectrex
 * in 1983, on the whole screen, nothing cut off, gameplay unchanged"): the arcade frame
 * is 4:3, the Vectrex tube stands upright. Positions fill the tube: x maps the arcade
 * width onto the visible width, y maps the arcade height onto the visible height
 * (size_x, size_y of the calibration). Shapes keep the arcade proportions: every object
 * (ship, sight, shot, text line, logo ...) is drawn around its anchor with the 4:3 scale
 * of the width, only the anchor takes the stretched position. Lines that span the
 * picture (trench, stars, lasers, panels) take the position mapping at every vertex.
 * So the sight over an enemy stays over it (both anchor where they are), the lasers start
 * at the gun tips (the guns anchor at their tip), and nothing can leave the frame. With
 * size_y = 3/4 size_x (HORIZONTAL) the two mappings coincide: the plain arcade picture.
 * Because an object's anchor is the centre of its strokes, all strokes of a frame are
 * buffered (s_sb) and mapped at the end (sb_flush), when every box is complete.
 */
#include "vx.h"

#include <string.h>
#include <vectrex/vectrexInterface.h>

#include "core/tags.h"

vx_render_stats vx_rstats;

static const sw_romset *s_rom;

/* The arcade frame in x256 (VGEDGL/R/B/T in vector words at VGSCAL, that is
 * +-127.5 x -153..+150 AVG units, sw/avg/avg.h). */
#define EDGE_L (-32640)
#define EDGE_R 32640
#define EDGE_B (-39168)
#define EDGE_T 38400
#define BR_MIN 6          /* darker is not visible on the tube: do not draw */

/* ── Mapping onto the Vectrex ────────────────────────────────────────────── */
static int32_t s_kx, s_ky, s_ky0;   /* Q16: deflection units per x256; ky positions, ky0 shapes (4:3 of kx) */
static int32_t s_kxf;               /* Q16: x of the BIG shapes (3-D objects), kx * ky / ky0: scaled to the height */
static int32_t s_size_x, s_size_y;  /* the frame's half extents (clip of the mapped strokes) */
static int32_t s_hkx, s_hky, s_hky0;    /* the same for the HUD (hud_sx, hud_sy) */
static int32_t s_edge_l[2], s_edge_r[2];   /* limits across in x256, [0] playfield, [1] HUD */
static int32_t s_dot_x, s_dot_y;    /* x256: shorter than this in both axes is a dot (DOT_LEN) */
static int32_t s_trench_w = 1000;   /* per mille: the trench wider across (vx_pic.trench_w) */

/* Pages (fit = 1): attract, high scores, choice of the Death Star, initials. If the picture
 * is cropped across (win_x), a page is shrunk undistorted so that its whole width fits the
 * visible window: otherwise text and the outer Death Stars would be missing.
 * Only the flight fills the height and loses a little on the left and right. */
static int s_fit;

#define DOT_LEN 64              /* deflection units: a dot as a stroke of this length (half a VPy unit) */
static int32_t s_aspect = 256;  /* the console's aspect (kit calibration): device x is divided by it */

/* The picture's half width and height in deflection units: the calibration's size_x/size_y, or
 * with 0 (the default) from the console's visible window (the kit's calibration, WIN X / WIN Y:
 * 15500 square until the wizard has measured the tube; one console showed +-18000 x +-20500),
 * less 1/32 of margin. VERTICAL fills the window; HORIZONTAL lays the arcade width along the
 * long axis, 4:3, as far as the short axis allows. So the whole picture, the sight included,
 * lies on the glass of every console that has been calibrated once (owner 2026-10-15: "the
 * sight never leaves the screen on the arcade machine"). */
#define WIN_UNCAL  15500        /* the kit's window before its wizard has run (square: not a tube's shape) */
#define DEF_WX     14500        /* then: a cautious portrait frame, to be fitted in the menu SCREEN */
#define DEF_WY     17500
void vx_pic_size(int orient, int32_t *sx, int32_t *sy)
{
    const vx_pic *p = &vx_set.pic[orient == VX_ORIENT_HORIZONTAL];
    int32_t wx, wy, asp;
    vx_console_window(&wx, &wy, &asp);
    if (wx == WIN_UNCAL && wy == WIN_UNCAL) { wx = DEF_WX; wy = DEF_WY; }   /* nobody has measured this tube yet */
    else { wx -= wx / 32; wy -= wy / 32; }
    int32_t x = wx, y = wy;
    if (orient == VX_ORIENT_HORIZONTAL) {
        x = wy; y = wy * 3 / 4;
        if (y > wx) { y = wx; x = wx * 4 / 3; }
    }
    *sx = p->size_x > 0 ? p->size_x : x;
    *sy = p->size_y > 0 ? p->size_y : y;
}

static void map_setup(void)
{
    /* size_x = half width (255 units) for positions and shapes; size_y = half height (303 units)
     * for positions; shapes keep 4:3 of the width (ky0). */
    const vx_pic *p = vx_cur_pic();
    int32_t size_x, size_y, wx, wy;
    vx_pic_size(vx_set.orient, &size_x, &size_y);
    vx_console_window(&wx, &wy, &s_aspect);
    if (s_aspect <= 0) s_aspect = 256;
    s_kx  = (int32_t)(((int64_t)size_x << 16) / 32640);
    s_ky0 = (int32_t)(((int64_t)size_x * 3 / 2 << 16) / (303 * 256));
    s_ky  = (int32_t)(((int64_t)size_y * 2 << 16) / (303 * 256));
    if (s_fit && p->win_x > 0 && p->win_x < size_x) {
        s_kx  = (int32_t)((int64_t)s_kx * p->win_x / size_x);
        s_ky0 = (int32_t)((int64_t)s_ky0 * p->win_x / size_x);
        s_ky  = (int32_t)((int64_t)s_ky * p->win_x / size_x);
        s_hkx = s_kx;           /* on a page everything fits, the HUD too */
        s_hky = s_ky;
        s_hky0 = s_ky0;
    } else {
        s_hkx  = (int32_t)((int64_t)s_kx * p->hud_sx / 1000);
        s_hky0 = (int32_t)((int64_t)s_ky0 * p->hud_sx / 1000);
        s_hky  = (int32_t)((int64_t)s_ky * p->hud_sy / 1000);
    }
    if (s_kx < 1) s_kx = 1;
    if (s_ky0 < 1) s_ky0 = 1;
    s_kxf = (int32_t)((int64_t)s_kx * s_ky / s_ky0);
    s_trench_w = p->trench_w > 0 ? p->trench_w : 1000;
    s_size_x = size_x;
    s_size_y = size_y;
    s_dot_x = (int32_t)(((int64_t)DOT_LEN << 16) / s_kx);
    s_dot_y = (int32_t)(((int64_t)DOT_LEN << 16) / s_ky0);
    /* The visible window across (win_x) as a limit in the arcade frame, separately for the
     * playfield and the HUD (the HUD is scaled differently). */
    s_edge_l[0] = s_edge_l[1] = EDGE_L;
    s_edge_r[0] = s_edge_r[1] = EDGE_R;
    if (p->win_x > 0) {
        for (int h = 0; h < 2; h++) {
            const int32_t k = h ? s_hkx : s_kx, o = p->off_x + (h && !s_fit ? p->hud_x : 0);
            if (k <= 0) continue;
            const int32_t l = (int32_t)(((int64_t)(-p->win_x - o) << 16) / k);
            const int32_t r = (int32_t)(((int64_t)(p->win_x - o) << 16) / k);
            if (l > s_edge_l[h]) s_edge_l[h] = l;
            if (r < s_edge_r[h]) s_edge_r[h] = r;
        }
    }
}

/* The mapping for a page (fit = 1) or the flight, e.g. for the calibration pattern. */
void vx_map_mode(int fit)
{
    s_fit = fit;
    map_setup();
}

/* A POSITION in deflection units, as the player sees the picture (rotation happens only
 * at output, out()). */
static void map_pos(int32_t x256, int32_t y256, int hud, int32_t *dx, int32_t *dy)
{
    const vx_pic *p = vx_cur_pic();
    if (hud) {
        const int32_t hx = s_fit ? 0 : p->hud_x, hy = s_fit ? 0 : p->hud_y;
        *dx = p->off_x + hx + (int32_t)(((int64_t)x256 * s_hkx) >> 16);
        *dy = p->off_y + hy + (int32_t)(((int64_t)y256 * s_hky) >> 16);
    } else {
        *dx = p->off_x + (int32_t)(((int64_t)x256 * s_kx) >> 16);
        *dy = p->off_y + (int32_t)(((int64_t)y256 * s_ky) >> 16);
    }
}

/* A point of an OBJECT: its anchor (ax, ay) takes the position, the point lies around it
 * with the arcade proportions. big: a 3-D object (ship, shot, sight, gun, Death Star, debris),
 * scaled to the HEIGHT of the tube (the picture's aspect is 3:4, so these are ky/ky0 times
 * larger than on a 4:3 picture of the same width; owner 2026-10-15: "fit the individual
 * objects to our screen size"); text, logo and HUD stay scaled to the width (a line of text
 * fills it). What reaches over the frame is clipped at its edge (clip_dev). */
static void map_obj(int32_t x256, int32_t y256, int32_t ax, int32_t ay, int hud, int big, int32_t *dx, int32_t *dy)
{
    int32_t px, py;
    map_pos(ax, ay, hud, &px, &py);
    const int32_t kx = hud ? s_hkx : (big ? s_kxf : s_kx), ky = hud ? s_hky0 : (big ? s_ky : s_ky0);
    *dx = px + (int32_t)(((int64_t)(x256 - ax) * kx) >> 16);
    *dy = py + (int32_t)(((int64_t)(y256 - ay) * ky) >> 16);
}

void vx_map(int32_t x256, int32_t y256, int hud, int32_t *dx, int32_t *dy) { map_pos(x256, y256, hud, dx, dy); }
void vx_map_obj(int32_t x256, int32_t y256, int32_t ax, int32_t ay, int hud, int32_t *dx, int32_t *dy)
{
    map_obj(x256, y256, ax, ay, hud, 0, dx, dy);
}

/* Cohen-Sutherland in deflection units against the frame (big objects at the edge reach over
 * it; the SDK does not clip). 0: nothing left. */
static int clip_dev(int32_t *x0, int32_t *y0, int32_t *x1, int32_t *y1)
{
    const vx_pic *p = vx_cur_pic();
    const int32_t l = p->off_x - s_size_x, r = p->off_x + s_size_x, b = p->off_y - s_size_y, t = p->off_y + s_size_y;
#define OC(x, y) ((((x) < l) | (((x) > r) << 1) | (((y) < b) << 2) | (((y) > t) << 3)))
    int c0 = OC(*x0, *y0), c1 = OC(*x1, *y1);
    for (int guard = 0; guard < 8; guard++) {
        if (!(c0 | c1)) return 1;
        if (c0 & c1) return 0;
        const int c = c0 ? c0 : c1;
        const int64_t dx = (int64_t)*x1 - *x0, dy = (int64_t)*y1 - *y0;
        int64_t x, y;
        if (c & 8)      { y = t; x = *x0 + dx * (t - *y0) / dy; }
        else if (c & 4) { y = b; x = *x0 + dx * (b - *y0) / dy; }
        else if (c & 2) { x = r; y = *y0 + dy * (r - *x0) / dx; }
        else            { x = l; y = *y0 + dy * (l - *x0) / dx; }
        if (c == c0) { *x0 = (int32_t)x; *y0 = (int32_t)y; c0 = OC(*x0, *y0); }
        else         { *x1 = (int32_t)x; *y1 = (int32_t)y; c1 = OC(*x1, *y1); }
    }
#undef OC
    return 0;
}

/* A stroke to the SDK, in HORIZONTAL rotated 90 degrees clockwise like uvm2_draw_rotate of
 * the kit ((x, y) -> (y, -x): what goes right on the arcade machine goes down on the
 * Vectrex; lying on its side that is right again). */
static void out(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b)
{
    int32_t dx0 = x0, dy0 = y0, dx1 = x1, dy1 = y1;
    if (vx_set.orient == VX_ORIENT_HORIZONTAL) { dx0 = y0; dy0 = -x0; dx1 = y1; dy1 = -x1; }
    if (s_aspect != 256) {      /* the console draws x units longer than y units by this much */
        dx0 = (int32_t)((int64_t)dx0 * 256 / s_aspect);
        dx1 = (int32_t)((int64_t)dx1 * 256 / s_aspect);
    }
    v_directDraw32(dx0, dy0, dx1, dy1, (uint8_t)b);
}

/* ── Brightness ──────────────────────────────────────────────────────────── */
/* The board turns ZZ (0..7) into a current through 12k/24k/47k and scales it with the
 * COLOR intensity (MAME avg_starwars_device::handler_7): weights 1, 1/2, 12/47 in
 * 1/256, sum 449; sw_avg_intensity of the Pi port in integers. vx_set.bright is the
 * Vectrex brightness of an intensity of 128 (ZZ 7 at COLOR intensity 80h). */
static int zz_w(unsigned zz) { return ((zz >> 2) & 1) * 256 + ((zz >> 1) & 1) * 128 + (zz & 1) * 65; }

static int bright_of(unsigned zz, unsigned lum)
{
    int i = zz_w(zz) * (int)(lum & 0xff) / 449;          /* 0..255 like sw_avg_intensity */
    int b = i * vx_set.bright / 128;
    return b > 127 ? 127 : b;
}

/* ── one stroke ──────────────────────────────────────────────────────────── */
static int s_hud;                   /* the current stroke belongs to the HUD */
static unsigned s_sec, s_key;       /* section and key of the current tag */
static int s_trench_simple;         /* setting trench: interior of distant panels dropped */
#define TRENCH_MIN (3 * 256)        /* shorter than 3 AVG units (x256); 2 was still a little too much for the owner (2026-10-15) */
#define TURRET_MIN (8 * 256)        /* the wall guns (PANEL 4/5, model TDSWGA): their 9 detail edges of 16..64 model units
                                     * against a body of 128..512 vanish until the gun is close ("draw the turrets simpler",
                                     * owner 2026-10-15) */
static int s_dim = 256;             /* brightness of the current piece in 1/256 (fading) */
/* The logo draws its front bright and the depth edges darker (ZZ per vector): 243 brightness
 * changes in one frame, and every change breaks the chain (measured 2026-10-14: 191 instead
 * of 97 jumps, 40000 cycles). With ATTRACT SHORT everything in one brightness. */
static int s_zz_flat;

/* Cohen-Sutherland against the arcade frame, in integers. 0: nothing visible. */
static int outcode(int32_t x, int32_t y)
{
    /* across: the arcade frame, narrower where the visible window (win_x) cuts */
    return (x < s_edge_l[s_hud]) | ((x > s_edge_r[s_hud]) << 1) | ((y < EDGE_B) << 2) | ((y > EDGE_T) << 3);
}

static int clip(int32_t *x0, int32_t *y0, int32_t *x1, int32_t *y1)
{
    int c0 = outcode(*x0, *y0), c1 = outcode(*x1, *y1);
    for (int guard = 0; guard < 8; guard++) {
        if (!(c0 | c1)) return 1;
        if (c0 & c1) return 0;
        int c = c0 ? c0 : c1;
        int64_t x, y;
        int64_t dx = (int64_t)*x1 - *x0, dy = (int64_t)*y1 - *y0;
        if (c & 8)      { y = EDGE_T; x = *x0 + dx * (EDGE_T - *y0) / dy; }
        else if (c & 4) { y = EDGE_B; x = *x0 + dx * (EDGE_B - *y0) / dy; }
        else if (c & 2) { x = s_edge_r[s_hud]; y = *y0 + dy * (x - *x0) / dx; }
        else            { x = s_edge_l[s_hud]; y = *y0 + dy * (x - *x0) / dx; }
        if (c == c0) { *x0 = (int32_t)x; *y0 = (int32_t)y; c0 = outcode(*x0, *y0); }
        else         { *x1 = (int32_t)x; *y1 = (int32_t)y; c1 = outcode(*x1, *y1); }
        vx_rstats.clipped++;
    }
    return 0;
}

#ifdef SW_HOST
static unsigned s_cur_tag;
uint16_t vx_tag_strokes[0x10000 >> 6 << 6];   /* measurement aid: strokes per tag in this frame */
#endif

/* ── Stroke buffer: layout, occlusion and order ───────────────────────────────
 *
 * All strokes of a frame are collected (in x256 / 4, the arcade frame fits int16) and
 * output at the end (sb_flush):
 *  1. Mapping onto the tube (sb_map): objects around their anchor, lines by position (see
 *     the header). The anchor of an object is the centre of the box of its strokes in this
 *     frame (bt_ent), complete only when the list is through.
 *  2. Occlusion (setting occl): the force fields in the trench (PANEL tags 2 and 3, model
 *     TDSWFF: a three-sided prism reaching from the wall to the middle) are solid. What
 *     lies behind them (trench lines, panels, turrets, farther fields) is cut at their
 *     outline (convex hull of the projected corners). The game draws the fields of a wall
 *     from near to far (pnvw), so a field only hides what is drawn later; the flat panels of
 *     the same wall overlap a field on the screen only if they are behind it (requirement
 *     2026-10-14: "barriers with occlusion").
 *  3. Output in the order of the game. NO SORTING: ordering the chains greedily by the
 *     nearest end (grid, modelled on Vectorblade) saved 15 % on the PC (host_cost.c
 *     SW_SORT=5: high score page 42.3k -> 35.9k cycles, trench -14 %), but on the console
 *     the picture was "completely wobbly and jumbled" (owner, 2026-10-14): the path of the
 *     beam (integrators, the debt of the ramps) depends on the order, and an order that
 *     changes with every small movement shifts the lines from frame to frame. The kit warns
 *     about it (CLAUDE.md, invariant 4: "stroke reordering ... measured as a shimmer"). The
 *     order of the arcade machine is stable.
 *  If the buffer is full (SB_MAX), the stroke is drawn at once (vx_rstats.unsorted) with the
 *  anchor known so far. The cost per tag (budget) is attributed to the stroke's tag at output. */
#define SB_MAX     1024
#define SB_SUBJECT 1                /* trench or panel: is hidden by force fields */
#define SB_HUD     2                /* belongs to the HUD (its own mapping) */
#define SB_BIG     4                /* a 3-D object: shape scaled to the height (map_obj) */
typedef struct sstroke { int16_t x0, y0, x1, y1; uint8_t b, fl, wedge, sec; uint16_t bt; } sstroke;
static sstroke s_sb[SB_MAX];
static int s_sb_n;
#define WG_MAX 12
typedef struct wedge { int16_t px[8], py[8]; uint8_t n; int32_t lx, ly; } wedge;
static wedge s_wg[WG_MAX];
static int s_wg_n, s_wg_open = -1;
static int s_occl;                  /* setting occl */
static int s_bt_idx = -1;           /* index of the current tag in s_bt (bt_open), -1 none */
static void sb_out(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b, int bt);
static int s_logo_q = -1, s_logo_f = 256;   /* the logo's place in the crawl (1/256 of the window; -1 none) and size (crawl section) */
static int s_logo_dim = 256;        /* its brightness, 1/256 */
static int32_t crawl_y(int32_t q);
#define LOGO_Q0 57                  /* 1/256 of the window: the place of a line that would stand where the logo stands when the
                                     * crawl starts (its centre about 46 units below the picture centre, measured) */
#define LOGO_LEAD 55                /* 1/256 of the window: the text waits this long before its first line enters, so the logo
                                     * (half-height 60 units, about two half-line spacings) is clear of it; with the
                                     * perspective the line gains on it, but only touches it at the very top */
static inline int16_t clamp16(int32_t v) { return (int16_t)(v > 32000 ? 32000 : (v < -32000 ? -32000 : v)); }
static inline int16_t q64(int32_t v256) { return (int16_t)((v256 + 2) >> 2); }    /* x256 -> x64, fits int16 */

/* ── Depth through brightness (setting depth; owner's wish 2026-10-14) ───────
 * The arcade machine draws almost everything in one brightness, which looks flat on the
 * tube. Where the renderer knows or can derive the distance there are three levels in a
 * ratio of 1.5 (finer is not visible on the tube, docs/STYLE.md):
 *   - objects (ships, bunkers, towers, Death Star on approach, fireballs, debris, panels):
 *     by their extent on the screen in the previous frame (bt_ent.ext): near is big;
 *   - the long lines of the trench: in three pieces, darker towards the vanishing point;
 *   - stars: dimmed by a fixed amount, they lie behind everything.
 * The catwalks are graded by distance by the game itself (WG_FCZ), that stays. */
#define BT_SIZE 256             /* hash over the tags of a frame (measured: at most about 100 different) */
typedef struct bt_ent {
    uint16_t tag;
    uint8_t  used, seen, drop;
    uint8_t  ext;               /* extent on the screen in the previous frame, deflection units / 64 (depth) */
    uint32_t cost;              /* last measured cost (bus cycles) */
    uint32_t now;               /* so far in this frame */
    int16_t  bx0, by0, bx1, by1;    /* box of its strokes in this frame, x256 / 4 (the anchor) */
} bt_ent;
static bt_ent s_bt[BT_SIZE];
static bt_ent *s_bt_cur;        /* the tag being drawn right now */
static bt_ent *bt_find(unsigned tag);
static bt_ent *bt_lookup(unsigned tag);
static int s_depth;
static int s_hud_seen;          /* the score (SCORE 0) occurred in this frame: in flight */
/* ── Entering the initials (phases ENT, ENT+1), re-laid out (owner 2026-10-15: "a flicker
 * fest", 977 strokes, 70000 cycles): with ATTRACT SHORT only the letter frame remains
 * (ALPHABET: A-Z, underscore, RUB, END, the chosen letter), the player's row (the white one)
 * and the sight. The five messages and the other nine rows are dropped.
 * The frame is enlarged by ENTRY_P around its centre and moved to the picture centre, the
 * letters themselves by ENTRY_G more (deltas in the ROM routines), the player's row by
 * ENTRY_ROW around its own centre; the sight goes with the frame so that it hits the letters.
 * Centres from the boxes of this frame (bt_ent). */
static int s_entry;
#define ENTRY_P   360           /* 1/256: the frame (position of the letters); +-100 -> +-112 units across */
#define ENTRY_G   352           /* 1/256: the letters themselves (1.9x together) */
#define ENTRY_ROW 384           /* 1/256: the player's row */
#define ENTRY_EDGE 1400         /* deflection units: the sight's centre stays this far inside the frame */
#define ENTRY_CY  (-66 * 256)   /* x256: the centre of the frame of letters in the arcade picture (measured 2026-10-15); the
                                 * fixed anchor of the frame and the sight, moved to the picture centre */
/* The frame's short side (A..I, V..Z; arcade y) is stretched by ENTRY_KY more than its long side:
 * scaled evenly the letters of the columns touched (user feedback 2026-10-26: "cluttered and hard
 * to select the letters"). Only the positions: the glyphs are compensated in their deltas, the
 * sight is moved as a whole. VERTICAL has room below the frame, HORIZONTAL less. */
#define ENTRY_KY_V 416
#define ENTRY_KY_H 352
static int s_entry_ky;          /* 1/256, ENTRY_KY_* of the current picture */
static int s_entry_row;         /* the player's row of the table (0..9), -1: none */
/* The chosen letter: the game draws the frame red and then the chosen letter once more in
 * white over it. Double-drawn it looked doubled on the tube, so the red copy under it is left
 * out, and the frame is dimmed instead: the chosen letter stands out by being the one at
 * normal brightness (owner 2026-10-26). s_hl_target: the glyph routine of the white copy
 * (pre-scan of the ALPHABET section), 0: none. */
#define ENTRY_DIM 150           /* 1/256: the letters not chosen */
#define ALPHA_GLYPHS 27         /* A..Z and the blank (underline): the ones that can be chosen */
static unsigned s_hl_target, s_alpha_n;
static int s_alpha_skip;        /* inside the red copy of the chosen glyph */
/* While entering, the top ENTRY_TOP rows and the player's row are shown as one block in the
 * frame (owner 2026-10-26: "at least the top 3 and our entry"); the player's row, when lower,
 * stands a little apart below them. Slots in half row spacings. */
#define ENTRY_TOP 3
#define ENTRY_ROW_GAP 448       /* 1/256: row spacing beyond the arcade's (scaled by ENTRY_ROW the rows touched) */
static int8_t s_row_slot[10];   /* -1: not shown; otherwise position in the block, half spacings from the top */
static int s_row_span;          /* half spacings from the first to the last slot */
static int32_t s_row_gap;       /* deflection units per half spacing (this frame), 0: no plan */
static int32_t s_row_cx;        /* deflection units: the common x centre of the rows (unscaled) */
static int phase_entry(void);
static unsigned s_shot_n;       /* strokes of the current fireball */
static unsigned s_dot_n;        /* dots of the current tag */
#define DEPTH_FAR  112          /* 1/256: the far level, 1.5 below the middle one (168), which is 1.5 below 256 */
#define DEPTH_MID  168
#define DEPTH_STAR 160
#define DEPTH_BIG  (4000 >> 6)  /* extent from 4000 units: near */
#define DEPTH_SMALL (1600 >> 6) /* below 1600: far */
#define VANISH_Y   (-26 * 256)  /* the vanishing point of the trench: the game's picture centre, VGOFFY (-104 raw / 4) */

static int depth_factor(void)
{
    switch (s_sec) {
    case SW_TAG_STAR: return DEPTH_STAR;
    case SW_TAG_SHOT: return 256;           /* fireballs: always bright, they must stand out (see stroke) */
    case SW_TAG_OBJECT: case SW_TAG_XPLD: case SW_TAG_PANEL:
    case SW_TAG_DSTAR:
        if (s_sec == SW_TAG_DSTAR && s_key != 3) return 256;    /* only the approach, not choice and explosion */
        if (!s_bt_cur || !s_bt_cur->ext) return 256;             /* seen for the first time: bright */
        if (s_bt_cur->ext >= DEPTH_BIG) return 256;
        return s_bt_cur->ext >= DEPTH_SMALL ? DEPTH_MID : DEPTH_FAR;
    default:
        return 256;
    }
}

/* The setting's strength (1..VX_DEPTH_FULL) mixes a level towards full brightness: on dim tubes
 * the far levels can vanish (user request 2026-10-26), the full levels are VX_DEPTH_FULL. */
static int depth_mix(int f) { return 256 - (256 - f) * s_depth / VX_DEPTH_FULL; }

static void stroke_raw(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b);

static void stroke(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b)
{
    if (s_depth) {
        if (s_sec == SW_TAG_TRENCH && s_key <= 8) {
            /* the far end is the one nearer the vanishing point; three pieces, the far one dark */
            const int64_t d0 = (int64_t)x0 * x0 + (int64_t)(y0 - VANISH_Y) * (y0 - VANISH_Y);
            const int64_t d1 = (int64_t)x1 * x1 + (int64_t)(y1 - VANISH_Y) * (y1 - VANISH_Y);
            int32_t nx = x0, ny = y0, fx = x1, fy = y1;
            if (d0 < d1) { nx = x1; ny = y1; fx = x0; fy = y0; }
            const int32_t ax = nx + (fx - nx) / 3, ay = ny + (fy - ny) / 3;
            const int32_t bx = nx + (fx - nx) * 2 / 3, by = ny + (fy - ny) * 2 / 3;
            stroke_raw(nx, ny, ax, ay, b);
            stroke_raw(ax, ay, bx, by, b * depth_mix(DEPTH_MID) >> 8);
            stroke_raw(bx, by, fx, fy, b * depth_mix(DEPTH_FAR) >> 8);
            return;
        }
        b = b * depth_mix(depth_factor()) >> 8;
    }
    /* Enemy fireballs (52 strokes per ball): every second stroke, but twice as bright (owner
     * 2026-10-14: "a little less detail, but clearly brighter"; 2026-10-15: "the shot does not
     * look brighter than the rest" - with BRIGHTNESS 96 a normal stroke was already near the
     * maximum, so the default is 72 now and the balls reach 127). The picture of the ball is a
     * fixed ROM routine (VRGNB), the selection by number is stable. */
    if (s_sec == SW_TAG_SHOT) {
        if (s_shot_n++ & 1) return;
        b = b * 2;
        if (b > 127) b = 127;
    }
    stroke_raw(x0, y0, x1, y1, b);
}

/* Lines that span the picture take the position mapping at every vertex; everything else is
 * an object around its anchor (header). */
static int sec_is_line(unsigned sec)
{
    return sec == SW_TAG_STAR || sec == SW_TAG_TRENCH || sec == SW_TAG_PANEL || sec == SW_TAG_LASER ||
           sec == SW_TAG_STARSEC || sec == SW_TAG_INIT;
}

/* The 3-D objects, scaled to the height (map_obj): not the Death Stars of the choice page. */
static int sec_is_big(unsigned sec, unsigned key)
{
    switch (sec) {
    case SW_TAG_OBJECT: case SW_TAG_SHOT: case SW_TAG_XPLD: case SW_TAG_SITE: case SW_TAG_PLANE: return 1;
    case SW_TAG_DSTAR: return key >= 3;
    default: return 0;
    }
}

/* The anchor of an object (x256): the centre of its box; for the X-wing's nose and guns the
 * point of the box nearest the picture centre, the tip, where the lasers start (they are
 * lines and take the position of the tip exactly). 0: no strokes yet. */
static int bt_anchor(const bt_ent *e, unsigned sec, int32_t *ax, int32_t *ay)
{
    if (!e || e->bx1 < e->bx0) return 0;
    const int32_t x0 = (int32_t)e->bx0 << 2, x1 = (int32_t)e->bx1 << 2, y0 = (int32_t)e->by0 << 2, y1 = (int32_t)e->by1 << 2;
    if (sec == SW_TAG_PLANE) {
        *ax = x0 > 0 ? x0 : (x1 < 0 ? x1 : 0);
        *ay = y0 > 0 ? y0 : (y1 < 0 ? y1 : 0);
    } else {
        *ax = (x0 + x1) / 2;
        *ay = (y0 + y1) / 2;
    }
    return 1;
}

/* The centre of the whole STAR WARS logo (x256): the union of the boxes of its tags (BANNER 0
 * the colour, 1..6 the letter groups ST, A, R, W, A, RS). 0: not drawn in this frame. */
static int logo_anchor(int32_t *ax, int32_t *ay)
{
    int16_t x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
    for (unsigned k = 0; k <= 6; k++) {
        const bt_ent *e = bt_lookup(SW_TAG(SW_TAG_BANNER, k));
        if (!e || e->bx1 < e->bx0) continue;
        if (e->bx0 < x0) x0 = e->bx0;
        if (e->by0 < y0) y0 = e->by0;
        if (e->bx1 > x1) x1 = e->bx1;
        if (e->by1 > y1) y1 = e->by1;
    }
    if (x1 < x0) return 0;
    *ax = ((int32_t)x0 + x1) * 2;      /* x256 / 4 -> x256, halved */
    *ay = ((int32_t)y0 + y1) * 2;
    return 1;
}

/* The centre of the player's row of the table while entering initials (x256): the union of
 * its three tags (HISCORE row*4 + 0 initials, 1 number, 2 score). Each scaled about its own
 * centre, the enlarged pieces ran into each other (initials over the period and the score,
 * 2026-10-26). 0: not drawn. */
static int row_anchor(int row, int32_t *ax, int32_t *ay)
{
    int16_t x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
    for (unsigned k = 0; k <= 2; k++) {
        const bt_ent *e = bt_lookup(SW_TAG(SW_TAG_HISCORE, (unsigned)row * 4u + k));
        if (!e || e->bx1 < e->bx0) continue;
        if (e->bx0 < x0) x0 = e->bx0;
        if (e->by0 < y0) y0 = e->by0;
        if (e->bx1 > x1) x1 = e->bx1;
        if (e->by1 > y1) y1 = e->by1;
    }
    if (x1 < x0) return 0;
    *ax = ((int32_t)x0 + x1) * 2;
    *ay = ((int32_t)y0 + y1) * 2;
    return 1;
}

/* One buffered stroke onto the tube (deflection units, in place): the object around its
 * anchor or the line by position; then a dot gets its length, and the entry screen its
 * transform. */
static void sb_map(sstroke *s)
{
    const int hud = (s->fl & SB_HUD) != 0;
    const unsigned sec = s->sec;
    const int32_t x0 = (int32_t)s->x0 << 2, y0 = (int32_t)s->y0 << 2, x1 = (int32_t)s->x1 << 2, y1 = (int32_t)s->y1 << 2;
    int32_t a, c, d, e, ax, ay;
    const bt_ent *ref = s->bt == 0xffff ? 0 : &s_bt[s->bt];
    if (s_entry && (sec == SW_TAG_ALPHABET || sec == SW_TAG_SITE)) {
        /* the frame of letters and the sight with ONE fixed anchor, the picture centre, and one
         * scale: so the sight is drawn over the letter it is over in the game (an object of its
         * own it was mapped with the big scale and its own anchor and stood well below it) */
        map_obj(x0, y0, 0, ENTRY_CY, hud, 0, &a, &c);
        map_obj(x1, y1, 0, ENTRY_CY, hud, 0, &d, &e);
    } else if (sec == SW_TAG_SPMESS) {
        /* the crawl (crawl_draw) is laid out as one picture: its lines keep their spacing and
         * perspective around the picture centre instead of spreading over the whole height */
        map_obj(x0, y0, 0, 0, hud, 0, &a, &c);
        map_obj(x1, y1, 0, 0, hud, 0, &d, &e);
    } else if (!sec_is_line(sec) && bt_anchor(ref, sec, &ax, &ay)) {
        const int big = (s->fl & SB_BIG) != 0;
        map_obj(x0, y0, ax, ay, hud, big, &a, &c);
        map_obj(x1, y1, ax, ay, hud, big, &d, &e);
        if (sec == SW_TAG_BANNER && s_logo_q >= 0) {   /* the logo moves and shrinks with the crawl */
            /* about the centre of the WHOLE logo: its six letter groups are six tags with six
             * anchors, and shrunk each about its own the logo fell apart (console, 2026-10-15) */
            int32_t lx, ly, px, py;
            if (logo_anchor(&lx, &ly)) {
                map_pos(lx, ly, 0, &px, &py);
                const int32_t dy = (int32_t)(((int64_t)(crawl_y(s_logo_q) - crawl_y(LOGO_Q0)) * s_ky0) >> 16);
                a = px + ((a - px) * s_logo_f >> 8); d = px + ((d - px) * s_logo_f >> 8);
                c = py + dy + ((c - py) * s_logo_f >> 8); e = py + dy + ((e - py) * s_logo_f >> 8);
            }
        }
    } else {
        map_pos(x0, y0, hud, &a, &c);
        map_pos(x1, y1, hud, &d, &e);
        if ((sec == SW_TAG_TRENCH || sec == SW_TAG_PANEL) && s_trench_w != 1000) {
            /* the trench wider across (setting TRENCH WIDTH, owner 2026-10-15: "a little narrow in
             * horizontal"): only its lines and what stands on its walls, about the picture centre */
            const int32_t cx = vx_cur_pic()->off_x;
            a = cx + (int32_t)((int64_t)(a - cx) * s_trench_w / 1000);
            d = cx + (int32_t)((int64_t)(d - cx) * s_trench_w / 1000);
        }
    }
    /* A dot (star, hit, pattern on the Death Star): a stroke of DOT_LEN, because an even
     * shorter one does not light reliably on the tube (the ramp is too short, the dot is
     * there one moment and gone the next; owner 2026-10-14). */
    {
        const int32_t ddx = d > a ? d - a : a - d, ddy = e > c ? e - c : c - e;
        if (ddx < DOT_LEN && ddy < DOT_LEN) { d = a + DOT_LEN; e = c; }
    }
    if (s_entry && (sec == SW_TAG_ALPHABET || sec == SW_TAG_SITE || sec == SW_TAG_HISCORE || sec == SW_TAG_MESS)) {
        /* about the picture centre (the frame of letters is laid out around it), the row about
         * its own centre. A FIXED centre: scaled about the frame's box, everything jumped when
         * the chosen letter was drawn larger (owner 2026-10-15: "a kind of jump at the O"). */
        int32_t tx, ty, cx, cy, k = ENTRY_P;
        map_pos(0, 0, 0, &tx, &ty);             /* where the frame's centre goes */
        map_pos(0, ENTRY_CY, 0, &cx, &cy);      /* where it is */
        if (sec == SW_TAG_HISCORE) {
            /* each shown row about its own centre (y) and the common one (x), stacked in its
             * slot of the block, the block centred in the frame */
            const unsigned row = ref ? (unsigned)(ref->tag & 0x3ff) >> 2 : 10u;
            k = ENTRY_ROW;
            if (row < 10 && s_row_slot[row] >= 0 && s_row_gap && row_anchor((int)row, &ax, &ay)) {
                map_pos(ax, ay, 0, &cx, &cy);
                cx = s_row_cx;
                ty += (s_row_span - 2 * s_row_slot[row]) * s_row_gap / 2;
            } else {
                k = 256; cx = tx; cy = ty;     /* not planned (first frame): left where it is */
            }
        }
        a = tx + ((a - cx) * k >> 8); d = tx + ((d - cx) * k >> 8);
        c = ty + ((c - cy) * k >> 8); e = ty + ((e - cy) * k >> 8);
        if (sec == SW_TAG_ALPHABET) {           /* the short side longer (glyph deltas compensated) */
            c = ty + ((c - ty) * s_entry_ky >> 8); e = ty + ((e - ty) * s_entry_ky >> 8);
        }
        if (sec == SW_TAG_SITE && ref && bt_anchor(ref, sec, &ax, &ay)) {
            /* the sight reaches ENTRY_P times farther than the frame: held at the edge of the
             * picture, as the arcade's monitor edge holds it ("the cursor can leave the picture") */
            int32_t sx, sy, nx, ny;
            map_obj(ax, ay, 0, ENTRY_CY, 0, 0, &sx, &sy);
            sx = tx + ((sx - cx) * k >> 8); sy = ty + ((sy - cy) * k >> 8);
            const vx_pic *p = vx_cur_pic();
            nx = sx; ny = ty + ((sy - ty) * s_entry_ky >> 8);  /* its centre goes with the stretched frame */
            if (nx < p->off_x - s_size_x + ENTRY_EDGE) nx = p->off_x - s_size_x + ENTRY_EDGE;
            if (nx > p->off_x + s_size_x - ENTRY_EDGE) nx = p->off_x + s_size_x - ENTRY_EDGE;
            if (ny < p->off_y - s_size_y + ENTRY_EDGE) ny = p->off_y - s_size_y + ENTRY_EDGE;
            if (ny > p->off_y + s_size_y - ENTRY_EDGE) ny = p->off_y + s_size_y - ENTRY_EDGE;
            a += nx - sx; d += nx - sx; c += ny - sy; e += ny - sy;
        }
    }
    if (!clip_dev(&a, &c, &d, &e)) { s->b = 0; vx_rstats.clipped++; return; }
    s->x0 = clamp16(a); s->y0 = clamp16(c); s->x1 = clamp16(d); s->y1 = clamp16(e);
}

static void stroke_raw(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b)
{
    if (s_dim < 256) b = b * s_dim >> 8;
    if (b < BR_MIN) { vx_rstats.skipped++; return; }
#ifdef SW_HOST
    vx_tag_strokes[s_cur_tag & 0xffff]++;
#endif
    if (!clip(&x0, &y0, &x1, &y1)) return;
    {
        /* the dot patterns on the Death Star (approach, up to 260 dots): only every second,
         * stable by number ("rather fewer, but then really there", owner 2026-10-14) */
        const int32_t ddx = x1 > x0 ? x1 - x0 : x0 - x1, ddy = y1 > y0 ? y1 - y0 : y0 - y1;
        if (ddx < s_dot_x && ddy < s_dot_y && s_sec == SW_TAG_DSTAR && s_key == 3 && (s_dot_n++ & 1)) { vx_rstats.skipped++; return; }
    }
    if (s_bt_cur) {                          /* the box of the tag: its anchor, and the depth of the next frame */
        bt_ent *t = s_bt_cur;
        const int16_t lx = q64(x0 < x1 ? x0 : x1), hx = q64(x0 < x1 ? x1 : x0), ly = q64(y0 < y1 ? y0 : y1), hy = q64(y0 < y1 ? y1 : y0);
        if (lx < t->bx0) t->bx0 = lx;
        if (hx > t->bx1) t->bx1 = hx;
        if (ly < t->by0) t->by0 = ly;
        if (hy > t->by1) t->by1 = hy;
    }
    /* a force field of the trench: its strokes hang together (7 edges, 8 corners), the
     * corners are collected for the outline (sb_flush) */
    int wg = 0;
    if (s_occl && s_sec == SW_TAG_PANEL && (s_key >> 1) == 1) {
        if (s_wg_open >= 0 && (s_wg[s_wg_open].lx != x0 || s_wg[s_wg_open].ly != y0 || s_wg[s_wg_open].n >= 8)) s_wg_open = -1;
        if (s_wg_open < 0 && s_wg_n < WG_MAX) {
            s_wg_open = s_wg_n++;
            s_wg[s_wg_open].n = 1;
        }
        if (s_wg_open >= 0) {
            wedge *w = &s_wg[s_wg_open];
            w->n++;
            w->lx = x1; w->ly = y1;
            wg = s_wg_open + 1;
        }
    }
    sstroke st;
    st.x0 = q64(x0); st.y0 = q64(y0); st.x1 = q64(x1); st.y1 = q64(y1);
    st.b = (uint8_t)b;
    st.fl = (uint8_t)(((s_sec == SW_TAG_TRENCH || s_sec == SW_TAG_PANEL) ? SB_SUBJECT : 0) | (s_hud ? SB_HUD : 0) |
                      (sec_is_big(s_sec, s_key) ? SB_BIG : 0));
    st.wedge = (uint8_t)wg;
    st.sec = (uint8_t)s_sec;
    st.bt = (uint16_t)s_bt_idx;
    if (s_sb_n >= SB_MAX) {
        vx_rstats.unsorted++;
        sb_map(&st);
        if (st.b) sb_out(st.x0, st.y0, st.x1, st.y1, b, s_bt_idx);
        return;
    }
    s_sb[s_sb_n++] = st;
}

/* The shield as strokes (SHIELD = BARS; owner 2026-10-15): one vertical stroke per shield,
 * at the top in the middle, at the height of the score (box of the SCORE tag in this frame);
 * in place of the arcade digit. S.GAS is the number of shields (0..9, negative after the loss
 * of the last; then SHIELDS GONE stands there, drawn by the game itself). */
#define BAR_H  700
#define BAR_DX 450
static int hidden_hud_phase(void) { return !(s_hud_seen); }
static void shield_bars(const sw_machine *m)
{
    const int8_t n = (int8_t)m->ram[SW_S_GAS - 0x4800];
    if (n <= 0) return;
    const bt_ent *ref = bt_lookup(SW_TAG(SW_TAG_SCORE, 0));
    int32_t tx, ty, ax, ay, top;
    map_pos(0, 0, 1, &tx, &ty);
    if (bt_anchor(ref, SW_TAG_SCORE, &ax, &ay)) {
        int32_t ux;
        map_obj(ax, (int32_t)ref->by1 << 2, ax, ay, 1, 0, &ux, &top);
    } else top = ty + 11000;
    const int32_t b = bright_of(7, 0x80);
    int32_t x = tx - (n - 1) * BAR_DX / 2;
    for (int i = 0; i < n; i++, x += BAR_DX) {
        if (vx_list_room() < 64) return;
        out(x, top - BAR_H, x, top, b);
        vx_rstats.strokes++;
    }
}

void vx_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int bright)
{
    if (bright <= 0) return;
    if (x0 == x1 && y0 == y1) x1++;
    out(x0, y0, x1, y1, bright > 127 ? 127 : bright);
    vx_rstats.strokes++;
}

/* ── Words of the VG address space ───────────────────────────────────────── */
static inline unsigned vg_word(const sw_machine *m, unsigned a)
{
    if (a + 1u < 0x3000u) return ((unsigned)m->vgram[a] << 8) | m->vgram[a + 1];
    if (a >= 0x3000u && a + 1u < 0x4000u) return ((unsigned)s_rom->vrom[a - 0x3000] << 8) | s_rom->vrom[a - 0x2fff];
    return 0x2020u;     /* outside: HALT */
}

static int sext13(unsigned v) { v &= 0x1fff; return (int)(v ^ 0x1000u) - 0x1000; }
static int sext5(unsigned v)  { v &= 0x1f;   return (int)(v ^ 0x10u) - 0x10; }

/* ── Routines of the vector ROM, reordered (text FAST) ───────────────────── */
/* An entry: polylines relative to the start in raw units (before the scale).
 * An item is a target (dx, dy) and whether it is drawn to (zz > 0) or only
 * jumped to (zz = 0). end: where the routine leaves the beam. */
#define RC_MAX     64          /* glyphs of the font and a few shapes: about 50 */
#define RC_ITEMS   1024
#define RC_SEGMAX  64

typedef struct rc_item { int16_t x, y; uint8_t zz; } rc_item;
typedef struct rc_entry {
    uint16_t addr;          /* byte address of the routine (0: free) */
    uint16_t first, n;      /* items */
    int16_t  endx, endy;
    uint8_t  ok;            /* 1: vectors only, reordered; 0: interpret normally */
} rc_entry;

static rc_entry s_rc[RC_MAX];
static rc_item  s_rci[RC_ITEMS];
static int      s_rc_n, s_rci_n;
uint32_t vx_rc_misses;      /* routines for which there was no room left (must stay 0) */

typedef struct seg { int16_t x0, y0, x1, y1; uint8_t zz, used; } seg;

/* Read the routine raw: only VCTR, SVEC, jumps and subroutines in the vector ROM (comma and
 * apostrophe share their hook via JSRL), end with the last RTSL. 0: not like this. */
static int rc_read(unsigned addr, seg *sg, int *nseg, int *endx, int *endy)
{
    int x = 0, y = 0, n = 0;
    unsigned pc = addr, stack[4], sp = 0;
    for (int k = 0; k < 256; k++) {
        if (pc < 0x3000u || pc + 1u >= 0x4000u) return 0;
        unsigned w = ((unsigned)s_rom->vrom[pc - 0x3000] << 8) | s_rom->vrom[pc - 0x2fff];
        pc += 2;
        int dx, dy;
        unsigned zz;
        switch (w >> 13) {
        case 0:
            if (pc + 1u >= 0x4000u) return 0;
            dy = sext13(w);
            w = ((unsigned)s_rom->vrom[pc - 0x3000] << 8) | s_rom->vrom[pc - 0x2fff];
            pc += 2;
            dx = sext13(w);
            zz = w >> 13;
            break;
        case 2:
            dy = sext5(w >> 8) * 2;
            dx = sext5(w) * 2;
            zz = (w >> 5) & 7;
            break;
        case 5:             /* JSRL */
            if (sp >= 4) return 0;
            stack[sp++] = pc;
            pc = (w & 0x1fff) << 1;
            continue;
        case 6:             /* RTSL: return, or done */
            if (sp) { pc = stack[--sp]; continue; }
            *nseg = n; *endx = x; *endy = y;
            return 1;
        case 7:             /* JMPL in the vector ROM: the font shares endings this way (e.g. 0 jumps into O) */
            pc = (w & 0x1fff) << 1;
            continue;
        default:            /* colour, scale, HALT, CNTR: not like this */
            return 0;
        }
        if (zz && (dx || dy)) {
            if (n >= RC_SEGMAX) return 0;
            sg[n].x0 = (int16_t)x; sg[n].y0 = (int16_t)y;
            sg[n].x1 = (int16_t)(x + dx); sg[n].y1 = (int16_t)(y + dy);
            sg[n].zz = (uint8_t)zz; sg[n].used = 0;
            n++;
        } else if (zz) {
            /* a dot: keep as a stroke of length 0 */
            if (n >= RC_SEGMAX) return 0;
            sg[n].x0 = sg[n].x1 = (int16_t)x; sg[n].y0 = sg[n].y1 = (int16_t)y;
            sg[n].zz = (uint8_t)zz; sg[n].used = 0;
            n++;
        }
        x += dx; y += dy;
    }
    return 0;
}

static int rc_push(int16_t x, int16_t y, uint8_t zz)
{
    if (s_rci_n >= RC_ITEMS) return 0;
    /* same direction and brightness as the previous stroke: extend it */
    if (zz && s_rci_n >= 2 && s_rci[s_rci_n - 1].zz == zz) {
        const rc_item *a = &s_rci[s_rci_n - 2], *b = &s_rci[s_rci_n - 1];
        int32_t ux = b->x - a->x, uy = b->y - a->y, vx = x - b->x, vy = y - b->y;
        if ((int64_t)ux * vy == (int64_t)uy * vx && (int64_t)ux * vx + (int64_t)uy * vy > 0 && (ux || uy)) {
            s_rci[s_rci_n - 1].x = x;
            s_rci[s_rci_n - 1].y = y;
            return 1;
        }
    }
    s_rci[s_rci_n].x = x; s_rci[s_rci_n].y = y; s_rci[s_rci_n].zz = zz;
    s_rci_n++;
    return 1;
}

static rc_entry *rc_get(unsigned addr)
{
    for (int i = 0; i < s_rc_n; i++) if (s_rc[i].addr == addr) return &s_rc[i];
    if (s_rc_n >= RC_MAX) { vx_rc_misses++; return 0; }
    rc_entry *e = &s_rc[s_rc_n++];
    memset(e, 0, sizeof *e);
    e->addr = (uint16_t)addr;
    static seg sg[RC_SEGMAX];
    int n, ex, ey;
    if (!rc_read(addr, sg, &n, &ex, &ey)) return e;   /* ok = 0 */
    int save = s_rci_n;
    e->first = (uint16_t)s_rci_n;
    int px = 0, py = 0;
    /* Greedy: first a stroke that starts or ends at the pen (equal brightness does not
     * matter for joining, only for extending); otherwise a jump to the nearest end. When
     * jumping, ends with only one stroke attached are preferred: a chain goes farthest
     * from there. */
    for (int done = 0; done < n; done++) {
        int best = -1, rev = 0;
        for (int i = 0; i < n && best < 0; i++) {
            if (sg[i].used) continue;
            if (sg[i].x0 == px && sg[i].y0 == py) { best = i; rev = 0; }
            else if (sg[i].x1 == px && sg[i].y1 == py) { best = i; rev = 1; }
        }
        if (best < 0) {
            int64_t bd = -1;
            for (int i = 0; i < n; i++) {
                if (sg[i].used) continue;
                for (int end = 0; end < 2; end++) {
                    int ex2 = end ? sg[i].x1 : sg[i].x0, ey2 = end ? sg[i].y1 : sg[i].y0;
                    int deg = 0;
                    for (int j = 0; j < n; j++) {
                        if (sg[j].used) continue;
                        deg += (sg[j].x0 == ex2 && sg[j].y0 == ey2) + (sg[j].x1 == ex2 && sg[j].y1 == ey2);
                    }
                    int64_t d = (int64_t)(ex2 - px) * (ex2 - px) + (int64_t)(ey2 - py) * (ey2 - py);
                    if (deg != 1) d += (int64_t)1 << 40;      /* ends with only one stroke first */
                    if (bd < 0 || d < bd) { bd = d; best = i; rev = end; }
                }
            }
            int sx = rev ? sg[best].x1 : sg[best].x0, sy = rev ? sg[best].y1 : sg[best].y0;
            if (!rc_push((int16_t)sx, (int16_t)sy, 0)) goto full;
            px = sx; py = sy;
        }
        sg[best].used = 1;
        int tx = rev ? sg[best].x0 : sg[best].x1, ty = rev ? sg[best].y0 : sg[best].y1;
        if (!rc_push((int16_t)tx, (int16_t)ty, sg[best].zz)) goto full;
        px = tx; py = ty;
    }
    e->n = (uint16_t)(s_rci_n - e->first);
    e->endx = (int16_t)ex; e->endy = (int16_t)ey;
    e->ok = 1;
    return e;
full:
    s_rci_n = save;
    vx_rc_misses++;
    return e;
}

/* ── The list ────────────────────────────────────────────────────────────── */
/* Running state of the interpreter */
typedef struct avg_state {
    int32_t  x, y;          /* x256 */
    unsigned lum, color;
    unsigned lin, bin;      /* scale: (lin ^ FF) / 256 / 2^bin */
} avg_state;

static inline int32_t scaled(const avg_state *s, int d)
{
    /* d * (lin^FF) / 256 / 2^bin in x256: d * (lin^FF) >> bin, rounded */
    int32_t v = d * (int32_t)(s->lin ^ 0xff);
    if (s->bin) v = (v + (1 << (s->bin - 1))) >> s->bin;
    return v;
}

/* ── Shortening the attract mode (ATTRACT TEXT = SHORT, owner's requirement 2026-10-14) ──
 *   - high score page: only "PRINCESS LEIA'S REBEL FORCE" and the table; gone are the
 *     displays above (score, wave, PULL TRIGGER TO START) and the copyright lines
 *     below (messages CPY..CPZ, 0..3);
 *   - STAR WARS picture (banner): score and wave at the top gone;
 *   - crawl: the logo goes with the text as its first element (crawl section), and the
 *     stars behind it are gone.
 * The game computes unchanged; it is only not drawn. */
static uint8_t s_phase;         /* phase of the game in this frame */
static int s_short;             /* attract mode is shortened */

/* WHICH PAGE the list on show belongs to, from its own tags (page_scan walks the list from
 * address 0, the current buffer only): the rules of the attract mode were keyed on the
 * phase, but the game changes the phase before it draws the next page, and the phases
 * after a start press (SG1, SDS) draw the old page once more - "the previous screen flashes
 * up in full" (owner 2026-10-15), with its stars, score and hidden lines. */
#define PG_BANNER  1            /* the STAR WARS logo or the game's crawl lines */
#define PG_INS     2            /* the flight instructions */
#define PG_SCORING 4            /* the scoring page */
#define PG_HISCORE 8            /* the high score table */
#define PG_ENTRY   16           /* entering the initials */
static unsigned s_pg;
static unsigned s_pg_digit;     /* the shield count message in the list (FLZ+1..FLZ+4), 0: none */
static void page_scan(const sw_machine *m)
{
    unsigned pc = 0;
    s_pg = 0;
    s_pg_digit = 0;
    for (int n = 0; n < 8192 && pc + 1u < 0x3000u; n++) {
        const unsigned w = vg_word(m, pc), op = w >> 13;
        if (op == 7) { pc = (w & 0x1fff) << 1; if (pc >= 0x3000u) break; continue; }   /* JMPL: into the buffer */
        if (op == 1) break;                                                              /* HALT */
        const unsigned t = m->vgtag[pc >> 1], sec = SW_TAG_SECTION(t), key = t & 0x3ff;
        if (sec == SW_TAG_BANNER || sec == SW_TAG_SPMESS) s_pg |= PG_BANNER;
        else if (sec == SW_TAG_HISCORE && key < 0x3fe) s_pg |= PG_HISCORE;
        else if (sec == SW_TAG_ALPHABET) s_pg |= PG_ENTRY;
        else if (sec == SW_TAG_MESS) {
            if (key >= SW_MS_FLI && key <= SW_MS_FLZ) s_pg |= PG_INS;
            else if (key > SW_MS_FLZ && key <= SW_MS_FLZ + 4) { s_pg |= PG_INS; s_pg_digit = key; }
            else if (key >= SW_MS_SCR && key <= SW_MS_SCZ) s_pg |= PG_SCORING;
        }
        pc += op == 0 ? 4 : 2;
    }
}
static int phase_hiscore(void) { return (s_pg & PG_HISCORE) != 0; }
static int phase_banner(void)  { return (s_pg & PG_BANNER) != 0; }
static int phase_attract(void) { return s_pg != 0; }

/* Instruction page (phase INS): the messages FLI.. (title, five items, the shield count); drawn
 * as a crawl, see the crawl section. The game's lines, the title and PULL TRIGGER TO START are
 * not drawn. */
static int phase_ins(void) { return (s_pg & PG_INS) != 0; }
static int phase_entry(void) { return (s_pg & PG_ENTRY) != 0; }

/* The explosion of the Death Star (VWXPLN, tag DSTAR 4): up to 63 concentric circles and
 * rings of 28 strokes each in one frame (over 1700). Of these at most XP_MAX remain (every
 * n-th call of the circle routine VJBCR2, which ends at its start; requirement 2026-10-14:
 * "reduce massively"). Counted before drawing over the section of the list. */
#define XP_MAX 8
static unsigned s_xp_step, s_xp_i;
static void xp_plan(const sw_machine *m, unsigned pc, unsigned tag)
{
    unsigned n = 0;
    while (pc + 1u < 0x3000u && m->vgtag[pc >> 1] == tag) {
        const unsigned w = vg_word(m, pc);
        const unsigned op = w >> 13;
        if (op == 1) break;
        if (w == SW_VJBCR2) n++;
        pc += op == 0 ? 4 : 2;
    }
    s_xp_step = (n + XP_MAX - 1) / XP_MAX;
    if (s_xp_step < 1) s_xp_step = 1;
    s_xp_i = 0;
}

/* ── Budget (setting budget) ──────────────────────────────────────────────────
 *
 * A frame that takes longer than 20 ms to draw comes less often than 50 times per second:
 * it flickers. So the renderer measures per tag (a text line, a star, a piece of an
 * explosion ...) what it cost in the command list (vx_list_cycles before and after). If the
 * previous frame was over BUDGET, as many tags as necessary are dropped in this frame, but
 * only decoration (bt_rank): stars, then debris. A dropped tag keeps its last cost, so
 * nothing oscillates.
 * If that is not enough, the frame simply gets slower: that is how it is on the arcade
 * machine too. */
#define BUDGET_50 27000u        /* bus cycles; 30000 per 50 Hz frame, the rest for recalibrate, frame, input */
#define BUDGET_60 22500u
static uint32_t s_bt_mark;      /* vx_list_cycles() at its start */
uint32_t vx_budget_dropped;     /* tags that were dropped in the last frame (measurement, menu) */

static bt_ent *bt_find(unsigned tag)
{
    unsigned h = (tag * 2654435761u) >> 23 & (BT_SIZE - 1);
    for (unsigned i = 0; i < BT_SIZE; i++) {
        bt_ent *e = &s_bt[(h + i) & (BT_SIZE - 1)];
        if (!e->used) {
            e->used = 1; e->tag = (uint16_t)tag; e->cost = 0; e->now = 0; e->drop = 0; e->seen = 0; e->ext = 0;
            e->bx0 = e->by0 = 32767; e->bx1 = e->by1 = -32768;
            return e;
        }
        if (e->tag == tag) return e;
    }
    return 0;
}

/* The entry of a tag if it has one (nothing is created). */
static bt_ent *bt_lookup(unsigned tag)
{
    unsigned h = (tag * 2654435761u) >> 23 & (BT_SIZE - 1);
    for (unsigned i = 0; i < BT_SIZE; i++) {
        bt_ent *e = &s_bt[(h + i) & (BT_SIZE - 1)];
        if (!e->used) return 0;
        if (e->tag == tag) return e;
    }
    return 0;
}

/* Rank when dropping: smaller falls first, 255 never. */
static unsigned bt_rank(unsigned tag)
{
    /* Only decoration may be missing, never content (requirement 2026-10-14: "rather drop
     * stars", a logo without ST or missing lines are worse than a slower frame): stars, then
     * the debris of explosions. Text, logo, ships, trench, HUD always stay. */
    /* Stars NO LONGER: when they fell away depending on the frame, the dots on the surface of
     * the Death Star blinked ("in and out of existence", owner 2026-10-14). Rather fewer stars
     * (setting STARS), but those stay. */
    switch (SW_TAG_SECTION(tag)) {
    case SW_TAG_XPLD:    return 10;
    default:             return 255;
    }
}

static void bt_close(void)
{
    if (!s_bt_cur) return;
    s_bt_cur->now += vx_list_cycles() - s_bt_mark;
    s_bt_cur = 0;
}

static void bt_open(unsigned tag)
{
    bt_close();
    bt_ent *e = bt_find(tag);
    if (!e) return;
    e->seen = 1;
    s_bt_cur = e;
    s_bt_idx = (int)(e - s_bt);
    s_bt_mark = vx_list_cycles();
}

/* ── sb_flush: mapping, outlines, occlusion, order, output ───────────────── */
static void sb_out(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b, int bt)
{
    /* The command list is full: rather drop the rest of the frame than half a stroke (the
     * SDK would then count it as dropped, and nothing on the picture would be reliable any
     * more). A stroke needs at most about 30 commands. */
    if (vx_list_room() < 64) { vx_rstats.list_full++; return; }
    const uint32_t c0 = vx_list_cycles();
    out(x0, y0, x1, y1, b);
    vx_rstats.strokes++;
    if (bt >= 0 && bt < BT_SIZE) s_bt[bt].now += vx_list_cycles() - c0;
}

static inline int64_t cross3(int32_t ox, int32_t oy, int32_t ax, int32_t ay, int32_t bx, int32_t by)
{
    return (int64_t)(ax - ox) * (by - oy) - (int64_t)(ay - oy) * (bx - ox);
}

/* The convex hull of the corners of a force field (Andrew, at most 8 points), counter-
 * clockwise; w->n becomes the number of hull points (0: no outline). */
static void wedge_hull(wedge *w)
{
    int n = w->n;
    int16_t x[8], y[8], hx[16], hy[16];
    for (int i = 0; i < n; i++) { x[i] = w->px[i]; y[i] = w->py[i]; }
    for (int i = 1; i < n; i++) {                       /* by x, then y */
        int16_t tx = x[i], ty = y[i];
        int j = i;
        while (j > 0 && (x[j - 1] > tx || (x[j - 1] == tx && y[j - 1] > ty))) { x[j] = x[j - 1]; y[j] = y[j - 1]; j--; }
        x[j] = tx; y[j] = ty;
    }
    int k = 0;
    for (int i = 0; i < n; i++) {                       /* lower chain */
        while (k >= 2 && cross3(hx[k - 2], hy[k - 2], hx[k - 1], hy[k - 1], x[i], y[i]) <= 0) k--;
        hx[k] = x[i]; hy[k] = y[i]; k++;
    }
    for (int i = n - 2, t = k + 1; i >= 0; i--) {       /* upper chain */
        while (k >= t && cross3(hx[k - 2], hy[k - 2], hx[k - 1], hy[k - 1], x[i], y[i]) <= 0) k--;
        hx[k] = x[i]; hy[k] = y[i]; k++;
    }
    k--;                                                /* the last is the first */
    if (k < 3) { w->n = 0; return; }
    for (int i = 0; i < k && i < 8; i++) { w->px[i] = hx[i]; w->py[i] = hy[i]; }
    w->n = (uint8_t)(k > 8 ? 8 : k);
}

/* The part of the segment A-B inside the outline, as [tin, tout] in 1/65536 (Cyrus-Beck). 0: none. */
static int wedge_inside(const wedge *w, int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t *tin, int32_t *tout)
{
    int64_t ti = 0, to = 65536;
    for (int i = 0; i < w->n; i++) {
        const int j = i + 1 < w->n ? i + 1 : 0;
        const int32_t ex = w->px[j] - w->px[i], ey = w->py[j] - w->py[i];
        const int64_t f0 = (int64_t)ex * (ay - w->py[i]) - (int64_t)ey * (ax - w->px[i]);
        const int64_t f1 = (int64_t)ex * (by - ay) - (int64_t)ey * (bx - ax);
        if (f1 == 0) { if (f0 < 0) return 0; continue; }
        const int64_t t = -f0 * 65536 / f1;
        if (f1 > 0) { if (t > ti) ti = t; }
        else        { if (t < to) to = t; }
    }
    if (ti >= to) return 0;
    *tin = (int32_t)ti; *tout = (int32_t)to;
    return 1;
}

/* The block of rows (s_row_slot) from the boxes of this frame: the common x centre and the
 * row spacing of the arcade table (rows 0 and 1), both mapped. */
static void entry_rows_plan(void)
{
    int32_t ax0, ay0, ax1, ay1, x0, y0, x1, y1;
    s_row_gap = 0;
    if (!row_anchor(0, &ax0, &ay0) || !row_anchor(1, &ax1, &ay1)) return;
    map_pos(ax0, ay0, 0, &x0, &y0);
    map_pos(ax1, ay1, 0, &x1, &y1);
    s_row_cx = x0;
    s_row_gap = ((y0 > y1 ? y0 - y1 : y1 - y0) * ENTRY_ROW >> 8) * ENTRY_ROW_GAP >> 9;
}

static void sb_flush(void)
{
    if (s_entry) entry_rows_plan();
    /* 1. mapping onto the tube; the corners of the force fields are collected on the way */
    for (int i = 0; i < s_wg_n; i++) s_wg[i].n = 0;
    for (int i = 0; i < s_sb_n; i++) {
        sstroke *s = &s_sb[i];
        sb_map(s);
        if (s->wedge) {
            wedge *w = &s_wg[s->wedge - 1];
            if (w->n == 0) { w->px[0] = s->x0; w->py[0] = s->y0; w->n = 1; }
            if (w->n < 8) { w->px[w->n] = s->x1; w->py[w->n] = s->y1; w->n++; }
        }
    }
    /* 2. outlines of the force fields */
    for (int i = 0; i < s_wg_n; i++) wedge_hull(&s_wg[i]);
    /* 3. occlusion: cut the strokes of the trench at the outlines; what an outline hides is
     *    dropped, the rest remains as one or more pieces */
    const int n0 = s_sb_n;
    for (int i = 0; i < n0 && s_wg_n; i++) {
        sstroke *s = &s_sb[i];
        if (!(s->fl & SB_SUBJECT) || !s->b) continue;
        int32_t piece[2 * (WG_MAX + 1)];
        int np = 1;
        piece[0] = 0; piece[1] = 65536;
        const int last = s->wedge ? s->wedge - 1 : s_wg_n;     /* a field only hides what is drawn later */
        for (int wi = 0; wi < last && np; wi++) {
            const wedge *w = &s_wg[wi];
            int32_t ti, to;
            if (!w->n || !wedge_inside(w, s->x0, s->y0, s->x1, s->y1, &ti, &to)) continue;
            int32_t np2 = 0, p2[2 * (WG_MAX + 1)];
            for (int p = 0; p < np; p++) {
                const int32_t a = piece[2 * p], b = piece[2 * p + 1];
                if (ti >= b || to <= a) { p2[2 * np2] = a; p2[2 * np2 + 1] = b; np2++; continue; }
                if (ti - a > 256 && np2 < WG_MAX + 1) { p2[2 * np2] = a; p2[2 * np2 + 1] = ti; np2++; }
                if (b - to > 256 && np2 < WG_MAX + 1) { p2[2 * np2] = to; p2[2 * np2 + 1] = b; np2++; }
            }
            np = np2;
            for (int p = 0; p < 2 * np; p++) piece[p] = p2[p];
        }
        if (np == 1 && piece[0] == 0 && piece[1] == 65536) continue;
        vx_rstats.clipped++;
        if (!np) { s->b = 0; continue; }
        const int32_t x0 = s->x0, y0 = s->y0, dx = s->x1 - x0, dy = s->y1 - y0;
        for (int p = 0; p < np; p++) {
            sstroke *t = s;
            if (p) {
                if (s_sb_n >= SB_MAX) break;
                t = &s_sb[s_sb_n++];
                *t = *s;
                t->fl = 0; t->wedge = 0;
            }
            const int32_t a = piece[2 * p], b = piece[2 * p + 1];
            t->x0 = (int16_t)(x0 + ((int64_t)dx * a >> 16)); t->y0 = (int16_t)(y0 + ((int64_t)dy * a >> 16));
            t->x1 = (int16_t)(x0 + ((int64_t)dx * b >> 16)); t->y1 = (int16_t)(y0 + ((int64_t)dy * b >> 16));
            if (t->x0 == t->x1 && t->y0 == t->y1) t->x1++;
        }
    }
    /* 4. output in the order of the game (the cut-off remainders at the end) */
    for (int i = 0; i < s_sb_n; i++) {
        const sstroke *t = &s_sb[i];
        if (t->b) sb_out(t->x0, t->y0, t->x1, t->y1, t->b, t->bt == 0xffff ? -1 : t->bt);
    }
    s_sb_n = 0;
    s_wg_n = 0;
    s_wg_open = -1;
}

/* Before the frame: what has to go, by the cost of the previous one. */
static void bt_plan(void)
{
    uint32_t total = 0;
    for (unsigned i = 0; i < BT_SIZE; i++) if (s_bt[i].used) total += s_bt[i].cost;
    const uint32_t budget = vx_set.hz == 60 ? BUDGET_60 : BUDGET_50;
    vx_budget_dropped = 0;
    for (unsigned i = 0; i < BT_SIZE; i++) s_bt[i].drop = 0;
    if (!vx_set.budget || total <= budget) return;
    while (total > budget) {
        bt_ent *best = 0;
        unsigned br = 255;
        for (unsigned i = 0; i < BT_SIZE; i++) {
            bt_ent *e = &s_bt[i];
            if (!e->used || e->drop || !e->cost) continue;
            unsigned r = bt_rank(e->tag);
            if (r < br) { br = r; best = e; }
        }
        if (!best) break;           /* nothing left that may be dropped */
        best->drop = 1;
        total -= best->cost;
        vx_budget_dropped++;
    }
}

/* After the frame: take over the measured cost, forget what has vanished. */
static void bt_finish(void)
{
    bt_close();
    for (unsigned i = 0; i < BT_SIZE; i++) {
        bt_ent *e = &s_bt[i];
        if (!e->used) continue;
        if (!e->seen) { e->used = 0; continue; }
        if (!e->drop) e->cost = e->now;
        e->now = 0;
        e->seen = 0;
        /* the extent of this frame on the tube, for the depth in the next one */
        if (e->bx1 >= e->bx0) {
            int32_t w = (int32_t)((((int64_t)(e->bx1 - e->bx0) << 2) * s_kx) >> 16);
            int32_t h = (int32_t)((((int64_t)(e->by1 - e->by0) << 2) * s_ky0) >> 16);
            if (h > w) w = h;
            w >>= 6;
            e->ext = (uint8_t)(w > 255 ? 255 : w);
        }
        e->bx0 = e->by0 = 32767; e->bx1 = e->by1 = -32768;
    }
    /* A hash with open addressing does not tolerate deletion in the middle of a chain:
     * re-insert what remains. */
    static bt_ent keep[BT_SIZE];
    unsigned n = 0;
    for (unsigned i = 0; i < BT_SIZE; i++) if (s_bt[i].used) keep[n++] = s_bt[i];
    memset(s_bt, 0, sizeof s_bt);
    for (unsigned i = 0; i < n; i++) {
        bt_ent *e = bt_find(keep[i].tag);
        if (e) { e->cost = keep[i].cost; e->drop = keep[i].drop; e->ext = keep[i].ext; }
    }
}

/* ── Nose and guns of the X-wing, SIMPLE (setting plane; owner 2026-10-15: the guns belong to
 * the picture, but the five ROM routines cost 191 strokes, 11000 cycles, a third of a frame).
 * The routines (VJSTBM hood, VJSTTL/TR/BL/BR guns; vector ROM, fixed) are drawn stroke by stroke
 * in ROM order; SIMPLE keeps, by index in the routine, the outer hood arc and the cockpit frame,
 * and of a gun the two outer edges of the wing, the outline of the wing-tip pod and the barrel:
 * 96 strokes instead of 191. Dropped are the pod's depth edges, the cap between wing and pod and
 * the hood's inner arc (strokes listed with tools in docs/DESIGN.md, 2026-10-15). */
static unsigned s_rt_addr, s_rt_i;      /* the routine a PLANE tag has called, and its stroke index */
static int plane_keep(unsigned addr, unsigned i)
{
    uint64_t m;
    if (addr == ((SW_VJSTBM & 0x1fffu) << 1))      m = 0x1ffull | (0x7full << 17);                   /* hood: 0-8, 17-23 */
    else if (addr == ((SW_VJSTTL & 0x1fffu) << 1) || addr == ((SW_VJSTTR & 0x1fffu) << 1))
        m = 1ull | (1ull << 6) | (0x3fffull << 14) | (0xfull << 34);                               /* top guns: 0, 6, 14-27, 34-37 */
    else if (addr == ((SW_VJSTBL & 0x1fffu) << 1) || addr == ((SW_VJSTBR & 0x1fffu) << 1))
        m = 1ull | (1ull << 5) | (0x1fffull << 17) | (0x1full << 37);                              /* bottom guns: 0, 5, 17-29, 37-41 */
    else return 1;
    return i < 64 && ((m >> i) & 1ull) != 0;
}

/* What a tag does with a bright stroke: 0 draw, 1 drop. Also whether it belongs to the
 * HUD, and how bright (s_dim). */
static int tag_hidden(unsigned tag, int *hud)
{
    unsigned sec = SW_TAG_SECTION(tag), key = tag & 0x3ff;
    *hud = sec == SW_TAG_SCORE || sec == SW_TAG_COIN;
    s_dim = 256;
    s_zz_flat = s_short && sec == SW_TAG_BANNER;
    /* There are no coins, the game always runs as free play (main.c): everything about
     * coins and credits is always dropped, also in the ARCADE profile (owner's requirement
     * 2026-10-14). VWCOIN: INSERT COINS (INS), the price (FRE..FRE+3), the credits (CRD,
     * CRD+1 and their number, SW_TAG_COIN). PULL TRIGGER TO START and GAME OVER stay. */
    if (sec == SW_TAG_COIN) return 1;
    if (sec == SW_TAG_MESS && (key == SW_MS_INS || (key >= SW_MS_FRE && key <= SW_MS_FRE + 3) ||
                               key == SW_MS_CRD || key == SW_MS_CRD + 1)) return 1;
    /* The four test dots in the corners (VJINIT): on the arcade machine for adjusting the
     * picture size, here the calibration does that (requirement 2026-10-14). */
    if (sec == SW_TAG_INIT) return 1;
    s_sec = sec;
    s_key = key;
    if (s_short) {
        if ((sec == SW_TAG_SCORE || sec == SW_TAG_COIN) && (phase_attract() || phase_hiscore())) return 1;
        if (phase_hiscore() && sec == SW_TAG_MESS && key <= SW_MS_CRD + 1) return 1;   /* copyright, GAME OVER, coins, credits, PULL TRIGGER */
        /* In attract mode only every eighth star (8 instead of 64): a few should be visible,
         * but the picture stays complete (requirement 2026-10-14). */
        if (sec == SW_TAG_STAR && (phase_attract() || phase_hiscore()) && (key & 7) != 0) return 1;
        /* the instructions: the game's lines (title, items, shield count) and PULL TRIGGER TO
         * START are not drawn; crawl_draw draws them as a crawl */
        if (phase_ins() && sec == SW_TAG_MESS && (key >= SW_MS_FLI && key <= SW_MS_FLZ + 4)) return 1;
        if (phase_ins() && sec == SW_TAG_MESS && key == SW_MS_STR) return 1;
        /* the messages of the initials entry. PRINCESS LEIA'S REBEL FORCE (RF1) went on 2026-10-26
         * (the page was "cluttered"); the heading SHOOT YOUR INITIALS (HSZ, kept since 2026-10-15)
         * the same day, for the top three rows of the table (owner: "at least the top 3 and our
         * entry"): with it the page stood over the budget (up to 35k in HORIZONTAL) */
        if (phase_entry() && sec == SW_TAG_MESS) return 1;
        if (sec == SW_TAG_SPMESS) return 1;         /* the crawl comes from crawl_draw */
        if (phase_banner() && s_logo_q >= 0) {      /* the crawl runs: no stars, the logo goes with it */
            if (sec == SW_TAG_STAR) return 1;
            if (sec == SW_TAG_BANNER) {
                if (s_logo_q >= 256 || s_logo_dim <= 0) return 1;
                s_dim = s_logo_dim;
            }
        }
    }
    /* The hint texts in flight (SHOOT FIREBALLS, SHOOT TIE FIGHTERS, AVOID CATWALKS, USE THE
     * FORCE, and the tower count POINTS NEXT TOWER / TOWERS over the surface): up to 100 strokes
     * each; off in BALANCED (owner 2026-10-15). What is shown once at the end of a wave stays. */
    if (!vx_set.hints && sec == SW_TAG_MESS && (key == SW_MS_SFB || key == SW_MS_STF || key == SW_MS_ACW ||
                                                key == SW_MS_USE || key == SW_MS_NXT || key == SW_MS_TWR ||
                                                key == SW_MS_RWD)) return 1;   /* RWD: 50,000 FOR SHOOTING ALL TOWERS */
    switch (sec) {
    case SW_TAG_STAR: {
        unsigned star = key & 63;
        switch (vx_set.stars) {
        case VX_STARS_HALF:    return (star & 1) != 0;
        case VX_STARS_QUARTER: return (star & 3) != 0;
        case VX_STARS_OFF:     return 1;
        default:               return 0;
        }
    }
    case SW_TAG_PLANE:
        switch (vx_set.plane) {
        case VX_PLANE_GUNS: return key == 0;
        case VX_PLANE_NOSE: return key != 0;
        case VX_PLANE_OFF:  return 1;
        default:            return 0;       /* ALL; SIMPLE keeps strokes by plane_keep */
        }
    case SW_TAG_SCORE:
        /* NUMBER: title and bar (3) gone; BARS: the digit (4) as well, shield_bars draws the strokes */
        return (vx_set.shield != VX_SHIELD_GAUGE && key == 3) || (vx_set.shield == VX_SHIELD_BARS && key == 4);
    default:
        return 0;
    }
}

/* ── The crawls: the title text and the instructions (ATTRACT TEXT = SHORT) ──────────────
 *
 * On the arcade machine (spmon/spmess/VWSPMS in sw/game/mess.c) the eight lines of the title
 * text (messages SPMS1..SPMSZ-1) appear one after another at the bottom, recede into the depth,
 * then all eight stand together for about 6 s (~700 strokes: far over any budget) and finally
 * fly to the vanishing point; the near lines reach far over the edge while doing so. The
 * instructions (phase INS, messages FLI..FLZ: the title, five items of 3, 4, 3, 2 and 3 lines,
 * the shield count "6".."9" for line 3) come one after another too and then stand as a page of
 * 15 lines (over 1500 strokes; items 1-3 alone were 963 strokes, 69k cycles, 22 frames per
 * second: "still flickering", owner 2026-10-15).
 *
 * Here both run as a crawl, as in the film: the lines evenly from bottom to top through a
 * perspective window, each long line broken at the space nearest its middle into two (owner
 * 2026-10-15: "the text bigger": half lines take twice the font for the same strokes), never
 * more than a good six half lines at once (CRAWL_WIN spacings), softly faded in at the bottom,
 * getting smaller and softly faded out at the top, all in the same font size (fitting the
 * longest half line), none wider than the screen. The time comes from the game: BN_CNT counts
 * the rounds of the banner up to 200h, the first line starts at the first alarm (TSPMAL);
 * PH_TIM counts the instructions down from 200h. Between two rounds the count continues at the
 * frame rate, so the text runs at 50 Hz and ends with the phase. The game's own lines
 * (SW_TAG_SPMESS, the MESS lines of the instructions) are not drawn; each line here takes a
 * SPMESS tag with the message's number (its anchor, its cost).
 *
 * The STAR WARS logo is the crawl's first element (owner 2026-10-15: "logo and text must go
 * up at the same pace"): when the crawl starts it stands LOGO_Q0 of the window ahead of the
 * first line, and from then on it moves and shrinks exactly as a line at that place would
 * (crawl_y, crawl_f, relative to where it started: sb_map), fades out at the top like a line
 * and is gone. From LOGO_FRONT_Q on only its front edges (zz 7) are drawn: the full logo costs
 * about 25k cycles (544 strokes), the front 103 strokes, about 5k, so the text fits beside it. */
#define CRAWL_N      8              /* lines of the title text: SPMS1 .. SPMSZ - 1 */
#define CRAWL_SPLIT  16             /* longer lines are broken into two */
#define CRAWL_WIN    640            /* height of the window in 1/100 half-line spacings (3.2 whole lines: "a little more", 2026-10-14; 340 whole were 42000 cycles) */
#define CRAWL_FIT    244            /* the longest line fills 244/256 of the picture width */
#define CRAWL_Y_BOT  (-128 * 256)   /* bottom of the window (x256) */
#define CRAWL_Y_TOP  (70 * 256)     /* top of the window */
#define CRAWL_CHARS  40
#define CRAWL_MAX    40             /* half lines of one crawl */
#define CRAWL_TMESS  0xE894         /* TCMES TMESS, pointer to the message texts (like SW_L_TMESS in sw/game/m6809.h) */
#define BN_RATE_Q8   5250           /* rounds per second * 256 in the banner (12 interrupts at 246.09 Hz: 20.51) */
#define INS_RATE_Q8  4045           /* in the instructions (measured: 200h rounds in 32.4 s) */
#define LOGO_FRONT_Q 150            /* 1/256 of the window: from here on the logo's front edges only (the depth edges stay
                                     * until the second line enters: LOGO_Q0 + LOGO_LEAD + one spacing of 40) */

static unsigned glyph_word(char c);

typedef struct crawl_line { uint8_t msg, start, len; } crawl_line;     /* msg 0, len 0: a blank half line */
static crawl_line s_cl[CRAWL_MAX];
static int s_cl_n;
static int32_t s_cr_u = -1, s_cr_win, s_cr_gap;     /* this frame's crawl: position, window and spacing in 1/256 rounds; u < 0: none */
static uint16_t s_cr_last;          /* the phase's counter in the previous frame */
static int32_t  s_cr_frac;          /* passed since then, in 1/256 round */

/* The text of a message (TMESS, end at the set bit 7, like MESOUT). */
static int crawl_text(const sw_machine *m, unsigned msg, char *txt)
{
    int len = 0;
    uint16_t p = sw_rom16(m, (uint16_t)(CRAWL_TMESS + 2 * msg));
    while (len < CRAWL_CHARS && p >= 0x6000) {
        const uint8_t ch = (uint8_t)(sw_rom16(m, p) >> 8);
        txt[len++] = (char)(ch & 0x7f);
        p++;
        if (ch & 0x80) break;
    }
    return len;
}

/* The text of a line of a crawl: line 3 of the instructions gets the shield count the game
 * shows there ("6".."9", message FLZ+1..FLZ+4, whichever is in the list) into its blanks. */
static int line_text(const sw_machine *m, unsigned msg, char *txt)
{
    const int len = crawl_text(m, msg, txt);
    if (msg == SW_MS_FLI + 3 && s_pg_digit) {
        char d[CRAWL_CHARS];
        if (crawl_text(m, s_pg_digit, d) > 0)
            for (int j = 1; j + 1 < len; j++) if (txt[j - 1] == ' ' && txt[j] == ' ' && txt[j + 1] == ' ') { txt[j] = d[0]; break; }
    }
    return len;
}

/* The perspective of a place q in the window (0 bottom .. 256 top): the size in 1/256
 * (1 / (1 + 1.5 q), so 40 % at the top) and the height in x256; the height follows the same
 * curve, so the spacings get narrower towards the top as on a slanted surface. */
static int32_t crawl_f(int32_t q) { return 65536 / (256 + 384 * q / 256); }
static int32_t crawl_y(int32_t q)
{
    const int32_t f = crawl_f(q), fe = 65536 / (256 + 384);
    return CRAWL_Y_BOT + (int32_t)((int64_t)(CRAWL_Y_TOP - CRAWL_Y_BOT) * (256 - f) / (256 - fe));
}

/* A message as half lines of the crawl (msg 0: a blank one). */
static void crawl_add(const sw_machine *m, unsigned msg)
{
    char txt[CRAWL_CHARS];
    const int len = msg ? crawl_text(m, msg, txt) : 0;
    int cut = 0;
    if (len > CRAWL_SPLIT) {
        for (int d = 0; d < len / 2 && !cut; d++) {
            if (txt[len / 2 - d] == ' ') cut = len / 2 - d;
            else if (len / 2 + d < len && txt[len / 2 + d] == ' ') cut = len / 2 + d;
        }
    }
    if (s_cl_n < CRAWL_MAX) { s_cl[s_cl_n].msg = (uint8_t)msg; s_cl[s_cl_n].start = 0; s_cl[s_cl_n].len = (uint8_t)(cut ? cut : len); s_cl_n++; }
    if (cut && s_cl_n < CRAWL_MAX) { s_cl[s_cl_n].msg = (uint8_t)msg; s_cl[s_cl_n].start = (uint8_t)(cut + 1); s_cl[s_cl_n].len = (uint8_t)(len - cut - 1); s_cl_n++; }
}

/* The phase's counter advanced by the frames since its last change (rate_q8: rounds per
 * second * 256), never beyond the next round. */
static int32_t crawl_counter(uint16_t cnt, int32_t rate_q8)
{
    if (cnt != s_cr_last) { s_cr_last = cnt; s_cr_frac = 0; }
    else {
        s_cr_frac += rate_q8 / (vx_set.hz ? vx_set.hz : 50);
        if (s_cr_frac > 255) s_cr_frac = 255;
    }
    return (int32_t)cnt * 256 + s_cr_frac;
}

/* Once per frame, before drawing: the lines and the timing of this phase's crawl, and the
 * logo's place in it. */
static void crawl_setup(const sw_machine *m)
{
    sw_machine *mm = (sw_machine *)m;
    int32_t t = 0, t0 = 0, t1 = 0;
    s_cl_n = 0;
    s_cr_u = -1;
    s_logo_q = -1;
    s_logo_f = 256;
    s_logo_dim = 256;
    if (phase_banner()) {
        for (int i = 0; i < CRAWL_N; i++) crawl_add(m, SW_SPMS1 + i);
        t = crawl_counter(RAM16(mm, SW_BN_CNT), BN_RATE_Q8);
        t0 = (int32_t)sw_rom16(m, SW_TSPMAL) * 256;
        t1 = 0x200 * 256;
    } else if (phase_ins()) {
        crawl_add(m, SW_MS_FLI);
        crawl_add(m, 0);
        for (unsigned k = 0; k < 15; k++) {
            crawl_add(m, SW_MS_FLI + 1 + k);
            if (k == 2 || k == 6 || k == 9 || k == 11) crawl_add(m, 0);     /* the items */
        }
        t = crawl_counter((uint16_t)(0x200 - RAM16(mm, SW_PH_TIM)), INS_RATE_Q8);
        t0 = 0;
        t1 = 0x200 * 256;
    } else return;
    /* the spacing of two half lines such that the last leaves the window exactly at the end */
    if (t < t0 || t1 <= t0 || s_cl_n < 2) return;
    int32_t delay = 0;
    if (phase_banner()) {       /* the text waits LOGO_LEAD of the window for the logo to get ahead */
        const int32_t g = (int32_t)((int64_t)(t1 - t0) * 100 / ((s_cl_n - 1) * 100 + CRAWL_WIN));
        delay = (int32_t)((int64_t)g * CRAWL_WIN / 100 * LOGO_LEAD / 256);
    }
    s_cr_gap = (int32_t)((int64_t)(t1 - t0 - delay) * 100 / ((s_cl_n - 1) * 100 + CRAWL_WIN));
    s_cr_win = s_cr_gap * CRAWL_WIN / 100;
    s_cr_u = t - t0 - delay;
    if (phase_banner() && s_cr_win > 0) {       /* the logo moves from the alarm on, as a line at LOGO_Q0 */
        s_logo_q = LOGO_Q0 + (int32_t)((int64_t)(t - t0) * 256 / s_cr_win);
        s_logo_f = crawl_f(s_logo_q) * 256 / crawl_f(LOGO_Q0);
        s_logo_dim = s_logo_q > 150 ? (256 - s_logo_q) * 256 / (256 - 150) : 256;
        if (s_logo_dim < 0) s_logo_dim = 0;
    }
}

static void crawl_draw(const sw_machine *m)
{
    if (s_cr_u < 0) return;
    /* one font size for all: the longest half line fills CRAWL_FIT of the width */
    int longest = 1;
    for (int i = 0; i < s_cl_n; i++) if (s_cl[i].len > longest) longest = s_cl[i].len;
    const int32_t s0 = (int32_t)(65280 * CRAWL_FIT / 256) / (longest * 24);   /* x256 per raw unit, at the very bottom */
    char txt[CRAWL_CHARS];
    s_hud = 0;
    s_dim = 256;
    s_sec = SW_TAG_SPMESS;
    for (int i = 0; i < s_cl_n; i++) {
        const int32_t p = s_cr_u - i * s_cr_gap;
        if (p < 0 || p > s_cr_win || !s_cl[i].len) continue;
        const int32_t q = (int32_t)((int64_t)p * 256 / s_cr_win);              /* 0 bottom .. 256 top */
        const int32_t y = crawl_y(q);
        const int32_t sc = s0 * crawl_f(q) / 256;
        int fade = 256;
        if (q < 24) fade = q * 256 / 24;                                     /* in at the bottom */
        if (q > 150) fade = fade * (256 - q) / (256 - 150);                  /* out at the top */
        const int br = bright_of(7, 0x80) * fade >> 8;
        if (br < BR_MIN) continue;
        line_text(m, s_cl[i].msg, txt);
        const int len = s_cl[i].len;
        const char *tp = txt + s_cl[i].start;
        bt_open(SW_TAG(SW_TAG_SPMESS, s_cl[i].msg));
        s_key = s_cl[i].msg;
        int32_t x = -(len * 24 * sc) / 2;
        for (int k = 0; k < len; k++) {
            const unsigned w = glyph_word(tp[k]);
            rc_entry *g = ((w >> 13) == 5) ? rc_get((w & 0x1fff) << 1) : 0;
            if (g && g->ok) {
                int32_t px = x, py = y;
                for (unsigned it = 0; it < g->n; it++) {
                    const rc_item *r = &s_rci[g->first + it];
                    const int32_t nx = x + r->x * sc, ny = y + r->y * sc;
                    if (r->zz) stroke(px, py, nx, ny, br);
                    px = nx; py = ny;
                }
            }
            x += 24 * sc;
        }
    }
    bt_close();
    s_bt_idx = -1;
    s_sec = SW_TAG_NONE;
}

/* The glyph of the chosen letter, from the ALPHABET section starting at pc: its depth-0 JSRLs
 * are A..Z, the underline, R U B, E N D and, when a letter (not RUB/END) is chosen, that glyph
 * once more in white: 34 then, the last one is it. */
static unsigned alpha_hl_target(const sw_machine *m, unsigned pc, unsigned tag)
{
    unsigned last = 0, n = 0;
    for (int ops = 0; ops < 1000 && pc + 1u < SW_AVG_SPACE_SIZE && pc < 0x3000u; ops++) {
        if (m->vgtag[pc >> 1] != tag) break;
        const unsigned w = vg_word(m, pc);
        pc += 2;
        const unsigned op = w >> 13;
        if (op == 0) pc += 2;                       /* VCTR: two words */
        else if (op == 1 || op == 7) break;         /* HALT, JMPL */
        else if (op == 5) { last = (w & 0x1fff) << 1; n++; }
    }
    return n == ALPHA_GLYPHS + 7 ? last : 0;
}

void vx_render_frame(const sw_machine *m)
{
    memset(&vx_rstats, 0, sizeof vx_rstats);
#ifdef SW_HOST
    memset(vx_tag_strokes, 0, sizeof vx_tag_strokes);
#endif
    avg_state s = { 0, 0, 0x80, 0, 0, 0 };
    unsigned pc = 0, sp = 0, depth = 0;
    unsigned stack[4] = { 0, 0, 0, 0 };
    unsigned tag = 0;
    int hidden = 0;
    /* The phase OF THE LIST, not of the RAM: the game changes its phase at the end of the round
     * that built the list, so after a start press the old page is still shown for a round
     * under the new phase (owner 2026-10-15: "the previous screen flashes up in full"); the
     * attract rules keyed on the phase would let its stars, score and hidden lines through. A
     * new list (m->frames) was built under the phase seen at the previous frame. */
    {
        static uint32_t round_seen;
        static uint8_t ram_phase_prev;
        const uint8_t ph = RAM8((sw_machine *)m, SW_PHASE);
        if (m->frames != round_seen) { s_phase = ram_phase_prev; round_seen = m->frames; }
        ram_phase_prev = ph;
    }
    s_short = vx_set.attract == VX_ATTRACT_SHORT;
    s_trench_simple = vx_set.trench == VX_TRENCH_SIMPLE;
    s_xp_step = 1;
    s_occl = vx_set.occl;
    s_depth = vx_set.depth;
    s_hud_seen = 0;
    s_sb_n = 0;
    s_wg_n = 0;
    s_wg_open = -1;
    s_bt_idx = -1;
    /* Flight: phases 1D..3A (space through death) and the explosion of the Death Star
     * (DX1..DX3); everything else is a page. */
    s_fit = !((s_phase >= SW_PHSBGN && s_phase <= SW_PHSB0D + 1) || (s_phase >= SW_PHSDX1 && s_phase <= SW_PHSDX3 + 1));
    page_scan(m);
    s_entry = s_short && phase_entry();
    s_entry_ky = vx_set.orient == VX_ORIENT_HORIZONTAL ? ENTRY_KY_H : ENTRY_KY_V;
    {
        /* The player's row by number (UPDFLG points at its initials), no longer by its colour: the
         * initial being entered flashes in the phase colour every other round, and with only the
         * white strokes shown it went fully on and off ("some text fades in and out", 2026-10-26).
         * The row stays steady; the underlines show the place. */
        const unsigned u = (unsigned)RAM8((sw_machine *)m, SW_UPDFLG) << 8 | RAM8((sw_machine *)m, SW_UPDFLG + 1);
        s_entry_row = (u & 0x8000u) || u < SW_INITLS || u >= SW_INITLS + 30u ? -1 : (int)(u - SW_INITLS) / 3;
        for (int r = 0; r < 10; r++) s_row_slot[r] = (int8_t)(r < ENTRY_TOP ? 2 * r : -1);
        s_row_span = 2 * (ENTRY_TOP - 1);
        if (s_entry_row >= ENTRY_TOP) {
            /* right below when it follows on, otherwise one and a half spacings apart */
            s_row_span += s_entry_row == ENTRY_TOP ? 2 : 3;
            s_row_slot[s_entry_row] = (int8_t)s_row_span;
        }
        s_row_gap = 0;
    }
    if (s_short) crawl_setup(m);
    else { s_cl_n = 0; s_cr_u = -1; s_logo_q = -1; s_logo_f = 256; }
    map_setup();
    bt_plan();

    for (int ops = 0; ops < 20000; ops++) {
        if (pc + 1u >= SW_AVG_SPACE_SIZE) break;
        unsigned w = vg_word(m, pc);
        if (depth == 0 && pc < 0x3000u) {
            unsigned t = m->vgtag[pc >> 1];
            if (t != tag || ops == 0) {
                tag = t;
                hidden = tag_hidden(tag, &s_hud);
                s_shot_n = 0;
                s_dot_n = 0;
                if (t == SW_TAG(SW_TAG_SCORE, 0) && !hidden) s_hud_seen = 1;
                if (t == SW_TAG(SW_TAG_DSTAR, 4)) xp_plan(m, pc, t);
                if (t == SW_TAG(SW_TAG_ALPHABET, 0)) { s_hl_target = s_entry ? alpha_hl_target(m, pc, t) : 0; s_alpha_n = 0; s_alpha_skip = 0; }
                bt_open(tag);
                if (s_bt_cur && s_bt_cur->drop) hidden = 1;
#ifdef SW_HOST
                s_cur_tag = tag;
#endif
            }
        }
        pc += 2;
        vx_rstats.avg_ops++;
        int dx, dy;
        unsigned zz;
        switch (w >> 13) {
        case 0:     /* VCTR */
            dy = sext13(w);
            w = vg_word(m, pc);
            pc += 2;
            dx = sext13(w);
            zz = w >> 13;
            break;
        case 1:     /* HALT */
            goto done;
        case 2:     /* SVEC */
            dy = sext5(w >> 8) * 2;
            dx = sext5(w) * 2;
            zz = (w >> 5) & 7;
            break;
        case 3:
            if (w & 0x1000) { s.bin = (w >> 8) & 7; s.lin = w & 0xff; }
            else            { s.color = (w >> 8) & 7; s.lum = w & 0xff; }
            continue;
        case 4:     /* CNTR */
            s.x = s.y = 0;
            continue;
        case 5: {   /* JSRL */
            unsigned target = (w & 0x1fff) << 1;
            if (w == SW_VJBCR2 && s_xp_step > 1 && s_sec == SW_TAG_DSTAR && s_key == 4 && depth == 0 &&
                (s_xp_i++ % s_xp_step) != 0) {
                /* a circle of the explosion that stays away; the routine ends with SCAL VGSCAL
                 * and CNTR (vector ROM 3B46), that has to happen without it too */
                s.bin = (SW_VGSCAL >> 8) & 7; s.lin = SW_VGSCAL & 0xff;
                s.x = s.y = 0;
                continue;
            }
            if (depth == 0 && s_sec == SW_TAG_PLANE) { s_rt_addr = target; s_rt_i = 0; }
            if (depth == 0 && s_sec == SW_TAG_ALPHABET && s_hl_target) {
                s_alpha_skip = s_alpha_n < ALPHA_GLYPHS && target == s_hl_target;   /* the red copy of the chosen one */
                s_alpha_n++;
            }
            stack[sp & 3] = pc;
            sp++;
            pc = target;
            depth++;
            continue;
        }
        case 6:     /* RTSL */
            sp--;
            pc = stack[sp & 3];
            if (depth) depth--;
            if (!depth) s_alpha_skip = 0;
            continue;
        default:    /* JMPL */
            pc = (w & 0x1fff) << 1;
            continue;
        }
        int32_t sdx = scaled(&s, dx), sdy = scaled(&s, dy);
        if (s_entry && s_sec == SW_TAG_ALPHABET && depth) { sdx = sdx * ENTRY_G >> 8; sdy = sdy * ENTRY_G / s_entry_ky; }
        int32_t nx = s.x + sdx, ny = s.y + sdy;
        if (s_entry && s_sec == SW_TAG_HISCORE && ((s_key >> 2) >= 10 || s_row_slot[s_key >> 2] < 0)) zz = 0;   /* top rows and the player's */
        if (s_alpha_skip && s_sec == SW_TAG_ALPHABET && depth) zz = 0;
        /* Colour 0 is black on the arcade's colour monitor, so invisible: that is how the game
         * keeps drawing destroyed bunkers and tower tops (gdview, VGCOFF). Trench simple: on
         * wall panels and turrets (not the force fields) whatever is shorter than TRENCH_MIN is
         * dropped, the interior of distant panels. */
        if (zz && !hidden && s.color) {
            int keep = 1;
            if (s_sec == SW_TAG_PLANE && depth && vx_set.plane == VX_PLANE_SIMPLE && !plane_keep(s_rt_addr, s_rt_i++)) keep = 0;
            if (s_sec == SW_TAG_BANNER && s_logo_q > LOGO_FRONT_Q && zz < 7) keep = 0;    /* the receding logo: front only */
            if (s_trench_simple && s_sec == SW_TAG_PANEL && (s_key >> 1) != 1) {
                const int32_t ax = nx > s.x ? nx - s.x : s.x - nx, ay = ny > s.y ? ny - s.y : s.y - ny;
                const int32_t lim = (s_key >> 1) == 2 ? TURRET_MIN : TRENCH_MIN;
                if (ax < lim && ay < lim) { keep = 0; vx_rstats.skipped++; }
            }
            if (keep) {
                int b = bright_of(s_zz_flat ? 7 : zz, s.lum);
                if (s_entry && s_sec == SW_TAG_ALPHABET && s.color != 7) b = b * ENTRY_DIM >> 8;   /* all but the chosen one */
                stroke(s.x, s.y, nx, ny, b);
            }
        }
        s.x = nx;
        s.y = ny;
    }
done:
    s_sec = SW_TAG_NONE;
    bt_close();
    s_bt_idx = -1;
    if (s_short) crawl_draw(m);
    if (vx_set.shield == VX_SHIELD_BARS && !hidden_hud_phase()) shield_bars(m);
    sb_flush();
    bt_finish();
    s_dim = 256;
}

/* ── Text in the arcade font (menu) ──────────────────────────────────────── */
/* VGMSGA (vector ROM 0x3002): table of JSRL words, 0 space, 2..0x14 digits, 0x16..
 * letters, 0x4A apostrophe, 0x4C comma, 0x4E period, 0x50 colon, 0x58 hyphen (TCMES
 * MESOUT, sw/game/mess.c). Height of a digit: GLYPH_H raw units, advance GLYPH_ADV
 * (both measured from the ROM at start-up). */
static int s_glyph_h = 24, s_glyph_adv = 24;

static unsigned glyph_word(char c)
{
    unsigned off;
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') off = 0x16 + 2u * (unsigned)(c - 'A');
    else if (c >= '0' && c <= '9') off = 2 + 2u * (unsigned)(c - '0');
    else if (c == '\'') off = 0x4a;
    else if (c == ',') off = 0x4c;
    else if (c == '.') off = 0x4e;
    else if (c == ':') off = 0x50;
    else if (c == '-') off = 0x58;
    else off = 0;
    unsigned a = SW_VGMSGA + off;
    return ((unsigned)s_rom->vrom[a - 0x3000] << 8) | s_rom->vrom[a - 0x2fff];
}

int32_t vx_text_width(int32_t size, const char *s)
{
    int32_t n = 0;
    while (*s++) n++;
    return n * size * s_glyph_adv / s_glyph_h;
}

void vx_text(int32_t x, int32_t y, int32_t size, int bright, const char *str)
{
    for (; *str; str++) {
        unsigned w = glyph_word(*str);
        if ((w >> 13) == 5) {
            rc_entry *e = rc_get((w & 0x1fff) << 1);
            if (e && e->ok) {
                int32_t px = x, py = y;
                for (unsigned i = 0; i < e->n; i++) {
                    const rc_item *it = &s_rci[e->first + i];
                    int32_t nx = x + it->x * size / s_glyph_h, ny = y + it->y * size / s_glyph_h;
                    if (it->zz) vx_line(px, py, nx, ny, bright);
                    px = nx; py = ny;
                }
            }
        }
        x += size * s_glyph_adv / s_glyph_h;
    }
}

void vx_render_init(const sw_romset *rs)
{
    s_rom = rs;
    s_rc_n = s_rci_n = 0;
    /* Size of the font: the digit 0 (height) and its advance. */
    unsigned w = glyph_word('0');
    rc_entry *e = ((w >> 13) == 5) ? rc_get((w & 0x1fff) << 1) : 0;
    if (e && e->ok) {
        int top = 1, adv = e->endx;
        for (unsigned i = 0; i < e->n; i++) if (s_rci[e->first + i].y > top) top = s_rci[e->first + i].y;
        s_glyph_h = top;
        if (adv > 0) s_glyph_adv = adv;
    }
}

#ifdef SW_HOST
#include <stdio.h>
/* Measurement aid on the PC: strokes per tag in the last frame (SW_TAGDUMP=frame, main.c). */
void vx_tag_dump(void)
{
    static const char *const SEC[] = { "NONE", "INIT", "MESS", "SPMESS", "BANNER", "SCORE", "COIN", "HISCORE", "ALPHABET",
        "STAR", "STARSEC", "SITE", "PLANE", "DSTAR", "COUNT", "OBJECT", "LASER", "SHOT", "XPLD", "TRENCH", "PANEL", "CODE" };
    unsigned sum[32] = { 0 };
    for (unsigned t = 0; t < 0x10000; t++) {
        if (!vx_tag_strokes[t]) continue;
        unsigned sec = t >> 10;
        sum[sec & 31] += vx_tag_strokes[t];
        printf("tag %-8s %4u: %u\n", sec < 22 ? SEC[sec] : "?", t & 0x3ff, vx_tag_strokes[t]);
    }
    for (unsigned sec = 0; sec < 22; sec++) if (sum[sec]) printf("section %-8s %u\n", SEC[sec], sum[sec]);
}
/* Measurement aid on the PC: the texts of all messages (SW_MESSDUMP=1, host_plat.c). */
void vx_mess_dump(const sw_machine *m)
{
    char txt[CRAWL_CHARS + 1];
    for (unsigned k = 0; k < 0x70; k++) {
        int n = crawl_text(m, k, txt);
        txt[n] = 0;
        printf("mess %02X: %s\n", k, txt);
    }
}
/* Measurement aid on the PC: what lies in the routine cache (SW_RCDUMP=1, main.c). */
void vx_rc_dump(void)
{
    int ok = 0, items = 0;
    for (int i = 0; i < s_rc_n; i++) {
        if (s_rc[i].ok) { ok++; items += s_rc[i].n; }
        printf("rc %04X ok %d n %u end %d,%d\n", s_rc[i].addr, s_rc[i].ok, s_rc[i].n, s_rc[i].endx, s_rc[i].endy);
    }
    printf("rc: %d routines, %d ok, %d items, %u misses, glyph h %d adv %d\n", s_rc_n, ok, items, vx_rc_misses, s_glyph_h, s_glyph_adv);
}
#endif

/* The phase of the game in which the last frame was drawn (diagnostics, plat.c). */
uint8_t vx_render_phase(void) { return s_phase; }
