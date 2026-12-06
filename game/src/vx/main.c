/* main.c - Star Wars on the Vectrex: the main loop.
 *
 * Per Vectrex frame (50 Hz):
 *   1. read buttons and stick (between frames, as the SDK requires);
 *   2. run as many of the game's 246 Hz interrupts as real time has passed since
 *      the last frame (master clock 12.096 MHz, 49152 cycles per interrupt); the
 *      interrupt calls the game's main loop, which computes one round at the fixed
 *      pace of its phase (steady_frames, sw/game/pace.c) and writes a new display list;
 *   3. draw the display list currently being shown (render.c);
 *   4. v_WaitRecal: the SDK hands the command list to core 1, which outputs it
 *      while core 0 computes the next frame here.
 * The Vectrex picture is thus redrawn 50 times per second even though the game only
 * computes 13 to 20 rounds per second: no flicker as long as the list fits the
 * budget (render.c, setting budget).
 */
#include "vx.h"

#include <string.h>
#include <vectrex/vectrexInterface.h>
#include <vpy.h>

#include "game/game.h"
#include "sound/sndboard.h"

int vx_input_cal_dirty(void);

static sw_romset  s_rom;
static sw_machine s_m;
static sw_sndboard s_snd;          /* the sound board: sound program in C, POKEYs, speech chip */
static int s_audio;                /* 1: there is an output */

/* sw_machine.sound_wait: the game waits until the board has taken a byte. */
static void on_sound_wait(void *u, int cycles)
{
    (void)u;
    sw_sndboard_run(&s_snd, cycles);
}

/* This frame's sound to the output (the board ran along with the interrupts). */
static void audio_frame(void)
{
    int16_t buf[256];
    /* SOUND OFF halts the board (saves CPU time on core 0); the game then sends its
     * requests into the void, as without a sound board. */
    s_snd.volume = vx_set.volume;
    s_m.sound_board = vx_set.sound != 0;
    int space = s_audio ? vx_audio_space() : 0;
    for (;;) {
        int n = sw_sndboard_avail(&s_snd);
        if (!s_audio) { while (n > 0) n -= sw_sndboard_read(&s_snd, buf, n > 256 ? 256 : n); return; }
        if (n <= 0 || space <= 0) break;
        if (n > space) n = space;
        if (n > 256) n = 256;
        n = sw_sndboard_read(&s_snd, buf, n);
        vx_audio_write(buf, n);
        space -= n;
    }
    /* what the output did not want is too old: do not let it pile up */
    while (sw_sndboard_avail(&s_snd) > SW_SOUND_RING / 2) sw_sndboard_read(&s_snd, buf, 256);
}

#define CYCLES_PER_MS 12096u     /* arcade master clock per millisecond */
#define MAX_CATCHUP_MS 250u      /* more backlog than this (card access, menu) is dropped, not caught up */

static uint32_t s_last_ms, s_acc;

/* The ROMs are missing: say so, with what is missing (the arcade font is not available
 * then, so use the libvpy one). */
static void rom_error(const char *msg)
{
    for (;;) {
        vpy_set_text_size(6);
        vpy_print_text(-110, 60, "STAR WARS");
        vpy_print_text(-110, 30, "ROMS NOT FOUND");
        /* in lines of 18 characters */
        char line[19];
        int y = 0;
        const char *p = msg;
        while (*p && y > -110) {
            int n = 0;
            while (*p && n < 18) line[n++] = *p++;
            line[n] = 0;
            vpy_print_text(-110, y, line);
            y -= 18;
        }
        vpy_wait_recal();
    }
}

/* Entering initials: phases ENT and ENT+1 (0F/10) while UPDFLG points at the initials. */
static int in_entry(const sw_machine *m)
{
    const uint8_t ph = RAM8((sw_machine *)m, SW_PHASE);
    return (ph == SW_PHSENT || ph == SW_PHSENT + 1) && !(RAM8((sw_machine *)m, SW_UPDFLG) & 0x80);
}

