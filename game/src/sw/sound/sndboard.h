/* sndboard.h - the Star Wars sound board.
 *
 * (Vectrex-Port: aus Star Wars Enhanced src/sound/sndboard.h. Nur das Soundprogramm in C
 * (sndprog.c), kein 6809-Kern, keine Aufnahmen; ganzzahlig; Abtastrate die der Buchse der
 * UVMC2 (32 kHz); die Sound-ROMs liegen in sw_romset.sound, 16 KB.)
 *
 * Around the program: a 6532 RIOT (RAM, timer, the ports to the speech chip), four POKEYs
 * and the TMS5220, and the two latches to the main board. Memory map and wiring as in
 * MAME's starwars.cpp. The board is run in step with the main CPU and makes samples at a
 * fixed rate into a ring; the platform takes them from there.
 */
#ifndef SWE_SNDBOARD_H
#define SWE_SNDBOARD_H

#include "core/machine.h"
#include "sound/pokey.h"
#include "sound/tms5220.h"

#define SW_SOUND_RATE 32000     /* UVM2_JACK_RATE */
#define SW_SOUND_RING 4096      /* samples: 128 ms */
#define SW_SND_CYCLES_PER_IRQ 6144  /* 1.512 MHz / 246.09 Hz: the board's clock between two interrupts of the main CPU */

typedef struct sw_sndboard {
    sw_machine *m;              /* the latches to the main board live there */
    uint8_t  ram[0x800];        /* 2000-27FF */

    /* the RIOT */
    uint8_t  riot_ram[0x80];
    uint8_t  dra, ddra, drb, ddrb;
    uint32_t timer;             /* CPU cycles until it runs out, then counts on */
    uint32_t timer_div;         /* 1, 8, 64, 1024 */
    uint8_t  timer_flag, timer_irq_enable;
    uint8_t  pa7_flag, pa7_irq_enable, pa7_edge_rising, pa7_last;
    uint32_t timer_sub;         /* cycles into the current count */
    int      timer_expired;     /* counting down from FF at one a cycle */

    pokey    pokeys[4];
    tms5220  tms;
    uint8_t  tms_bus;           /* what the CPU put on the speech chip's data bus */
    uint32_t tms_phase;         /* clock fraction to the next speech sample */
    int      tms_out;

    /* making samples */
    uint32_t sample_phase;      /* CPU cycles times the rate, to the next sample */
    uint32_t pending_ticks;     /* CPU cycles since the last sample */
    uint32_t pokey_sum;         /* POKEY output (0..60 each) times ticks since the last sample */
    uint32_t pokey_done;        /* of pending_ticks, how many the POKEYs have run */
    int32_t  last_pokey;        /* the POKEYs' last level, 1/65536 of full scale */
    int32_t  dc;                /* the standing part of the output, 1/65536 */
    int32_t  budget;            /* CPU cycles to run */
    int16_t  ring[SW_SOUND_RING];
    uint32_t ring_w, ring_r;
    int32_t  volume;            /* 0..256 */
    uint32_t overrun;           /* samples dropped because the ring was full (Messung) */

    int32_t  late_cycles;       /* how long after its first call of the speech driver a pass makes the second */
    int32_t  late;              /* CPU cycles until the pass of the main line ends (sw_sndprog_late), 0: it has */
} sw_sndboard;

void sw_sndboard_init(sw_sndboard *s, sw_machine *m);
void sw_sndboard_reset(sw_sndboard *s);

/* The board's bus, for the program in C. */
uint8_t sw_snd_rd(sw_sndboard *s, uint16_t a);
void    sw_snd_wr(sw_sndboard *s, uint16_t a, uint8_t v);

/* sndprog.c: the reset, a request waiting in the latch of the main board,
 * and the main line's pass every 4 ms. */
void sw_sndprog_init(sw_sndboard *s);
void sw_sndprog_command(sw_sndboard *s);
void sw_sndprog_tick(sw_sndboard *s);
void sw_sndprog_late(sw_sndboard *s);

/* Run the board for `cycles` of the 1.512 MHz clock. */
void sw_sndboard_run(sw_sndboard *s, int cycles);

/* Take up to n samples out of the ring (mono, 16 bit). Returns how many. */
int sw_sndboard_read(sw_sndboard *s, int16_t *out, int n);
/* Samples waiting in the ring. */
int sw_sndboard_avail(const sw_sndboard *s);

#endif
