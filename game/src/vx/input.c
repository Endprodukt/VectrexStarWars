/* input.c - the Vectrex controller as the arcade yoke.
 *
 * As in the Enhanced build (yoke_autocenter): the yoke passes through exactly
 * (sw_machine.yoke_exact, instead of the game learning the yoke's range after
 * power-on as in 1983), and the rest position counts as the centre. On top of that,
 * because every Vectrex stick is different, SELF-CALIBRATION:
 *
 *   - Rest position: the SDK subtracts the rest position at power-on (uvm2_input.c,
 *     centre_axis). Whatever still deviates after that, this file learns: if the
 *     stick sits still and near the centre for about two seconds in attract mode,
 *     the centre drifts there (slowly, 1/8 per step).
 *   - Range: per direction the widest deflection ever seen. Some sticks never reach
 *     127; then their own maximum counts as full deflection. The start value is
 *     deliberately only 3/4 of the travel so that a weak stick reaches the whole
 *     crosshair from the first frame on. Learned values are stored with the
 *     settings (cal_*).
 *
 * Buttons: 1 = left trigger, 2 = left thumb, 3 = right thumb, 4 = right trigger.
 * On the arcade machine all four fire; triggers also start the game in attract mode.
 * There are no coins: the game runs as FREE PLAY (settings.c).
 * Buttons 3+4 together for half a second: options menu.
 */
#include "vx.h"

#include <string.h>
#include <vectrex/vectrexInterface.h>


vx_input vx_in;

#define CAL_START   96      /* start value of the range: 3/4 of the travel */
#define CAL_FLOOR   48      /* less range than this is not believed (glitch) */
#define REST_NEAR   24      /* closer to the centre than this: the stick is at rest */
#define STILL_MAX   3       /* this little movement per frame: still */
#define STILL_FRAMES 100    /* 2 s at 50 Hz */
#define COMBO_FRAMES 25     /* 0.5 s: buttons 3+4 for the menu */

static int s_still, s_lastx, s_lasty, s_combo, s_cal_dirty;
static void relearn_step(int x, int y, int still);

void vx_input_init(void)
{
    memset(&vx_in, 0, sizeof vx_in);
    vx_in.adc_x = vx_in.adc_y = 0x80;
    vx_in.in0 = vx_in.in1 = 0xff;
    v_setAnalog(1);             /* centred analog value instead of -127/0/+127 */
    if (!vx_set.cal_known) {
        vx_set.cal_cx = vx_set.cal_cy = 0;
        vx_set.cal_minx = vx_set.cal_miny = -CAL_START;
        vx_set.cal_maxx = vx_set.cal_maxy = CAL_START;
    }
}

/* A deflection v (rest at c, ends lo/hi) as -1024..1024. */
static int norm(int v, int c, int lo, int hi)
{
    int r;
    if (v >= c) r = hi > c ? (v - c) * 1024 / (hi - c) : 0;
    else        r = lo < c ? (v - c) * 1024 / (c - lo) : 0;
    return r > 1024 ? 1024 : (r < -1024 ? -1024 : r);
}

static uint8_t to_adc(int a)
{
    /* MAME's mapping: up and left at the low end, centre 80h, ends 01h/FFh. */
    int v = 128 + (a * 127) / 1024;
    return (uint8_t)(v < 1 ? 1 : (v > 255 ? 255 : v));
}

/* Entering initials (setting INITIALS SIGHT = STEER, user feedback 2026-10-26: "hard to select
 * the letters"): the arcade yoke SETS the sight's position, and a Vectrex stick has a short,
 * springy travel, so a letter away from the centre had to be held steady while firing. Here the
 * stick MOVES the sight instead: its deflection beyond STEER_DEAD is a speed, released the sight
 * stays where it is. Linear plus square: small deflections creep letter by letter, a full one
 * crosses the frame in about a second. Only what the game reads as the yoke changes. */
#define STEER_DEAD 96           /* of 1024 */
#define STEER_LIN  192          /* 1/16 units per frame at full deflection, linear part (x 1/1024) */
#define STEER_SQ   2500         /* square part: a^2 / STEER_SQ in 1/16 units */
static int s_steer, s_steer_on, s_sx, s_sy;     /* s_sx/s_sy: the position in 1/16 of the -1024..1024 range */
void vx_input_steer(int on) { s_steer = on; }

