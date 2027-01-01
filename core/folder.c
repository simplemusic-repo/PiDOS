/*
 * folder.c -- a folder of the card as a hard disk of the PC
 *
 * At the start a FAT16 disk is laid out: partition table, FAT and folders are
 * made in memory, the contents of the files are read from the card when the PC
 * asks for them. What the PC writes stays in memory first. When it has been
 * quiet for a moment, the FAT disk is read like a DOS would do it, compared
 * with the folder, and the differences are made in the folder: changed files
 * are written under a temporary name first and then take the place of the old
 * ones. Nothing is touched as long as the FAT disk is not in order.
 * A long installation is never quiet: after every HOLD pieces the PC waits
 * while the folder is brought up to date, or the memory would run out.
 */
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include "menu.h"
#include <unistd.h>
#include <86box/86box.h>
#include <86box/plat.h>
#include <86box/thread.h>
#include "pidos.h"
#include "pidos_folder.h"

#define START    63             /* first sector of the partition */
#define CHUNK    8              /* sectors per piece of memory */
#define MAXCLU   65520
#define DISKS    8
#define QUIET    1500000        /* us without writing before the folder is brought up to date */
#define GIVE_UP  15000000       /* us: then also with a disk that is not quite in order */
#define TMP      "~pidos"
#ifndef HOLD
#define HOLD     8192           /* pieces of memory (4 KB) before the PC has to wait for the card */
#endif
#define SLAB     1020           /* pieces that are fetched from the system together, 4 MB */
#define SPARE    (10u << 20)    /* bytes that stay free for everything else */

typedef struct {
    int      parent;            /* index, -1: the root */
    char    *name;              /* on the card */
    uint8_t  sfn[11];           /* in DOS */
    int      dir;
    uint32_t size, stamp;       /* stamp: date << 16 | time, as in FAT */
    uint32_t first, clusters, hash;
    /* while the folder is brought up to date */
    int      old;               /* the same file in the list before, -1: new */
    int      aside;             /* old list: the folder is at temporary name aside - 1 */
    int      used, write, moved, bad;
} node_t;

typedef struct chunk { union { struct chunk *next; uint8_t valid; }; uint8_t data[CHUNK * 512]; } chunk_t;

typedef struct {
    char      root[512];
    uint32_t  sectors, fat, fatsize, rootdir, rootents, data, spc, clusters;
    chunk_t **chunk;
    node_t   *node;
    int       nodes;
    uint32_t *owner;            /* per cluster: node + 1, 0: none */
    uint32_t *place;            /* per cluster: number within its file */
    uint8_t  *changed;          /* per cluster: written since the last time */
    mutex_t  *lock;
    volatile uint32_t gen;      /* counts the writes */
    uint32_t  done;             /* gen the folder agrees with */
    uint64_t  last, since;
    int       fd, fdnode;       /* the file read last */
    int       complained;
    int       held, limit;      /* pieces in memory now, and when to write them out */
    int       busy;             /* update() is at work; it lets others in between */
} disk_t;

static disk_t  *disks[DISKS];
static mutex_t *list_lock;

/* Pieces come from large blocks of their own. One by one each would take 16 KB
   in the kernel's heap, and only in the lower gigabyte. */
static mutex_t *pool_lock;
static chunk_t *pool;
static int      pool_n;         /* pieces in it */

static chunk_t *
chunk_new(disk_t *d)
{
    thread_wait_mutex(pool_lock);
    if (!pool && pidos_mem_left(SLAB * sizeof(chunk_t)) > SPARE + SLAB * sizeof(chunk_t)) {
        chunk_t *c = malloc(SLAB * sizeof *c);
        for (int i = 0; c && i < SLAB; i++) { c[i].next = pool; pool = &c[i]; pool_n++; }
    }
    chunk_t *c = pool;
    if (c) { pool = c->next; pool_n--; }
    thread_release_mutex(pool_lock);
    if (!c) return NULL;
    memset(c, 0, sizeof *c);
    d->held++;
    return c;
}

static void
chunk_free(disk_t *d, chunk_t *c)
{
    if (!c) return;
    thread_wait_mutex(pool_lock);
    c->next = pool;
    pool    = c;
    pool_n++;
    thread_release_mutex(pool_lock);
    d->held--;
}

static uint16_t r16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t r32(const uint8_t *p) { return r16(p) | (uint32_t) r16(p + 2) << 16; }
static void     w16(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; }
static void     w32(uint8_t *p, uint32_t v) { w16(p, v); w16(p + 2, v >> 16); }

