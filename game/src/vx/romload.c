/* romload.c - the arcade ROMs from the owner's MAME set on the SD card.
 *
 * Searched are roms/starwars1.zip, roms/starwars.zip and roms/starwar1.zip (in
 * that order, until everything is there). Every file is recognised by CRC and size,
 * as in the Pi port (Star Wars Enhanced src/rom/romset.c): names and the split
 * across zips do not matter, a merged MAME set (starwars.zip with
 * starwars1/136021.114.1f inside) works as well as a split one.
 *
 * Needed are the program ROMs, the vector ROM and the sound ROMs (tables, music,
 * speech data of the sound program in C): the game runs in C, the Math Box is
 * C code from the published microcode.
 * Unpacking uses junzip/puff from the kit (third_party/aae), from memory.
 */
#include "vx.h"

#include <string.h>

#include "junzip.h"

enum dest { D_MAIN0, D_MAIN, D_VROM, D_SOUND };

typedef struct rom_entry {
    const char *name;     /* MAME's name, only for messages */
    uint32_t    crc;
    uint32_t    size;
    enum dest   dest;
    uint32_t    offset;
} rom_entry;

/* MAME "starwars1" (src/mame/atari/starwars.cpp), the program ROMs of 22 June
 * 1983, against which the C port is verified frame by frame. */
static const rom_entry ROMS[] = {
    { "136021-114.1F",  0xe75ff867, 0x4000, D_MAIN0, 0x6000 },
    { "136021.102.1HJ", 0xf725e344, 0x2000, D_MAIN,  0x8000 },
    { "136021.203.1JK", 0xf6da0a00, 0x2000, D_MAIN,  0xa000 },
    { "136021.104.1KL", 0x7e406703, 0x2000, D_MAIN,  0xc000 },
    { "136021.206.1M",  0xc7e51237, 0x2000, D_MAIN,  0xe000 },
    { "136021-105.1L",  0x538e7d2f, 0x1000, D_VROM,  0x0000 },
    { "136021-107.1JK", 0xdbf3aea2, 0x2000, D_SOUND, 0x0000 },
    { "136021-208.1H",  0xe38070a8, 0x2000, D_SOUND, 0x2000 },
};
#define NROMS ((int)(sizeof ROMS / sizeof ROMS[0]))
#define ALL_FOUND ((1u << NROMS) - 1u)

static const char *const ZIPS[] = { "roms/starwars1.zip", "roms/starwars.zip", "roms/starwar1.zip" };
#define ZIP_MAX 0x40000u     /* 256 KB: a merged MAME set is about 60 KB */

/* ── a zip in memory as a JZFile ─────────────────────────────────────────── */
typedef struct memzip {
    JZFile         h;
    const uint8_t *base;
    size_t         len, pos;
} memzip;

static size_t mz_read(JZFile *f, void *buf, size_t n)
{
    memzip *z = (memzip *)f;
    if (z->pos >= z->len) return 0;
    if (n > z->len - z->pos) n = z->len - z->pos;
    memcpy(buf, z->base + z->pos, n);
    z->pos += n;
    return n;
}
static size_t mz_tell(JZFile *f) { return ((memzip *)f)->pos; }
static int mz_seek(JZFile *f, size_t off, int whence)
{
    memzip *z = (memzip *)f;
    size_t p = whence == 0 ? off : whence == 1 ? z->pos + off : z->len - off;   /* SEEK_SET/CUR/END */
    if (p > z->len) return -1;
    z->pos = p;
    return 0;
}
static int  mz_error(JZFile *f) { (void)f; return 0; }
static void mz_close(JZFile *f) { (void)f; }
static const unsigned char *mz_direct(JZFile *f, unsigned long n)
{
    memzip *z = (memzip *)f;
    if (z->pos + n > z->len) return 0;
    const unsigned char *p = z->base + z->pos;
    z->pos += n;
    return p;
}

