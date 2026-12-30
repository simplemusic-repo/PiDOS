/* A paired Bluetooth controller that comes back and then waits for the other
 * side to open the channels; one that opens them itself; one that is just
 * pairing; one that never gets there. The real bluetooth.c with a made-up radio.
 * SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
static uint64_t now_ms(void);
static int tx(const uint8_t *b, int n);
#include "host.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint64_t ms = 100000;
static uint64_t now_ms(void) { return ms; }
static struct { uint16_t op; uint8_t p[40]; } said_[256]; static int sn;       /* commands to the radio */
static int asked11, asked13; static uint16_t lc11;                             /* channels we open */
static int tx(const uint8_t *b, int n)
{
    if (b[0] == 1) { said_[sn & 255].op = (uint16_t)(b[1] | b[2] << 8); memcpy(said_[sn++ & 255].p, b + 4, b[3] < 40 ? b[3] : 40); return 0; }
    acl_credits++;
    if (n >= 17 && b[7] == 1 && b[9] == 2) { if (b[13] == 0x11) { asked11++; lc11 = (uint16_t)(b[15] | b[16] << 8); } if (b[13] == 0x13) asked13++; }
    return 0;
}
static int count(uint16_t op) { int k = 0; for (int i = 0; i < sn && i < 256; i++) k += said_[i].op == op; return k; }
static void ev(uint8_t code, const uint8_t *p, int n) { uint8_t e[260] = { code, (uint8_t)n }; memcpy(e + 2, p, (size_t)n); on_event(e, n + 2); }
static void run(int t)
{
    for (; t > 0; t -= 10) {
        ms += 10; bt_step();
        if (!cmd_wait) continue;
        uint16_t op = cmd_wait; uint8_t s[4] = { 0, 1, (uint8_t)op, (uint8_t)(op >> 8) }, c[4] = { 1, (uint8_t)op, (uint8_t)(op >> 8), 0 };
        if (op == 0x0406 || op == 0x0409 || op == 0x0411 || op == 0x0413 || op == 0x0419) ev(0x0f, s, 4); else ev(0x0e, c, 4);
    }
}
static const uint8_t A[6] = { 1, 2, 3, 4, 5, 6 };
static void key(const uint8_t *a) { memset(&keys[0], 0, sizeof keys[0]); memcpy(keys[0].addr, a, 6); strcpy(keys[0].name, "Wireless Controller"); nkeys = 1; }
static conn_t *comes(void)
{
    uint8_t p[10] = { 0 }, q[11] = { 0, 11, 0 };
    memset(conns, 0, sizeof conns); sn = asked11 = asked13 = 0;
    memcpy(p, A, 6); p[9] = 1; ev(4, p, 10); run(20);
    memcpy(q + 3, A, 6); q[9] = 1; ev(3, q, 11); run(20);
    conn_t *c = conn_by_addr(A); assert(c && c->handle == 11);
    return c;
}
static void crypt(void) { uint8_t p[4] = { 0, 11, 0, 1 }; ev(8, p, 4); run(20); }
static void sig(const uint8_t *d, int n) { uint8_t a[64] = { 11, 0x20, (uint8_t)(n + 4), 0, (uint8_t)n, 0, 1, 0 }; memcpy(a + 8, d, (size_t)n); on_acl(a, n + 8); run(20); }

int main(void)
{
    st = ST_READY; key(A);
    /* it asks for the service list, gets none, and waits */
    conn_t *c = comes(); crypt();
    uint8_t list[8] = { 2, 1, 4, 0, 0x01, 0, 0x40, 0 }; sig(list, 8);
    run(500); assert(!asked11);                       /* it has its time first */
    run(400);
    if (asked11 != 1) { puts("it waits for the channels, and nobody opens them"); return 1; }
    /* and the way goes on: control channel open, then the other one */
    uint8_t yes[12] = { 3, 1, 8, 0, 0x70, 0, (uint8_t)lc11, (uint8_t)(lc11 >> 8) }; sig(yes, 12);
    uint8_t cq[8] = { 4, 2, 4, 0, (uint8_t)lc11, (uint8_t)(lc11 >> 8), 0, 0 }; sig(cq, 8);
    uint8_t cr[10] = { 5, 1, 6, 0, (uint8_t)lc11, (uint8_t)(lc11 >> 8), 0, 0, 0, 0 }; sig(cr, 10);
    assert(asked13 == 1);
    c->int_cfg = 3; chan_ready(c); assert(c->hello); run(15000); assert(asked11 == 1 && !count(0x0406));
    /* the link not encrypted yet: that comes first */
    comes(); run(900); assert(count(0x0411) == 1 && !asked11); crypt(); run(200); assert(!asked11); run(200); assert(asked11 == 1 && count(0x0411) == 1);
    /* encrypted late, and then it opens its channels itself: left alone */
    uint8_t own[8] = { 2, 1, 4, 0, 0x11, 0, 0x40, 0 };
    c = comes(); run(900); crypt(); run(100); sig(own, 8); assert(!c->outgoing); c->hello = 1; run(15000); assert(!asked11 && !asked13 && !count(0x0406));
    /* it was just doing the same, and our try is refused for that: not hung up, and helped once it is encrypted */
    c = comes(); run(900); uint8_t no[3] = { 0x23, 11, 0 }; ev(6, no, 3); run(100); assert(!count(0x0406) && nkeys == 1); crypt(); run(400); assert(asked11 == 1);
    /* its key is refused: as ever, the old key goes and it pairs anew; refused again, it is hung up */
    comes(); run(900); no[0] = 5; ev(6, no, 3); run(50); assert(!nkeys && count(0x0411) == 2); ev(6, no, 3); run(50); assert(count(0x0406) == 1); key(A);
    /* one that opens its channels itself is left alone */
    c = comes(); crypt(); sig(own, 8); run(5000); assert(!asked11 && !count(0x0411) && !count(0x0406));
    c->hello = 1; run(20000); assert(!asked11 && !count(0x0406));
    /* its reports come, though an answer about its channels was lost: it is in use */
    c = comes(); crypt(); sig(own, 8); c->reports = 100; run(20000); assert(!c->hello && !count(0x0406));
    /* one that is just pairing (picked in the menu, but it called first) is not disturbed */
    nkeys = 0; memcpy(pick_addr, A, 6); pick_t = ms; c = comes(); run(3000); assert(!asked11 && !count(0x0411) && !count(0x0406));
    /* its key is there now: from here on it has its 0.7 s, then it is helped as well */
    uint8_t lk[23] = { 0 }; memcpy(lk, A, 6); lk[22] = 4; ev(0x18, lk, 23); run(500); assert(nkeys == 1 && !asked11 && !count(0x0411)); crypt(); run(400); assert(asked11 == 1);
    /* nothing ever comes of it: hung up once, after 10 s */
    key(A); comes(); crypt(); run(9000); assert(!count(0x0406)); run(2000); assert(count(0x0406) == 1); run(20000); assert(count(0x0406) == 1);
    puts("Bluetooth, controllers that wait: ok");
    return 0;
}
