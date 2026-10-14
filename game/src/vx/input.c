/* input.c - der Vectrex-Controller als Joch des Automaten.
 *
 * Wie im Enhanced-Build (yoke_autocenter): das Joch geht exakt durch
 * (sw_machine.yoke_exact, statt dass das Spiel wie 1983 nach dem Einschalten erst
 * die Reichweite des Jochs lernt), und die Ruhelage gilt als Mitte. Dazu, weil
 * jeder Vectrex-Knueppel anders ist, SELBSTKALIBRIERUNG:
 *
 *   - Ruhelage: das SDK zieht beim Einschalten die Ruhelage ab (uvm2_input.c,
 *     centre_axis). Was danach noch abweicht, lernt diese Datei: liegt der Knueppel
 *     im Attract-Modus rund zwei Sekunden still und nahe der Mitte, wandert die Mitte
 *     dorthin (langsam, 1/8 je Schritt).
 *   - Reichweite: je Richtung der weiteste Ausschlag, der je gesehen wurde. Mancher
 *     Knueppel erreicht 127 nicht; dann gilt sein eigenes Maximum als Vollausschlag.
 *     Startwert ist bewusst nur 3/4 des Weges, damit ein schwacher Knueppel vom
 *     ersten Bild an das ganze Fadenkreuz erreicht. Gelernte Werte werden mit den
 *     Einstellungen gespeichert (cal_*).
 *
 * Knoepfe: 1 = linker Abzug, 2 = linker Daumen, 3 = rechter Daumen, 4 = rechter
 * Abzug. Am Automaten feuern alle vier; Abzuege starten im Attract auch das Spiel.
 * Muenzen gibt es keine: das Spiel laeuft als FREE PLAY (settings.c).
 * Knoepfe 3+4 eine halbe Sekunde zusammen: Optionsmenue.
 */
#include "vx.h"

#include <string.h>
#include <vectrex/vectrexInterface.h>


vx_input vx_in;

#define CAL_START   96      /* Startwert der Reichweite: 3/4 des Weges */
#define CAL_FLOOR   48      /* weniger Reichweite als das wird nicht geglaubt (Stoerung) */
#define REST_NEAR   24      /* naeher an der Mitte als das: der Knueppel ruht */
#define STILL_MAX   3       /* so wenig Bewegung je Bild: still */
#define STILL_FRAMES 100    /* 2 s bei 50 Hz */
#define COMBO_FRAMES 25     /* 0,5 s: Knoepfe 3+4 zum Menue */

static int s_still, s_lastx, s_lasty, s_combo, s_cal_dirty;
static void relearn_step(int x, int y, int still);

void vx_input_init(void)
{
    memset(&vx_in, 0, sizeof vx_in);
    vx_in.adc_x = vx_in.adc_y = 0x80;
    vx_in.in0 = vx_in.in1 = 0xff;
    v_setAnalog(1);             /* zentrierter Analogwert statt -127/0/+127 */
    if (!vx_set.cal_known) {
        vx_set.cal_cx = vx_set.cal_cy = 0;
        vx_set.cal_minx = vx_set.cal_miny = -CAL_START;
        vx_set.cal_maxx = vx_set.cal_maxy = CAL_START;
    }
}

/* Ein Ausschlag v (Ruhe bei c, Enden lo/hi) als -1024..1024. */
static int norm(int v, int c, int lo, int hi)
{
    int r;
    if (v >= c) r = hi > c ? (v - c) * 1024 / (hi - c) : 0;
    else        r = lo < c ? (v - c) * 1024 / (c - lo) : 0;
    return r > 1024 ? 1024 : (r < -1024 ? -1024 : r);
}

static uint8_t to_adc(int a)
{
    /* MAMEs Zuordnung: hoch und links am unteren Ende, Mitte 80h, Enden 01h/FFh. */
    int v = 128 + (a * 127) / 1024;
    return (uint8_t)(v < 1 ? 1 : (v > 255 ? 255 : v));
}

/* Nach dem Menue: kein Knopf zaehlt, bis alle losgelassen sind (sonst startete der
 * Knopf, der das Menue schloss, gleich ein Spiel). */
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

    /* Reichweite lernen: jeder weitere Ausschlag erweitert sie. */
    if (x > vx_set.cal_maxx) { vx_set.cal_maxx = x; s_cal_dirty = 1; }
    if (x < vx_set.cal_minx) { vx_set.cal_minx = x; s_cal_dirty = 1; }
    if (y > vx_set.cal_maxy) { vx_set.cal_maxy = y; s_cal_dirty = 1; }
    if (y < vx_set.cal_miny) { vx_set.cal_miny = y; s_cal_dirty = 1; }

    /* Ruhelage nachfuehren: still, nahe der Mitte, und nur wenn niemand spielt. */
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
    vx_in.ax = (int16_t)ax;
    vx_in.ay = (int16_t)ay;
    /* Joch: links ist das untere Ende (wie MAME, Kanal 1). Nicken (Kanal 0): ein hoher Wert
     * hebt das Fadenkreuz; so ist Knueppel nach oben = Fadenkreuz nach oben (im Simulator
     * geprueft 2026-10-14). invert_y: wie das Joch des Automaten bzw. MAMEs Pfeil nach oben,
     * nach vorn gedrueckt senkt die Nase, das Fadenkreuz geht nach unten. */
    vx_in.adc_x = to_adc(ax);
    vx_in.adc_y = to_adc(vx_set.invert_y ? -ay : ay);

    /* Das Spiel sieht nur die Knoepfe in game_mask: im Attract oeffnet Knopf 1 das Menue
     * (main.c) und startet das Spiel nicht. Die Tastenkombination 3+4 zaehlt davon unberuehrt. */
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
    if (s_combo == COMBO_FRAMES) { s_combo = 255; return 1; }   /* einmal je Druck */
    return 0;
}

void vx_input_to_machine(sw_machine *m)
{
    m->in.in0 = vx_in.in0;
    m->in.in1 = vx_in.in1;
    m->in.adc[0] = vx_in.adc_y;    /* Kanal 0: Nicken (Joch hoch/runter) */
    m->in.adc[1] = vx_in.adc_x;    /* Kanal 1: Gieren (links/rechts) */
}

/* Menue RELEARN STICK: alles Gelernte vergessen, Reichweite zurueck auf den Startwert. */
/* Menue RELEARN STICK: ein Durchgang von RELEARN_FRAMES Bildern (3 s). Die Reichweite faengt
 * klein an (RELEARN_START) und waechst mit jedem Ausschlag, den der Spieler macht; am Ende, wenn
 * der Knueppel losgelassen ist (nahe der Mitte und still), wird seine Lage die Mitte. Vorher
 * (2026-10-14) setzte RELEARN nur auf die Startwerte zurueck, und man sah nichts davon
 * ("macht nichts?"). Das Menue zeigt den Durchgang (controls_view). */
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

/* je Bild aus vx_input_frame: x, y roh, still: seit einigen Bildern unbewegt */
static void relearn_step(int x, int y, int still)
{
    if (!s_relearn) return;
    const int rest = still && x > -REST_NEAR && x < REST_NEAR && y > -REST_NEAR && y < REST_NEAR;
    if (s_relearn == 1 && !rest && ++s_relearn_wait < 500) return;    /* noch nicht losgelassen: warten (bis 10 s) */
    s_relearn--;
    vx_in.relearn = (uint8_t)s_relearn;
    if (s_relearn) return;
    /* das Ende: losgelassen? dann ist das die Mitte */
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
