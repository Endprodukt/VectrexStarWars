/* vx.h - Star Wars (Atari 1983) on Vectrex + UVMC2: the Vectrex side.
 *
 * The game itself is the original hand-ported to C from Star Wars Enhanced
 * (src/sw/: interrupt, main loop, all phases, Math Box). As on the arcade machine
 * it writes an AVG display list into VG RAM every round. Everything the Vectrex
 * needs on top of that lives here:
 *
 *   main.c      main loop: real time -> the game's 246 Hz interrupts, one picture per 50 Hz
 *   render.c    the display list as Vectrex strokes (integer, switchable savings)
 *   input.c     joystick -> the arcade yoke, self-calibrating; buttons
 *   menu.c      options menu and calibration screens (font from the vector ROM)
 *   settings.c  settings and NOVRAM on the SD card
 *   romload.c   the ROMs from roms/starwars.zip (by CRC)
 *   plat.c      SD card or files on the PC, time
 *
 * Coordinates: AVG units of the arcade machine (x +-127.5, y -153..+150 at VGSCAL)
 * are computed in 1/256 ("x256") and only converted to Vectrex deflection units
 * (v_directDraw32, about +-16000) when drawing.
 */
#ifndef VX_H
#define VX_H

#include <stdint.h>

#include "core/machine.h"

/* ── Settings ────────────────────────────────────────────────────────────── */

/* Profiles: one choice sets all savings at once; any single change in the menu
 * turns it into CUSTOM. */
enum { VX_PROF_ARCADE, VX_PROF_BALANCED, VX_PROF_SMOOTH, VX_PROF_CUSTOM, VX_PROF_N };
enum { VX_STARS_ALL, VX_STARS_HALF, VX_STARS_QUARTER, VX_STARS_OFF, VX_STARS_N };
enum { VX_PLANE_ALL, VX_PLANE_GUNS, VX_PLANE_NOSE, VX_PLANE_OFF, VX_PLANE_SIMPLE, VX_PLANE_N };   /* SIMPLE: outlines only (render.c) */
enum { VX_SHIELD_GAUGE, VX_SHIELD_NUMBER, VX_SHIELD_BARS, VX_SHIELD_N };
enum { VX_ATTRACT_FULL, VX_ATTRACT_SHORT, VX_ATTRACT_N };
enum { VX_TRENCH_FULL, VX_TRENCH_SIMPLE, VX_TRENCH_N };
/* depth shading strength: 0 = off, VX_DEPTH_FULL = the full levels (render.c), in between mixed towards bright */
enum { VX_DEPTH_OFF, VX_DEPTH_FULL = 4, VX_DEPTH_N };

enum { VX_ORIENT_VERTICAL, VX_ORIENT_HORIZONTAL, VX_ORIENT_N };

/* Picture placement (calibration) in deflection units, measured in the arcade picture
 * (x across, y up, as the player sees it; rotation happens afterwards). */
typedef struct vx_pic {
    int32_t size_x, size_y; /* half width, half height of the picture; 0: from the console's calibrated
                             * window (the kit's WIN X / WIN Y), see vx_pic_size in render.c */
    int32_t off_x, off_y;   /* centre of the picture */
    int32_t win_x;          /* half visible width; anything further out is clipped (0: nothing) */
    int32_t hud_sx, hud_sy; /* per mille: HUD (score, shield, wave) pulled towards the centre, across and up */
    int32_t hud_x, hud_y;   /* HUD shifted additionally */
    int32_t trench_w;       /* per mille: the trench (its lines and panels) wider across; 0 = 1000 */
} vx_pic;

