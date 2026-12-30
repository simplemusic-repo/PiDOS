/* v1.80 (issue #56): Bluetooth controllers read as they say themselves, with
 * the real bluetooth.c and a made-up radio: an 8BitDo in its X-input mode and in
 * its D-input mode, an Xbox controller of the newer kind; the PS4's and the
 * Switch's as ever. SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
static uint64_t now_ms(void);
static int tx(const uint8_t *b, int n);
#include "host.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint64_t ms = 100000;
static uint64_t now_ms(void) { return ms; }

/* ---- the controller's side: L2CAP and an SDP server ---- */
static uint8_t desc[600]; static unsigned desc_n; static int sdp_mode, cut, asked; static conn_t *C; static uint16_t ch[4];   /* 0 answers, 1 refuses the channel, 2 is silent, 3 answers "error" */
static void in(uint16_t cid, const uint8_t *p, int n)            /* to us, in pieces of `cut` bytes */
{
    uint8_t f[1100]; int first = cut && n + 4 > cut ? cut : n + 4, o = 0;
    uint8_t w[1000] = { (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)cid, (uint8_t)(cid >> 8) }; memcpy(w + 4, p, n);
    for (int k = first; o < n + 4; o += k) {
        if (k > n + 4 - o) k = n + 4 - o;
        f[0] = 0x0b; f[1] = o ? 0x10 : 0x20; f[2] = (uint8_t)k; f[3] = 0; memcpy(f + 4, w + o, k); on_acl(f, k + 4);
    }
}
static void sig(uint8_t code, uint8_t id, const uint8_t *d, int n) { uint8_t b[64] = { code, id, (uint8_t)n, 0 }; memcpy(b + 4, d, n); int c = cut; cut = 0; in(1, b, n + 4); cut = c; }
static struct { uint8_t b[320]; int n; } pq[32]; static int qh, qt;
static int tx(const uint8_t *b, int n) { if (b[0] == 2) { memcpy(pq[qt & 31].b, b, n); pq[qt++ & 31].n = n; acl_credits++; } return 0; }
static void peer(const uint8_t *b, int n)
{
    uint16_t cid = (uint16_t)(b[7] | b[8] << 8); const uint8_t *p = b + 9; n -= 9;
    if (cid == 1) {
        const uint8_t *d = p + 4;
        if (p[0] == 2) {                                          /* open a channel */
            uint8_t r[8] = { 0x70, 0, d[2], d[3], 0, 0, 0, 0 };
            assert(d[0] == 1);                                    /* ours to SDP */
            if (sdp_mode == 1) { r[0] = 0; r[4] = 2; }
            if (sdp_mode == 2) return;
            sig(3, p[1], r, 8);
            if (!r[4]) { uint8_t c[4] = { d[2], d[3], 0, 0 }; sig(4, 9, c, 4); }
        } else if (p[0] == 4) { uint8_t r[6] = { (uint8_t)C->sdp_l, (uint8_t)(C->sdp_l >> 8), 0, 0, 0, 0 }; if (d[0] == 0x70) sig(5, p[1], r, 6); }
        else if (p[0] == 6) { assert(d[0] == 0x70); sig(7, p[1], d, 4); }
        return;
    }
    if (cid != 0x70) return;                                      /* greetings to the HID channels */
    asked++;
    assert(p[0] == 6 && n == 5 + p[4] && !memcmp(p + 5, "\x35\x03\x19\x11\x24", 5) && !memcmp(p + 12, "\x35\x03\x09\x02\x06", 5));
    if (sdp_mode == 3) { uint8_t e[7] = { 1, p[1], p[2], 0, 2, 0, 3 }; in(C->sdp_l, e, 7); return; }
    /* 35 xx 35 xx 09 02 06 35 xx 35 xx 08 22 26 hh ll descriptor */
    static uint8_t a[700]; int an = 0; const uint8_t hd[] = { 0x36, 1, 90, 0x36, 1, 87, 9, 2, 6, 0x36, 1, 81, 0x36, 1, 78, 8, 0x22, 0x26, (uint8_t)(desc_n >> 8), (uint8_t)desc_n };
    memcpy(a, hd, sizeof hd); an = sizeof hd; memcpy(a + an, desc, desc_n); an += desc_n;
    int at = p[17] ? p[18] << 8 | p[19] : 0, max = p[10] << 8 | p[11], k = an - at < max ? an - at : max; if (k > 133) k = 133;
    uint8_t r[400] = { 7, p[1], p[2], 0, 0, 0, (uint8_t)k }; memcpy(r + 7, a + at, k); int l = 7 + k;
    if (at + k < an) { r[l++] = 2; r[l++] = (uint8_t)((at + k) >> 8); r[l++] = (uint8_t)(at + k); } else r[l++] = 0;
    r[4] = (uint8_t)(l - 5); in(C->sdp_l, r, l);
}
static void run(int n) { while (n--) { ms += 10; sdp_service(); while (qh != qt) { peer(pq[qh & 31].b, pq[qh & 31].n); qh++; } } }
static void connect_(const char *name)
{
    memset(conns, 0, sizeof conns); sdp_who = 0; asked = 0; qh = qt; R = J = 0;
    C = &conns[0]; C->used = 1; C->handle = 0x0b; C->addr[0] = 5; strcpy(C->name, name);
    C->ctl_l = 0x50; C->ctl_r = 0x51; C->int_l = 0x52; C->int_r = 0x53; C->ctl_cfg = C->int_cfg = 3; next_cid = 0x60;
    chan_ready(C);
}
static void rep(const uint8_t *r, int n) { uint8_t b[80] = { 0xa1 }; memcpy(b + 1, r, n); int c = cut; cut = 0; ms += 100; in(C->int_l, b, n + 1); ms += 100; cut = c; }
enum { L = 0x0300, RT = 0x0003, U = 0x0100, D = 0x0001 };

