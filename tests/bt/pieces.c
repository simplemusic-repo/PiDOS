/* Bluetooth controllers: the radio may pass a packet on in pieces, and begin
 * with that in the middle of a game. Before, only the first piece was read and
 * the report dropped, so the buttons went dead. The real bluetooth.c with a
 * made-up radio. SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
static uint64_t now_ms(void);
static int tx(const uint8_t *b, int n);
#include "host.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint64_t ms = 100000;
static uint64_t now_ms(void) { return ms; }
static int tx(const uint8_t *b, int n) { if (b[0] == 2) acl_credits++; return 0; }

/* what the radio hands over: pb 2 = a new packet, 1 = one more piece of it */
static void acl(int h, int pb, const uint8_t *d, int n)
{
    uint8_t *a = malloc((size_t)n + 4);              /* just as long: reading past its end shows with a sanitizer */
    a[0] = (uint8_t)h; a[1] = (uint8_t)(h >> 8 | pb << 4); a[2] = (uint8_t)n; a[3] = (uint8_t)(n >> 8);
    memcpy(a + 4, d, (size_t)n);
    on_acl(a, n + 4);
    free(a);
}
/* a PS4 controller's report 0x11, as an L2CAP packet of 83 bytes */
static int report(uint8_t *o, int cid, uint8_t face)
{
    uint8_t *p = o + 4;
    memset(o, 0, 83);
    o[0] = 79; o[2] = (uint8_t)cid;
    p[0] = 0xa1; p[1] = 0x11; p[2] = 0xc0; p[4] = 0x80; p[5] = 0x7f; p[6] = 0x80; p[7] = 0x7f; p[8] = (uint8_t)(face | 8);
    uint32_t crc = ~crc32_bt(p, 75, 0xffffffffu);
    for (int i = 0; i < 4; i++) p[75 + i] = (uint8_t)(crc >> (8 * i));
    return 83;
}
static conn_t *pad(int i, int h, int cid)
{
    conn_t *c = &conns[i];
    memset(c, 0, sizeof *c);
    c->used = 1; c->handle = (uint16_t)h; c->addr[0] = (uint8_t)h; c->int_l = (uint16_t)cid; strcpy(c->name, "Wireless Controller");
    return c;
}

int main(void)
{
    uint8_t r[83], s[83];
    conn_t *c = pad(0, 11, 0x41), *d = pad(1, 12, 0x43);
    /* whole ones, as before */
    acl(11, 2, r, report(r, 0x41, 0xf0)); assert(WANT(c));
    acl(11, 2, r, report(r, 0x41, 0)); assert(!WANT(c));
    /* now in pieces, cut at every place, as 54 + 29 bytes on the Pi 500 */
    int dead = 0;
    for (int k = 4; k < 83; k++) {
        report(r, 0x41, 0xf0); acl(11, 2, r, k); acl(11, 1, r + k, 83 - k); dead += !WANT(c);
        report(r, 0x41, 0);    acl(11, 2, r, k); acl(11, 1, r + k, 83 - k); dead += !!WANT(c);
    }
    if (dead) { printf("%d of 158 reports in two pieces were not read\n", dead); return 1; }
    /* three pieces, and two controllers at the same time */
    report(r, 0x41, 0xf0); report(s, 0x43, 0xf0);
    acl(11, 2, r, 30); acl(12, 2, s, 54); acl(11, 1, r + 30, 30); acl(12, 1, s + 54, 29); assert(WANT(d) && !WANT(c));
    acl(11, 1, r + 60, 23); assert(WANT(c));
    /* one that is never finished does not spoil the next */
    report(r, 0x41, 0); acl(11, 2, r, 54); report(s, 0x41, 0xf0); acl(11, 2, s, 83); assert(WANT(c));
    acl(11, 1, r + 54, 29); assert(WANT(c));
    report(r, 0x41, 0); acl(11, 2, r, 54); acl(11, 1, r + 54, 28); acl(11, 1, r + 54, 28); assert(WANT(c));      /* too much */
    acl(11, 1, r, 0); assert(WANT(c));
    acl(11, 2, r, 83); assert(!WANT(c));
    /* the answer about a controller's reports, longer than a piece, still arrives whole */
    uint8_t q[4 + 5 + 300] = { 5 + 44, 0, 0x45, 0, 7, 0, 1, 0, 44 };
    c->sdp_l = 0x45; c->sdp_r = 0x50; c->ask = 2; sdp_who = c; memset(&sdp, 0, sizeof sdp); sdp.tid = 1;
    acl(11, 2, q, 20); assert(c->ask == 2); acl(11, 1, q + 20, 9 + 44 - 20); assert(c->ask != 2);
    /* nonsense from the air */
    srand(1);
    for (int i = 0; i < 200000; i++) {
        uint8_t b[300]; int n = rand() % 8 ? rand() % 40 : rand() % 300;
        for (int k = 0; k < n; k++) b[k] = (uint8_t)rand();
        if (n > 3 && rand() % 4) { b[1] = (uint8_t)(rand() % 4); b[2] = (uint8_t)(rand() % 2 ? 0x41 : 1); b[3] = 0; }
        acl(11 + rand() % 3, rand() % 4, b, n);
        if (!conns[0].used) pad(0, 11, 0x41);
    }
    puts("Bluetooth, packets in pieces: ok");
    return 0;
}
