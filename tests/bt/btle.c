/* v1.85 (issue #60): Bluetooth LE controllers, the parts that need no other
 * side: the search among many, what a card's file keeps, the classic search as
 * before without LE, and nonsense from the air. The whole way - pairing,
 * reading, coming back - is tools/tests/btle, against another Bluetooth.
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
static uint16_t ops[4096]; static int on; static int has_le;
static int tx(const uint8_t *b, int n) { assert(n <= 260); if (b[0] == 1) ops[on++ & 4095] = (uint16_t)(b[1] | b[2] << 8); else { acl_credits = 4; le_credits = 8; } return 0; }
static int count(uint16_t op) { int k = 0; for (int i = 0; i < on; i++) k += ops[i] == op; return k; }
static void ev(uint8_t code, const uint8_t *p, int n) { uint8_t e[260] = { code, (uint8_t)n }; memcpy(e + 2, p, n); on_event(e, n + 2); }
static void run(int n)
{
    while (n--) {
        ms += 10; bt_step();
        if (!cmd_wait) continue;
        uint16_t op = cmd_wait; int le = op >> 10 == 8 || op == 0x0c6d;
        uint8_t s[4] = { 0, 1, (uint8_t)op, (uint8_t)(op >> 8) }, c[16] = { 1, (uint8_t)op, (uint8_t)(op >> 8), le && !has_le ? 1 : 0, 27, 0, 8 };
        if (op == 0x0401 || op == 0x0406 || op == 0x200d || op == 0x2019 || op == 0x2013) ev(0x0f, s, 4); else ev(0x0e, c, op == 0x2018 ? 12 : op == 0x2002 && has_le ? 7 : 4);
    }
}
static void adv(int kind, int type, uint8_t a0, uint8_t a1, const char *ad, int n) { uint8_t p[80] = { 2, 1, (uint8_t)kind, (uint8_t)type, a0, a1, 3, 4, 5, 0xc6, (uint8_t)n }; memcpy(p + 11, ad, n); p[11 + n] = 0xc0; ev(0x3e, p, 12 + n); }
#define ADV(k, t, a, b, s) adv(k, t, a, b, s, sizeof s - 1)

int main(void)
{
    uint8_t z = 0;
    /* a radio without LE: the search as it was, nothing of LE after the start */
    st = ST_CONFIG; run(30); assert(st == ST_READY && !le_ok);
    on = 0; bt_scan(); run(5); assert(count(0x0401) == 1); ev(1, &z, 1); assert(!scanning); run(1000); assert(!count(0x200b) && !count(0x200c));

    /* with LE: after the classic part 4 s of LE, and only controllers */
    has_le = 1; st = ST_CONFIG; run(40); assert(le_ok && le_mtu == 27 && le_credits == 8);
    on = 0; run(2000); assert(!count(0x200c));                                   /* none paired: it does not listen for any */
    bt_scan(); run(5); ev(1, &z, 1); run(5); assert(scanning && le_scan == 2);
    for (int i = 0; i < 70; i++) { ADV(0, 1, i, 9, "\x02\x01\x06\x03\x03\x0f\x18"); ADV(4, 1, i, 9, "\x05\x09Lamp"); }        /* the neighbours */
    ADV(0, 0, 1, 1, "\x02\x01\x06\x03\x02\x12\x18\x03\x19\xc4\x03"); ADV(4, 0, 1, 1, "\x19\x09Xbox Wireless Controller");
    ADV(0, 0, 2, 1, "\x02\x01\x06\x03\x02\x12\x18\x03\x19\xc1\x03"); ADV(4, 0, 2, 1, "\x09\x09Keyboard");
    ADV(0, 0, 3, 1, "\x02\x01\x06\x03\x02\x12\x18\x03\x19\xc2\x03"); ADV(4, 0, 3, 1, "\x06\x09Mouse");
    ADV(3, 0, 4, 1, "\x03\x19\xc4\x03");                                          /* only talks, cannot be connected */
    ADV(0, 1, 5, 1, "\x03\x03\x12\x18");                                          /* says no more than "HID", and no name */
    for (int i = 70; i < 140; i++) ADV(0, 1, i, 9, "\x02\x01\x06");
    assert(scanning); run(450); assert(!scanning && !le_phase && !le_scan);
    assert(nfound == 2 && !strcmp(bt_found_name(0), "Xbox Wireless Controller") && !strcmp(bt_found_name(1), "Bluetooth LE") && !count(0x0419));
    /* picked, and nobody is there: given up after 12 s */
    on = 0; bt_pair(0); run(20); assert(count(0x200d) == 1 && le_pending() && count(0x2018) == 12); run(1300); assert(count(0x200e) == 1);
    uint8_t no[19] = { 1, 2 }; ev(0x3e, no, 19); assert(!le_pending());
    /* a search picked from while it is running */
    bt_scan(); run(5); ev(1, &z, 1); run(5); ADV(0, 0, 1, 1, "\x03\x19\xc4\x03"); on = 0; bt_pair(0); run(5); assert(!scanning && !le_scan && count(0x200c) == 1 && count(0x200d) == 1);
    ev(0x3e, no, 19); run(5);

    /* the card's file: classic and LE side by side; a broken line is left out, not half taken */
    nkeys = 0; static lkey_t was[3];
    for (int i = 0; i < 3; i++) { lkey_t *k = &keys[nkeys++]; memset(k, 0, sizeof *k); for (int j = 0; j < 16; j++) { k->key[j] = rand(); if (i) k->irk[j] = rand(); } for (int j = 0; j < 6; j++) k->addr[j] = rand(); k->type = 4;
        if (i) { k->le = 1; k->atype = i - 1; k->type = 14 + i - 1; k->ediv[0] = 7; k->rnd[7] = 9; } strcpy(k->name, i ? "Xbox Wireless Controller" : "DS4 E 12"); }
    memcpy(was, keys, sizeof was); keys_save(); memset(keys, 0, sizeof keys); nkeys = 0; keys_load();
    assert(nkeys == 3 && !memcmp(was, keys, sizeof was));
    assert(!key_find(was[1].addr) && key_find(was[0].addr) && le_key(was[1].addr, 0) && !le_key(was[1].addr, 1) && !le_key(was[0].addr, 0));
    for (int cut = 1; cut < 60; cut++) { char sv[2100]; int sn = filen_; memcpy(sv, file_, sn); filen_ -= cut; nkeys = 0; memset(keys, 0, sizeof keys); keys_load(); assert(nkeys == 3 || nkeys == 2); memcpy(file_, sv, sn); filen_ = sn; }
    nkeys = 8; for (int i = 0; i < 8; i++) { keys[i] = was[1]; memset(keys[i].name, 'x', 31); keys[i].name[31] = 0; } keys_save();       /* eight long ones fit */

    /* nonsense from the air, in every state: never outside its memory (run with -fsanitize=address too) */
    nkeys = 1; keys[0] = was[1];
    for (int r = 0; r < 3000; r++) {
        memset(conns, 0, sizeof conns); memset(les, 0, sizeof les); qh = qt; cmd_wait = 0; nkeys = r & 1; keys[0] = was[1]; le_scan = 0;
        conn_t *c = &conns[1]; le_t *l = &les[1];
        c->used = c->le = 1; c->handle = 0x40; c->outgoing = r >> 1 & 1; memcpy(c->addr, was[1].addr, 6); strcpy(c->name, "Xbox"); l->mtu = 23; l->step_t = ms;
        l->sm = rand() % (SM_DONE + 1); l->g = rand() % (G_DEAD + 1); l->nsvc = rand() % 5; l->isvc = l->nsvc ? rand() % l->nsvc : 0;
        for (int i = 0; i < l->nsvc; i++) { l->svc[i][0] = rand(); l->svc[i][1] = rand(); }
        l->nch = rand() % (LE_CHARS + 1); for (int i = 0; i < l->nch; i++) { l->ch[i].decl = i * 3; l->ch[i].val = i * 3 + 1; l->ch[i].uuid = rand() & 1 ? 0x2a4d : 0x2a4b; l->ch[i].type = 1; }
        if (l->g == G_MAP && le_char(l, 0, 0x2a4b) < 0) l->g = G_SVC;
        l->cur = l->nch ? rand() % l->nch : 0; if (l->g >= G_REF && l->g <= G_ON && !l->nch) l->g = G_SVC;
        c->bp.ok = rand() % 3; le_pooln = rand() % 97;
        for (int k = 0; k < 40 && c->used; k++) {
            uint8_t a[300]; int n = rand() % 250; for (int i = 0; i < n + 8; i++) a[i] = rand();
            static const uint8_t op[] = { 1, 3, 5, 7, 9, 11, 13, 19, 27, 29, 2, 8 };
            a[0] = 0x40; a[1] = rand() % 5 ? 0x20 : 0x10; a[2] = n + 4; a[3] = 0; if (rand() % 8) { a[4] = n; a[5] = 0; } a[6] = 4 + rand() % 3; a[7] = 0; a[8] = a[6] == 4 ? op[rand() % 12] : rand() % 16; if (rand() & 1) a[9] = rand() % 24;
            if (rand() % 6) on_acl(a, n + 8); else { a[0] = 0x3e; if (rand() & 1) a[0] = rand() % 0x40; a[1] = n; a[2] = rand() % 4; if (a[0] != 0x0e && a[0] != 0x02 && a[0] != 0x22 && a[0] != 0x13) on_event(a, n + 2); }
            run(1);
        }
    }
    puts("Bluetooth LE: ok");
    return 0;
}