static int steer_axis(int a, int *pos)
{
    int m = a < 0 ? -a : a;
    if (m > STEER_DEAD) {
        m -= STEER_DEAD;
        int v = m * STEER_LIN / 1024 + m * m / STEER_SQ;
        *pos += a < 0 ? -v : v;
        if (*pos > 1024 * 16) *pos = 1024 * 16;
        if (*pos < -1024 * 16) *pos = -1024 * 16;
    }
    return *pos / 16;
}

/* After the menu: no button counts until all are released (otherwise the button
 * that closed the menu would immediately start a game). */
static int s_hold;
void vx_input_hold(void) { s_hold = 1; }

void vx_input_frame(int learn, uint8_t game_mask)
{
    uint8_t b = v_readButtons();
    v_readJoystick1Analog();
    b &= 0x0f;
    if (s_hold) {
        if (b) b = 0;
        else s_hold = 0;
    }
    vx_in.pressed = (uint8_t)(b & ~vx_in.buttons);
    vx_in.buttons = b;
    vx_in.jx = currentJoy1X;
    vx_in.jy = currentJoy1Y;
    const int x = currentJoy1X, y = currentJoy1Y;

    /* Learn the range: every further deflection extends it. */
    if (x > vx_set.cal_maxx) { vx_set.cal_maxx = x; s_cal_dirty = 1; }
    if (x < vx_set.cal_minx) { vx_set.cal_minx = x; s_cal_dirty = 1; }
    if (y > vx_set.cal_maxy) { vx_set.cal_maxy = y; s_cal_dirty = 1; }
    if (y < vx_set.cal_miny) { vx_set.cal_miny = y; s_cal_dirty = 1; }

    /* Track the rest position: still, near the centre, and only when nobody plays. */
    int dx = x - s_lastx, dy = y - s_lasty;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    if (dx <= STILL_MAX && dy <= STILL_MAX) { if (s_still < STILL_FRAMES) s_still++; }
    else s_still = 0;
    s_lastx = x; s_lasty = y;
    relearn_step(x, y, s_still >= 10);
    vx_in.learning = 0;
    if (learn && s_still >= STILL_FRAMES && x - vx_set.cal_cx < REST_NEAR && vx_set.cal_cx - x < REST_NEAR &&
        y - vx_set.cal_cy < REST_NEAR && vx_set.cal_cy - y < REST_NEAR) {
        int ncx = vx_set.cal_cx + (x - vx_set.cal_cx) / 8, ncy = vx_set.cal_cy + (y - vx_set.cal_cy) / 8;
        if (ncx != vx_set.cal_cx || ncy != vx_set.cal_cy) { vx_set.cal_cx = ncx; vx_set.cal_cy = ncy; s_cal_dirty = 1; }
        vx_in.learning = 1;
    }
    if (s_cal_dirty) vx_set.cal_known = 1;

    int lo_x = vx_set.cal_minx < -CAL_FLOOR ? vx_set.cal_minx : -CAL_FLOOR;
    int hi_x = vx_set.cal_maxx > CAL_FLOOR ? vx_set.cal_maxx : CAL_FLOOR;
    int lo_y = vx_set.cal_miny < -CAL_FLOOR ? vx_set.cal_miny : -CAL_FLOOR;
    int hi_y = vx_set.cal_maxy > CAL_FLOOR ? vx_set.cal_maxy : CAL_FLOOR;
    int ax = norm(x, vx_set.cal_cx, lo_x, hi_x);
    int ay = norm(y, vx_set.cal_cy, lo_y, hi_y);
    if (vx_set.sens > 0 && vx_set.sens != 1000) {
        ax = ax * vx_set.sens / 1000;
        ay = ay * vx_set.sens / 1000;
        ax = ax > 1024 ? 1024 : (ax < -1024 ? -1024 : ax);
        ay = ay > 1024 ? 1024 : (ay < -1024 ? -1024 : ay);
    }
    if (s_steer) {
        if (!s_steer_on) { s_steer_on = 1; s_sx = s_sy = 0; }      /* each entry starts in the middle */
        ax = steer_axis(ax, &s_sx);
        ay = steer_axis(ay, &s_sy);
    } else {
        s_steer_on = 0;
    }
    vx_in.ax = (int16_t)ax;
    vx_in.ay = (int16_t)ay;
    /* Yoke: left is the low end (like MAME, channel 1). Pitch (channel 0): a high value
     * raises the crosshair; so stick up = crosshair up (checked in the simulator
     * 2026-10-14). invert_y: like the arcade yoke or MAME's arrow up, pushed forward
     * lowers the nose, the crosshair goes down. */
    vx_in.adc_x = to_adc(ax);
    vx_in.adc_y = to_adc(vx_set.invert_y ? -ay : ay);

    /* The game only sees the buttons in game_mask: in attract mode button 1 opens the menu
     * (main.c) and does not start the game. The 3+4 combination is unaffected by this. */
    const uint8_t bm = (uint8_t)(b & game_mask);
    uint8_t in0 = 0xff, in1 = 0xff;
    if (bm & 1) in0 &= (uint8_t)~SW_IN0_LFIRE;
    if (bm & 8) in0 &= (uint8_t)~SW_IN0_RFIRE;
    if (bm & 2) in1 &= (uint8_t)~SW_IN1_LTHUMB;
    if (bm & 4) in1 &= (uint8_t)~SW_IN1_RTHUMB;
    vx_in.in0 = in0;
    vx_in.in1 = in1;

    if ((b & 0x0c) == 0x0c) { if (s_combo < 255) s_combo++; }
    else s_combo = 0;
}