int
folder_is(const char *path)
{
    struct stat st;
    return path[0] && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* ---------------- sectors ---------------- */

static void
full_path(disk_t *d, const node_t *list, int n, char *out, size_t size)
{
    int    way[40], depth = 0;
    size_t l = snprintf(out, size, "%s", d->root);
    for (; n >= 0 && depth < 40; n = list[n].parent) {
        if (list[n].aside) { l = snprintf(out, size, "%s/" TMP "%d.tmp", d->root, list[n].aside - 1); break; }
        way[depth++] = n;
    }
    while (depth-- && l < size) l += snprintf(out + l, size - l, "/%s", list[way[depth]].name);
}

static void
close_file(disk_t *d)
{
    if (d->fd >= 0) close(d->fd);
    d->fd     = -1;
    d->fdnode = -1;
}

/* from the card, without what the PC has written */
static int
from_card(disk_t *d, uint32_t sector, uint8_t *buf, uint32_t count)
{
    memset(buf, 0, count * 512);
    if (sector < d->data) return 0;
    uint32_t c = (sector - d->data) / d->spc + 2, in = (sector - d->data) % d->spc;
    if (c >= d->clusters + 2 || !d->owner[c]) return 0;
    int      n   = d->owner[c] - 1;
    uint64_t off = ((uint64_t) d->place[c] * d->spc + in) * 512;
    if (off >= d->node[n].size) return 0;
    if (d->fdnode != n) {
        char path[1024];
        close_file(d);
        full_path(d, d->node, n, path, sizeof path);
        d->fd = open(path, O_RDONLY);
        if (d->fd < 0) return -1;
        d->fdnode = n;
    }
    uint32_t want = count * 512;
    if (want > d->node[n].size - off) want = d->node[n].size - off;
    return pread(d->fd, buf, want, off) == (ssize_t) want ? 0 : -1;
}

static int
get(disk_t *d, uint32_t sector, uint8_t *buf, uint32_t count)
{
    while (count) {
        chunk_t *c = d->chunk[sector / CHUNK];
        uint32_t n = 1;
        if (sector >= d->sectors) return -1;
        if (c && c->valid >> (sector % CHUNK) & 1) memcpy(buf, c->data + sector % CHUNK * 512, 512);
        else {
            /* as many as are next to each other in one cluster */
            while (n < count && (sector + n < d->data ? 1 : (sector + n - d->data) % d->spc != 0)) {
                chunk_t *e = d->chunk[(sector + n) / CHUNK];
                if (e && e->valid >> ((sector + n) % CHUNK) & 1) break;
                n++;
            }
            if (from_card(d, sector, buf, n)) return -1;
        }
        sector += n; buf += n * 512; count -= n;
    }
    return 0;
}

static int
put(disk_t *d, uint32_t sector, const uint8_t *buf, uint32_t count)
{
    for (; count; sector++, buf += 512, count--) {
        if (sector >= d->sectors) return -1;
        chunk_t **c = &d->chunk[sector / CHUNK];
        if (!*c && !(*c = chunk_new(d))) return -1;
        memcpy((*c)->data + sector % CHUNK * 512, buf, 512);
        (*c)->valid |= 1 << sector % CHUNK;
        if (sector >= d->data && (sector - d->data) / d->spc < d->clusters) d->changed[(sector - d->data) / d->spc + 2] = 1;
    }
    return 0;
}

static uint32_t cluster_sector(const disk_t *d, uint32_t c) { return d->data + (c - 2) * d->spc; }

int
folder_read(void *disk, uint64_t off, void *buf, uint64_t len)
{
    disk_t *d = disk;
    thread_wait_mutex(d->lock);
    int r = get(d, off / 512, buf, len / 512);
    thread_release_mutex(d->lock);
    return r;
}

static int update(disk_t *d, int force);

/* the pieces for len bytes may not be there */
static int
scarce(uint64_t len)
{
    thread_wait_mutex(pool_lock);
    int r = pool_n < (int) (len / (CHUNK * 512)) + 2 && pidos_mem_left(SLAB * sizeof(chunk_t)) <= SPARE + SLAB * sizeof(chunk_t);
    thread_release_mutex(pool_lock);
    return r;
}

int
folder_write(void *disk, uint64_t off, const void *buf, uint64_t len)
{
    disk_t *d = disk;
    thread_wait_mutex(d->lock);
    int r = -1;
    if (!scarce(len)) r = put(d, off / 512, buf, len / 512);
    else {                                                  /* first make room: no piece may be missing */
        if (d->gen != d->done && !update(d, 0)) pidos_log("folder: hardly any memory left");
        r = put(d, off / 512, buf, len / 512);
    }
    if (d->gen == d->done) d->since = pidos_micros();
    d->gen++;
    if (d->held > d->limit && !d->busy) {
        int done = update(d, 0);
        d->limit = d->held + (done ? HOLD : HOLD / 8);      /* not in order at the moment: again soon */
        if (!done) pidos_log("folder: %d KB wait in memory", d->held * 4);
    }
    d->last = pidos_micros();
    thread_release_mutex(d->lock);
    return r;
}

/* ---------------- the folder becomes a FAT disk ---------------- */

static uint32_t
stamp_of(time_t t)
{
    struct tm m;
    if (!gmtime_r(&t, &m) || m.tm_year < 80) return 0x21u << 16;
    return (uint32_t) ((m.tm_year - 80) << 9 | (m.tm_mon + 1) << 5 | m.tm_mday) << 16
         | m.tm_hour << 11 | m.tm_min << 5 | m.tm_sec / 2;
}

static int
up(int c)
{
    static const char lo[] = "\x84\x94\x81\x82\x87\x91\xA4\x86", hi[] = "\x8E\x99\x9A\x90\x80\x92\xA5\x8F";    /* code page 850 */
    const char *p = c >= 0x80 ? strchr(lo, c) : NULL;
    return p ? (uint8_t) hi[p - lo] : c < 0x80 ? toupper(c) : c;
}

/* 8.3 name; 1: it is the whole name */
static int
short_name(const char *name, uint8_t *sfn)
{
    int         whole = 1, n = 0;
    const char *dot = strrchr(name, '.');
    memset(sfn, ' ', 11);
    if (dot == name) dot = NULL;
    for (const char *p = name; *p; p++) {
        uint8_t c = *p;
        if (p == dot) { n = 8; continue; }
        if (c == ' ' || c == '.') { whole = 0; continue; }
        if (c < 33 || strchr("\"*+,/:;<=>?[\\]|", c)) { c = '_'; whole = 0; }
        if (n == (dot && p > dot ? 11 : 8)) { whole = 0; continue; }
        if (up(c) != c) whole &= ~2;
        sfn[n++] = up(c);
    }
    if (sfn[0] == ' ') { sfn[0] = '_'; whole = 0; }
    if (sfn[0] == 0xE5) sfn[0] = 5;
    return whole;
}

static void
number_name(uint8_t *sfn, int k)
{
    char t[8];
    int  l = snprintf(t, sizeof t, "~%d", k), n = 0;
    while (n < 8 - l && sfn[n] != ' ') n++;
    memset(sfn + n, ' ', 8 - n);
    memcpy(sfn + n, t, l);
}

static int
add(node_t **list, int *n, const node_t *e)
{
    if (*n % 256 == 0) {
        node_t *p = realloc(*list, (*n + 256) * sizeof **list);
        if (!p) return -1;
        *list = p;
    }
    (*list)[*n] = *e;
    return (*n)++;
}

/* all files and folders; those of one folder follow each other */
static int
scan(disk_t *d)
{
    char path[1024], file[1400];

    for (int at = -1; at < d->nodes; at++) {
        if (at >= 0 && !d->node[at].dir) continue;
        int from = d->nodes, depth = 0;
        for (int p = at; p >= 0; p = d->node[p].parent) depth++;
        if (depth > 30) continue;
        full_path(d, d->node, at, path, sizeof path);
        DIR           *dir = opendir(path);
        struct dirent *e;
        while (dir && (e = readdir(dir))) {
            struct stat st;
            node_t      n = { .parent = at, .old = -1 };
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            if (at < 0 && !strcasecmp(e->d_name, "System Volume Information")) continue;
            snprintf(file, sizeof file, "%s/%s", path, e->d_name);
            if (stat(file, &st)) continue;
            if (at < 0 && !strncmp(e->d_name, TMP, strlen(TMP))) {      /* power was lost: keep it where one can see it */
                char to[1400];
                snprintf(to, sizeof to, "%s/RETTUNG%s", path, e->d_name + strlen(TMP));
                if (rename(file, to) == 0) { free(n.name); n.name = strdup(strrchr(to, '/') + 1); }
            }
            if (!n.name) n.name = strdup(e->d_name);
            n.dir = S_ISDIR(st.st_mode);
            if (!n.dir && st.st_size > 0x7FFFFFFF) { closedir(dir); return 0; }
            n.size  = n.dir ? 0 : st.st_size;
            n.stamp = stamp_of(st.st_mtime);
            int whole = short_name(n.name, n.sfn);
            for (int k = whole ? 0 : 1; ; k++) {
                uint8_t s[11];
                int     i;
                memcpy(s, n.sfn, 11);
                if (k) number_name(s, k);
                for (i = from; i < d->nodes && memcmp(d->node[i].sfn, s, 11); i++) ;
                if (i == d->nodes) { memcpy(n.sfn, s, 11); break; }
            }
            if (add(&d->node, &d->nodes, &n) < 0) { closedir(dir); return 0; }
        }
        if (dir) closedir(dir);
    }
    return 1;
}

static uint8_t
sum(const uint8_t *s)
{
    uint8_t v = 0;
    for (int i = 0; i < 11; i++) v = (v >> 1 | v << 7) + s[i];
    return v;
}

/* Is the 8.3 name all there is to say? Then no long name is needed. */
static int
is_plain(const node_t *n)
{
    char t[13];
    int  l = 0;
    for (int i = 0; i < 8 && n->sfn[i] != ' '; i++) t[l++] = n->sfn[i];
    if (n->sfn[8] != ' ') t[l++] = '.';
    for (int i = 8; i < 11 && n->sfn[i] != ' '; i++) t[l++] = n->sfn[i];
    t[l] = 0;
    if ((uint8_t) t[0] == 5) t[0] = (char) 0xE5;
    for (int i = 0; ; i++) {
        if (up((uint8_t) n->name[i]) != (uint8_t) t[i]) return 0;
        if (!t[i]) return 1;
    }
}

static const uint16_t cp850[128] = {
    0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xF8,0xA3,0xD8,0xD7,0x192,
    0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0xAE,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,0x2591,0x2592,0x2593,0x2502,0x2524,0xC1,0xC2,0xC0,0xA9,0x2563,0x2551,0x2557,0x255D,0xA2,0xA5,0x2510,
    0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0xE3,0xC3,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0xA4,0xF0,0xD0,0xCA,0xCB,0xC8,0x131,0xCD,0xCE,0xCF,0x2518,0x250C,0x2588,0x2584,0xA6,0xCC,0x2580,
    0xD3,0xDF,0xD4,0xD2,0xF5,0xD5,0xB5,0xFE,0xDE,0xDA,0xDB,0xD9,0xFD,0xDD,0xAF,0xB4,0xAD,0xB1,0x2017,0xBE,0xB6,0xA7,0xF7,0xB8,0xB0,0xA8,0xB7,0xB9,0xB3,0xB2,0x25A0,0xA0
};
static const uint8_t lfn_at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };

