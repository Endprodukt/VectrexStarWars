/* plat.c - SD-Karte, Zeit und PSRAM auf der UVMC2. Am PC stellt host/host_plat.c
 * dieselben Funktionen ueber stdio bereit. */
#include "vx.h"

#include <vectrex/vectrexInterface.h>

#include "uvm2_bus.h"
#include "uvm2_draw.h"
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
