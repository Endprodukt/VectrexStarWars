/* romload.c - die ROMs des Automaten aus dem eigenen MAME-Satz auf der SD-Karte.
 *
 * Gesucht wird in roms/starwars1.zip, roms/starwars.zip und roms/starwar1.zip (in
 * dieser Reihenfolge, bis alles da ist). Erkannt wird jede Datei an CRC und Groesse,
 * wie im Pi-Port (Star Wars Enhanced src/rom/romset.c): Namen und Aufteilung auf die
 * Zips spielen keine Rolle, ein gemischter MAME-Satz (starwars.zip mit
 * starwars1/136021.114.1f darin) geht ebenso wie ein geteilter.
 *
 * Gebraucht werden die Programm-ROMs, das Vektor-ROM und die Sound-ROMs (Tabellen,
 * Musik, Sprachdaten des Soundprogramms in C): das Spiel laeuft in C, die Math Box ist
 * C-Code aus dem veroeffentlichten Mikrocode.
 * Entpackt wird mit junzip/puff aus dem Kit (third_party/aae), aus dem Speicher.
 */
#include "vx.h"

#include <string.h>

#include "junzip.h"

enum dest { D_MAIN0, D_MAIN, D_VROM, D_SOUND };

typedef struct rom_entry {
    const char *name;     /* MAMEs Name, nur fuer Meldungen */
    uint32_t    crc;
    uint32_t    size;
    enum dest   dest;
    uint32_t    offset;
} rom_entry;

/* MAME "starwars1" (src/mame/atari/starwars.cpp), die Programm-ROMs vom 22. Juni
 * 1983, gegen die der C-Port Frame fuer Frame geprueft ist. */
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
#define ZIP_MAX 0x40000u     /* 256 KB: ein gemischter MAME-Satz hat rund 60 KB */

/* ── ein Zip im Speicher als JZFile ─────────────────────────────────────── */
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

/* Eine gefundene Datei an ihren Platz. */
static void place(sw_romset *rs, int i, const uint8_t *data)
{
    const rom_entry *e = &ROMS[i];
    switch (e->dest) {
    case D_MAIN0:   /* 16 KB: Seite 0 bei 0x6000, Seite 1 umschaltbar bei 0x10000 */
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
    int        want[16];     /* je Eintrag des Verzeichnisses: welcher ROM, -1 keiner */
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
    return 1;   /* weiter */
}

#define FILE_MAX 0x4000u   /* eine entpackte Datei (die groesste hat 16 KB); liegt hinter dem Zip im selben Puffer */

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
        if (crc32_of(s_file, lh.uncompressedSize) != e->crc) continue;   /* entpackt, aber falsch */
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
    /* Was fehlt, mit Namen: ein unvollstaendiger Satz und ein fehlender werden
     * verschieden behoben. */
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