static int lfn_count(const node_t *n) { return is_plain(n) ? 0 : (int) (strlen(n->name) + 12) / 13; }

static uint8_t *
dir_entry(uint8_t *p, const node_t *n)
{
    int l = strlen(n->name), c = lfn_count(n);
    for (int k = c; k > 0; k--, p += 32) {
        memset(p, 0, 32);
        p[0]  = k | (k == c ? 0x40 : 0);
        p[11] = 0x0F;
        p[13] = sum(n->sfn);
        for (int i = 0; i < 13; i++) {
            int at = (k - 1) * 13 + i;
            uint8_t ch = at < l ? n->name[at] : 0;
            w16(p + lfn_at[i], at < l ? (ch < 128 ? ch : cp850[ch - 128]) : at == l ? 0 : 0xFFFF);
        }
    }
    memset(p, 0, 32);
    memcpy(p, n->sfn, 11);
    p[11] = n->dir ? 0x10 : 0x20;
    w32(p + 22, n->stamp);
    w32(p + 14, n->stamp);
    w16(p + 18, n->stamp >> 16);
    w16(p + 26, n->first);
    w32(p + 28, n->size);
    return p + 32;
}

static uint32_t hash_step(uint32_t h, uint32_t c) { return (h ^ c) * 16777619u; }

