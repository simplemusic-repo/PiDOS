/*
 * image.c -- new, empty disk images, partitioned and formatted (FAT), so that
 * DOS can use them at once. Only what is not zero or has to be zero is written;
 * the rest of the file keeps what the card had there.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "pidos.h"
#include "image.h"

#define SPT   63
#define HEADS 16
#define START 63                /* first sector of the partition */

/* dos/mbr.asm */
static const uint8_t mbr[] = {
    0xFA, 0x31, 0xC0, 0x8E, 0xD0, 0xBC, 0x00, 0x7C, 0x8E, 0xD8, 0x8E, 0xC0, 0xFB, 0xFC, 0xBE, 0x00, 
    0x7C, 0xBF, 0x00, 0x06, 0xB9, 0x00, 0x01, 0xF3, 0xA5, 0xEA, 0x1E, 0x06, 0x00, 0x00, 0xBE, 0xBE, 
    0x07, 0xB9, 0x04, 0x00, 0xF6, 0x04, 0x80, 0x75, 0x09, 0x83, 0xC6, 0x10, 0xE2, 0xF6, 0xCD, 0x18, 
    0xEB, 0xFE, 0xBD, 0x03, 0x00, 0xB2, 0x80, 0x8A, 0x74, 0x01, 0x8B, 0x4C, 0x02, 0xBB, 0x00, 0x7C, 
    0xB8, 0x01, 0x02, 0xCD, 0x13, 0x73, 0x09, 0x31, 0xC0, 0xCD, 0x13, 0x4D, 0x75, 0xE7, 0xEB, 0xDE, 
    0x81, 0x3E, 0xFE, 0x7D, 0x55, 0xAA, 0x75, 0xD6, 0xEA, 0x00, 0x7C, 0x00, 0x00
};
static const uint8_t no_system[] = { 0xCD, 0x18, 0xEB, 0xFE };     /* the BIOS tries the next disk */

const int image_mb[IMAGE_SIZES]      = { 20, 40, 80, 120, 250, 500, 1000, 2000 };
const int image_kb[IMAGE_FLOPPIES]   = { 360, 720, 1200, 1440 };

static void w16(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; }
static void w32(uint8_t *p, uint32_t v) { w16(p, v); w16(p + 2, v >> 16); }

static int
put(int fd, uint32_t sector, const uint8_t *data, int n)
{
    return lseek(fd, (off_t) sector * 512, SEEK_SET) >= 0 && write(fd, data, n * 512) == n * 512;
}

static int
zero(int fd, uint32_t sector, uint32_t n)
{
    static const uint8_t none[64 * 512];
    for (; n; ) {
        int k = n < 64 ? n : 64;
        if (!put(fd, sector, none, k)) return 0;
        sector += k;
        n -= k;
    }
    return 1;
}

/* the volume from sector at on: boot sector, two FATs, the root */
static int
format(int fd, uint32_t at, uint32_t len, int spc, uint32_t fatsize, int root, int media, int spt, int heads, uint32_t serial)
{
    uint8_t s[512] = { 0 };
    int     hd = media == 0xF8, ok;

    memcpy(s, "\xEB\x3C\x90MSDOS5.0", 11);
    w16(s + 11, 512); s[13] = spc; w16(s + 14, 1); s[16] = 2; w16(s + 17, root);
    if (len < 65536) w16(s + 19, len); else w32(s + 32, len);
    s[21] = media; w16(s + 22, fatsize); w16(s + 24, spt); w16(s + 26, heads); w32(s + 28, at);
    s[36] = hd ? 0x80 : 0; s[38] = 0x29; w32(s + 39, serial);
    memcpy(s + 43, hd ? "NO NAME    FAT16   " : "NO NAME    FAT12   ", 19);
    memcpy(s + 62, no_system, sizeof no_system);
    s[510] = 0x55; s[511] = 0xAA;
    ok = put(fd, at, s, 1) && zero(fd, at + 1, 2 * fatsize + root / 16);
    memset(s, 0, sizeof s);
    s[0] = media; s[1] = s[2] = 0xFF;
    if (hd) s[3] = 0xFF;
    return ok && put(fd, at + 1, s, 1) && put(fd, at + 1 + fatsize, s, 1);
}

static int
hard_disk(int fd, int mb, uint32_t serial)
{
    uint32_t tracks = (uint32_t) mb * 2048 / (SPT * HEADS), heads = HEADS, cyl = tracks;
    uint8_t  s[512] = { 0 }, *p = s + 446;

    if (ftruncate(fd, (off_t) tracks * SPT * HEADS * 512)) return 0;
    while (cyl > 1024) { cyl /= 2; heads *= 2; }            /* as the BIOS shows it to DOS */
    uint32_t len = cyl * heads * SPT - START, end = cyl - 1;
    int      spc = 4;
    while (len / spc > 65500) spc *= 2;
    uint32_t fatsize = (len / spc + 2 + 255) / 256;

    memcpy(s, mbr, sizeof mbr);
    w32(s + 440, serial);
    p[0] = 0x80; p[1] = 1; p[2] = 1; p[3] = 0;
    p[4] = len < 65536 ? 4 : 6;
    p[5] = heads - 1; p[6] = SPT | (end >> 2 & 0xC0); p[7] = end;
    w32(p + 8, START);
    w32(p + 12, len);
    s[510] = 0x55; s[511] = 0xAA;
    return put(fd, 0, s, 1) && zero(fd, 1, START - 1) && format(fd, START, len, spc, fatsize, 512, 0xF8, SPT, heads, serial);
}

static int
floppy(int fd, int kb, uint32_t serial)
{
    static const struct { short kb, spt; uint8_t spc, fat, root, media; } k[] = {
        { 360, 9, 2, 2, 112, 0xFD }, { 720, 9, 2, 3, 112, 0xF9 }, { 1200, 15, 1, 7, 224, 0xF9 }, { 1440, 18, 1, 9, 224, 0xF0 } };
    for (unsigned i = 0; i < sizeof k / sizeof *k; i++)
        if (k[i].kb == kb) {
            if (!zero(fd, 0, kb * 2)) return 0;
            return format(fd, 0, kb * 2, k[i].spc, k[i].fat, k[i].root, k[i].media, k[i].spt, 2, serial);
        }
    return 0;
}

/* 0: no room or no card; then the file is gone again */
int
image_make(const char *path, int is_floppy, int size)
{
    uint32_t serial = 0x20260000 ^ (uint32_t) pidos_micros();
    int      fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0666), ok;

    if (fd < 0) return 0;
    ok = is_floppy ? floppy(fd, size, serial) : hard_disk(fd, size, serial);
    if (close(fd)) ok = 0;
    if (!ok) unlink(path);
    return ok;
}
