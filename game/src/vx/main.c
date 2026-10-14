/* main.c - Star Wars auf dem Vectrex: die Hauptschleife.
 *
 * Je Bild des Vectrex (50 Hz):
 *   1. Knoepfe und Knueppel lesen (zwischen den Bildern, wie das SDK es verlangt);
 *   2. so viele 246-Hz-Interrupts des Spiels laufen lassen, wie seit dem letzten Bild
 *      Echtzeit vergangen ist (Haupttakt 12,096 MHz, 49152 Takte je Interrupt); der
 *      Interrupt ruft die Hauptschleife des Spiels, die im festen Takt ihrer Phase
 *      eine Runde rechnet (steady_frames, sw/game/pace.c) und eine neue
 *      Displayliste schreibt;
 *   3. die Displayliste zeichnen (render.c), die gerade gezeigt wird;
 *   4. v_WaitRecal: das SDK gibt die Kommandoliste an Kern 1, der sie ausgibt,
 *      waehrend Kern 0 hier das naechste Bild rechnet.
 * Das Bild des Vectrex wird damit 50-mal je Sekunde neu gezeichnet, auch wenn das
 * Spiel nur 13 bis 20 Runden je Sekunde rechnet: kein Flackern, solange die Liste ins
 * Budget passt (render.c, Einstellung budget).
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
static sw_sndboard s_snd;          /* die Soundplatine: Soundprogramm in C, POKEYs, Sprachchip */
static int s_audio;                /* 1: es gibt einen Ausgang */

/* sw_machine.sound_wait: das Spiel wartet, bis die Platine ein Byte genommen hat. */
static void on_sound_wait(void *u, int cycles)
{
    (void)u;
    sw_sndboard_run(&s_snd, cycles);
}

/* Den Ton dieses Bildes an den Ausgang (die Platine lief mit den Interrupts mit). */
static void audio_frame(void)
{
    int16_t buf[256];
    /* SOUND OFF haelt die Platine an (spart Rechenzeit auf Kern 0); das Spiel schickt seine
     * Anforderungen dann ins Leere, wie ohne Soundplatine. */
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
    /* was der Ausgang nicht wollte, ist zu alt: nicht aufstauen */
    while (sw_sndboard_avail(&s_snd) > SW_SOUND_RING / 2) sw_sndboard_read(&s_snd, buf, 256);
}

#define CYCLES_PER_MS 12096u     /* Haupttakt des Automaten je Millisekunde */
#define MAX_CATCHUP_MS 250u      /* mehr Rueckstand (Kartenzugriff, Menue) wird verworfen, nicht nachgeholt */

static uint32_t s_last_ms, s_acc;

/* Die ROMs fehlen: das sagen, mit dem, was fehlt (die Schrift des Automaten gibt es
 * dann nicht, also die von libvpy). */
static void rom_error(const char *msg)
{
    for (;;) {
        vpy_set_text_size(6);
        vpy_print_text(-110, 60, "STAR WARS");
        vpy_print_text(-110, 30, "ROMS NOT FOUND");
        /* in Zeilen zu 18 Zeichen */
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

/* Attract-Modus (Banner bis Highscores): niemand spielt, der Knueppel darf lernen. */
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

/* Muenzen gibt es keine: COIN VALUE steht immer auf FREE PLAY (Option 0, Wert 0).
 * Gesetzt, sobald das Spiel sein NOVRAM gelesen hat (EEINIT im ersten Bild; vorher
 * ueberschriebe es den Wert). */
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
    s_m.yoke_exact = 1;                      /* wie yoke_autocenter im Enhanced-Build */
    s_m.steady = (uint8_t)vx_set.pace;
    sw_sndboard_init(&s_snd, &s_m);
    sw_reset(&s_m);
    s_m.sound_board = 1;
    s_m.sound_wait = on_sound_wait;
    s_audio = vx_audio_init();

    s_last_ms = vx_now_ms();
    uint32_t hz = (uint32_t)vx_set.hz, slow = 0;
    for (;;) {
        /* Menue: im Attract mit Knopf 1 (der dort dann kein Spiel startet; das tun 2 bis 4),
         * jederzeit mit 3+4 zusammen (Vorgabe des Besitzers 2026-10-14). */
        const int attract = in_attract(&s_m) && !vx_menu_active();
        vx_input_frame(attract, attract ? 0x0e : 0x0f);
        if (!vx_menu_active() && (vx_input_menu_combo() || (attract && (vx_in.pressed & 1)))) vx_menu_open(&s_m);

        if (vx_menu_active()) {
            vx_menu_frame(&s_m);
            if (!vx_menu_active()) vx_input_hold();   /* der schliessende Knopf startet kein Spiel */
            s_last_ms = vx_now_ms();          /* das Spiel steht, solange das Menue offen ist */
            if ((uint32_t)vx_set.hz != hz) { hz = (uint32_t)vx_set.hz; v_setRefresh(vx_set.hz); }
        } else {
            run_time(vx_now_ms());
            vx_render_frame(&s_m);
            audio_frame();
        }

        keep_free_play();
        /* Schreiben auf die Karte nur, wenn niemand spielt (das Bild steht dabei kurz). */
        if (++slow >= 50) {
            slow = 0;
            if (in_attract(&s_m) && !vx_menu_active()) {
                vx_nvram_save_if_changed(&s_m);
                if (vx_input_cal_dirty()) vx_settings_save();
            }
        }
#ifdef SW_HOST
        {   /* Messhilfen am PC (host/host_plat.c): Phase des Bildes, Striche je Tag */
            extern void vx_host_frame(const sw_machine *m, int menu);
            vx_host_frame(&s_m, vx_menu_active());
        }
#endif
        vpy_flush();
        v_WaitRecal();
    }
    return 0;
}