static void
set_owner(disk_t *d, int n, uint32_t c, uint32_t k) { d->owner[c] = n + 1; d->place[c] = k; }

static int
build(disk_t *d, uint32_t *cyl)
{
    uint32_t  dirbytes[1] = { 0 };
    uint64_t  need = 0;
    uint32_t *ents = calloc(d->nodes + 1, sizeof *ents);       /* entries of each folder, [0] is the root */
    (void) dirbytes;

    for (int i = 0; i < d->nodes; i++) ents[d->node[i].parent + 1] += 1 + lfn_count(&d->node[i]);
    for (int big = 0; ; big++) {
        if (big == 2) { free(ents); return 0; }
        *cyl       = big ? 4096 : 1023;
        d->sectors = *cyl * 16 * 63;
        d->spc     = big ? 64 : 16;
        need = 0;
        for (int i = 0; i < d->nodes; i++) {
            uint64_t bytes = d->node[i].dir ? (ents[i + 1] + 2) * 32ull : d->node[i].size;
            need += (bytes + d->spc * 512 - 1) / (d->spc * 512);
        }
        d->rootents = (ents[0] + 1 + 256 + 15) & ~15u;
        if (d->rootents < 512) d->rootents = 512;
        if (d->rootents > 16384) { free(ents); return 0; }
        d->fatsize  = 256;                                      /* 65536 entries */
        d->fat      = START + 1;
        d->rootdir  = d->fat + 2 * d->fatsize;
        d->data     = d->rootdir + d->rootents / 16;
        d->clusters = (d->sectors - d->data) / d->spc;
        if (d->clusters > MAXCLU) d->clusters = MAXCLU;
        if (need + (big ? 0 : 12800) <= d->clusters) break;     /* the small one only with 100 MB left */
    }

    d->chunk   = calloc(d->sectors / CHUNK + 1, sizeof *d->chunk);
    d->owner   = calloc(65536, sizeof *d->owner);
    d->place   = calloc(65536, sizeof *d->place);
    d->changed = calloc(65536, 1);
    uint8_t *fat = calloc(1, 131072), s[512] = { 0 };
    if (!d->chunk || !d->owner || !d->place || !d->changed || !fat) { free(fat); free(ents); return 0; }

    /* partition table; nothing to start from here: the BIOS tries the next one */
    static const uint8_t code[] = { 0xCD, 0x18, 0xEB, 0xFE };
    uint32_t len = d->sectors - START, heads = d->sectors > 1024 * 16 * 63 ? 64 : 16;
    memcpy(s, code, sizeof code);
    w32(s + 440, 0x50694453);
    uint8_t *p = s + 446;
    p[1] = 1; p[2] = 1; p[3] = 0;
    p[4] = 6;
    uint32_t end = d->sectors / (heads * 63) - 1;
    p[5] = heads - 1; p[6] = 63 | (end >> 2 & 0xC0); p[7] = end;
    w32(p + 8, START);
    w32(p + 12, len);
    s[510] = 0x55; s[511] = 0xAA;
    put(d, 0, s, 1);
    memset(s, 0, sizeof s);
    memcpy(s, "\xEB\x3C\x90MSDOS5.0", 11);
    w16(s + 11, 512); s[13] = d->spc; w16(s + 14, 1); s[16] = 2; w16(s + 17, d->rootents);
    s[21] = 0xF8; w16(s + 22, d->fatsize); w16(s + 24, 63); w16(s + 26, heads); w32(s + 28, START); w32(s + 32, len);
    s[36] = 0x80; s[38] = 0x29; w32(s + 39, 0x20260001);
    memcpy(s + 43, "PIDOS      FAT16   ", 19);
    memcpy(s + 62, code, sizeof code);
    s[510] = 0x55; s[511] = 0xAA;
    put(d, START, s, 1);

    /* clusters, one file after the other */
    uint32_t next = 2;
    w16(fat, 0xFFF8); w16(fat + 2, 0xFFFF);
    for (int i = 0; i < d->nodes; i++) {
        node_t  *n     = &d->node[i];
        uint64_t bytes = n->dir ? (ents[i + 1] + 2) * 32ull : n->size;
        n->clusters = (bytes + d->spc * 512 - 1) / (d->spc * 512);
        n->first    = n->clusters ? next : 0;
        n->hash     = 2166136261u;
        for (uint32_t k = 0; k < n->clusters; k++, next++) {
            w16(fat + next * 2, k + 1 < n->clusters ? next + 1 : 0xFFFF);
            n->hash = hash_step(n->hash, next);
            if (!n->dir) set_owner(d, i, next, k);
        }
    }
    put(d, d->fat, fat, d->fatsize);
    put(d, d->fat + d->fatsize, fat, d->fatsize);
    free(fat);

    /* folders; their files follow each other in the list */
    for (int f = -1; f < d->nodes; f++) {
        if (f >= 0 && !d->node[f].dir) continue;
        uint32_t size = f < 0 ? d->rootents * 32 : d->node[f].clusters * d->spc * 512;
        uint8_t *buf  = calloc(1, size), *q = buf;
        if (!buf) { free(ents); return 0; }
        if (f < 0) { memcpy(q, "PIDOS      \x08", 12); w32(q + 22, 0x21u << 16); q += 32; }
        else {
            node_t dot = d->node[f];
            for (int k = 0; k < 2; k++) {
                memset(q, 0, 32);
                memset(q, ' ', 11);
                memset(q, '.', k + 1);
                q[11] = 0x10;
                w32(q + 22, dot.stamp);
                w16(q + 26, k == 0 ? dot.first : dot.parent < 0 ? 0 : d->node[dot.parent].first);
                q += 32;
            }
        }
        for (int i = 0; i < d->nodes; i++) if (d->node[i].parent == f) q = dir_entry(q, &d->node[i]);
        put(d, f < 0 ? d->rootdir : cluster_sector(d, d->node[f].first), buf, size / 512);
        free(buf);
    }
    memset(d->changed, 0, 65536);
    free(ents);
    return 1;
}

