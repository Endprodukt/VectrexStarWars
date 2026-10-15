/* vx.h - Star Wars (Atari 1983) auf Vectrex + UVMC2: der Vectrex-Teil.
 *
 * Das Spiel selbst ist das von Hand nach C portierte Original aus Star Wars
 * Enhanced (src/sw/: Interrupt, Hauptschleife, alle Phasen, Math Box). Es schreibt
 * wie am Automaten jede Runde eine AVG-Displayliste ins VG-RAM. Hier liegt alles,
 * was der Vectrex dazu braucht:
 *
 *   main.c      Hauptschleife: Echtzeit -> 246-Hz-Interrupts des Spiels, ein Bild je 50 Hz
 *   render.c    die Displayliste als Vectrex-Striche (ganzzahlig, abschaltbare Sparstufen)
 *   input.c     Steuerknueppel -> Joch des Automaten, selbstkalibrierend; Knoepfe
 *   menu.c      Optionsmenue und Kalibrierbilder (Schrift aus dem Vektor-ROM)
 *   settings.c  Einstellungen und NOVRAM auf der SD-Karte
 *   romload.c   die ROMs aus roms/starwars.zip (per CRC)
 *   plat.c      SD-Karte bzw. Dateien am PC, Zeit
 *
 * Koordinaten: AVG-Einheiten des Automaten (x +-127,5, y -153..+150 bei VGSCAL)
 * werden in 1/256 gerechnet ("x256") und erst beim Zeichnen in Ablenkeinheiten
 * des Vectrex (v_directDraw32, rund +-16000) umgerechnet.
 */
#ifndef VX_H
#define VX_H

#include <stdint.h>

#include "core/machine.h"

/* ── Einstellungen ───────────────────────────────────────────────────────── */

/* Profile: eine Wahl setzt alle Sparstufen auf einmal; jede Einzelaenderung im Menue
 * macht daraus CUSTOM. */
enum { VX_PROF_ARCADE, VX_PROF_BALANCED, VX_PROF_SMOOTH, VX_PROF_CUSTOM, VX_PROF_N };
enum { VX_STARS_ALL, VX_STARS_HALF, VX_STARS_QUARTER, VX_STARS_OFF, VX_STARS_N };
enum { VX_PLANE_ALL, VX_PLANE_GUNS, VX_PLANE_NOSE, VX_PLANE_OFF, VX_PLANE_N };
enum { VX_SHIELD_GAUGE, VX_SHIELD_NUMBER, VX_SHIELD_BARS, VX_SHIELD_N };
enum { VX_ATTRACT_FULL, VX_ATTRACT_SHORT, VX_ATTRACT_N };
enum { VX_TRENCH_FULL, VX_TRENCH_SIMPLE, VX_TRENCH_N };

enum { VX_ORIENT_VERTICAL, VX_ORIENT_HORIZONTAL, VX_ORIENT_N };

/* Bildlage (Kalibrierung) in Ablenkeinheiten, im Bild des Automaten gemessen (x quer,
 * y hoch, wie der Spieler es sieht; gedreht wird danach). */
typedef struct vx_pic {
    int32_t size_x, size_y; /* halbe Breite, halbe Hoehe des Automatenbildes */
    int32_t off_x, off_y;   /* Mitte des Bildes */
    int32_t win_x;          /* halbe sichtbare Breite; was weiter aussen liegt, wird abgeschnitten (0: nichts) */
    int32_t hud_sx, hud_sy; /* Promille: Anzeigen (Punkte, Schild, Welle) quer und hoch zur Mitte hin */
    int32_t hud_x, hud_y;   /* Anzeigen zusaetzlich verschoben */
} vx_pic;

typedef struct vx_settings {
    /* Darstellung */
    int32_t cfgver;         /* Stand der Vorgaben in der Datei (settings.c: aeltere werden angepasst) */
    int32_t profile;        /* VX_PROF_* */
    int32_t stars;          /* VX_STARS_* */
    int32_t plane;          /* VX_PLANE_*: Nase und Kanonen des X-Wings */
    int32_t shield;         /* VX_SHIELD_* */
    int32_t attract;        /* VX_ATTRACT_*: lange Textseiten im Attract gekuerzt */
    int32_t trench;         /* VX_TRENCH_*: Innenleben ferner Wandpaneele und Geschuetze weg */
    int32_t occl;           /* 1: die Kraftfelder im Graben verdecken, was hinter ihnen liegt (render.c) */
    int32_t depth;          /* 1: Tiefe durch Helligkeitsstufen (Objekte nach Groesse, Grabenlinien, Sterne) */
    int32_t budget;         /* 1: Bild ueber dem 50-Hz-Budget wird nach Rang gekuerzt (render.c) */
    int32_t bright;         /* Helligkeit 40..127 (Strich normaler Intensitaet des Automaten) */
    int32_t hz;             /* 50 oder 60 */
    /* Lage des Bildes (Vorgaben des Besitzers 2026-10-14): VERTICAL, die Vectrex steht wie
     * immer, das Bild ist unverzerrt (4:3) so gross, dass seine Hoehe den hohen Schirm
     * fuellt; links und rechts geht dafuer etwas verloren (win_x), die Anzeigen ruecken nach
     * innen. HORIZONTAL, das Bild ist um 90 Grad gedreht (im Uhrzeigersinn, wie
     * uvm2_draw_rotate des Kits), die Vectrex liegt auf der Seite, das ganze Bild ist zu
     * sehen. Jede Lage hat ihre eigene Kalibrierung. */
    int32_t orient;         /* VX_ORIENT_* */
    vx_pic  pic[VX_ORIENT_N];
    /* Steuerung */
    int32_t invert_y;       /* 1: Knueppel nach vorn = Fadenkreuz runter (wie Joch und MAME); 0: nach oben = oben */
    int32_t sens;           /* Promille Ausschlag: 1000 = voller Weg des Knueppels ist voller Weg des Jochs */
    /* Spiel */
    int32_t pace;           /* steady_frames: 1 Tempo des Automaten, 2 ueberall 20,5/s, 0 wie der 6809 */
    /* Ton (Soundplatine in C, ueber die Buchse der UVMC2) */
    int32_t sound;          /* 0 aus, 1 an */
    int32_t volume;         /* 0..256 */
    /* Gelernte Ruhelage und Reichweite des Knueppels (input.c), schreibt das Programm selbst */
    int32_t cal_known;
    int32_t cal_cx, cal_cy;
    int32_t cal_minx, cal_maxx, cal_miny, cal_maxy;
} vx_settings;

