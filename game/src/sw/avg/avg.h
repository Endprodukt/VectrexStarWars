/* avg.h - what the game core needs from the vector generator (Vectrex port).
 *
 * In the original project (Star Wars Enhanced, src/avg/avg.h) this is the whole
 * AVG interpreter with floating-point lines for the Pi. The Vectrex port draws
 * the display list with its own integer interpreter (src/vx/render.c); of the old
 * header only the note per VG word (sw_machine.vgnote) and the drawing time of the
 * arcade machine remain (for steady_frames = 0, pace like the 6809).
 *
 * Instruction set (WSVGMC.MAC, 16-bit words, big-endian):
 *   000 VCTR  two words: DY (13 bits), then ZZ<<13 | DX (13 bits)
 *   001 HALT
 *   010 SVEC  one word: DY/2 in bits 12-8, ZZ in 7-5, DX/2 in 4-0
 *   011 COLOR (bit 12 = 0: colour 10-8, FUZZ 11, intensity 7-0) / SCAL (bit 12 = 1)
 *   100 CNTR  101 JSRL  110 RTSL  111 JMPL
 */
#ifndef SWE_AVG_H
#define SWE_AVG_H

#include <stdint.h>

#define SW_AVG_SPACE_SIZE 0x4000   /* VG address space: RAM 0000-2FFF, ROM 3000-3FFF */

/* A note next to a word of VG RAM (sw_machine.vgnote). The Vectrex port only keeps
 * it in a single entry (SW_NO_VGNOTES), the game's routines write it unchanged. */
typedef struct sw_avg_note {
    uint16_t w;
    uint16_t inst;
    uint8_t  pt;
    uint8_t  model;
    uint8_t  d3;
    uint8_t  unused;
    int16_t  v[3];
} sw_avg_note;

/* How long the board draws the list from byte address start, in cycles of the
 * 12.096 MHz master clock (after MAME's avgdvg.cpp, BSD-3-Clause, Mathis
 * Rosenhauer). Only for steady_frames = 0. */
uint32_t sw_avg_cycles(const uint8_t *vgram, const uint8_t *vrom, uint16_t start);

#endif
