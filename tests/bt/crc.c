/* PS4 controllers over Bluetooth: a damaged report is dropped however many
 * good ones came before it. The count of good reports had 16 bits, so after
 * 65536 of them (about 17 minutes) the next damaged one was let through. The
 * real bluetooth.c with a made-up radio. SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
static uint64_t now_ms(void);
static int tx(const uint8_t *b, int n);
#include "host.h"
#include <assert.h>
#include <stdio.h>
static uint64_t now_ms(void) { return 100000; }
static int tx(const uint8_t *b, int n) { if (b[0] == 2) acl_credits++; return 0; }

/* one report 0x11 as a PS4 controller sends it: sticks in the middle, the
   directions let go; "face" is the byte with the four big buttons */
static void report(conn_t *c, uint8_t face, int damaged)
{
    uint8_t p[79] = { 0xa1, 0x11, 0xc0, 0x00, 0x80, 0x7f, 0x80, 0x7f, (uint8_t)(face | 8) };
    uint32_t crc = ~crc32_bt(p, 75, 0xffffffffu);
    if (damaged) crc ^= 1;
    for (int i = 0; i < 4; i++) p[75 + i] = (uint8_t)(crc >> (8 * i));
    on_hid(c, p, 79);
}
static conn_t *fresh(void)
{
    conn_t *c = &conns[0];
    memset(c, 0, sizeof *c);
    c->used = 1; strcpy(c->name, "Wireless Controller");
    return c;
}

int main(void)
{
    static const uint32_t good[] = { 1, 1000, 65535, 65536, 65537, 131072, 200000 };
    uint32_t through[8]; int bad = 0;
    for (unsigned k = 0; k < sizeof good / sizeof *good; k++) {
        conn_t *c = fresh();
        report(c, 0xf0, 0); assert(WANT(c));                       /* the test does see buttons */
        for (uint32_t i = 1; i < good[k]; i++) report(c, 0, 0);
        if (good[k] == 1) report(c, 0xf0, 0); else assert(!WANT(c));
        uint32_t was = WANT(c);
        report(c, was ? 0 : 0xf0, 1);
        if (WANT(c) != was) through[bad++] = good[k];
    }
    /* one whose CRC never matches (some clones) is not checked, as before */
    conn_t *c = fresh();
    for (int i = 0; i < 70000; i++) report(c, 0, 1);
    assert(!WANT(c)); report(c, 0xf0, 1); assert(WANT(c));
    for (int i = 0; i < bad; i++) printf("a damaged report after %u good ones was let through\n", (unsigned)through[i]);
    if (bad) return 1;
    puts("Bluetooth, damaged reports: ok");
    return 0;
}