extern vx_settings vx_set;

/* die Kalibrierung der eingestellten Lage */
static inline vx_pic *vx_cur_pic(void) { return &vx_set.pic[vx_set.orient == VX_ORIENT_HORIZONTAL]; }

void vx_settings_defaults(vx_settings *s);
void vx_settings_apply_profile(vx_settings *s, int profile);
int  vx_settings_load(void);           /* 1: Datei gelesen */
int  vx_settings_load_from(const char *path);
int  vx_settings_save(void);           /* 1: geschrieben */
void vx_nvram_load(sw_machine *m);
void vx_nvram_save_if_changed(sw_machine *m);

/* ── Plattform (plat.c) ──────────────────────────────────────────────────── */
uint32_t vx_now_ms(void);
uint32_t vx_file_read(const char *path, uint8_t *dst, uint32_t max);    /* Bytes, 0 = Fehler */
int      vx_file_write(const char *path, const uint8_t *src, uint32_t n); /* 1 = ok */
uint8_t *vx_big_buffer(uint32_t bytes);  /* Zwischenpuffer fuer die ROM-Zips (PSRAM auf der UVMC2) */
int      vx_audio_init(void);           /* 1: es gibt einen Ausgang (die Buchse der UVMC2) */
int      vx_audio_space(void);          /* Samples (32 kHz, mono), die der Ausgang jetzt nehmen will */
void     vx_audio_write(const int16_t *s, int n);
uint32_t vx_list_cycles(void);           /* Buszyklen der Kommandoliste dieses Bildes bis jetzt (Schaetzung am PC) */
uint32_t vx_list_room(void);             /* Befehle, die noch in die Kommandoliste passen */

/* ── ROMs (romload.c) ────────────────────────────────────────────────────── */
/* 0 = vollstaendig; sonst steht in msg, was fehlt oder schiefging. */
int vx_rom_load(sw_romset *rs, char *msg, int msgsize);

/* ── Eingabe (input.c) ───────────────────────────────────────────────────── */
typedef struct vx_input {
    uint8_t buttons;        /* Knoepfe 1..4 als Bit 0..3, 1 = gedrueckt */
    uint8_t pressed;        /* in diesem Bild neu gedrueckt */
    int8_t  jx, jy;         /* Knueppel roh, -128..127 */
    int16_t ax, ay;         /* kalibriert, -1024..1024 */
    uint8_t adc_x, adc_y;   /* was das Joch des Automaten liefern wuerde */
    uint8_t in0, in1;       /* Schalter des Automaten (aktiv LOW) */
    uint8_t learning;       /* 1: Ruhelage wird gerade nachgefuehrt */
    uint8_t relearn;        /* Bilder, die der Durchgang RELEARN STICK noch laeuft (0: keiner) */
} vx_input;

extern vx_input vx_in;

void vx_input_init(void);
void vx_input_frame(int learn, uint8_t game_mask);   /* einmal je Bild; game_mask: Knoepfe, die das Spiel sieht */
void vx_input_hold(void);                /* Knoepfe sperren, bis alle losgelassen sind */
void vx_input_reset_cal(void);           /* RELEARN STICK: Reichweite und Mitte neu lernen (3 s) */
void vx_input_to_machine(sw_machine *m); /* vor jedem Interrupt */
int  vx_input_menu_combo(void);          /* 1: Knoepfe 3+4 lange genug gehalten -> Menue */

/* ── Zeichnen (render.c) ─────────────────────────────────────────────────── */
typedef struct vx_render_stats {
    uint32_t strokes, skipped, clipped, budget_cut, list_full, unsorted, avg_ops, cycles;
} vx_render_stats;
extern vx_render_stats vx_rstats;

void vx_render_init(const sw_romset *rs);
void vx_render_frame(const sw_machine *m);
/* Ein Text in der Schrift des Automaten (Menue): x,y in Ablenkeinheiten (linke
 * untere Ecke), size = Hoehe eines Buchstabens in Ablenkeinheiten. */
void vx_text(int32_t x, int32_t y, int32_t size, int bright, const char *s);
int32_t vx_text_width(int32_t size, const char *s);
void vx_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int bright);
/* AVG-Koordinaten (1/256) des Spielfelds in Ablenkeinheiten, wie das Bild sie zeichnet. */
void vx_map(int32_t x256, int32_t y256, int hud, int32_t *dx, int32_t *dy);
void vx_map_mode(int fit);   /* 1: Seite (passt quer ins Sichtfenster), 0: Flug (fuellt die Hoehe) */

/* ── Menue (menu.c) ──────────────────────────────────────────────────────── */
int  vx_menu_active(void);
void vx_menu_open(sw_machine *m);
void vx_menu_frame(sw_machine *m);       /* zeichnet und bedient; schliesst sich selbst */

#endif
