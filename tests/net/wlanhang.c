/* the real wlan.c against a made-up chip. While
 * the share is copied the firmware stops: no frame in, no room for one out.
 * The driver has to notice, print the firmware's last words and start the chip
 * again, with the network above kept; and never do so while all is well.
 */
#include <stdint.h>
#include <stdio.h>
static uint64_t T = 1000000;
static uint64_t us_now(void) { return T += 2; }
static int cmd53(int fn, int write, uint32_t addr, int incr, uint8_t *buf, uint32_t len);
static int cmd52(int fn, int write, uint32_t addr, uint8_t in, uint8_t *out) { if (out) *out = 0; return 0; }
#include "wlan_host.c"
#include <stdarg.h>
#include <stdlib.h>
static int bad, links, down; static char said[20000];
void kprintf(const char *f, ...) { va_list v; va_start(v, f); vsnprintf(said + strlen(said), sizeof said - strlen(said), f, v); va_end(v); }
int bt_gpio(uint32_t g, uint32_t v) { return 0; }
uint32_t net_emmc_clock(void) { return 200000000; }
int net_english(void) { return 1; }
volatile int bm_bt_enable = 1;
int bm_fat_find(const char *p, bm_file_t *f) { return -1; }
int bm_fat_read(const bm_file_t *f, void *d, uint32_t n) { return -1; }
void bm_net_link(int up) { links++; if (!up) down++; }

static uint8_t ram[512 * 1024];
static uint8_t q[64][256]; static int qr, qw;
static int dead, mute, cmds_open, cmds_most, cmds, data; static uint8_t max_ = 20;
static uint16_t open_id;
static uint32_t sent_len[16];                       /* v1.95: what went over the bus, by channel */
static int fc, fc_irq, fc_ack, pushed, asleep;      /* v1.88: "no more data", data that came all the same */
static void out(int chan, const uint8_t *p, int n)
{
    uint8_t *f = q[qw++ % 64]; int l = 12 + n; memset(f, 0, 256);
    put16(f, l); put16(f + 2, ~l & 0xffff); put32(f + 4, (uint32_t)chan << 8 | 12u << 24); put32(f + 8, (uint32_t)max_ << 8 | (fc ? 4u : 0) | 0x80u);
    memcpy(f + 12, p, n);
}
static void answer(void) { uint8_t a[20] = { 0 }; put32(a, 1); put32(a + 8, (uint32_t)open_id << 16); out(0, a, 20); cmds_open = 0; }
/* A 43455 joining an access point. Answer commands immediately, including
   the indexed, little-endian btc_params query. */
