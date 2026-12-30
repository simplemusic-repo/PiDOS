/* v1.83 (issue #56): a removed Bluetooth controller stays removed until it is
 * picked in a search again, and a connected one shows its name. The real
 * bluetooth.c with a made-up radio. SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
static uint64_t now_ms(void);
static int tx(const uint8_t *b, int n);
#include "host.h"
#include <assert.h>
#include <stdio.h>
static uint64_t ms = 100000;
static uint64_t now_ms(void) { return ms; }

static struct { uint16_t op; uint8_t p[40]; int n; } log_[256]; static int ln, acl;
static int tx(const uint8_t *b, int n)
{
    if (b[0] == 2) { acl++; acl_credits++; return 0; }
    log_[ln].op = (uint16_t)(b[1] | b[2] << 8); log_[ln].n = b[3]; memcpy(log_[ln++].p, b + 4, b[3]);
    return 0;
}
static int count(uint16_t op) { int k = 0; for (int i = 0; i < ln; i++) k += log_[i].op == op; return k; }
static int last(uint16_t op) { for (int i = ln - 1; i >= 0; i--) if (log_[i].op == op) return i; return -1; }
static void ev(uint8_t code, const uint8_t *p, int n) { uint8_t e[260] = { code, (uint8_t)n }; memcpy(e + 2, p, n); on_event(e, n + 2); }
static int refuse_name;
static void run(int n)
{
    while (n--) {
        ms += 10; bt_step();
        if (cmd_wait) {
            uint16_t op = cmd_wait; uint8_t st_[4] = { op == 0x0419 && refuse_name ? 0x0c : 0, 1, (uint8_t)op, (uint8_t)(op >> 8) }, cc[4] = { 1, (uint8_t)op, (uint8_t)(op >> 8), 0 };
            int stat = op == 0x0419 || op == 0x0401 || op == 0x0405 || op == 0x0406 || op == 0x0409 || op == 0x040a || op == 0x0411 || op == 0x0413;
            if (stat) ev(0x0f, st_, 4); else ev(0x0e, cc, 4);
        }
    }
}
static const uint8_t A[6] = { 1, 2, 3, 4, 5, 6 }, B[6] = { 9, 8, 7, 6, 5, 4 };
static void calls(const uint8_t *a) { uint8_t p[10] = { 0 }; memcpy(p, a, 6); p[7] = 5; p[9] = 1; ev(4, p, 10); run(5); }
static void complete(const uint8_t *a, int h, int st_) { uint8_t p[11] = { (uint8_t)st_, (uint8_t)h, 0 }; memcpy(p + 3, a, 6); p[9] = 1; ev(3, p, 11); run(5); }
static void named(const uint8_t *a, const char *n) { uint8_t p[255] = { n ? 0 : 4 }; memcpy(p + 1, a, 6); if (n) strcpy((char *)p + 7, n); ev(7, p, 255); run(5); }
static void linkkey(const uint8_t *a) { uint8_t p[23] = { 0 }; memcpy(p, a, 6); memset(p + 6, 0x5a, 16); p[22] = 4; ev(0x18, p, 23); run(5); }
static void gone(int h) { uint8_t p[4] = { 0, (uint8_t)h, 0, 0x16 }; ev(5, p, 4); run(5); }
static void status(const char *want) { char t[80]; bt_status(t, 1); if (strcmp(t, want)) { printf("status \"%s\", expected \"%s\"\n", t, want); assert(0); } }
static void found_(const uint8_t *a) { uint8_t p[15] = { 1 }; memcpy(p + 1, a, 6); p[7] = 1; p[10] = 8; p[11] = 5; ev(2, p, 15); }
static void search(const uint8_t *a, const char *n) { bt_scan(); run(5); found_(a); run(5); assert(count(0x0419) == 0); uint8_t z = 0; ev(1, &z, 1); run(5); assert(count(0x0419) == 1); named(a, n); }

static int bt_pads(void) { int n = 0; for (int i = 0; i < MAXCONN; i++) n += conns[i].used && conns[i].handle != 0xffff; return n; }
int main(void)
{
    st = ST_READY; run(10); ln = 0;
    /* a stranger is not let in */
    calls(A); assert(count(0x040a) == 1 && !count(0x0409) && log_[last(0x040a)].p[6] == 0x0f && !conn_by_addr(A));
    /* found, picked, paired; its name is there already and is not asked again */
    ln = 0; search(A, "8BitDo SN30 Pro"); ln = 0;
    bt_pair(0); run(5); assert(count(0x0405) == 1);
    complete(A, 11, 0); assert(count(0x0411) == 1 && !count(0x0419)); linkkey(A);
    status("connected: 8BitDo SN30 Pro"); assert(nkeys == 1 && strstr(file_, "8BitDo SN30 Pro"));
    /* off and on again: let in; it is asked, as it may have changed its mode */
    gone(11); ln = 0; calls(A); assert(count(0x0409) == 1); complete(A, 12, 0); assert(count(0x0419) == 1);
    status("connected: 8BitDo SN30 Pro"); conn_t *c = conn_by_addr(A);
    c->hello = 1; c->ask = 3; c->bp.ok = 1; c->pad = PAD_UNKNOWN;
    named(A, "Pro Controller"); status("connected: Pro Controller"); assert(strstr(file_, "Pro Controller") && !c->ask && !c->bp.ok);
    /* and back: asked for its layout again */
    gone(12); calls(A); complete(A, 12, 0); c = conn_by_addr(A); c->hello = 1; c->pad = PAD_SWITCH; named(A, "8BitDo SN30 Pro");
    assert(c->ask == 1 && c->pad == PAD_UNKNOWN); status("connected: 8BitDo SN30 Pro");
    /* no answer, a refused question: the name it had stays */
    gone(12); calls(A); complete(A, 12, 0); named(A, 0); status("connected: 8BitDo SN30 Pro");
    gone(12); refuse_name = 1; calls(A); complete(A, 12, 0); refuse_name = 0; status("connected: 8BitDo SN30 Pro"); assert(!name_busy);
    /* one saved as "?" by an older version gets its name */
    nfound = 0; strcpy(keys[0].name, "?"); gone(12); calls(A); complete(A, 13, 0); status("connected: ?"); named(A, "8BitDo SN30 Pro"); status("connected: 8BitDo SN30 Pro"); assert(!strcmp(keys[0].name, "8BitDo SN30 Pro"));
    /* a silent one does not block the next */
    ms += 13000; gone(13); calls(A); complete(A, 13, 0); assert(name_busy); run(1300); assert(!name_busy);
    /* all removed: hung up, forgotten on the file_, and not let in again */
    ln = 0; bt_forget(); run(10); assert(count(0x0406) == 1 && count(0x0c12) == 1 && !nkeys && !strstr(file_, "8BitDo"));
    gone(13); status("pairings removed"); ln = 0; ms += 70000;
    for (int i = 0; i < 5; i++) calls(A);
    assert(count(0x040a) == 5 && !count(0x0409) && !bt_pads()); status("not paired: search first");
    /* searched and picked again: as the first time, also when it calls first */
    ln = 0; search(A, "8BitDo SN30 Pro"); bt_pair(0); run(5); complete(A, 0, 4); assert(!bt_pads());
    ln = 0; calls(A); assert(count(0x0409) == 1); complete(A, 14, 0); linkkey(A); assert(nkeys == 1); status("connected: 8BitDo SN30 Pro");
    calls(B); assert(!conn_by_addr(B));
    bt_forget(); run(10); gone(14); ln = 0; calls(A); assert(count(0x040a) == 1 && !count(0x0409));
    puts("Bluetooth pairing: ok");
    return 0;
}
