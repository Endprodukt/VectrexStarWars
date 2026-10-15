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
/* (Vectrex port: from Star Wars Enhanced src/rom/romset.h, structure reduced.) */
#ifndef SWE_ROMSET_H
#define SWE_ROMSET_H

#include <stdint.h>

/* VECTREX PORT: the UVMC2 image lies entirely in SRAM (about 500 KB for code and
 * data). The Pi port held the whole address space of the main CPU from 0 (72 KB, of
 * which 24 KB unused below 0x6000), plus sound ROMs and PROMs. Here only what the
 * game program in C reads: program ROM from 0x6000 (page 1 of ROM 0 at 0x10000)
 * and the vector ROM, plus the two sound ROMs (sound program in C, speech). Access
 * through SW_ROMB, never through main[] directly. Loading: src/vx/romload.c (CRC as
 * in the Pi port). */
#define SW_ROM_BASE 0x6000u
typedef struct sw_romset {
    uint8_t main[0x12000 - SW_ROM_BASE]; /* 6000-FFFF; 0x10000-0x11FFF = ROM 0 page 1 */
    uint8_t vrom[0x1000];    /* vector ROM, at 0x3000 in the main space */
    uint8_t sound[0x4000];   /* (Vectrex port) sound ROMs 107 and 208: 4000-7FFF of the sound CPU, mirrored at C000 */
    uint32_t found;          /* bit per entry of the ROM table */
} sw_romset;

/* A byte of the program ROM by address (0x6000..0x11FFF). */
#define SW_ROMB(rs, a) ((rs)->main[(uint32_t)(a) - SW_ROM_BASE])

#endif
