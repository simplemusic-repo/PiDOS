/* hdmi.c -- test of core/hdmi.c with the EDIDs of some kinds of monitors: gcc tests/hdmi.c core/hdmi.c */
#include "../core/hdmi.h"
#include <stdio.h>
#include <string.h>
static unsigned char e[256];
static void dtd(unsigned char *d, int clk, int ha, int hb, int hf, int hs, int va, int vb, int vf, int vs, int pol)
{
    clk /= 10000; d[0] = clk; d[1] = clk >> 8; d[2] = ha; d[3] = hb; d[4] = ha >> 8 << 4 | hb >> 8; d[5] = va; d[6] = vb; d[7] = va >> 8 << 4 | vb >> 8;
    d[8] = hf; d[9] = hs; d[10] = (vf & 15) << 4 | (vs & 15); d[11] = hf >> 8 << 6 | hs >> 8 << 4 | vf >> 4 << 2 | vs >> 4; d[17] = 0x18 | pol << 1;
}
static void base(void) { memset(e, 0, sizeof e); memset(e + 1, 255, 6); for (int i = 38; i < 54; i++) e[i] = 1; }
static void limits(unsigned char *d, int v0, int v1, int h0, int h1, int mhz) { memset(d, 0, 18); d[3] = 0xFD; d[5] = v0; d[6] = v1; d[7] = h0; d[8] = h1; d[9] = mhz / 10; }
static void show(const char *n, int w, int h, int blocks)
{
    static const char *const r[] = { "", "50", "60", "70", "75" }; char t[900];
    printf("== %s\n", n);
    for (int i = 1; i < RATE_COUNT; i++) { int ok = hdmi_lines(e, blocks, w, h, i, t, sizeof t); printf("-- %s: %s\n%s", r[i], ok == 1 ? "yes" : ok ? "attempt" : "no", t); }
}
int main(void)
{
    base(); dtd(e + 54, 148500000, 1920, 280, 88, 44, 1080, 45, 4, 5, 3); limits(e + 72, 50, 75, 30, 85, 170);
    e[126] = 1; e[128] = 2; e[130] = 4 + 4 + 4; e[131] = 0x40; e[132] = 0x43; e[133] = 16; e[134] = 31; e[135] = 4; e[136] = 0x63 + 0; e[137] = 3; e[138] = 12; e[139] = 0;
    show("16:9 monitor with sound, 50-75 Hz, 170 MHz", 1920, 1080, 2);
    base(); dtd(e + 54, 65000000, 1024, 320, 24, 136, 768, 38, 3, 6, 0); limits(e + 72, 56, 75, 30, 61, 80); e[35] = 0x25; e[36] = 0x4A;
    show("4:3 monitor 1024x768, DVI", 1024, 768, 1);
    base(); dtd(e + 54, 108000000, 1280, 408, 48, 112, 1024, 42, 1, 3, 3); limits(e + 72, 56, 76, 30, 82, 140); e[36] = 1;
    show("5:4 monitor 1280x1024", 1280, 1024, 1);
    base(); dtd(e + 54, 162000000, 1600, 560, 64, 192, 1200, 50, 1, 3, 3); limits(e + 72, 48, 75, 30, 94, 170);
    show("4:3 monitor 1600x1200", 1600, 1200, 1);
    base(); dtd(e + 54, 148500000, 1920, 720, 528, 44, 1080, 45, 4, 5, 3); limits(e + 72, 48, 62, 15, 70, 150);
    e[128] = 2; e[130] = 4 + 3 + 4; e[131] = 0x40; e[132] = 0x42; e[133] = 16; e[134] = 0x80 | 31; e[135] = 0x63; e[136] = 3; e[137] = 12;
    show("TV 50/60", 1920, 1080, 2);
    base(); dtd(e + 54, 148500000, 1920, 280, 88, 44, 1080, 45, 4, 5, 3);
    show("monitor without limits", 1920, 1080, 1);
    show("no EDID", 1920, 1080, 0);
    return 0;
}
