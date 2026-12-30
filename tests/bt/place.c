/* A Bluetooth controller calls, and is gone before we say yes: its place has
 * to be free again, and paired LE controllers are looked for as before. The
 * real bluetooth.c with a made-up radio. SPDX-License-Identifier: GPL-2.0-only */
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
static void ev(uint8_t code, const uint8_t *p, int n) { uint8_t e[260] = { code, (uint8_t)n }; memcpy(e + 2, p, (size_t)n); on_event(e, n + 2); }
static int accept_fails;
static void run(int t)
{
    for (; t > 0; t -= 10) {
        ms += 10; bt_step();
        if (!cmd_wait) continue;
        uint16_t op = cmd_wait; uint8_t s[4] = { op == 0x0409 && accept_fails ? 0x02 : 0, 1, (uint8_t)op, (uint8_t)(op >> 8) }, c[4] = { 1, (uint8_t)op, (uint8_t)(op >> 8), 0 };
        if (op == 0x0405 || op == 0x0406 || op == 0x0409 || op == 0x0419) ev(0x0f, s, 4); else ev(0x0e, c, 4);
    }
}
static void calls(int k) { uint8_t p[10] = { (uint8_t)k, 2, 3, 4, 5, 6 }; p[9] = 1; ev(4, p, 10); }
static void complete(int k, int h) { uint8_t p[11] = { 0, (uint8_t)h, 0, (uint8_t)k, 2, 3, 4, 5, 6 }; p[9] = 1; ev(3, p, 11); }
static int hung(int h) { int k = 0; for (int i = 0; i < 24; i++) k += q[i].op == 0x0406 && q[i].p[0] == h; return k; }
static int taken(void) { int n = 0; for (int i = 0; i < MAXCONN; i++) n += conns[i].used; return n; }

int main(void)
{
    st = ST_READY; le_ok = 1; nkeys = 6;
    for (int i = 0; i < 6; i++) { memset(&keys[i], 0, sizeof keys[i]); uint8_t a[6] = { (uint8_t)(i + 1), 2, 3, 4, 5, 6 }; memcpy(keys[i].addr, a, 6); strcpy(keys[i].name, "Pad"); }
    keys[5].le = 1; keys[5].addr[0] = 0x77;                    /* a paired LE one, away */
    run(300); assert(le_scan == 1);                            /* it is being looked for */
    /* a classic one calls and is gone */
    accept_fails = 1; calls(1); run(300); int left = taken(), look = le_scan;
    /* so do three more; then the fifth comes for real */
    for (int k = 2; k <= 4; k++) { calls(k); run(100); }
    accept_fails = 0; calls(5); run(50); complete(5, 20); run(50);
    uint8_t a5[6] = { 5, 2, 3, 4, 5, 6 }; int in = conn_by_addr(a5) != NULL;
    if (left || !look || !in) {
        printf("gone, but its place is taken: %d; LE ones looked for: %s; after four of them the next one gets in: %s\n", left, look ? "yes" : "no", in ? "yes" : "no");
        return 1;
    }
    /* two call together, the first is gone: the second keeps its place */
    accept_fails = 1; calls(1); calls(2); while (cmd_wait != 0x0409) { ms += 10; bt_step(); }
    uint8_t s[4] = { 2, 1, 0x09, 0x04 }; ev(0x0f, s, 4); accept_fails = 0; run(50);
    uint8_t a1[6] = { 1, 2, 3, 4, 5, 6 }, a2[6] = { 2, 2, 3, 4, 5, 6 };
    assert(!conn_by_addr(a1) && conn_by_addr(a2)); complete(2, 21); run(50); assert(conn_by_handle(21) && taken() == 2);
    /* one calls twice, one of the two is refused, and its link comes: not left hanging */
    calls(4); calls(4); for (int i = 0; cmd_wait != 0x0409; i++) { assert(i < 1000); ms += 10; bt_step(); }
    ev(0x0f, s, 4); run(50); complete(4, 22); run(50);
    assert(conn_by_handle(22) || hung(22)); assert(!hung(21) && conn_by_handle(21));
    puts("Bluetooth, a place that is free again: ok");
    return 0;
}