int vx_input_menu_combo(void)
{
    if (s_combo == COMBO_FRAMES) { s_combo = 255; return 1; }   /* once per press */
    return 0;
}

void vx_input_to_machine(sw_machine *m)
{
    m->in.in0 = vx_in.in0;
    m->in.in1 = vx_in.in1;
    m->in.adc[0] = vx_in.adc_y;    /* channel 0: pitch (yoke up/down) */
    m->in.adc[1] = vx_in.adc_x;    /* channel 1: yaw (left/right) */
}

/* Menu RELEARN STICK: forget everything learned, range back to the start value. */
/* Menu RELEARN STICK: one pass of RELEARN_FRAMES frames (3 s). The range starts small
 * (RELEARN_START) and grows with every deflection the player makes; at the end, when the
 * stick is released (near the centre and still), its position becomes the centre. Before
 * (2026-10-14) RELEARN only reset to the start values and nothing of it was visible
 * ("does nothing?"). The menu shows the pass (controls_view). */
#define RELEARN_FRAMES 150
#define RELEARN_START  32
static int s_relearn, s_relearn_wait;

void vx_input_reset_cal(void)
{
    vx_set.cal_known = 0;
    vx_set.cal_cx = vx_set.cal_cy = 0;
    vx_set.cal_minx = vx_set.cal_miny = -RELEARN_START;
    vx_set.cal_maxx = vx_set.cal_maxy = RELEARN_START;
    s_still = 0;
    s_relearn = RELEARN_FRAMES;
    s_cal_dirty = 1;
}

/* per frame from vx_input_frame: x, y raw, still: unmoved for a few frames */
static void relearn_step(int x, int y, int still)
{
    if (!s_relearn) return;
    const int rest = still && x > -REST_NEAR && x < REST_NEAR && y > -REST_NEAR && y < REST_NEAR;
    if (s_relearn == 1 && !rest && ++s_relearn_wait < 500) return;    /* not released yet: wait (up to 10 s) */
    s_relearn--;
    vx_in.relearn = (uint8_t)s_relearn;
    if (s_relearn) return;
    /* the end: released? then this is the centre */
    if (rest) {
        vx_set.cal_cx = x;
        vx_set.cal_cy = y;
    }
    vx_set.cal_known = 1;
    s_cal_dirty = 1;
    s_relearn_wait = 0;
}

int vx_input_cal_dirty(void)
{
    int d = s_cal_dirty;
    s_cal_dirty = 0;
    return d;
}