/* ---- descriptors, put together here ---- */
static void d1(int a) { desc[desc_n++] = (uint8_t)a; }
static void it(int tag, int v) { d1(tag | (v > 127 || v < 0 ? 2 : 1)); d1(v); if (v > 127 || v < 0) d1(v >> 8); }
static void it4(int tag, uint32_t v) { d1(tag | 3); for (int i = 0; i < 4; i++) d1(v >> 8 * i); }
static void inp(int size, int count, int flags) { it(0x74, size); it(0x94, count); it(0x80, flags); }
static void top(void) { desc_n = 0; it(4, 1); it(8, 5); it(0xa0, 1); it(0x84, 1); }
static void xbox(int newer)
{
    top();
    it(8, 1); it(0xa0, 0); it(8, 0x30); it(8, 0x31); it(0x14, 0); it4(0x24, 65535); inp(16, 2, 2); d1(0xc0);
    it(8, 1); it(0xa0, 0); it(8, newer ? 0x32 : 0x33); it(8, newer ? 0x35 : 0x34); inp(16, 2, 2); d1(0xc0);
    for (int k = 0; k < 2; k++) { it(4, newer ? 2 : 1); it(8, newer ? 0xc5 - k : k ? 0x35 : 0x32); it(0x24, 1023); inp(10, 1, 2); it(0x24, 0); inp(6, 1, 3); }
    it(4, 1); it(8, 0x39); it(0x14, 1); it(0x24, 8); inp(4, 1, 0x42); inp(4, 1, 3);
    it(4, 9); it(0x18, 1); it(0x28, newer ? 15 : 10); it(0x14, 0); it(0x24, 1); inp(1, newer ? 15 : 10, 2); inp(newer ? 1 : 6, 1, 3);
    if (newer) { it(4, 12); it(8, 0x224); inp(1, 1, 2); inp(7, 1, 3); }
    it(4, 1); it(8, 0x80); it(0x84, 2); it(0xa0, 0); it(8, 0x85); inp(1, 1, 2); inp(7, 1, 3); d1(0xc0);
    it(4, 15); it(8, 0x21); it(0x84, 3); it(0xa0, 2); it(8, 0x97); it(0x74, 8); it(0x94, 8); it(0x90, 2); d1(0xc0);      /* the motors: output, not counted */
    d1(0xc0); d1(0);
}
static void dinput(int ids)                                       /* hat, sticks, triggers, 15 buttons */
{
    desc_n = 0; it(4, 1); it(8, 5); it(0xa0, 1); if (ids) it(0x84, 3);
    it(8, 0x39); it(0x14, 0); it(0x24, 7); inp(4, 1, 0x42); inp(4, 1, 3);
    it(0x24, 255); it(8, 0x30); it(8, 0x31); it(8, 0x32); it(8, 0x35); inp(8, 4, 2);
    it(4, 2); it(8, 0xc4); it(8, 0xc5); inp(8, 2, 2);
    it(4, 9); it(0x18, 1); it(0x28, 16); it(0x24, 1); inp(1, 16, 2); d1(0xc0);
}
static const char *const DS = "Wireless Controller";
int main(void)
{
    for (cut = 0; cut <= 64; cut += 27) {                         /* whole, and in pieces of 27 and 54 bytes */
        /* X-input: what issue #56 saw - the stick's noise is no direction, the buttons are where they belong */
        xbox(0); assert(desc_n > 130); connect_("8BitDo SN30 Pro");
        uint8_t x[17] = { 1, 0x07, 0x80, 0xf9, 0x7f, 0, 0x80, 0, 0x80 };
        rep(x, 17); assert(!J && !R);                             /* before it has said anything: nothing */
        run(60); assert(C->ask == 3 && asked >= 2 && !C->sdp_l && !sdp_who);
        for (int i = 0; i < 256; i++) { x[1] = (uint8_t)i; x[3] = (uint8_t)(i * 7); rep(x, 17); assert(!J && !R); }
        static const uint32_t want[10] = { 1, 2, 4, 8, 16, 32, 256, 512, 1024, 2048 };
        for (int i = 0; i < 10; i++) { x[14] = (uint8_t)(1 << i); x[15] = (uint8_t)(1 << i >> 8); rep(x, 17); assert(R == want[i] && !J); }
        x[14] = x[15] = 0;
        for (int i = 1; i <= 8; i++) { x[13] = (uint8_t)i; rep(x, 17); assert(!R); int l = !!(J & 0x200), r = !!(J & 2), u = l ^ !!(J & 0x100), d = r ^ (J & 1); assert(u == (i == 8 || i < 3) && r == (i > 1 && i < 5) && d == (i > 3 && i < 7) && l == (i > 5)); }
        x[13] = 0;
        x[2] = 0; rep(x, 17); assert(J == L); x[2] = 0xff; rep(x, 17); assert(J == RT); x[2] = 0x80; x[4] = 0; rep(x, 17); assert(J == U); x[4] = 0xf0; rep(x, 17); assert(J == D); x[4] = 0x80;
        x[9] = 0xff; x[10] = 3; rep(x, 17); assert(R == 64); x[9] = x[10] = 0; x[12] = 3; rep(x, 17); assert(R == 128); x[12] = 0;
        uint8_t home[2] = { 2, 1 }; x[14] = 1; rep(x, 17); rep(home, 2); assert(R == 4097); home[1] = 0; rep(home, 2); assert(R == 1); x[14] = 0; rep(x, 17); assert(!R);
        uint8_t bat[2] = { 4, 0x55 }; rep(bat, 2); assert(!R && !J);

        /* D-input: A is on the right */
        dinput(1); connect_("8Bitdo SN30 Pro"); run(60); assert(C->ask == 3 && C->bp.ok == 1);
        uint8_t y[10] = { 3, 0x0f, 0x7f, 0x7f, 0x7f, 0x7f, 0, 0 }; rep(y, 10); assert(!R && !J);
        static const uint32_t wd[16] = { 2, 1, 4096, 8, 4, 0, 16, 32, 64, 128, 256, 512, 4096, 1024, 2048, 0 };
        for (int i = 0; i < 16; i++) { y[8] = (uint8_t)(1 << i); y[9] = (uint8_t)(1 << i >> 8); rep(y, 10); assert(R == wd[i] && !J); }
        y[8] = y[9] = 0; y[1] = 6; rep(y, 10); assert(J == L); y[1] = 0x0f; y[2] = 255; rep(y, 10); assert(J == RT); y[2] = 0x7f;
        y[6] = 200; rep(y, 10); assert(R == 128);
        /* the same without report ids */
        dinput(0); connect_("Some Gamepad"); run(60); assert(C->ask == 3 && !C->bp.ids);
        uint8_t z[9] = { 0x0f, 0x7f, 0x7f, 0x7f, 0x7f, 0, 0, 1, 0 }; rep(z, 9); assert(R == 1 && !J); z[7] = 2; z[0] = 0; rep(z, 9); assert(R == 2 && J == U);

        /* a newer Xbox controller */
        xbox(1); connect_("Xbox Wireless Controller"); run(60); assert(C->ask == 3);
        uint8_t w[18] = { 1, 1, 0x80, 0xff, 0x7f, 0, 0x80, 0, 0x80 }; rep(w, 18); assert(!R && !J);
        static const uint32_t wn[15] = { 1, 2, 0, 4, 8, 0, 16, 32, 64, 128, 256, 512, 4096, 1024, 2048 };
        for (int i = 0; i < 15; i++) { w[14] = (uint8_t)(1 << i); w[15] = (uint8_t)(1 << i >> 8); rep(w, 17); assert(R == wn[i] && !J); }
        w[14] = w[15] = 0; w[16] = 1; rep(w, 17); assert(R == 256);
    }
    cut = 0;
    /* the ones we know are not asked, and read as before */
    connect_(DS); run(500); assert(!asked && !C->ask);
    uint8_t d[10] = { 1, 128, 128, 128, 128, 0x28, 0x01, 0, 0, 0 }; rep(d, 10); assert(R == (1 | 16) && !J && C->pad == PAD_DS4); d[1] = 0; d[5] = 8; d[6] = 0; rep(d, 10); assert(J == L && !R);
    connect_("Pro Controller"); run(500); assert(!asked);
    uint8_t s[12] = { 0x3f, 2, 0, 8, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80 }; rep(s, 12); assert(R == 2 && C->pad == PAD_SWITCH);
    /* a PS4's by another name says so, and is read as one */
    top(); it(0x14, 0); it(0x24, 255); it(8, 0x30); it(8, 0x31); it(8, 0x32); it(8, 0x35); inp(8, 4, 2); it(8, 0x39); it(0x24, 7); inp(4, 1, 0x42);
    it(4, 9); it(0x18, 1); it(0x28, 14); it(0x24, 1); inp(1, 14, 2); it(4, 1); it(8, 0x33); it(8, 0x34); it(0x24, 255); inp(6, 1, 3); inp(8, 2, 2); d1(0xc0);
    connect_("PS4 Clone"); run(60); assert(C->ask == 3 && C->bp.ok == 2); d[1] = 128; d[5] = 0x28; rep(d, 10); assert(R == 1 && C->pad == PAD_DS4);
    /* one that does not say: after at most three seconds as before */
    for (sdp_mode = 1; sdp_mode <= 3; sdp_mode++) {
        memset(known, 0, sizeof known); known_n = 0;
        connect_("Mystery"); run(350); assert(C->ask == 4 && !sdp_who); rep(d, 10); assert(R == 1 && C->pad == PAD_DS4);
    }
    /* it did before: then as it said then */
    sdp_mode = 0; xbox(0); connect_("8BitDo SN30 Pro"); run(60); sdp_mode = 2; connect_("8BitDo SN30 Pro"); run(350); assert(C->ask == 3 && C->bp.ok == 1);
    /* gone while it is asked; the next one is asked all the same */
    connect_("8BitDo SN30 Pro"); run(20); assert(sdp_who == C); C->used = 0; run(5); sdp_mode = 0; connect_("8BitDo SN30 Pro"); run(60); assert(C->ask == 3 && asked);
    /* nonsense: never outside its memory */
    srand(1); static struct btpad p; for (int i = 0; i < 300000; i++) { uint8_t r[90]; unsigned n = rand() % 90; for (unsigned k = 0; k < n; k++) r[k] = k < desc_n && rand() % 8 ? desc[k] : (uint8_t)rand(); uint8_t *h = malloc(n + 1); memcpy(h, r, n); if (btp_parse(&p, h, n, 0)) { uint32_t raw; int dir; for (int k = 0; k < 5; k++) { unsigned m = rand() % 20; uint8_t *e = malloc(m + 1); memset(e, rand(), m); btp_read(&p, (uint8_t)k, e, m, &raw, &dir); free(e); } } free(h); }
    puts("Bluetooth controllers: ok");
    return 0;
}
