/* render.c - die AVG-Displayliste des Spiels als Striche auf dem Vectrex.
 *
 * Der Automat zeichnet aus dem VG-RAM: ab Adresse 0 springt die Liste in den Puffer,
 * den das Spiel zuletzt fertig hatte. Hier wird dieselbe Liste ganzzahlig
 * interpretiert (Befehlssatz in sw/avg/avg.h) und jeder helle Vektor als
 * v_directDraw32 ausgegeben. Positionen in 1/256 AVG-Einheit ("x256").
 *
 * Was der Vectrex nicht schafft, wird hier gespart, nicht im Spiel: jedes Wort des
 * VG-RAM traegt einen Tag (sw/core/tags.h), welche Routine es schrieb. Danach
 * entscheiden die Einstellungen (vx.h):
 *   - Sterne: jeder 2., 4. oder keiner (SW_TAG_STAR, Schluessel = Sternnummer);
 *   - Nase und Kanonen des X-Wings (SW_TAG_PLANE 0 Nase, 1-4 Kanonen);
 *   - Schild als Zahl: Titel und Balken (SW_TAG_SCORE 3) fallen weg, die Ziffer (4)
 *     und SHIELDS GONE (5) bleiben;
 *   - Text FAST: Routinen des Vektor-ROMs, die nur Vektoren zeichnen (Buchstaben,
 *     Ziffern, Formen), werden einmal gelesen und als moeglichst wenige
 *     zusammenhaengende Linienzuege gespeichert (gleiche Geometrie, weniger Spruenge
 *     und Striche). ARCADE zeichnet sie in der Reihenfolge des ROMs.
 * Unsichtbares (dunkler als BR_MIN) und alles ausserhalb des Bildes des Automaten
 * (VGEDG*) kostet nichts: abgeschnitten wird hier, das SDK schneidet nicht.
 */
#include "vx.h"

#include <string.h>
#include <vectrex/vectrexInterface.h>

#include "core/tags.h"

vx_render_stats vx_rstats;

static const sw_romset *s_rom;

/* Das Bild des Automaten in x256 (VGEDGL/R/B/T in Vektorwoertern bei VGSCAL, also
 * +-127,5 x -153..+150 AVG-Einheiten, sw/avg/avg.h). */
#define EDGE_L (-32640)
#define EDGE_R 32640
#define EDGE_B (-39168)
#define EDGE_T 38400
#define BR_MIN 6          /* dunkler ist auf der Roehre nicht zu sehen: nicht zeichnen */

/* ── Abbildung auf den Vectrex ───────────────────────────────────────────── */
static int32_t s_kx, s_ky;          /* Q16: Ablenkeinheiten je x256 */
static int32_t s_hkx, s_hky;        /* dasselbe fuer Anzeigen (hud_sx, hud_sy) */
static int32_t s_edge_l[2], s_edge_r[2];   /* Grenzen quer in x256, [0] Spielfeld, [1] Anzeigen */

/* Seiten (fit = 1): Attract, Highscores, Wahl des Todessterns, Initialen. Ist das Bild
 * quer beschnitten (win_x, Lage VERTICAL), wird eine Seite unverzerrt so verkleinert, dass
 * ihre ganze Breite ins Sichtfenster passt: sonst fehlten Text und die Todessterne aussen.
 * Nur der Flug fuellt die Hoehe und verliert links und rechts etwas. */
static int s_fit;

