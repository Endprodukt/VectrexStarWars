/* plat.c - SD-Karte, Zeit und PSRAM auf der UVMC2. Am PC stellt host/host_plat.c
 * dieselben Funktionen ueber stdio bereit. */
#include "vx.h"

#include <vectrex/vectrexInterface.h>

#include "uvm2_bus.h"
#include "uvm2_draw.h"
#include "uvm2_jack.h"
#include "uvm2_psram.h"
#include "uvm2_sd.h"

extern int uvm2_psram_ready;   /* uvm2_pico_main.c: 1 = das PSRAM antwortete */

/* v_millis gibt es auf der .um2 nicht; TIMER0 zaehlt Mikrosekunden (laeuft nach
 * 71 Minuten ueber, darum die Millisekunden selbst fortgezaehlt). */
uint32_t vx_now_ms(void)
{
    static uint32_t last_us, ms, rest_us;
    uint32_t now = uvm2_now_us();
    rest_us += now - last_us;
    last_us = now;
    ms += rest_us / 1000u;
    rest_us %= 1000u;
    return ms;
}

uint32_t vx_file_read(const char *path, uint8_t *dst, uint32_t max)
{
    /* uvm2_sd_read_from: weniger als max ist kein Fehler (eine NOVRAM-Datei hat
     * genau 256 Byte, die Einstellungen sind kuerzer als der Puffer). */
    return uvm2_sd_read_from(path, dst, max, 0);
}

int vx_file_write(const char *path, const uint8_t *src, uint32_t n)
{
    return uvm2_sd_write(path, src, n);
}

/* Die ROM-Zips werden nur beim Start gelesen: ins PSRAM, ueber den UNGECACHTEN
 * Alias (uvm2_romzip.c: ueber das normale Fenster geschrieben kommen die Daten
 * verfaelscht zurueck). 6 MB hinein, fern der Kommandoliste (0) und des Kit-Romsets
 * (4 MB). Ohne PSRAM: NULL, der ROM-Lader meldet das. */
uint8_t *vx_big_buffer(uint32_t bytes)
{
    if (uvm2_psram_ready != 1 || bytes > 0x100000u) return 0;
    return (uint8_t *)(uintptr_t)(UVM2_PSRAM_NO_CACHE + 0x600000u);
}

uint32_t vx_list_cycles(void) { return uvm2_list_cycles(); }

uint32_t vx_list_room(void) { return uvm2_list_room(); }

/* Zwei Zeilen des Spiels im Diagnose-HUD des Kits (Knoepfe 1+4 zwei Sekunden halten,
 * uvm2_hud.c): S Striche je Bild, B weggelassene Tags (Budget), L Bilder mit voller
 * Liste, P Phase des Spiels. Das SDK zeigt darueber Bildrate und Buszyklen (F, C). */
extern uint32_t vx_budget_dropped;
uint8_t vx_render_phase(void);

static char *put_u(char *p, uint32_t v)
{
    char t[10];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 10);
    while (n) *p++ = t[--n];
    return p;
}

void uvm2_hud_game(uint32_t frames, uint32_t us, char lines[2][32])
{
    (void)frames; (void)us;
    char *p = lines[0];
    *p++ = 'S'; p = put_u(p, vx_rstats.strokes);
    *p++ = ' '; *p++ = 'B'; p = put_u(p, vx_budget_dropped);
    *p++ = ' '; *p++ = 'L'; p = put_u(p, vx_rstats.list_full);
    *p = 0;
    p = lines[1];
    static const char HEX[] = "0123456789ABCDEF";
    const uint8_t ph = vx_render_phase();
    *p++ = 'P'; *p++ = HEX[ph >> 4]; *p++ = HEX[ph & 15];
    *p = 0;
}

/* Der Ton: die Buchse der UVMC2 (PT8211, 32 kHz, uvm2_jack.h); sie belastet das Bild nicht.
 * Ohne Buchse (andere Cartridge) gibt es keinen Ton. Beide Kanaele bekommen dasselbe. */
int vx_audio_init(void) { return uvm2_jack_init(); }
int vx_audio_space(void) { return uvm2_jack_space(); }
void vx_audio_write(const int16_t *s, int n) { uvm2_jack_write(s, n); }