static const char *version;
static int reads51, writes51, refuse51;
static uint32_t param51;
static void radio_answer(const uint8_t *buf)
{
    uint8_t a[80] = { 0 };
    uint32_t op = get32(buf + 12), n = get32(buf + 16);
    const uint8_t *s = buf + 28;
    memcpy(a, buf + 12, 16);
    int l = 4;
    if (op == 262 && n >= 4 && !memcmp(s, "ver", 4)) {
        l = strlen(version) + 1;
        memcpy(a + 16, version, l);
    } else if ((op == 262 || op == 263) && n >= 11 && !memcmp(s, "btc_params", 11)) {
        if (n != (op == 262 ? 15 : 19) || get32(s + 11) != 51) bad++;
        else if (op == 262) { reads51++; put32(a + 16, param51); }
        else { writes51++; param51 = get32(s + 15); }
        if (refuse51) { a[8] |= 1; put32(a + 12, -23); }
    }
    max_ = (uint8_t)(buf[4] + 21);
    out(0, a, 16 + l);
}
static int cmd53(int fn, int write, uint32_t addr, int incr, uint8_t *buf, uint32_t len)
{
    static uint8_t *cur; static int at;
    T += 5 + len / 12;
    if (fn == 1) {
        uint32_t a = (sbwin & 0xffff8000u) + (addr & 0x7fff);
        if (!write) { if (a + len <= sizeof ram) memcpy(buf, ram + a, len); else { memset(buf, 0, len); if (a == 0x18002000u + SD_INTSTATUS && !dead) { put32(buf, (qr != qw ? I_HMB_FRAME : 0) | (fc_irq ? I_HMB_FC_STATE : 0) | (fc_ack ? I_HMB_FC_CHANGE : 0)); fc_ack = 0; } } }
        return 0;
    }
    if (write) {
        sent_len[buf[5] & 15] = len;
        if (dead) return 0;
        if (version && !(buf[5] & 15)) { radio_answer(buf); return 0; }
        if ((buf[5] & 15) == 2 && (fc || fc_irq)) pushed++;
        if (asleep) { if ((buf[5] & 15) == 0) { cmds_open = 1; open_id = (uint16_t)(get32(buf + 20) >> 16); max_ = (uint8_t)(buf[4] + 21); } else data++; return 0; }
        if ((buf[5] & 15) == 0) { cmds++; if (++cmds_open > cmds_most) cmds_most = cmds_open; open_id = (uint16_t)(get32(buf + 20) >> 16); }
        else if (++data % 4 == 0 && !mute) { uint8_t p[40] = { 0x20, 0, 0, 0, 2 }; max_ = (uint8_t)(buf[4] + 21); out(2, p, 40); }     /* the PC's answer */
        max_ = (uint8_t)(buf[4] + 21);
        return 0;
    }
    if (len == 64) { if (dead || qr == qw) { memset(buf, 0, 64); return 0; } cur = q[qr++ % 64]; memcpy(buf, cur, 64); return 0; }
    memset(buf, 0, len); memcpy(buf, cur + 64, len < 192 ? len : 192);
    return 0;
}
static void start(void)
{
    static core_t sd = { 0x829, 0, 0x18002000u, 0 };
    c_sdio = &sd; chip_id = 43430; ram_base = 0; ram_size = sizeof ram;
    st = S_RUN; w_state = BM_WLAN_CONNECTED; link_up = keyed = 1; events_ok = 1;
    scpy(w_cur_ssid, "Home", 33); scpy(w_join_ssid, "Home", 33); scpy(w_join_pw, "geheim12", 65); w_join_secure = 1;
    tx_seq = 0; tx_max = 20; dead = mute = 0; qr = qw = 0; cmds_open = 0; wake_due = wake_out = wake_lost = 0; wake_ok = 1; said[0] = 0; links = down = 0; fc = fc_irq = fc_ack = pushed = asleep = 0; fc_reset(); fc_n = fc_us = fc_late = 0; held_until = 0; w_want_on = w_want_join = 0; txq_rd = txq_wr;
    /* the firmware's own notes, as in the real chip */
    put32(ram + sizeof ram - 65536 - 4, 0x4000);
    put32(ram + 0x4000, 0x403); put32(ram + 0x4004, 0x5000); put32(ram + 0x4010, 0); put32(ram + 0x4014, 0x6000);
    put32(ram + 0x5000, 4); put32(ram + 0x5004, 0x1234); put32(ram + 0x5000 + 76, 0x1234); put32(ram + 0x5000 + 72, 0x4321);
    put32(ram + 0x6008, 0x7000); put32(ram + 0x600c, 1024); const char *c = "000123.4 wl0: hello\r\nTRAP here\r\n"; put32(ram + 0x6010, strlen(c)); memset(ram + 0x7000, 0, 1024); memcpy(ram + 0x7000, c, strlen(c));
}
static void go_on(double s, int copy, int hears)
{
    static uint8_t e[1514] = { 2, 0, 0, 0, 0, 1 }; uint64_t end = T + (uint64_t)(s * 1e6), nx = T, an = T;
    while (T < end && st == S_RUN) {
        if (copy && txq_wr - txq_rd < 8 && T >= nx) { bm_wlan_tx(e, sizeof e); nx = T + (uint64_t)copy; }
        if (cmds_open && !mute && !dead && T - an > 20000) { answer(); an = T; }
        if (!cmds_open) an = T;
        static uint64_t h; if (hears && !dead && T - h > 200000) { uint8_t p[40] = { 0x20, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }; h = T; out(2, p, 40); }
        bm_wlan_service(); T += 50;
    }
}
static void check(const char *what, int ok) { printf("  %s %s\n", ok ? "ok    " : "FAILED", what); bad += !ok; }
/* v1.98 (issue #73): a search asked for in the menu; the chip tells of one network
   after 0.3 s and ends after 2.5 s (ends = 0: never) */