static void map_setup(void)
{
    /* size_x = halbe Breite (255 Einheiten), size_y = halbe Hoehe (303 Einheiten). */
    const vx_pic *p = vx_cur_pic();
    s_kx = (int32_t)(((int64_t)p->size_x << 16) / 32640);
    s_ky = (int32_t)(((int64_t)p->size_y * 2 << 16) / (303 * 256));
    if (s_fit && p->win_x > 0 && p->win_x < p->size_x) {
        s_kx = (int32_t)((int64_t)s_kx * p->win_x / p->size_x);
        s_ky = (int32_t)((int64_t)s_ky * p->win_x / p->size_x);
        s_hkx = s_kx;           /* auf einer Seite passt alles, auch die Anzeigen */
        s_hky = s_ky;
    } else {
        s_hkx = (int32_t)((int64_t)s_kx * p->hud_sx / 1000);
        s_hky = (int32_t)((int64_t)s_ky * p->hud_sy / 1000);
    }
    /* Das Sichtfenster quer (win_x) als Grenze im Bild des Automaten, fuer Spielfeld und
     * Anzeigen getrennt (die Anzeigen sind anders skaliert). */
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

/* Die Abbildung fuer eine Seite (fit = 1) oder den Flug, z. B. fuer das Kalibrierbild. */
void vx_map_mode(int fit)
{
    s_fit = fit;
    map_setup();
}

/* In Ablenkeinheiten, wie der Spieler das Bild sieht (gedreht wird erst bei der Ausgabe,
 * out()). */
void vx_map(int32_t x256, int32_t y256, int hud, int32_t *dx, int32_t *dy)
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

/* Ein Strich an das SDK, in der Lage HORIZONTAL um 90 Grad im Uhrzeigersinn gedreht wie
 * uvm2_draw_rotate des Kits ((x, y) -> (y, -x): was am Automaten nach rechts geht, geht
 * auf der Vectrex nach unten; auf die Seite gelegt ist es wieder rechts). */
static void out(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b)
{
    if (vx_set.orient == VX_ORIENT_HORIZONTAL) v_directDraw32(y0, -x0, y1, -x1, (uint8_t)b);
    else v_directDraw32(x0, y0, x1, y1, (uint8_t)b);
}

/* ── Helligkeit ──────────────────────────────────────────────────────────── */
/* Die Platine macht aus ZZ (0..7) einen Strom ueber 12k/24k/47k und skaliert ihn mit
 * der COLOR-Intensitaet (MAME avg_starwars_device::handler_7): Gewichte 1, 1/2, 12/47
 * in 1/256, Summe 449; sw_avg_intensity des Pi-Ports ganzzahlig. vx_set.bright ist die
 * Vectrex-Helligkeit einer Intensitaet von 128 (ZZ 7 bei COLOR-Intensitaet 80h). */
static int zz_w(unsigned zz) { return ((zz >> 2) & 1) * 256 + ((zz >> 1) & 1) * 128 + (zz & 1) * 65; }

static int bright_of(unsigned zz, unsigned lum)
{
    int i = zz_w(zz) * (int)(lum & 0xff) / 449;          /* 0..255 wie sw_avg_intensity */
    int b = i * vx_set.bright / 128;
    return b > 127 ? 127 : b;
}

/* ── ein Strich ──────────────────────────────────────────────────────────── */
static int s_hud;                   /* der laufende Strich gehoert zu einer Anzeige */
static unsigned s_sec, s_key;       /* Abschnitt und Schluessel des laufenden Tags */
static int s_trench_simple;         /* Einstellung trench: Innenleben ferner Paneele weg */
#define TRENCH_MIN (3 * 256)        /* kuerzer als 3 AVG-Einheiten (x256); 2 war dem Besitzer noch etwas zu viel (2026-10-15) */
static int s_dim = 256;             /* Helligkeit des laufenden Stuecks in 1/256 (Ausblenden) */
/* Das Logo zeichnet seine Vorderseite hell und die Tiefenkanten dunkler (ZZ je Vektor): 243
 * Wechsel der Helligkeit in einem Bild, und jeder Wechsel trennt die Kette (gemessen
 * 2026-10-14: 191 statt 97 Spruenge, 40000 Zyklen). Mit ATTRACT SHORT alles in einer Helligkeit. */
static int s_zz_flat;

/* Cohen-Sutherland auf das Bild des Automaten, ganzzahlig. 0: nichts sichtbar. */
static int outcode(int32_t x, int32_t y)
{
    /* quer: das Bild des Automaten, enger, wo das Sichtfenster (win_x) abschneidet */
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
uint16_t vx_tag_strokes[0x10000 >> 6 << 6];   /* Messhilfe: Striche je Tag in diesem Bild */
#endif

/* ── Strichpuffer: Verdeckung und Reihenfolge ─────────────────────────────────
 *
 * Alle Striche eines Bildes werden gesammelt und am Ende (sb_flush) ausgegeben:
 *  1. Verdeckung (Einstellung occl): die Kraftfelder im Graben (PANEL-Tags 2 und 3, Modell
 *     TDSWFF: ein dreiseitiges Prisma, das von der Wand bis zur Mitte ragt) sind massiv.
 *     Was dahinter liegt (Grabenlinien, Paneele, Geschuetze, fernere Felder), wird an
 *     ihrem Umriss (konvexe Huelle der projizierten Ecken) abgeschnitten. Das Spiel
 *     zeichnet die Felder einer Wand von nah nach fern (pnvw), also verdeckt ein Feld nur
 *     spaeter gezeichnete; die flachen Paneele derselben Wand ueberlappen ein Feld auf dem
 *     Schirm nur, wenn sie dahinter sind (Vorgabe 2026-10-14: "Blockaden mit Occlusion").
 *  2. Ausgabe in der Reihenfolge des Spiels. KEINE SORTIERUNG: die Zuege gierig nach dem
 *     naechsten Ende zu ordnen (Gitter, Vorbild Vectorblade) sparte am PC 15 % (host_cost.c
 *     SW_SORT=5: Highscore-Seite 42,3k -> 35,9k Zyklen, Graben -14 %), aber auf der Konsole
 *     war das Bild "komplett wobbly und durcheinander" (Besitzer, 2026-10-14): der Weg des
 *     Strahls (Integratoren, die Schuld der Rampen) haengt von der Reihenfolge ab, und eine
 *     Reihenfolge, die sich mit jeder kleinen Bewegung aendert, verschiebt die Linien von
 *     Bild zu Bild. Das Kit warnt davor (CLAUDE.md, Invariante 4: "stroke reordering ...
 *     measured as a shimmer"). Die Reihenfolge des Automaten ist stabil.
 *  Ist der Puffer voll (SB_MAX), wird direkt gezeichnet (vx_rstats.unsorted). Die
 *  Kosten je Tag (Budget) werden beim Ausgeben dem Tag des Strichs zugeschrieben. */
#define SB_MAX     1024
#define SB_SUBJECT 1                /* Graben oder Paneel: wird von Kraftfeldern verdeckt */
typedef struct sstroke { int16_t x0, y0, x1, y1; uint8_t b, fl, wedge, pad; uint16_t bt; } sstroke;
static sstroke s_sb[SB_MAX];
static int s_sb_n;
#define WG_MAX 12
typedef struct wedge { int16_t px[8], py[8]; uint8_t n; int16_t lx, ly; } wedge;
static wedge s_wg[WG_MAX];
static int s_wg_n, s_wg_open = -1;
static int s_occl;                  /* Einstellung occl */
static int s_bt_idx = -1;           /* Index des laufenden Tags in s_bt (bt_open), -1 keiner */
static void sb_out(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b, int bt);
static inline int16_t clamp16(int32_t v) { return (int16_t)(v > 32000 ? 32000 : (v < -32000 ? -32000 : v)); }

/* ── Tiefe durch Helligkeit (Einstellung depth; Wunsch des Besitzers 2026-10-14) ───────
 * Der Automat zeichnet fast alles in einer Helligkeit, auf der Roehre wirkt das flach. Wo der
 * Renderer die Entfernung kennt oder ableiten kann, gibt es drei Stufen im Verhaeltnis 1,5
 * (feiner sieht man auf der Roehre nicht, docs/STYLE.md):
 *   - Objekte (Schiffe, Bunker, Tuerme, Todesstern im Anflug, Feuerbaelle, Truemmer, Paneele):
 *     nach ihrer Ausdehnung auf dem Schirm im vorigen Bild (bt_ent.ext): nah ist gross;
 *   - die langen Linien des Grabens: in drei Stuecken, zum Fluchtpunkt hin dunkler;
 *   - Sterne: fest gedimmt, sie liegen hinter allem.
 * Die Catwalks stuft das Spiel selbst nach Entfernung ab (WG_FCZ), das bleibt. */
#define BT_SIZE 256             /* Hash ueber die Tags eines Bildes (gemessen: hoechstens rund 100 verschiedene) */
typedef struct bt_ent {
    uint16_t tag;
    uint8_t  used, seen, drop;
    uint8_t  ext;               /* Ausdehnung auf dem Schirm im vorigen Bild, Ablenkeinheiten / 64 (Tiefe) */
    uint32_t cost;              /* zuletzt gemessene Kosten (Buszyklen) */
    uint32_t now;               /* in diesem Bild bisher */
    int16_t  bx0, by0, bx1, by1;    /* Umgrenzung in diesem Bild */
    int16_t  px0, py0, px1, py1;    /* Umgrenzung im vorigen Bild (fertig) */
} bt_ent;
static bt_ent s_bt[BT_SIZE];
static bt_ent *s_bt_cur;        /* der Tag, der gerade gezeichnet wird */
static bt_ent *bt_find(unsigned tag);
static int s_depth;
static int s_hud_seen;          /* in diesem Bild kam die Punkteanzeige vor (SCORE 0): im Flug */
/* ── Die Eingabe der Initialen (Phasen ENT, ENT+1), neu gesetzt (Besitzer 2026-10-15: "ein
 * Flicker-Fest", 977 Striche, 70000 Zyklen): mit ATTRACT SHORT bleiben nur der Buchstabenrahmen
 * (ALPHABET: A-Z, Unterstrich, RUB, END, der gewaehlte Buchstabe), die Zeile des Spielers
 * (die weisse) und das Fadenkreuz. Die fuenf Meldungen und die anderen neun Zeilen fallen weg.
 * Der Rahmen wird um ENTRY_P um seine Mitte vergroessert und in die Bildmitte gerueckt, die
 * Buchstaben selbst noch um ENTRY_G (Deltas in den ROM-Routinen), die Zeile des Spielers um
 * ENTRY_ROW um ihre Mitte; das Fadenkreuz geht mit dem Rahmen, damit es die Buchstaben trifft.
 * Mitten aus der Umgrenzung des vorigen Bildes (bt_ent). */
static int s_entry;
#define ENTRY_P   360           /* 1/256: der Rahmen (Lage der Buchstaben); +-100 -> +-112 Einheiten quer */
#define ENTRY_G   352           /* 1/256: die Buchstaben selbst (zusammen 1,9-fach) */
#define ENTRY_ROW 384           /* 1/256: die Zeile des Spielers */
static int phase_entry(void);
static unsigned s_shot_n;       /* Striche des laufenden Feuerballs */
static unsigned s_dot_n;        /* Punkte des laufenden Tags */
#define DOT_LEN 64              /* Ablenkeinheiten: ein Punkt als Strich dieser Laenge (halbe VPy-Einheit) */
#define DEPTH_FAR  112          /* 1/256: die ferne Stufe, 1,5 unter der mittleren (168), die 1,5 unter 256 */
#define DEPTH_MID  168
#define DEPTH_STAR 160
#define DEPTH_BIG  (4000 >> 6)  /* Ausdehnung ab 4000 Einheiten: nah */
#define DEPTH_SMALL (1600 >> 6) /* unter 1600: fern */
#define VANISH_Y   (-26 * 256)  /* der Fluchtpunkt des Grabens: die Bildmitte des Spiels, VGOFFY (-104 roh / 4) */

static int depth_factor(void)
{
    switch (s_sec) {
    case SW_TAG_STAR: return DEPTH_STAR;
    case SW_TAG_SHOT: return 256;           /* Feuerbaelle: immer hell, sie muessen auffallen (s. stroke) */
    case SW_TAG_OBJECT: case SW_TAG_XPLD: case SW_TAG_PANEL:
    case SW_TAG_DSTAR:
        if (s_sec == SW_TAG_DSTAR && s_key != 3) return 256;    /* nur der Anflug, nicht Auswahl und Explosion */
        if (!s_bt_cur || !s_bt_cur->ext) return 256;             /* zum ersten Mal zu sehen: hell */
        if (s_bt_cur->ext >= DEPTH_BIG) return 256;
        return s_bt_cur->ext >= DEPTH_SMALL ? DEPTH_MID : DEPTH_FAR;
    default:
        return 256;
    }
}

static void stroke_raw(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b);

static void stroke(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b)
{
    if (s_depth) {
        if (s_sec == SW_TAG_TRENCH && s_key <= 8) {
            /* das ferne Ende ist das naeher am Fluchtpunkt; drei Stuecke, das ferne dunkel */
            const int64_t d0 = (int64_t)x0 * x0 + (int64_t)(y0 - VANISH_Y) * (y0 - VANISH_Y);
            const int64_t d1 = (int64_t)x1 * x1 + (int64_t)(y1 - VANISH_Y) * (y1 - VANISH_Y);
            int32_t nx = x0, ny = y0, fx = x1, fy = y1;
            if (d0 < d1) { nx = x1; ny = y1; fx = x0; fy = y0; }
            const int32_t ax = nx + (fx - nx) / 3, ay = ny + (fy - ny) / 3;
            const int32_t bx = nx + (fx - nx) * 2 / 3, by = ny + (fy - ny) * 2 / 3;
            stroke_raw(nx, ny, ax, ay, b);
            stroke_raw(ax, ay, bx, by, b * DEPTH_MID >> 8);
            stroke_raw(bx, by, fx, fy, b * DEPTH_FAR >> 8);
            return;
        }
        b = b * depth_factor() >> 8;
    }
    /* Feuerbaelle der Gegner (52 Striche je Ball): jeder zweite Strich, dafuer anderthalbmal so
     * hell (Besitzer 2026-10-14: "etwas reduzieren im Detail, aber deutlich heller"). Das Bild
     * des Balls ist eine feste ROM-Routine (VRGNB), die Auswahl nach Nummer ist stabil. */
    if (s_sec == SW_TAG_SHOT) {
        if (s_shot_n++ & 1) return;
        b = b * 3 / 2;
        if (b > 127) b = 127;
    }
    stroke_raw(x0, y0, x1, y1, b);
}

static void stroke_raw(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b)
{
    if (s_dim < 256) b = b * s_dim >> 8;
    if (b < BR_MIN) { vx_rstats.skipped++; return; }
#ifdef SW_HOST
    vx_tag_strokes[s_cur_tag & 0xffff]++;
#endif
    if (!clip(&x0, &y0, &x1, &y1)) return;
    int32_t a, c, d, e;
    vx_map(x0, y0, s_hud, &a, &c);
    vx_map(x1, y1, s_hud, &d, &e);
    /* Ein Punkt (Stern, Treffer, Muster auf dem Todesstern): ein Strich von DOT_LEN, denn ein
     * noch kuerzerer leuchtet auf der Roehre nicht verlaesslich (die Rampe ist zu kurz, der
     * Punkt ist mal da, mal nicht; Besitzer 2026-10-14). */
    {
        const int32_t ddx = d > a ? d - a : a - d, ddy = e > c ? e - c : c - e;
        if (ddx < DOT_LEN && ddy < DOT_LEN) {
            /* die Punktmuster auf dem Todesstern (Anflug, bis 260 Punkte): nur jeder zweite,
             * stabil nach Nummer ("lieber weniger, aber dann auch da", Besitzer 2026-10-14) */
            if (s_sec == SW_TAG_DSTAR && s_key == 3 && (s_dot_n++ & 1)) { vx_rstats.skipped++; return; }
            d = a + DOT_LEN; e = c;
        }
    }
    if (s_bt_cur) {                          /* die Ausdehnung des Tags, fuer die Tiefe im naechsten Bild */
        bt_ent *t = s_bt_cur;
        const int32_t lx = a < d ? a : d, hx = a < d ? d : a, ly = c < e ? c : e, hy = c < e ? e : c;
        if (lx < t->bx0) t->bx0 = clamp16(lx);
        if (hx > t->bx1) t->bx1 = clamp16(hx);
        if (ly < t->by0) t->by0 = clamp16(ly);
        if (hy > t->by1) t->by1 = clamp16(hy);
    }
    if (s_entry && (s_sec == SW_TAG_ALPHABET || s_sec == SW_TAG_SITE || s_sec == SW_TAG_HISCORE || s_sec == SW_TAG_MESS)) {
        /* um die Mitte des Rahmens (ALPHABET, voriges Bild) in die Bildmitte, bzw. die Zeile um
         * ihre eigene Mitte */
        bt_ent *ref = s_sec == SW_TAG_HISCORE ? s_bt_cur : bt_find(SW_TAG(SW_TAG_ALPHABET, 0));
        if (ref && ref->ext) {
            const int32_t cx = (ref->px0 + ref->px1) / 2, cy = (ref->py0 + ref->py1) / 2;
            int32_t tx = cx, ty = cy, k = ENTRY_ROW;
            if (s_sec != SW_TAG_HISCORE) { vx_map(0, 0, 0, &tx, &ty); k = ENTRY_P; }
            a = tx + ((a - cx) * k >> 8); d = tx + ((d - cx) * k >> 8);
            c = ty + ((c - cy) * k >> 8); e = ty + ((e - cy) * k >> 8);
        }
    }
    /* ein Kraftfeld des Grabens: seine Striche haengen aneinander (7 Kanten, 8 Ecken), die
     * Ecken werden fuer den Umriss gesammelt (sb_flush) */
    int wg = 0;
    if (s_occl && s_sec == SW_TAG_PANEL && (s_key >> 1) == 1) {
        if (s_wg_open >= 0 && (s_wg[s_wg_open].lx != a || s_wg[s_wg_open].ly != c || s_wg[s_wg_open].n >= 8)) s_wg_open = -1;
        if (s_wg_open < 0 && s_wg_n < WG_MAX) {
            s_wg_open = s_wg_n++;
            wedge *w = &s_wg[s_wg_open];
            w->n = 1; w->px[0] = (int16_t)a; w->py[0] = (int16_t)c;
        }
        if (s_wg_open >= 0) {
            wedge *w = &s_wg[s_wg_open];
            w->px[w->n] = (int16_t)d; w->py[w->n] = (int16_t)e; w->n++;
            w->lx = d; w->ly = e;
            wg = s_wg_open + 1;
        }
    }
    if (s_sb_n >= SB_MAX) { vx_rstats.unsorted++; sb_out(a, c, d, e, b, s_bt_idx); return; }
    sstroke *s = &s_sb[s_sb_n++];
    s->x0 = clamp16(a); s->y0 = clamp16(c); s->x1 = clamp16(d); s->y1 = clamp16(e);
    s->b = (uint8_t)b;
    s->fl = (uint8_t)((s_sec == SW_TAG_TRENCH || s_sec == SW_TAG_PANEL) ? SB_SUBJECT : 0);
    s->wedge = (uint8_t)wg;
    s->bt = (uint16_t)s_bt_idx;
}

/* Das Schild als Striche (SHIELD = BARS; Besitzer 2026-10-15): je Schild ein senkrechter Strich,
 * oben in der Mitte, auf der Hoehe der Punkteanzeige (Umgrenzung des SCORE-Tags im vorigen
 * Bild); an der Stelle der Ziffer des Automaten. S.GAS ist die Zahl der Schilde (0..9, negativ
 * nach dem Verlust des letzten; dann steht SHIELDS GONE, das das Spiel selbst zeichnet). */
#define BAR_H  700
#define BAR_DX 450
static int hidden_hud_phase(void) { return !(s_hud_seen); }
static void shield_bars(const sw_machine *m)
{
    const int8_t n = (int8_t)m->ram[SW_S_GAS - 0x4800];
    if (n <= 0) return;
    const bt_ent *ref = bt_find(SW_TAG(SW_TAG_SCORE, 0));
    int32_t tx, ty;
    vx_map(0, 0, 1, &tx, &ty);
    const int32_t top = (ref && ref->ext) ? ref->py1 : ty + 11000;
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

/* ── Woerter des VG-Adressraums ──────────────────────────────────────────── */
static inline unsigned vg_word(const sw_machine *m, unsigned a)
{
    if (a + 1u < 0x3000u) return ((unsigned)m->vgram[a] << 8) | m->vgram[a + 1];
    if (a >= 0x3000u && a + 1u < 0x4000u) return ((unsigned)s_rom->vrom[a - 0x3000] << 8) | s_rom->vrom[a - 0x2fff];
    return 0x2020u;     /* ausserhalb: HALT */
}

static int sext13(unsigned v) { v &= 0x1fff; return (int)(v ^ 0x1000u) - 0x1000; }
static int sext5(unsigned v)  { v &= 0x1f;   return (int)(v ^ 0x10u) - 0x10; }

/* ── Routinen des Vektor-ROMs, umsortiert (Text FAST) ────────────────────── */
/* Ein Eintrag: Linienzuege relativ zum Anfang in rohen Einheiten (vor der Skala).
 * Ein Item ist ein Ziel (dx, dy) und ob dorthin gezeichnet (zz > 0) oder nur
 * gesprungen wird (zz = 0). end: wo die Routine den Strahl laesst. */
#define RC_MAX     64          /* Glyphen der Schrift und ein paar Formen: rund 50 */
#define RC_ITEMS   1024
#define RC_SEGMAX  64

typedef struct rc_item { int16_t x, y; uint8_t zz; } rc_item;
typedef struct rc_entry {
    uint16_t addr;          /* Byteadresse der Routine (0: frei) */
    uint16_t first, n;      /* Items */
    int16_t  endx, endy;
    uint8_t  ok;            /* 1: nur Vektoren, umsortiert; 0: normal interpretieren */
} rc_entry;

static rc_entry s_rc[RC_MAX];
static rc_item  s_rci[RC_ITEMS];
static int      s_rc_n, s_rci_n;
uint32_t vx_rc_misses;      /* Routinen, fuer die kein Platz mehr war (muss 0 bleiben) */

typedef struct seg { int16_t x0, y0, x1, y1; uint8_t zz, used; } seg;

/* Die Routine roh lesen: nur VCTR, SVEC, Spruenge und Unterprogramme im Vektor-ROM (Komma und
 * Apostroph teilen sich ihr Haekchen per JSRL), Ende mit dem letzten RTSL. 0: so nicht. */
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
        case 6:             /* RTSL: zurueck, oder fertig */
            if (sp) { pc = stack[--sp]; continue; }
            *nseg = n; *endx = x; *endy = y;
            return 1;
        case 7:             /* JMPL im Vektor-ROM: die Schrift teilt sich Enden so (z. B. 0 springt in O) */
            pc = (w & 0x1fff) << 1;
            continue;
        default:            /* Farbe, Skala, HALT, CNTR: so nicht */
            return 0;
        }
        if (zz && (dx || dy)) {
            if (n >= RC_SEGMAX) return 0;
            sg[n].x0 = (int16_t)x; sg[n].y0 = (int16_t)y;
            sg[n].x1 = (int16_t)(x + dx); sg[n].y1 = (int16_t)(y + dy);
            sg[n].zz = (uint8_t)zz; sg[n].used = 0;
            n++;
        } else if (zz) {
            /* ein Punkt: als Strich der Laenge 0 behalten */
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
    /* gleich gerichtet und gleich hell wie der vorige Strich: verlaengern */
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
    /* Gierig: zuerst ein Strich, der am Stift anfaengt oder endet (gleiche Helligkeit
     * spielt fuer das Anschliessen keine Rolle, nur fuer das Verlaengern); sonst ein
     * Sprung zum naechsten Ende. Bevorzugt werden beim Springen Enden, an denen nur
     * ein Strich haengt: von dort geht ein Zug am weitesten. */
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
                    if (deg != 1) d += (int64_t)1 << 40;      /* Enden mit nur einem Strich zuerst */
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

/* ── Die Liste ───────────────────────────────────────────────────────────── */
/* Laufender Zustand des Interpreters */
typedef struct avg_state {
    int32_t  x, y;          /* x256 */
    unsigned lum, color;
    unsigned lin, bin;      /* Skala: (lin ^ FF) / 256 / 2^bin */
} avg_state;

static inline int32_t scaled(const avg_state *s, int d)
{
    /* d * (lin^FF) / 256 / 2^bin in x256: d * (lin^FF) >> bin, gerundet */
    int32_t v = d * (int32_t)(s->lin ^ 0xff);
    if (s->bin) v = (v + (1 << (s->bin - 1))) >> s->bin;
    return v;
}

/* ── Attract kuerzen (ATTRACT TEXT = SHORT, Vorgabe des Besitzers 2026-10-14) ──
 *   - Highscore-Seite: nur "PRINCESS LEIA'S REBEL FORCE" und die Tabelle; weg sind
 *     die Anzeigen darueber (Punkte, Welle, PULL TRIGGER TO START) und die
 *     Copyright-Zeilen darunter (Meldungen CPY..CPZ, 0..3);
 *   - STAR-WARS-Bild (Banner): oben Punkte und Welle weg;
 *   - Lauftext: das Logo blendet aus, sobald der Text kommt (LOGO_FADE Bilder statt
 *     wie am Automaten erst mit seinem Zoom), und die Sterne dahinter sind weg.
 * Das Spiel rechnet unveraendert; es wird nur nicht gezeichnet. */
#define LOGO_FADE 40            /* Bilder (0,8 s bei 50 Hz) */
static uint8_t s_phase;         /* Phase des Spiels in diesem Bild */
static int s_short;             /* Attract wird gekuerzt */
static int s_crawl_seen;        /* im vorigen Bild stand Lauftext */
static int s_logo_t;            /* Bilder seit Beginn des Lauftexts */

static int s_hiscore_seen;      /* im vorigen Bild stand die Highscore-Tabelle (auch nach dem Spiel, Phase 0D/0E) */
static int phase_hiscore(void) { return s_hiscore_seen || (s_phase >= SW_PHSHIS && s_phase <= SW_PHSHIS + 1); }
static int phase_banner(void)  { return s_phase >= SW_PHSBNR && s_phase <= SW_PHSBNR + 1; }
static int phase_attract(void) { return s_phase >= SW_PHSBNR && s_phase <= SW_PHSHIS + 1; }

/* Anleitungsseite (Phase INS): die Zeilen sind die Meldungen FLI.. (0x0F Titel, dann
 * fuenf Punkte zu 3, 4, 3, 2 und 3 Zeilen), sie erscheinen nacheinander. Gekuerzt stehen
 * sie auf DREI SEITEN zu zwei Punkten (Vorgabe 2026-10-14: 1+2, 3+4, 5): alle fuenf auf
 * einmal sind rund 1550 Striche, zwei Punkte bis 630. Zu sehen ist die Seite des neuesten
 * Punkts; der Titel und PULL TRIGGER TO START bleiben weg. */
static const uint8_t INS_ITEM[5] = { SW_MS_FLI + 1, SW_MS_FLI + 4, SW_MS_FLI + 8, SW_MS_FLI + 11, SW_MS_FLI + 13 };
static unsigned s_ins_max;      /* hoechste Zeile der Anleitung im vorigen Bild */
static int phase_ins(void) { return s_phase >= SW_PHSINS && s_phase <= SW_PHSINS + 1; }
static int phase_entry(void) { return s_phase >= SW_PHSENT && s_phase <= SW_PHSENT + 1; }
static unsigned ins_first_shown(void)
{
    unsigned k = 0;
    for (unsigned i = 0; i < 5; i++) if (s_ins_max >= INS_ITEM[i]) k = i;
    return INS_ITEM[(k / 2) * 2];
}

/* Die Explosion des Todessterns (VWXPLN, Tag DSTAR 4): bis 63 konzentrische Kreise und Ringe
 * zu je 28 Strichen in einem Bild (ueber 1700). Davon bleiben hoechstens XP_MAX (jeder n-te
 * Aufruf der Kreisroutine VJBCR2, die am Anfang endet; Vorgabe 2026-10-14: "massiv
 * reduzieren"). Gezaehlt wird vor dem Zeichnen ueber den Abschnitt der Liste. */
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

/* ── Budget (Einstellung budget) ──────────────────────────────────────────────
 *
 * Ein Bild, das laenger als 20 ms zeichnet, kommt seltener als 50-mal je Sekunde: es
 * flackert. Darum misst der Renderer je Tag (eine Textzeile, ein Stern, ein Stueck
 * Explosion ...), was es in der Kommandoliste gekostet hat (vx_list_cycles vorher und
 * nachher). Lag das vorige Bild ueber BUDGET, fallen in diesem Bild so viele Tags weg,
 * wie noetig, aber nur Schmuck (bt_rank): Sterne, dann Truemmer. Ein weggelassener Tag
 * behaelt seine letzten Kosten, so schaukelt nichts.
 * Reicht das nicht, wird das Bild eben langsamer: das ist dann so am Automaten auch. */
#define BUDGET_50 27000u        /* Buszyklen; 30000 je 50-Hz-Bild, Rest fuer Recalibrate, Rahmen, Eingabe */
#define BUDGET_60 22500u
static uint32_t s_bt_mark;      /* vx_list_cycles() bei seinem Beginn */
uint32_t vx_budget_dropped;     /* Tags, die im letzten Bild wegfielen (Messung, Menue) */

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

/* Rang beim Weglassen: kleiner faellt zuerst, 255 nie. */
static unsigned bt_rank(unsigned tag)
{
    /* Nur Schmuck darf fehlen, nie Inhalt (Vorgabe 2026-10-14: "lieber Sterne raus", ein Logo
     * ohne ST oder fehlende Zeilen sind schlimmer als ein langsameres Bild): Sterne, dann die
     * Truemmer von Explosionen. Text, Logo, Schiffe, Graben, Anzeigen bleiben immer. */
    /* Sterne NICHT mehr: fielen sie je nach Bild weg, blinkten die Punkte auf der Oberflaeche
     * des Todessterns ("in and out of existence", Besitzer 2026-10-14). Lieber weniger Sterne
     * (Einstellung STARS), aber die bleiben da. */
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

/* ── sb_flush: Umrisse, Verdeckung, Zuege, Reihenfolge, Ausgabe ──────────── */
static void sb_out(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int b, int bt)
{
    /* Die Kommandoliste ist voll: lieber den Rest des Bildes weglassen als einen Strich
     * halb (dann zaehlte das SDK ihn als dropped, und nichts auf dem Bild waere mehr
     * verlaesslich). Ein Strich braucht hoechstens rund 30 Befehle. */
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

/* Die konvexe Huelle der Ecken eines Kraftfelds (Andrew, hoechstens 8 Punkte), gegen den
 * Uhrzeigersinn; w->n wird die Zahl der Eckpunkte (0: kein Umriss). */
static void wedge_hull(wedge *w)
{
    int n = w->n;
    int16_t x[8], y[8], hx[16], hy[16];
    for (int i = 0; i < n; i++) { x[i] = w->px[i]; y[i] = w->py[i]; }
    for (int i = 1; i < n; i++) {                       /* nach x, dann y */
        int16_t tx = x[i], ty = y[i];
        int j = i;
        while (j > 0 && (x[j - 1] > tx || (x[j - 1] == tx && y[j - 1] > ty))) { x[j] = x[j - 1]; y[j] = y[j - 1]; j--; }
        x[j] = tx; y[j] = ty;
    }
    int k = 0;
    for (int i = 0; i < n; i++) {                       /* untere Kette */
        while (k >= 2 && cross3(hx[k - 2], hy[k - 2], hx[k - 1], hy[k - 1], x[i], y[i]) <= 0) k--;
        hx[k] = x[i]; hy[k] = y[i]; k++;
    }
    for (int i = n - 2, t = k + 1; i >= 0; i--) {       /* obere Kette */
        while (k >= t && cross3(hx[k - 2], hy[k - 2], hx[k - 1], hy[k - 1], x[i], y[i]) <= 0) k--;
        hx[k] = x[i]; hy[k] = y[i]; k++;
    }
    k--;                                                /* der letzte ist der erste */
    if (k < 3) { w->n = 0; return; }
    for (int i = 0; i < k && i < 8; i++) { w->px[i] = hx[i]; w->py[i] = hy[i]; }
    w->n = (uint8_t)(k > 8 ? 8 : k);
}

/* Der Teil der Strecke A-B im Umriss, als [tin, tout] in 1/65536 (Cyrus-Beck). 0: keiner. */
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

static void sb_flush(void)
{
    /* 1. Umrisse der Kraftfelder */
    for (int i = 0; i < s_wg_n; i++) wedge_hull(&s_wg[i]);
    /* 2. Verdeckung: Striche des Grabens an den Umrissen abschneiden; was ein Umriss
     *    verdeckt, faellt weg, der Rest bleibt als ein oder mehrere Stuecke */
    const int n0 = s_sb_n;
    for (int i = 0; i < n0 && s_wg_n; i++) {
        sstroke *s = &s_sb[i];
        if (!(s->fl & SB_SUBJECT) || !s->b) continue;
        int32_t piece[2 * (WG_MAX + 1)];
        int np = 1;
        piece[0] = 0; piece[1] = 65536;
        const int last = s->wedge ? s->wedge - 1 : s_wg_n;     /* ein Feld verdeckt nur spaeter gezeichnete */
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
    /* 3. Ausgabe in der Reihenfolge des Spiels (die abgeschnittenen Reststuecke am Ende) */
    for (int i = 0; i < s_sb_n; i++) {
        const sstroke *t = &s_sb[i];
        if (t->b) sb_out(t->x0, t->y0, t->x1, t->y1, t->b, t->bt == 0xffff ? -1 : t->bt);
    }
    s_sb_n = 0;
    s_wg_n = 0;
    s_wg_open = -1;
}

/* Vor dem Bild: was weg muss, nach den Kosten des vorigen. */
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
        if (!best) break;           /* nichts mehr, das wegfallen darf */
        best->drop = 1;
        total -= best->cost;
        vx_budget_dropped++;
    }
}

/* Nach dem Bild: gemessene Kosten uebernehmen, Verschwundenes vergessen. */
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
        /* die Ausdehnung dieses Bildes fuer die Tiefe im naechsten */
        if (e->bx1 >= e->bx0) {
            int32_t w = e->bx1 - e->bx0, h = e->by1 - e->by0;
            if (h > w) w = h;
            w >>= 6;
            e->ext = (uint8_t)(w > 255 ? 255 : w);
            e->px0 = e->bx0; e->py0 = e->by0; e->px1 = e->bx1; e->py1 = e->by1;
        }
        e->bx0 = e->by0 = 32767; e->bx1 = e->by1 = -32768;
    }
    /* Ein Hash mit offener Adressierung vertraegt kein Loeschen mitten in einer Kette:
     * neu einsortieren, was bleibt. */
    static bt_ent keep[BT_SIZE];
    unsigned n = 0;
    for (unsigned i = 0; i < BT_SIZE; i++) if (s_bt[i].used) keep[n++] = s_bt[i];
    memset(s_bt, 0, sizeof s_bt);
    for (unsigned i = 0; i < n; i++) {
        bt_ent *e = bt_find(keep[i].tag);
        if (e) {
            e->cost = keep[i].cost; e->drop = keep[i].drop; e->ext = keep[i].ext;
            e->px0 = keep[i].px0; e->py0 = keep[i].py0; e->px1 = keep[i].px1; e->py1 = keep[i].py1;
        }
    }
}

/* Was ein Tag mit einem hellen Strich macht: 0 zeichnen, 1 weglassen. Dazu, ob er
 * zu den Anzeigen gehoert, und wie hell (s_dim). */
static int tag_hidden(unsigned tag, int *hud)
{
    unsigned sec = SW_TAG_SECTION(tag), key = tag & 0x3ff;
    *hud = sec == SW_TAG_SCORE || sec == SW_TAG_COIN;
    s_dim = 256;
    s_zz_flat = s_short && sec == SW_TAG_BANNER;
    /* Muenzen gibt es nicht, das Spiel laeuft immer als Free Play (main.c): alles ueber
     * Muenzen und Credits faellt immer weg, auch im Profil ARCADE (Vorgabe des Besitzers
     * 2026-10-14). VWCOIN: INSERT COINS (INS), der Preis (FRE..FRE+3), die Credits (CRD,
     * CRD+1 und ihre Zahl, SW_TAG_COIN). PULL TRIGGER TO START und GAME OVER bleiben. */
    if (sec == SW_TAG_COIN) return 1;
    if (sec == SW_TAG_MESS && (key == SW_MS_INS || (key >= SW_MS_FRE && key <= SW_MS_FRE + 3) ||
                               key == SW_MS_CRD || key == SW_MS_CRD + 1)) return 1;
    /* Die vier Testpunkte in den Ecken (VJINIT): am Automaten zum Einstellen der Bildgroesse,
     * hier macht das die Kalibrierung (Vorgabe 2026-10-14). */
    if (sec == SW_TAG_INIT) return 1;
    s_sec = sec;
    s_key = key;
    if (s_short) {
        if ((sec == SW_TAG_SCORE || sec == SW_TAG_COIN) && (phase_attract() || phase_hiscore())) return 1;
        if (phase_hiscore() && sec == SW_TAG_MESS && key <= SW_MS_CRD + 1) return 1;   /* Copyright, GAME OVER, Muenzen, Credits, PULL TRIGGER */
        /* Im Attract nur jeder achte Stern (8 statt 64): ein paar sollen zu sehen sein, aber
         * das Bild bleibt vollstaendig (Vorgabe 2026-10-14). */
        if (sec == SW_TAG_STAR && (phase_attract() || phase_hiscore()) && (key & 7) != 0) return 1;
        if (phase_ins() && sec == SW_TAG_MESS && key >= INS_ITEM[0] && key < ins_first_shown()) return 1;
        /* Titel (FLIGHT INSTRUCTIONS TO RED FIVE) und PULL TRIGGER TO START weg: der laengste
         * Punkt (2., vier Zeilen) allein sind rund 360 Striche, mehr passt nicht ruhig. */
        if (phase_ins() && sec == SW_TAG_MESS && (key == SW_MS_FLI || key == SW_MS_STR)) return 1;
        /* die Meldungen der Initialeneingabe bis auf die Ueberschrift SHOOT YOUR INITIALS (HSZ;
         * Besitzer 2026-10-15: "noch ne Ueberschrift waere nett") */
        if (phase_entry() && sec == SW_TAG_MESS && key != SW_MS_HSZ && key != SW_MS_RF1) return 1;
        /* die Schildzahl in Punkt 1 ("FOR 6 COLLISIONS") ist eine Meldung fuer sich (FLZ + 1) */
        if (phase_ins() && sec == SW_TAG_MESS && key == SW_MS_FLZ + 1 && ins_first_shown() > INS_ITEM[0]) return 1;
        if (sec == SW_TAG_SPMESS) return 1;         /* der Lauftext kommt aus crawl_draw */
        if (phase_banner() && s_crawl_seen) {
            if (sec == SW_TAG_STAR) return 1;
            if (sec == SW_TAG_BANNER) {
                if (s_logo_t >= LOGO_FADE) return 1;
                s_dim = 256 - s_logo_t * 256 / LOGO_FADE;
            }
        }
    }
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
        default:            return 0;
        }
    case SW_TAG_SCORE:
        /* NUMBER: Titel und Balken (3) weg; BARS: dazu die Ziffer (4), die Striche zeichnet shield_bars */
        return (vx_set.shield != VX_SHIELD_GAUGE && key == 3) || (vx_set.shield == VX_SHIELD_BARS && key == 4);
    default:
        return 0;
    }
}