/* ---------------- the FAT disk becomes the folder ---------------- */

typedef struct { node_t *node; int nodes, trouble; uint8_t *fat, *seen; } tree_t;

/* follows a chain; number of clusters, 0xFFFFFFFF: not in order */
static uint32_t
chain(disk_t *d, tree_t *t, uint32_t c, uint32_t *hash, uint32_t *list, uint32_t max)
{
    uint32_t n = 0;
    *hash = 2166136261u;
    while (c < 0xFFF8) {
        if (c < 2 || c >= d->clusters + 2 || t->seen[c]) return 0xFFFFFFFF;
        t->seen[c] = 1;
        *hash = hash_step(*hash, c);
        if (list && n < max) list[n] = c;
        n++;
        c = r16(t->fat + c * 2);
    }
    return n;
}

static void
read_dir(disk_t *d, tree_t *t, int f, int depth)
{
    uint32_t size, hash, n = 0, *list = NULL;
    if (depth > 35) { t->trouble = 1; return; }
    if (f < 0) size = d->rootents * 32;
    else {
        list = malloc(65536 * sizeof *list);
        n    = chain(d, t, t->node[f].first, &hash, list, 65536);
        if (n == 0xFFFFFFFF || n == 0) { t->trouble = 1; t->node[f].bad = 1; free(list); return; }
        t->node[f].clusters = n;
        t->node[f].hash     = hash;
        size = n * d->spc * 512;
    }
    uint8_t *buf = malloc(size);
    int      oldf = f < 0 ? -1 : t->node[f].old, first = t->nodes;
    if (f < 0) { if (get(d, d->rootdir, buf, size / 512)) t->trouble = 1; }
    else for (uint32_t i = 0; i < n; i++)
        if (get(d, cluster_sector(d, list[i]), buf + i * d->spc * 512, d->spc)) t->trouble = 1;
    free(list);

    char    lname[260];
    int     lnext = 0;
    uint8_t lsum  = 0;
    for (uint8_t *p = buf; p < buf + size && p[0]; p += 32) {
        if (p[0] == 0xE5) { lnext = 0; continue; }
        if ((p[11] & 0x3F) == 0x0F) {
            int k = p[0] & 0x1F;
            if (p[0] & 0x40) { memset(lname, 0, sizeof lname); lnext = k + 1; lsum = p[13]; }
            if (k == 0 || k > 19 || k != lnext - 1 || p[13] != lsum) { lnext = 0; continue; }
            lnext = k;
            for (int i = 0; i < 13; i++) {
                uint32_t u = r16(p + lfn_at[i]);
                int      c = '_';
                if (u == 0 || u == 0xFFFF) c = 0;
                else if (u < 128) c = u;
                else for (int j = 0; j < 128; j++) if (cp850[j] == u) c = 128 + j;
                lname[(k - 1) * 13 + i] = c;
            }
            continue;
        }
        int with_long = lnext == 1 && lsum == sum(p) && lname[0];
        lnext = 0;
        if (p[11] & 8 || p[0] == '.') continue;
        node_t e = { .parent = f, .old = -1, .dir = (p[11] & 0x10) != 0, .size = r32(p + 28), .first = r16(p + 26), .stamp = r32(p + 22) };
        memcpy(e.sfn, p, 11);
        char t83[14];
        int  l = 0;
        for (int i = 0; i < 8 && p[i] != ' '; i++) t83[l++] = i == 0 && p[0] == 5 ? 0xE5 : p[i];
        if (p[8] != ' ') t83[l++] = '.';
        for (int i = 8; i < 11 && p[i] != ' '; i++) t83[l++] = p[i];
        t83[l] = 0;
        for (int i = 0; i < l; i++)
            if ((uint8_t) t83[i] < 32 || strchr("\"*+,/:;<=>?[\\]|", t83[i])) { t->trouble = 1; t83[i] = '_'; }
        if (!l) { t->trouble = 1; continue; }
        if (e.dir) {                                    /* a folder is the same one if it is at the same place */
            e.size = 0;
            for (int i = 0; i < d->nodes; i++)
                if (d->node[i].dir && !d->node[i].used && d->node[i].first == e.first) { e.old = i; break; }
        } else if (f < 0 || oldf >= 0)
            for (int i = 0; i < d->nodes; i++)
                if (!d->node[i].dir && !d->node[i].used && d->node[i].parent == oldf && !memcmp(d->node[i].sfn, e.sfn, 11)) { e.old = i; break; }
        if (e.old >= 0) d->node[e.old].used = 1;
        int same = e.old >= 0 && !memcmp(d->node[e.old].sfn, e.sfn, 11);
        e.name = strdup(with_long ? lname : same ? d->node[e.old].name : t83);
        if (add(&t->node, &t->nodes, &e) < 0) t->trouble = 1;
    }
    free(buf);
    for (int i = first, end = t->nodes; i < end; i++) {
        if (t->node[i].dir) { read_dir(d, t, i, depth + 1); continue; }
        node_t  *e    = &t->node[i];
        uint32_t want = (e->size + (uint64_t) d->spc * 512 - 1) / (d->spc * 512);
        e->hash       = 2166136261u;
        e->clusters   = e->first ? chain(d, t, e->first, &e->hash, NULL, 0) : 0;
        if (e->clusters == 0xFFFFFFFF || e->clusters < want) { t->trouble = 1; e->bad = 1; }
    }
}