typedef struct vx_settings {
    /* display */
    int32_t cfgver;         /* version of the defaults in the file (settings.c: older ones are migrated) */
    int32_t profile;        /* VX_PROF_* */
    int32_t stars;          /* VX_STARS_* */
    int32_t plane;          /* VX_PLANE_*: nose and guns of the X-wing */
    int32_t shield;         /* VX_SHIELD_* */
    int32_t attract;        /* VX_ATTRACT_*: long text pages in attract mode shortened */
    int32_t trench;         /* VX_TRENCH_*: interior of distant wall panels and turrets dropped */
    int32_t occl;           /* 1: the force fields in the trench hide what lies behind them (render.c) */
    int32_t depth;          /* 0..VX_DEPTH_FULL: strength of depth through brightness (objects by size, trench lines, stars) */
    int32_t budget;         /* 1: a picture over the 50 Hz budget is trimmed by rank (render.c) */
    int32_t hints;          /* 1: the hint texts in flight (SHOOT FIREBALLS, USE THE FORCE, tower count ...) */
    int32_t bright;         /* brightness 40..127 (a stroke of normal arcade intensity) */
    int32_t hz;             /* 50 or 60 */
    /* Picture placement (owner's requirements 2026-10-15): VERTICAL, the Vectrex stands as
     * usual and the game uses the WHOLE tube: positions fill size_x by size_y, every object
     * keeps the arcade proportions around its anchor (render.c, header). Nothing is cut off.
     * HORIZONTAL, the picture is rotated 90 degrees (clockwise, like uvm2_draw_rotate of
     * the kit), the Vectrex lies on its side, the plain 4:3 arcade picture (size_y = 3/4
     * size_x). Each orientation has its own calibration. */
    int32_t orient;         /* VX_ORIENT_* */
    vx_pic  pic[VX_ORIENT_N];
    /* controls */
    int32_t invert_y;       /* 1: stick forward = crosshair down (like the yoke and MAME); 0: up = up */
    int32_t entry_steer;    /* 0: entering initials the stick sets the sight, released it centres (arcade, default);
                             * 1: the stick MOVES the sight and it stays (input.c) */
    int32_t sens;           /* per mille deflection: 1000 = full stick travel is full yoke travel */
    /* game */
    int32_t pace;           /* steady_frames: 1 arcade pace, 2 always 20.5/s, 0 like the 6809 */
    int32_t hitbox;         /* 0 arcade, 1 a little wider (sw_machine.hit_fudge 6) */
    /* sound (sound board in C, via the UVMC2 jack) */
    int32_t sound;          /* 0 off, 1 on */
    int32_t volume;         /* 0..256 */
    /* learned rest position and range of the stick (input.c), written by the program itself */
    int32_t cal_known;
    int32_t cal_cx, cal_cy;
    int32_t cal_minx, cal_maxx, cal_miny, cal_maxy;
} vx_settings;

extern vx_settings vx_set;

#define SW_HIT_FUDGE 6          /* the wider hit box: screen units added to the sight radius of 10 (the arcade's) */

/* the calibration of the selected orientation */
static inline vx_pic *vx_cur_pic(void) { return &vx_set.pic[vx_set.orient == VX_ORIENT_HORIZONTAL]; }

void vx_settings_defaults(vx_settings *s);
void vx_settings_apply_profile(vx_settings *s, int profile);
int  vx_settings_load(void);           /* 1: file read */
int  vx_settings_load_from(const char *path);
int  vx_settings_save(void);           /* 1: written */
void vx_nvram_load(sw_machine *m);
void vx_nvram_save_if_changed(sw_machine *m);

/* ── Platform (plat.c) ───────────────────────────────────────────────────── */
uint32_t vx_now_ms(void);
uint32_t vx_file_read(const char *path, uint8_t *dst, uint32_t max);    /* bytes, 0 = error */
int      vx_file_write(const char *path, const uint8_t *src, uint32_t n); /* 1 = ok */
uint8_t *vx_big_buffer(uint32_t bytes);
void vx_beam_wizard(void (*figure)(void));  /* the kit's beam calibration screen with the game's figure; returns when left */  /* staging buffer for the ROM zips (PSRAM on the UVMC2) */
int      vx_audio_init(void);           /* 1: there is an output (the UVMC2 jack) */
int      vx_audio_space(void);          /* samples (32 kHz, mono) the output wants right now */
void     vx_audio_write(const int16_t *s, int n);
/* The console's visible window (half extents in deflection units) and its aspect (256 = x and y
 * units equally long), from the kit's calibration (uvm2.cfg: WIN X, WIN Y, ASPECT; defaults
 * 15500 square and 256 until the wizard has measured the tube). */