/* ── Der Lauftext, neu gezeichnet (ATTRACT TEXT = SHORT; Wunsch des Besitzers 2026-10-14:
 * "komplett neu und sauber bauen ... ohne dass es ueberlaedt") ──────────────────────
 *
 * Am Automaten (spmon/spmess/VWSPMS in sw/game/mess.c) erscheinen die acht Zeilen
 * (Meldungen SPMS1..SPMSZ-1) nacheinander unten, wandern in die Tiefe, stehen dann rund
 * 6 s alle acht zugleich (~700 Striche: weit ueber jedem Budget) und fliegen zuletzt zum
 * Fluchtpunkt; die nahen Zeilen ragen dabei weit ueber den Rand.
 *
 * Hier laufen dieselben acht Zeilen gleichmaessig von unten nach oben durch ein
 * perspektivisches Fenster, wie im Film: immer nur gut drei zugleich (CRAWL_WIN Abstaende),
 * unten weich eingeblendet, oben kleiner werdend und weich ausgeblendet, alle in derselben
 * Schriftgroesse (passend fuer die laengste Zeile), keine breiter als der Schirm.
 * Die Zeit kommt aus dem Spiel: BN_CNT zaehlt die Runden des Banners bis 200h (dann folgt
 * die Anleitung), die erste Zeile startet beim ersten Alarm (TSPMAL). Zwischen zwei Runden
 * wird mit der Bildrate weitergezaehlt (20,5 Runden je Sekunde), so laeuft der Text in 50 Hz
 * und endet mit der Phase. Die Zeilen des Spiels selbst (SW_TAG_SPMESS) werden nicht
 * gezeichnet. */