static int
untouched(disk_t *d, tree_t *t, const node_t *e)
{
    for (uint32_t c = e->first; c >= 2 && c < d->clusters + 2; c = r16(t->fat + c * 2)) if (d->changed[c]) return 0;
    return 1;
}

static void
free_nodes(node_t *list, int n)
{
    for (int i = 0; i < n; i++) free(list[i].name);
    free(list);
}

static void tmp_path(disk_t *d, int i, char *out, size_t n) { snprintf(out, n, "%s/" TMP "%d.tmp", d->root, i); }

static int
bring_up(disk_t *d, int force)
{
    tree_t   t   = { 0 };
    uint32_t gen = d->gen;
    char     path[1400], tmp[700];
    int      ok = 1, written = 0;
    uint8_t *buf = malloc(d->spc * 512);

    t.fat  = malloc(131072);
    t.seen = calloc(1, 65536);
    if (!t.fat || !t.seen || !buf || get(d, d->fat, t.fat, d->fatsize)) { free(t.fat); free(t.seen); free(buf); return 0; }
    for (int i = 0; i < d->nodes; i++) d->node[i].used = 0;
    read_dir(d, &t, -1, 0);
    if (t.trouble && !force) { ok = 0; goto out; }

    /* what has a new name or place, but is the same otherwise */
    for (int i = 0; i < t.nodes; i++) {
        node_t *e = &t.node[i];
        if (e->dir || e->bad || e->old >= 0 || !e->first || !untouched(d, &t, e)) continue;
        for (int k = 0; k < d->nodes; k++) {
            node_t *o = &d->node[k];
            if (!o->dir && !o->used && o->first == e->first && o->hash == e->hash && o->size == e->size) { e->old = k; o->used = 1; break; }
        }
    }
    for (int i = 0; i < t.nodes; i++) {
        node_t *e = &t.node[i], *o = e->old >= 0 ? &d->node[e->old] : NULL;
        int     op = e->parent < 0 ? -1 : t.node[e->parent].old;
        if (o) e->moved = strcmp(o->name, e->name) || o->parent != op || (e->parent >= 0 && op < 0);
        if (!e->dir && !e->bad) e->write = !o || o->size != e->size || o->hash != e->hash || !untouched(d, &t, e);
        if (e->bad && !e->dir && o) { e->size = o->size; e->first = 0; }        /* the old contents stay */
    }

    /* everything gone at once: formatted? The files are put aside, not deleted. */
    int gone = d->nodes > 3 && !t.nodes;

    /* new contents under temporary names; the folder is not touched yet */
    for (int i = 0; i < t.nodes && ok; i++) {
        node_t *e = &t.node[i];
        if (!e->write) continue;
        tmp_path(d, i, tmp, sizeof tmp);
        int fd = open(tmp, O_RDWR | O_CREAT | O_TRUNC, 0666);
        if (fd < 0) { ok = -1; break; }
        written = i + 1;
        uint32_t left = e->size, c = e->first, quiet = 0;
        while (left && ok == 1) {
            uint32_t n = left < d->spc * 512 ? left : d->spc * 512;
            if (get(d, cluster_sector(d, c), buf, d->spc) || write(fd, buf, n) != (ssize_t) n) { ok = -1; break; }
            left -= n;
            c = r16(t.fat + c * 2);
            quiet += n;
            if (quiet >= 65536) {                       /* let the PC and the sound have their turn */
                quiet = 0;
                thread_release_mutex(d->lock);
                pidos_yield();
                thread_wait_mutex(d->lock);
                if (d->gen != gen && !force) ok = 0;
            }
        }
        if (close(fd) && ok == 1) ok = -1;
    }
    if (ok == 1 && d->gen != gen && !force) ok = 0;
    if (ok != 1) {
        for (int i = 0; i < written; i++) if (t.node[i].write) { tmp_path(d, i, tmp, sizeof tmp); unlink(tmp); }
        if (ok < 0 && !d->complained) {
            d->complained = 1;
            pidos_message(0, options.language ? "Folder as hard disk" : "Ordner als Festplatte", options.language ? "The files cannot be written into the folder.\nIs the card full?" : "Die Dateien lassen sich nicht in den Ordner\nschreiben. Ist die Karte voll?");
        }
        ok = 0;
        goto out;
    }

    /* now the folder itself */
    close_file(d);
    if (gone) {
        char aside[600];
        struct stat st;
        for (int k = 1; ; k++) { snprintf(aside, sizeof aside, "%s-alt%d", d->root, k); if (stat(aside, &st)) break; }
        mkdir(aside, 0777);
        for (int i = 0; i < d->nodes; i++)
            if (d->node[i].parent < 0) {
                char to[1400];
                full_path(d, d->node, i, path, sizeof path);
                snprintf(to, sizeof to, "%s/%s", aside, d->node[i].name);
                rename(path, to);
            }
        pidos_log("folder: everything is gone, the files are in %s", aside);
    } else {
        if (!t.trouble)
            for (int i = 0; i < d->nodes; i++)
                if (!d->node[i].used && !d->node[i].dir) { full_path(d, d->node, i, path, sizeof path); unlink(path); }
        for (int i = 0; i < t.nodes; i++)               /* moved files away from their old places */
            if (t.node[i].moved && !t.node[i].dir) {
                full_path(d, d->node, t.node[i].old, path, sizeof path);
                tmp_path(d, i, tmp, sizeof tmp);
                if (t.node[i].write) unlink(path);
                else rename(path, tmp);
            }
        for (int i = t.nodes - 1; i >= 0; i--)          /* then the folders, the inner ones first */
            if (t.node[i].moved && t.node[i].dir) {
                full_path(d, d->node, t.node[i].old, path, sizeof path);
                tmp_path(d, i, tmp, sizeof tmp);
                if (rename(path, tmp) == 0) d->node[t.node[i].old].aside = i + 1;
            }
        if (!t.trouble)
            for (int i = d->nodes - 1; i >= 0; i--)
                if (!d->node[i].used && d->node[i].dir) { full_path(d, d->node, i, path, sizeof path); rmdir(path); }
        for (int i = 0; i < t.nodes; i++) {             /* a folder comes before its files in the list */
            node_t *e = &t.node[i];
            full_path(d, t.node, i, path, sizeof path);
            tmp_path(d, i, tmp, sizeof tmp);
            if (e->dir && e->old < 0) mkdir(path, 0777);
            else if (e->write || e->moved) {
                if (!e->dir) unlink(path);
                if (rename(tmp, path)) { pidos_log("folder: %s stays as %s", path, tmp); continue; }
                if (!e->dir) pidos_utime(path, e->stamp);
            }
        }
    }

    /* from here on the files on the card hold the contents */
    for (uint32_t c = 2; c < d->clusters + 2; c++) d->owner[c] = 0;
    for (int i = 0; i < t.nodes; i++) {
        node_t *e = &t.node[i];
        if (e->dir || e->bad) continue;
        uint32_t k = 0;
        for (uint32_t c = e->first; c >= 2 && c < d->clusters + 2; c = r16(t.fat + c * 2), k++) {
            set_owner(d, i, c, k);
            for (uint32_t s = cluster_sector(d, c); s < cluster_sector(d, c) + d->spc; s++) {
                chunk_t **h = &d->chunk[s / CHUNK];
                if (!*h) continue;
                (*h)->valid &= ~(1 << s % CHUNK);
                if (!(*h)->valid) { chunk_free(d, *h); *h = NULL; }
            }
        }
        e->used = e->write = e->moved = 0;
    }
    memset(d->changed, 0, 65536);
    free_nodes(d->node, d->nodes);
    d->node  = t.node;
    d->nodes = t.nodes;
    t.node   = NULL;
    t.nodes  = 0;
    d->done  = gen;
    d->complained = 0;
out:
    free_nodes(t.node, t.nodes);
    free(t.fat);
    free(t.seen);
    free(buf);
    return ok;
}