/* Attract mode (banner through high scores): nobody is playing, the stick may learn. */
static int in_attract(const sw_machine *m)
{
    uint8_t ph = RAM8((sw_machine *)m, SW_PHASE);
    return ph >= SW_PHSBNR && ph <= SW_PHSHIS + 1;
}

static void run_time(uint32_t now)
{
    uint32_t dt = now - s_last_ms;
    s_last_ms = now;
    if (dt > MAX_CATCHUP_MS) dt = MAX_CATCHUP_MS;
    s_acc += dt * CYCLES_PER_MS;
    while (s_acc >= SW_IRQ_CYCLES) {
        s_acc -= SW_IRQ_CYCLES;
        vx_input_to_machine(&s_m);
        sw_irq(&s_m);
        sw_main_poll(&s_m);
        if (s_m.sound_board) sw_sndboard_run(&s_snd, SW_SND_CYCLES_PER_IRQ);
    }
}

/* There are no coins: COIN VALUE is always FREE PLAY (option 0, value 0).
 * Set once the game has read its NOVRAM (EEINIT in the first frame; before that
 * it would overwrite the value). */
static void keep_free_play(void)
{
    int max;
    if (s_m.frames > 2 && sw_option_get(&s_m, 0, &max) != 0) sw_option_set(&s_m, 0, 0);
}

int main(void)
{
    vectrexinit(1);
    v_init();
    vx_settings_defaults(&vx_set);
    vx_settings_load();
#ifdef SW_HOST
    { extern void vx_host_overrides(void); vx_host_overrides(); }
#endif
    v_setRefresh(vx_set.hz);
    vx_input_init();

    static char msg[96];
    if (vx_rom_load(&s_rom, msg, sizeof msg) != 0) rom_error(msg);
    vx_render_init(&s_rom);

    sw_machine_init(&s_m, &s_rom);
    vx_nvram_load(&s_m);
    s_m.yoke_exact = 1;                      /* like yoke_autocenter in the Enhanced build */
    s_m.steady = (uint8_t)vx_set.pace;
    s_m.hit_fudge = vx_set.hitbox ? SW_HIT_FUDGE : 0;
    sw_sndboard_init(&s_snd, &s_m);
    sw_reset(&s_m);
    s_m.sound_board = 1;
    s_m.sound_wait = on_sound_wait;
    s_audio = vx_audio_init();

    s_last_ms = vx_now_ms();
    uint32_t hz = (uint32_t)vx_set.hz, slow = 0;
    for (;;) {
        /* Menu: in attract mode with button 1 (which then does not start a game; 2 to 4 do),
         * at any time with 3+4 together (owner's requirement 2026-10-14). */
        const int attract = in_attract(&s_m) && !vx_menu_active();
        vx_input_steer(vx_set.entry_steer && in_entry(&s_m) && !vx_menu_active());
        vx_input_frame(attract, attract ? 0x0e : 0x0f);
        if (!vx_menu_active() && (vx_input_menu_combo() || (attract && (vx_in.pressed & 1)))) vx_menu_open(&s_m);

        if (vx_menu_active()) {
            vx_menu_frame(&s_m);
            if (!vx_menu_active()) vx_input_hold();   /* the closing button does not start a game */
            s_last_ms = vx_now_ms();          /* the game stands still while the menu is open */
            if ((uint32_t)vx_set.hz != hz) { hz = (uint32_t)vx_set.hz; v_setRefresh(vx_set.hz); }
        } else {
            run_time(vx_now_ms());
            vx_render_frame(&s_m);
            audio_frame();
        }

        keep_free_play();
        /* Writing to the card only while nobody plays (the picture stalls briefly). */
        if (++slow >= 50) {
            slow = 0;
            if (in_attract(&s_m) && !vx_menu_active()) {
                vx_nvram_save_if_changed(&s_m);
                if (vx_input_cal_dirty()) vx_settings_save();
            }
        }
#ifdef SW_HOST
        {   /* measurement aids on the PC (host/host_plat.c): phase of the frame, strokes per tag */
            extern void vx_host_frame(const sw_machine *m, int menu);
            vx_host_frame(&s_m, vx_menu_active());
        }
#endif
        vpy_flush();
        v_WaitRecal();
    }
    return 0;
}