#define CRAWL_N      8              /* Zeilen: SPMS1 .. SPMSZ - 1 */
#define CRAWL_WIN    320            /* Hoehe des Fensters in 1/100 Zeilenabstaenden ("ein bisschen mehr", 2026-10-14: 300 -> 320; 340 waren 42000 Zyklen) */
#define CRAWL_FIT    244            /* die laengste Zeile fuellt 244/256 der Bildbreite */
#define CRAWL_Y_BOT  (-128 * 256)   /* unten im Fenster (x256) */
#define CRAWL_Y_TOP  (70 * 256)     /* oben im Fenster */
#define CRAWL_CHARS  40
#define CRAWL_TMESS  0xE894         /* TCMES TMESS, Zeiger auf die Meldungstexte (wie SW_L_TMESS in sw/game/m6809.h) */
#define CRAWL_RATE_Q8 5250          /* Runden des Banners je Sekunde * 256 (12 Interrupts zu 246,09 Hz: 20,51) */

static unsigned glyph_word(char c);

static uint16_t s_cr_last;          /* BN_CNT im vorigen Bild */
static int32_t  s_cr_frac;          /* seitdem vergangen, in 1/256 Runde */

/* Der Text einer Meldung (TMESS, Ende am gesetzten Bit 7, wie MESOUT). */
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