static void escan(uint32_t status, const char *ssid)
{
    uint8_t p[4 + 72 + 12 + 128] = { 0 }; uint8_t *e = p + 4, *m = e + 24, *d = m + 48;
    e[12] = 0x88; e[13] = 0x6c; e[18] = 0; e[19] = 0; e[20] = 0x10; e[21] = 0x18; e[22] = 0; e[23] = 1;
    p[0] = 0x20;
    m[7] = EV_ESCAN; m[11] = (uint8_t)status; m[23] = ssid ? 140 : 12;
    put16(d + 8, scan_sync);
    if (ssid) { put16(d + 10, 1); put32(d + 12 + 4, 128); d[12 + 8] = 2; d[12 + 18] = (uint8_t)strlen(ssid); memcpy(d + 12 + 19, ssid, strlen(ssid)); put16(d + 12 + 72, 6); put16(d + 12 + 78, (uint32_t)-50); }
    out(1, p, ssid ? (int)sizeof p : 4 + 72 + 12);
}
static double search(int ends)
{
    said[0] = 0; w_nnets = 0; w_want_scan = 1;
    uint64_t a = T; int told = 0, over = 0;
    do {
        bm_wlan_service(); T += 50;
        if (!told && scanning && T - a > 300000) { told = 1; escan(8, "Home"); }
        if (ends && told && !over && T - a > 2500000) { over = 1; escan(0, 0); }
    } while (bm_wlan_scanning() && T - a < 40000000);
    return (T - a) / 1e6;
}
static void join_radio(int channel)
{
    w_nnets = 1; scpy(w_nets[0].ssid, w_join_ssid, 33);
    w_nets[0].bssid[0] = 2; w_nets[0].channel = channel;
    w_join_secure = 0; w_state = BM_WLAN_JOINING;
    start_join();
    link_up = 1;
    bm_wlan_service();
    check("WLAN is up", w_state == BM_WLAN_CONNECTED);
}
int main(void)
{
    start(); go_on(60, 700, 1);
    check("a minute of copying: goes on", st == S_RUN && data > 10000);
    start(); go_on(2, 700, 1); fc = 1; { uint8_t p[40] = { 0x20, 0, 0, 0, 2 }; out(2, p, 40); } go_on(.05, 0, 1); pushed = 0; int d0 = data; go_on(1, 700, 1);
    check("the chip wants no more data: it gets none", !pushed && data == d0 && txq_wr != txq_rd);
    fc = 0; { uint8_t p[40] = { 0x20, 0, 0, 0, 2 }; out(2, p, 40); } go_on(1, 700, 1);
    check("it takes it back: on it goes", data > d0 + 300 && st == S_RUN);
    start(); go_on(2, 700, 1); fc_irq = fc_ack = 1; go_on(.01, 700, 1); pushed = 0; go_on(1, 700, 1); int p1 = pushed; fc_irq = 0; fc_ack = 1; d0 = data; go_on(1, 700, 1);
    check("the same by interrupt", !p1 && data > d0 + 300);
    start(); go_on(2, 700, 1); fc = 1; go_on(8, 700, 1); fc = 0; d0 = data; go_on(1, 700, 1);
    check("never taken back, but the chip lives: not held up for ever, not started again", fc_late > 1 && data > d0 + 300 && st == S_RUN);
    start(); go_on(2, 700, 1); asleep = 1; d0 = data; go_on(10, 700, 0);
    check("the chip only makes room at a command: the last room is kept for one", st == S_RUN && data > d0 + 300);
    start(); cmds = cmds_most = 0; go_on(20, 5000, 1);
    check("many small answers: never two small commands at once", cmds > 20 && cmds_most == 1);
    start(); go_on(120, 0, 0);
    check("two quiet minutes, nothing heard: nothing happens", st == S_RUN && !strstr(said, "stopped"));
    start(); mute = 1; go_on(60, 400000, 1);
    check("the small commands go unanswered, but frames come: nothing happens", st == S_RUN);
    start(); mute = 1; dead = 0; go_on(40, 0, 0); for (int i = 0; i < 8; i++) { static uint8_t e[60]; bm_wlan_tx(e, 60); go_on(.7, 0, 0); if (st != S_RUN) break; }
    check("room left, but no command answered and nothing heard: started again", st == S_IDLE);
    start(); mute = 1; wake_ok = 0; tx_max = 40; for (int i = 0; i < 8; i++) { static uint8_t e[60]; bm_wlan_tx(e, 60); go_on(.7, 0, 0); }
    check("a chip that never answers these commands is left alone", st == S_RUN);
    start(); go_on(5, 700, 1); dead = 1; uint64_t t = T; go_on(30, 700, 1);
    printf("     stopped after %.1f s\n%s", (T - t) / 1e6, said);
    check("the firmware stops while copying: started again within 5 s", st == S_IDLE && T - t < 5000000 && w_want_on && w_want_join);
    check("the network above is kept", links == 0 && held_until);
    check("the firmware's last words are in the log", strstr(said, "TRAP here") && strstr(said, "pc 00001234 lr 00004321"));
    /* it comes back: here the start itself is skipped */
    st = S_RUN; w_state = BM_WLAN_JOINING; link_up = keyed = 1; dead = 0; tx_seq = 0; tx_max = 20; max_ = 20; w_want_join = w_want_on = 0; joining = 1; join_t = T; mute = 0; ioc_limit_us = 30000;
    go_on(3, 0, 1);
    check("back in the network: the hold ends, never let go", w_state == BM_WLAN_CONNECTED && !held_until && !down);
    ioc_limit_us = 2000000;
    start(); dead = 1; go_on(30, 700, 0); w_want_on = 0;
    for (int i = 0; i < 700; i++) { T += 100000; w_want_on = 0; bm_wlan_service(); }
    check("not back within a minute: the network is let go, once", down == 1 && !held_until);
    start(); dead = 1; go_on(30, 700, 0); bm_wlan_request_on(0); bm_wlan_service();
    check("switched off meanwhile: off, and let go", down == 1 && w_state == BM_WLAN_OFF && !held_until);
    /* v1.95: the Pi 3's chip gets data at its own length, commands and the other chips as before */
    start(); go_on(1, 700, 1); static uint8_t big[1512] ; memset(txb, 0, sizeof txb); send_frame(0, txb, 1400);
    check("Pi 3: a data frame is not longer than it says", sent_len[2] == 1532 && sent_len[0] == 1536);   /* 12 + 4 + 1514, whole words */
    chip_id = 0x4345; bm_wlan_tx(big, 1512); tx_max = (uint8_t)(tx_seq + 8); wake_ok = 0; tx_drain();
    check("the other chips: whole blocks as before", sent_len[2] == 1536);
    start(); chip_id = 0x4345; chip_rev = 6; fwname = fw_name();
    version = "wl0: version 7.45.241 (1a2f2fa CY) FWID 01-5209c09";
    param51 = 0x190;
    proto_init(); join_radio(36);
    check("5 GHz: leave the firmware alone", !reads51 && !writes51);
    join_radio(11);
    check("43455, 2.4 GHz: adjust and verify coexistence", reads51 == 2 && writes51 == 1 && param51 == 0x1f0);
    join_radio(1);
    check("no repeated write on reconnect", writes51 == 1);
    join_radio(36);
    check("back on 5 GHz: restore the original value", writes51 == 2 && param51 == 0x190);
    bm_bt_enable = 0; writes51 = 0; join_radio(11); bm_bt_enable = 1;
    check("Bluetooth switched off: leave the firmware alone", !writes51 && param51 == 0x190);
    writes51 = 0; param51 = 0x40ff; join_radio(11);
    check("leave a custom value alone", !writes51 && param51 == 0x40ff);
    refuse51 = 1; param51 = 0x190; join_radio(11);
    check("no write after a failed read", !writes51);
    refuse51 = 0; reads51 = 0; chip_rev = 9; proto_init(); join_radio(11);
    check("43456: leave the firmware alone", !reads51 && !writes51);
    chip_rev = 6; version = "wl0: version 7.45.286 (other)"; proto_init(); join_radio(11);
    check("other firmware: leave it alone", !reads51 && !writes51);
    start(); chip_id = 0x4345; chip_rev = 6; version = "wl0: version 7.45.241 (1a2f2fa CY)"; w_state = BM_WLAN_READY; link_up = keyed = 0; w_cur_ssid[0] = 0; wake_ok = 0;
    double s1 = search(1);
    check("a search from the menu waits for the chip and finds the network", w_nnets == 1 && !strcmp(w_nets[0].ssid, "Home") && s1 > 2.4 && s1 < 3 && strstr(said, "scan ended"));
    s1 = search(1);
    check("once more: the same", w_nnets == 1 && s1 > 2.4 && s1 < 3);
    s1 = search(0);
    check("the chip never says that it is done: over after 15 s, with what there is", w_nnets == 1 && s1 > 14.9 && s1 < 15.2);
    printf("%s\n", bad ? "FAILED" : "PASSED");
    return bad != 0;
}