/* 1: done, 0: later. The lock is held, except between the pieces of big files. */
static int
update(disk_t *d, int force)
{
    while (d->busy) {
        thread_release_mutex(d->lock);
        pidos_yield();
        thread_wait_mutex(d->lock);
    }
    d->busy = 1;
    int r   = bring_up(d, force);
    d->busy = 0;
    return r;
}

static void
worker(UNUSED(void *arg))
{
    for (;;) {
        plat_delay_ms(300);
        for (int i = 0; i < DISKS; i++) {
            thread_wait_mutex(list_lock);
            disk_t *d = disks[i];
            if (d) {
                thread_wait_mutex(d->lock);
                uint64_t now = pidos_micros();
                if (d->gen != d->done && !d->busy && now - d->last > QUIET) {
                    if (!update(d, 0) && now - d->since > GIVE_UP) d->last = now;       /* asks again later */
                }
                thread_release_mutex(d->lock);
            }
            thread_release_mutex(list_lock);
        }
    }
}

int pidos_folder_mounts;                        /* see pidos.h */

void *
folder_open(const char *path, uint32_t *cyl, uint32_t *heads, uint32_t *spt)
{
    pidos_folder_mounts++;
    disk_t *d = calloc(1, sizeof *d);
    if (!list_lock) {
        pool_lock = thread_create_mutex();
        list_lock = thread_create_mutex();
        thread_create_named(worker, NULL, "folder");
    }
    snprintf(d->root, sizeof d->root, "%s", path);
    while (strlen(d->root) > 1 && d->root[strlen(d->root) - 1] == '/') d->root[strlen(d->root) - 1] = 0;
    d->fd = d->fdnode = -1;
    d->lock = thread_create_mutex();
    if (!scan(d) || !build(d, cyl)) {
        pidos_message(0, "Ordner als Festplatte", "Der Ordner ist zu groß für eine Festplatte\n(höchstens 2 GB).");
        folder_close(d);
        return NULL;
    }
    *heads   = 16;
    *spt     = 63;
    d->limit = d->held + HOLD;
    thread_wait_mutex(list_lock);
    for (int i = 0; i < DISKS; i++) if (!disks[i]) { disks[i] = d; break; }
    thread_release_mutex(list_lock);
    pidos_log("folder: %s, %d files and folders, %u MB", d->root, d->nodes, d->sectors / 2048);
    return d;
}

void
folder_sync(void *disk)
{
    disk_t *d = disk;
    thread_wait_mutex(d->lock);
    if (d->gen != d->done && !update(d, 0)) update(d, 1);
    thread_release_mutex(d->lock);
}

void
folder_close(void *disk)
{
    disk_t *d = disk;
    if (d->chunk && d->changed) folder_sync(d);
    thread_wait_mutex(list_lock);
    for (int i = 0; i < DISKS; i++) if (disks[i] == d) disks[i] = NULL;
    thread_release_mutex(list_lock);
    close_file(d);
    for (uint32_t i = 0; d->chunk && i <= d->sectors / CHUNK; i++) chunk_free(d, d->chunk[i]);
    free(d->chunk);
    free(d->owner);
    free(d->place);
    free(d->changed);
    free_nodes(d->node, d->nodes);
    thread_close_mutex(d->lock);
    free(d);
}