static void crawl_draw(const sw_machine *m)
{
    sw_machine *mm = (sw_machine *)m;
    const uint16_t bn = RAM16(mm, SW_BN_CNT);
    if (bn != s_cr_last) { s_cr_last = bn; s_cr_frac = 0; }
    else {
        s_cr_frac += CRAWL_RATE_Q8 / (vx_set.hz ? vx_set.hz : 50);
        if (s_cr_frac > 255) s_cr_frac = 255;   /* nie ueber die naechste Runde hinaus */
    }
    const int32_t t = (int32_t)bn * 256 + s_cr_frac;
    const int32_t t0 = (int32_t)sw_rom16(m, SW_TSPMAL) * 256;
    const int32_t T = 0x200 * 256 - t0;
    if (t < t0 || T <= 0) return;
    /* Abstand zweier Zeilen so, dass die letzte das Fenster genau am Ende verlaesst */
    const int32_t gap = (int32_t)((int64_t)T * 100 / ((CRAWL_N - 1) * 100 + CRAWL_WIN));
    const int32_t win = gap * CRAWL_WIN / 100;
    const int32_t u = t - t0;

    /* eine Schriftgroesse fuer alle: die laengste Zeile fuellt CRAWL_FIT der Breite */
    char txt[CRAWL_CHARS];
    int longest = 1;
    for (int i = 0; i < CRAWL_N; i++) { int l = crawl_text(m, SW_SPMS1 + i, txt); if (l > longest) longest = l; }
    const int32_t s0 = (int32_t)(65280 * CRAWL_FIT / 256) / (longest * 24);   /* x256 je roher Einheit, ganz unten */

    s_hud = 0;
    s_dim = 256;
    for (int i = 0; i < CRAWL_N; i++) {
        const int32_t p = u - i * gap;
        if (p < 0 || p > win) continue;
        const int32_t q = (int32_t)((int64_t)p * 256 / win);                 /* 0 unten .. 256 oben */
        /* Perspektive: Groesse 1 / (1 + 1,5 q), oben also 40 %; die Hoehe folgt derselben Kurve,
         * so werden die Abstaende nach oben enger wie auf einer schraegen Flaeche */
        const int32_t f = 65536 / (256 + 384 * q / 256);                     /* 256 .. 102 */
        const int32_t fe = 65536 / (256 + 384);                              /* f oben */
        const int32_t y = CRAWL_Y_BOT + (int32_t)((int64_t)(CRAWL_Y_TOP - CRAWL_Y_BOT) * (256 - f) / (256 - fe));
        const int32_t sc = s0 * f / 256;
        int fade = 256;
        if (q < 24) fade = q * 256 / 24;                                     /* unten herein */
        if (q > 150) fade = fade * (256 - q) / (256 - 150);                  /* oben hinaus */
        const int br = bright_of(7, 0x80) * fade >> 8;
        if (br < BR_MIN) continue;
        const int len = crawl_text(m, SW_SPMS1 + i, txt);
        int32_t x = -(len * 24 * sc) / 2;
        for (int k = 0; k < len; k++) {
            const unsigned w = glyph_word(txt[k]);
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
    int hidden = 0, crawl = 0, hisc = 0;
    unsigned ins_max = 0;
    s_phase = RAM8((sw_machine *)m, SW_PHASE);
    s_short = vx_set.attract == VX_ATTRACT_SHORT;
    s_trench_simple = vx_set.trench == VX_TRENCH_SIMPLE;
    s_xp_step = 1;
    s_occl = vx_set.occl;
    s_depth = vx_set.depth;
    s_entry = s_short && phase_entry();
    s_hud_seen = 0;
    s_sb_n = 0;
    s_wg_n = 0;
    s_wg_open = -1;
    s_bt_idx = -1;
    /* Flug: Phasen 1D..3A (Weltraum bis Tode) und die Explosion des Todessterns (DX1..DX3);
     * alles andere ist eine Seite. */
    s_fit = !((s_phase >= SW_PHSBGN && s_phase <= SW_PHSB0D + 1) || (s_phase >= SW_PHSDX1 && s_phase <= SW_PHSDX3 + 1));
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
                bt_open(tag);
                if (s_bt_cur && s_bt_cur->drop) hidden = 1;
                if (SW_TAG_SECTION(tag) == SW_TAG_SPMESS) crawl = 1;
                if (SW_TAG_SECTION(tag) == SW_TAG_HISCORE && (tag & 0x3ff) < 0x3fe) hisc = 1;
                if (SW_TAG_SECTION(tag) == SW_TAG_MESS && (tag & 0x3ff) >= INS_ITEM[0] && (tag & 0x3ff) <= SW_MS_FLZ &&
                    (tag & 0x3ff) > ins_max) ins_max = tag & 0x3ff;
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
                /* ein Kreis der Explosion, der wegbleibt; die Routine endet mit SCAL VGSCAL und
                 * CNTR (Vektor-ROM 3B46), das muss auch ohne sie geschehen */
                s.bin = (SW_VGSCAL >> 8) & 7; s.lin = SW_VGSCAL & 0xff;
                s.x = s.y = 0;
                continue;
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
            continue;
        default:    /* JMPL */
            pc = (w & 0x1fff) << 1;
            continue;
        }
        int32_t sdx = scaled(&s, dx), sdy = scaled(&s, dy);
        if (s_entry && s_sec == SW_TAG_ALPHABET && depth) { sdx = sdx * ENTRY_G >> 8; sdy = sdy * ENTRY_G >> 8; }
        int32_t nx = s.x + sdx, ny = s.y + sdy;
        if (s_entry && s_sec == SW_TAG_HISCORE && s.color != 7) zz = 0;   /* nur die Zeile des Spielers (weiss) */
        /* Farbe 0 ist auf dem Farbmonitor des Automaten schwarz, also unsichtbar: so zeichnet das
         * Spiel zerstoerte Bunker und Turmspitzen weiter (gdview, VGCOFF). Graben einfach: an
         * Wandpaneelen und Geschuetzen (nicht den Kraftfeldern) faellt weg, was kuerzer als
         * TRENCH_MIN ist, das Innenleben ferner Paneele. */
        if (zz && !hidden && s.color) {
            int keep = 1;
            if (s_trench_simple && s_sec == SW_TAG_PANEL && (s_key >> 1) != 1) {
                const int32_t ax = nx > s.x ? nx - s.x : s.x - nx, ay = ny > s.y ? ny - s.y : s.y - ny;
                if (ax < TRENCH_MIN && ay < TRENCH_MIN) { keep = 0; vx_rstats.skipped++; }
            }
            if (keep) stroke(s.x, s.y, nx, ny, bright_of(s_zz_flat ? 7 : zz, s.lum));
        }
        s.x = nx;
        s.y = ny;
    }
done:
    s_sec = SW_TAG_NONE;
    s_bt_cur = 0;
    if (s_short && phase_banner()) crawl_draw(m);
    if (vx_set.shield == VX_SHIELD_BARS && !hidden_hud_phase()) shield_bars(m);
    sb_flush();
    bt_finish();
    s_hiscore_seen = hisc;
    s_ins_max = phase_ins() ? ins_max : 0;
    /* Lauftext: ab seinem ersten Bild zaehlt das Ausblenden des Logos. */
    s_crawl_seen = crawl && phase_banner();
    if (s_crawl_seen) { if (s_logo_t < LOGO_FADE) s_logo_t++; }
    else s_logo_t = 0;
    s_dim = 256;
}

/* ── Text in der Schrift des Automaten (Menue) ───────────────────────────── */
/* VGMSGA (Vektor-ROM 0x3002): Tabelle von JSRL-Woertern, 0 Leerzeichen, 2..0x14
 * Ziffern, 0x16.. Buchstaben, 0x4A Apostroph, 0x4C Komma, 0x4E Punkt, 0x50 Doppel-
 * punkt, 0x58 Bindestrich (TCMES MESOUT, sw/game/mess.c). Hoehe einer Ziffer: GLYPH_H
 * rohe Einheiten, Vorschub GLYPH_ADV (beide beim Start aus dem ROM gemessen). */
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
    /* Groesse der Schrift: die Ziffer 0 (Hoehe) und ihr Vorschub. */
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
/* Messhilfe am PC: Striche je Tag im letzten Bild (SW_TAGDUMP=bild, main.c). */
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
/* Messhilfe am PC: was im Routinen-Cache liegt (SW_RCDUMP=1, main.c). */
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

/* Die Phase des Spiels, in der das letzte Bild gezeichnet wurde (Diagnose, plat.c). */
uint8_t vx_render_phase(void) { return s_phase; }
