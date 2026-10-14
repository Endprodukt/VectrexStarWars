/* avg.h - was der Spielkern vom Vektorgenerator braucht (Vectrex-Port).
 *
 * Im Original-Projekt (Star Wars Enhanced, src/avg/avg.h) steht hier der ganze
 * AVG-Interpreter mit Gleitkomma-Linien fuer den Pi. Der Vectrex-Port zeichnet
 * die Displayliste mit einem eigenen, ganzzahligen Interpreter (src/vx/render.c);
 * vom alten Kopf bleiben nur die Notiz je VG-Wort (sw_machine.vgnote) und die
 * Zeichenzeit des Automaten (fuer steady_frames = 0, Tempo wie der 6809).
 *
 * Befehlssatz (WSVGMC.MAC, 16-Bit-Woerter, big-endian):
 *   000 VCTR  zwei Woerter: DY (13 Bit), dann ZZ<<13 | DX (13 Bit)
 *   001 HALT
 *   010 SVEC  ein Wort: DY/2 in Bit 12-8, ZZ in 7-5, DX/2 in 4-0
 *   011 COLOR (Bit 12 = 0: Farbe 10-8, FUZZ 11, Intensitaet 7-0) / SCAL (Bit 12 = 1)
 *   100 CNTR  101 JSRL  110 RTSL  111 JMPL
 */
#ifndef SWE_AVG_H
#define SWE_AVG_H

#include <stdint.h>

#define SW_AVG_SPACE_SIZE 0x4000   /* VG-Adressraum: RAM 0000-2FFF, ROM 3000-3FFF */

/* Eine Notiz neben einem Wort des VG-RAM (sw_machine.vgnote). Der Vectrex-Port
 * fuehrt sie nur noch in einem Eintrag mit (SW_NO_VGNOTES), die Routinen des
 * Spiels schreiben sie unveraendert. */
typedef struct sw_avg_note {
    uint16_t w;
    uint16_t inst;
    uint8_t  pt;
    uint8_t  model;
    uint8_t  d3;
    uint8_t  unused;
    int16_t  v[3];
} sw_avg_note;

/* Wie lange die Platine an der Liste ab Byteadresse start zeichnet, in Takten
 * der 12,096-MHz-Haupttaktes (nach MAMEs avgdvg.cpp, BSD-3-Clause, Mathis
 * Rosenhauer). Nur fuer steady_frames = 0. */
uint32_t sw_avg_cycles(const uint8_t *vgram, const uint8_t *vrom, uint16_t start);

#endif
