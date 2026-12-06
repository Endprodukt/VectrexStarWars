/* plat.c - SD card, time and PSRAM on the UVMC2. On the PC host/host_plat.c
 * provides the same functions via stdio. */
#include "vx.h"

#include <vectrex/vectrexInterface.h>

#include "uvm2_bus.h"
#include "uvm2_config.h"
#include "uvm2_draw.h"
#include "uvm2_jack.h"
#include "uvm2_psram.h"
#include "uvm2_sd.h"

extern int uvm2_psram_ready;   /* uvm2_pico_main.c: 1 = the PSRAM answered */

/* v_millis does not exist on the .um2; TIMER0 counts microseconds (wraps after
 * 71 minutes, hence the milliseconds are accumulated here). */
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
    /* uvm2_sd_read_from: fewer than max is not an error (a NOVRAM file has exactly
     * 256 bytes, the settings are shorter than the buffer). */
    return uvm2_sd_read_from(path, dst, max, 0);
}

int vx_file_write(const char *path, const uint8_t *src, uint32_t n)
{
    return uvm2_sd_write(path, src, n);
}

/* The kit's calibration screen, from the menu (SCREEN, BEAM CALIBRATION): its own frame loop
 * until button 4, saves config/uvm2.cfg. `figure` (menu.c beam_pattern) is drawn for the fields
 * other than ZERO and the screen shape; ZERO shows the kit's own text with reference lines. */
void vx_beam_wizard(void (*figure)(void)) { uvm2_config_wizard_with(figure); }

/* The ROM zips are read only at start-up: into PSRAM, through the UNCACHED alias
 * (uvm2_romzip.c: written through the normal window the data comes back
 * corrupted). 6 MB in, away from the command list (0) and the kit's romset
 * (4 MB). Without PSRAM: NULL, the ROM loader reports it. */
uint8_t *vx_big_buffer(uint32_t bytes)
{
    if (uvm2_psram_ready != 1 || bytes > 0x100000u) return 0;
    return (uint8_t *)(uintptr_t)(UVM2_PSRAM_NO_CACHE + 0x600000u);
}

/* The console's window from the kit's calibration (uvm2_config.h; the wizard with buttons 2+3
 * at start-up sets WIN X / WIN Y / ASPECT by eye; before that 15500 square). */
void vx_console_window(int32_t *wx, int32_t *wy, int32_t *aspect_q8)
{
    *wx = uvm2_screen_win_x > 0 ? uvm2_screen_win_x : 15500;
    *wy = uvm2_screen_win_y > 0 ? uvm2_screen_win_y : 15500;
    *aspect_q8 = uvm2_screen_aspect_q8 > 0 ? uvm2_screen_aspect_q8 : 256;
}

uint32_t vx_list_cycles(void) { return uvm2_list_cycles(); }

uint32_t vx_list_room(void) { return uvm2_list_room(); }

/* Two lines of the game in the kit's diagnostic HUD (hold buttons 1+4 for two seconds,
 * uvm2_hud.c): S strokes per frame, B dropped tags (budget), L frames with a full
 * list, P phase of the game. Above it the SDK shows frame rate and bus cycles (F, C). */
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

/* Sound: the UVMC2 jack (PT8211, 32 kHz, uvm2_jack.h); it does not load the picture.
 * Without a jack (other cartridge) there is no sound. Both channels get the same. */
int vx_audio_init(void) { return uvm2_jack_init(); }
int vx_audio_space(void) { return uvm2_jack_space(); }
void vx_audio_write(const int16_t *s, int n) { uvm2_jack_write(s, n); }