void     vx_console_window(int32_t *wx, int32_t *wy, int32_t *aspect_q8);
uint32_t vx_list_cycles(void);           /* bus cycles of this frame's command list so far (estimate on the PC) */
uint32_t vx_list_room(void);             /* commands that still fit into the command list */

/* ── ROMs (romload.c) ────────────────────────────────────────────────────── */
/* 0 = complete; otherwise msg says what is missing or went wrong. */
int vx_rom_load(sw_romset *rs, char *msg, int msgsize);

/* ── Input (input.c) ─────────────────────────────────────────────────────── */
typedef struct vx_input {
    uint8_t buttons;        /* buttons 1..4 as bits 0..3, 1 = pressed */
    uint8_t pressed;        /* newly pressed in this frame */
    int8_t  jx, jy;         /* stick raw, -128..127 */
    int16_t ax, ay;         /* calibrated, -1024..1024 */
    uint8_t adc_x, adc_y;   /* what the arcade yoke would deliver */
    uint8_t in0, in1;       /* arcade switches (active LOW) */
    uint8_t learning;       /* 1: the rest position is being tracked right now */
    uint8_t relearn;        /* frames the RELEARN STICK pass still runs (0: none) */
} vx_input;

extern vx_input vx_in;

void vx_input_init(void);
void vx_input_steer(int on);              /* 1 while entering initials with INITIALS SIGHT = STEER */
void vx_input_frame(int learn, uint8_t game_mask);   /* once per frame; game_mask: buttons the game sees */
void vx_input_hold(void);                /* lock the buttons until all are released */
void vx_input_reset_cal(void);           /* RELEARN STICK: learn range and centre anew (3 s) */
void vx_input_to_machine(sw_machine *m); /* before every interrupt */
int  vx_input_menu_combo(void);          /* 1: buttons 3+4 held long enough -> menu */

/* ── Drawing (render.c) ──────────────────────────────────────────────────── */
typedef struct vx_render_stats {
    uint32_t strokes, skipped, clipped, budget_cut, list_full, unsorted, avg_ops, cycles;
} vx_render_stats;
extern vx_render_stats vx_rstats;

void vx_render_init(const sw_romset *rs);
void vx_render_frame(const sw_machine *m);
/* A text in the arcade font (menu): x,y in deflection units (lower left corner),
 * size = height of a letter in deflection units. */
void vx_text(int32_t x, int32_t y, int32_t size, int bright, const char *s);
int32_t vx_text_width(int32_t size, const char *s);
void vx_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int bright);
/* AVG coordinates (1/256) of the playfield in deflection units, as the picture draws them:
 * a position, or a point of an object around its anchor (ax, ay), see render.c. */
void vx_map(int32_t x256, int32_t y256, int hud, int32_t *dx, int32_t *dy);
void vx_map_obj(int32_t x256, int32_t y256, int32_t ax, int32_t ay, int hud, int32_t *dx, int32_t *dy);
void vx_map_mode(int fit);   /* 1: page (fits across into the visible window), 0: flight (fills the height) */
void vx_pic_size(int orient, int32_t *sx, int32_t *sy);   /* the effective half width and height of the picture */

/* ── Menu (menu.c) ───────────────────────────────────────────────────────── */
int  vx_menu_active(void);
void vx_menu_open(sw_machine *m);
void vx_menu_frame(sw_machine *m);       /* draws and handles input; closes itself */

#endif