static uint32_t crc32_of(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xffffffffu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

/* A found file to its place. */
static void place(sw_romset *rs, int i, const uint8_t *data)
{
    const rom_entry *e = &ROMS[i];
    switch (e->dest) {
    case D_MAIN0:   /* 16 KB: page 0 at 0x6000, page 1 bank-switched at 0x10000 */
        memcpy(&SW_ROMB(rs, 0x6000), data, 0x2000);
        memcpy(&SW_ROMB(rs, 0x10000), data + 0x2000, 0x2000);
        break;
    case D_MAIN:
        memcpy(&SW_ROMB(rs, e->offset), data, e->size);
        break;
    case D_VROM:
        memcpy(rs->vrom, data, e->size);
        break;
    case D_SOUND:
        memcpy(rs->sound + e->offset, data, e->size);
        break;
    }
    rs->found |= 1u << i;
}

typedef struct scan {
    sw_romset *rs;
    int        want[16];     /* per directory entry: which ROM, -1 none */
    uint32_t   offset[16];
    int        n;
} scan;

static int on_entry(JZFile *zip, int idx, JZFileHeader *h, char *name, void *user)
{
    scan *s = (scan *)user;
    (void)zip; (void)idx; (void)name;
    for (int i = 0; i < NROMS && s->n < 16; i++) {
        if (ROMS[i].crc == h->crc32 && ROMS[i].size == h->uncompressedSize && !(s->rs->found & (1u << i))) {
            s->want[s->n] = i;
            s->offset[s->n] = h->offset;
            s->n++;
            break;
        }
    }
    return 1;   /* continue */
}

#define FILE_MAX 0x4000u   /* one unpacked file (the largest has 16 KB); lies behind the zip in the same buffer */

static void scan_zip(sw_romset *rs, const uint8_t *zipdata, uint32_t len, uint8_t *s_file)
{
    memzip z;
    memset(&z, 0, sizeof z);
    z.h.read = mz_read; z.h.tell = mz_tell; z.h.seek = mz_seek;
    z.h.error = mz_error; z.h.close = mz_close; z.h.direct = mz_direct;
    z.base = zipdata;
    z.len = len;

    JZEndRecord end;
    if (jzReadEndRecord(&z.h, &end) != Z_OK) return;
    scan s;
    memset(&s, 0, sizeof s);
    s.rs = rs;
    jzReadCentralDirectory(&z.h, &end, on_entry, &s);
    for (int k = 0; k < s.n; k++) {
        JZFileHeader lh;
        char lname[128];
        if (z.h.seek(&z.h, s.offset[k], 0)) continue;
        if (jzReadLocalFileHeader(&z.h, &lh, lname, sizeof lname) != Z_OK) continue;
        if (lh.uncompressedSize > FILE_MAX) continue;
        if (jzReadData(&z.h, &lh, s_file) != Z_OK) continue;
        const rom_entry *e = &ROMS[s.want[k]];
        if (crc32_of(s_file, lh.uncompressedSize) != e->crc) continue;   /* unpacked, but wrong */
        place(rs, s.want[k], s_file);
    }
}

int vx_rom_load(sw_romset *rs, char *msg, int msgsize)
{
    memset(rs, 0, sizeof *rs);
    uint8_t *buf = vx_big_buffer(ZIP_MAX + FILE_MAX);
    if (!buf) {
        strncpy(msg, "NO PSRAM FOR THE ROM ZIP", (size_t)msgsize);
        return -1;
    }
    int read_any = 0;
    for (unsigned z = 0; z < sizeof ZIPS / sizeof ZIPS[0] && rs->found != ALL_FOUND; z++) {
        uint32_t n = vx_file_read(ZIPS[z], buf, ZIP_MAX);
        if (!n) continue;
        read_any = 1;
        scan_zip(rs, buf, n, buf + ZIP_MAX);
    }
    if (rs->found == ALL_FOUND) { msg[0] = 0; return 0; }
    /* What is missing, by name: an incomplete set and a missing one are fixed
     * differently. */
    int p = 0;
    const char *head = read_any ? "MISSING " : "NO ROMS/STARWARS.ZIP ";
    for (const char *c = head; *c && p < msgsize - 1; c++) msg[p++] = *c;
    if (read_any) {
        for (int i = 0; i < NROMS; i++) {
            if (rs->found & (1u << i)) continue;
            for (const char *c = ROMS[i].name; *c && p < msgsize - 2; c++) msg[p++] = *c;
            if (p < msgsize - 2) msg[p++] = ' ';
        }
    }
    msg[p] = 0;
    return -1;
}
