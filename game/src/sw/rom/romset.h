/* romset.h - the original ROMs, read from the owner's MAME ROM set.
 *
 * The game's data (vector ROM shapes and font, object tables, Death Star
 * surface, sound program and speech) stays in the ROMs and is read from
 * the cabinet's own set at start-up; none of it is part of this program.
 *
 * The target set is MAME's "starwars1" (Star Wars, Atari, set 2): its
 * program ROMs are exactly the 22-June-1983 release (SW3.DOC: 114, 102,
 * 203, 104, 206) that the historical source and its load map
 * (WSROOT.MAP) describe. MAME keeps the shared ROMs in the parent
 * "starwars.zip" and only 136021-114 in "starwars1.zip": give both.
 * Files are matched by CRC32, so names and zip layout do not matter. Older
 * sets work too (starwar1.zip, math box PROMs dumped with other upper
 * bits, no AVG state PROM).
 */
/* (Vectrex-Port: aus Star Wars Enhanced src/rom/romset.h, Struktur verkleinert.) */
#ifndef SWE_ROMSET_H
#define SWE_ROMSET_H

#include <stdint.h>

/* VECTREX-PORT: Das Image der UVMC2 liegt ganz im SRAM (rund 500 KB fuer Code und
 * Daten). Der Pi-Port hielt den ganzen Adressraum der Haupt-CPU ab 0 (72 KB, davon
 * 24 KB unbenutzt unter 0x6000), dazu Sound-ROMs und PROMs. Hier nur, was das
 * Spielprogramm in C liest: Programm-ROM ab 0x6000 (Seite 1 von ROM 0 bei 0x10000)
 * und das Vektor-ROM, dazu die beiden Sound-ROMs (Soundprogramm in C, Sprache). Zugriff ueber SW_ROMB, nie ueber main[] direkt. Laden:
 * src/vx/romload.c (CRC wie im Pi-Port). */
#define SW_ROM_BASE 0x6000u
typedef struct sw_romset {
    uint8_t main[0x12000 - SW_ROM_BASE]; /* 6000-FFFF; 0x10000-0x11FFF = ROM 0 page 1 */
    uint8_t vrom[0x1000];    /* vector ROM, at 0x3000 in the main space */
    uint8_t sound[0x4000];   /* (Vectrex-Port) sound ROMs 107 and 208: 4000-7FFF of the sound CPU, mirrored at C000 */
    uint32_t found;          /* bit per entry of the ROM table */
} sw_romset;

/* Ein Byte des Programm-ROMs nach Adresse (0x6000..0x11FFF). */
#define SW_ROMB(rs, a) ((rs)->main[(uint32_t)(a) - SW_ROM_BASE])

#endif
