/* Switch Pro Controllers and their copies over Bluetooth (v1.99): one that sends
 * its reports as soon as it is asked for them; one that wants the longer start;
 * one that only ever answers; one that knows the simple mode only. The real
 * bluetooth.c with a made-up radio. SPDX-License-Identifier: GPL-2.0-only */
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
static void out(const uint8_t *b, int n);
static int tx(const uint8_t *b, int n)
{
    if (b[0] == 1) { said_[sn & 255].op = (uint16_t)(b[1] | b[2] << 8); memcpy(said_[sn++ & 255].p, b + 4, b[3] < 40 ? b[3] : 40); return 0; }
    acl_credits++;
    out(b, n);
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

enum { GOOD, LONG, MUTE, SIMPLE, SIMPLE_LATE, DEAD };
static int kind, full, simple, seen48, polls, cmds, b_down; static uint64_t last_cmd, least = 9999;
static conn_t *c;
static void in(uint8_t id, uint8_t sub)
{
    uint8_t p[50] = { 0xa1, id, 7, 0x8f, b_down ? 0x04 : 0, 0, 0, 0x00, 0x08, 0x7f, 0x00, 0x08, 0x7f, 0, 0x80, sub };   /* sticks in the middle */
    if (id == 0x3f) { uint8_t q[13] = { 0xa1, 0x3f, b_down ? 1 : 0, 0, 8, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80 }; on_hid(c, q, 13); return; }
    on_hid(c, p, 50);
}
static int due = -1; static uint8_t due_sub;
static void out(const uint8_t *b, int n)
{
    if (n < 21 || b[7] != 0x71 || b[9] != 0xa2 || b[10] != 1) return;
    uint8_t sub = b[20];
    cmds++; if (last_cmd && ms - last_cmd < least) least = ms - last_cmd; last_cmd = ms;
    if (sub == 0x48) seen48 = 1;
    if (sub == 0x03) { full = b[21] == 0x30; simple = b[21] == 0x3f; }
    if (sub == 0x00) polls++;
    due = 10; due_sub = sub;
}
static void go_on(int t)
{
    static int b_was;
    for (; t > 0; t -= 10) {
        run(10);
        if (kind != DEAD && due >= 0 && (due -= 10) < 0) in(0x21, due_sub);
        if (kind == GOOD && full && ms % 20 == 0) in(0x30, 0);
        if (kind == LONG && full && seen48 && ms % 20 == 0) in(0x30, 0);
        if ((kind == SIMPLE || (kind == SIMPLE_LATE && simple)) && b_down != b_was) in(0x3f, 0);
        b_was = b_down;
    }
}
static void begin(int k)
{
    static conn_t none; kind = k; full = simple = seen48 = polls = cmds = b_down = 0; due = -1; last_cmd = 0; least = 9999;
    c = &conns[0]; *c = none; c->used = 1; c->handle = 11; c->int_l = 0x41; c->int_r = 0x71; c->int_cfg = 3; strcpy(c->name, "Pro Controller");
    pad_hello(c); go_on(200); assert(c->pad == PAD_SWITCH || k == DEAD); least = 9999; go_on(4000);
}
static void press(const char *what, int within)
{
    for (int i = 0; i < 5; i++) {
        b_down = 1; go_on(within); assert((WANT(c) & 0xffff) == 1);
        b_down = 0; go_on(within); assert(!WANT(c));
    }
    printf("  ok     %s: button down and up within %d ms (commands %d, asked %d times)\n", what, within, cmds, polls);
}
int main(void)
{
    st = ST_READY; acl_credits = 4;
    begin(GOOD); assert(cmds == 2 && !c->sw_step); press("sends at once", 30); go_on(20000); assert(cmds == 2);
    begin(LONG); assert(c->sw_live && !polls && !simple && least >= 60); press("wants the longer start", 30);
    begin(MUTE); go_on(1000); assert(polls > 20 && !c->sw_live); press("only answers", 60); assert(acl_credits == 4);
    begin(SIMPLE_LATE); go_on(1000); press("simple mode only", 60); { int p = polls; go_on(1000); assert(c->sw_live && polls == p && simple && !full); }
    begin(SIMPLE); b_down = 1; go_on(20); assert(c->sw_live || WANT(c)); b_down = 0; go_on(20); assert(!WANT(c));
    begin(DEAD); go_on(60000); assert(cmds < 100);
    c->pad = PAD_DS4; cmds = 0; go_on(3000); assert(!cmds);                    /* others are left alone */
    puts("PASSED"); return 0;
}
