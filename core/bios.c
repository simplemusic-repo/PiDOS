/*
 * bios.c -- answers the questions a BIOS has when its battery was empty
 *
 * Every board starts with an empty CMOS. Its BIOS then stops and wants F1, and
 * many ask again at every start until somebody has saved the setup. This looks
 * at the screen from the hard reset until something is booted, presses the key
 * that is asked for and, where F1 leads into the setup, saves it and leaves.
 * A setup the user opens himself is left alone. PC's thread only.
 *
 * Some BIOSes measure times and stop with a black screen when the turbo is on. If
 * nothing at all is to be seen, the PC starts again and has its turbo only from the
 * moment something is booted; a file next to its CMOS keeps that in mind.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <86box/86box.h>
#include <86box/device.h>
#include <86box/keyboard.h>
#include <86box/mem.h>
#include <86box/timer.h>
#include <86box/video.h>
#include <86box/vid_svga.h>
#include "cpu.h"
#include "pidos.h"
#include "menu.h"

extern void pidos_no_boot(void);          /* settings.c */
extern int  pidos_board_slow(int mark);   /* settings.c: this BIOS wants no turbo; 1: it is so from now on, and start again */
extern void turbo_now(int n);             /* turbo.c */

#define LOOK  250000            /* us between two looks */
#define LIMIT 120000000ull      /* us after the reset */

#define BLACK 12000000ull       /* us without anything on the screen */

static int      slow, seen;             /* slow: no turbo until something is booted */
static int      on, presses, ours;      /* ours: we have pressed F1 */
static uint64_t began, next;
static uint16_t keys[6];
static int      nkeys;
static char     text[80 * 50 + 1];

void
bios_reset(int watch)
{
    on      = watch;
    began   = pidos_micros();
    next    = 0;
    presses = ours = nkeys = seen = 0;
    slow    = watch && pidos_board_slow(0);
    if (!slow) turbo_now(options.turbo);
}

/* the text screen in small letters; 0: graphics */
static int
read_screen(void)
{
    const svga_t *s = svga_get_pri();

    text[0] = 0;
    if (!s || !s->vram) return 1;
    if (s->gdcreg[6] & 1) return 0;
    for (unsigned i = 0; i < sizeof text - 1; i++) {
        uint8_t c = s->vram[(((s->memaddr_latch + i) << 3) & s->vram_mask)];
        text[i]   = c >= 'A' && c <= 'Z' ? c + 32 : c < 32 || c > 126 ? ' ' : c;
    }
    text[sizeof text - 1] = 0;
    return 1;
}

static int has(const char *t) { return strstr(text, t) != NULL; }

/* in the last lines with text: a question that waits, not one that was answered */
static int
waits(const char *t)
{
    int n = 0, i;
    for (i = 24; i > 0 && n < 5; i--)
        if (strspn(text + i * 80, " ") < 80) n++;
    return strstr(text + i * 80, t) != NULL;
}

/* nobody has written on the screen since the reset; 0 also where that is not known */
static int
black(void)
{
    const svga_t *s = svga_get_pri();
    return s && s->vram && read_screen() && strspn(text, " ") == strlen(text);
}

static void
done(void)
{
    on   = 0;
    slow = 0;
    turbo_now(options.turbo);
}

static uint16_t held;
static uint64_t held_to;
static void
press(uint16_t k)
{
    keyboard_input(1, k);
    held = k;                           /* until the next look */
}

static void
queue(int n, const uint16_t *k)
{
    memcpy(keys, k, n * sizeof *k);
    nkeys = n;
}

void
bios_pass(void)
{
    static const uint16_t save[] = { 0x44, 0x15, 0x1C }, leave[] = { 0x01, 0x1C };       /* F10 Y Enter; Esc Enter */
    uint64_t now = pidos_micros();

    if (held && now >= held_to) {
        keyboard_input(0, held);
        held = 0;
    }
    if (!on || now < next) return;
    next = now + LOOK;
    held_to = now + 80000;
    if (slow) turbo_now(0);
    if (!seen && !black()) seen = 1;
    if (!seen && !slow && options.turbo && now - began > BLACK) {
        pidos_board_slow(1);
        on = 0;
        return;
    }
    if (now - began > LIMIT || (!ours && ram[0x7DFE] == 0x55 && ram[0x7DFF] == 0xAA) || presses > 12) {  /* something was booted */
        done();
        return;
    }
    if (nkeys) {
        press(keys[0]);
        memmove(keys, keys + 1, --nkeys * sizeof *keys);
        next = now + 1200000;
        return;
    }
    int      graphics = !read_screen();
    uint16_t k = 0;
    static uint32_t was;
    uint32_t        sum = graphics;

    for (const char *c = text; *c; c++) sum = sum * 31 + *c;
    if (sum != was) {                                       /* still at work */
        was = sum;
        return;
    }

    if (graphics) return;
    if (ours && has("amibios setup") && has("utility")) {   /* AMI with windows, drawn with letters */
        queue(2, leave);
        ours = 0;
        presses++;
        return;
    }
    if (ours && (has("f10 to record") || (has("setup") && (has("f10:save") || has("f10 : save"))))) {
        queue(3, save);
        ours = 0;
        presses++;
        return;
    }
    if (waits("<esc> to boot")) k = 0x01;
    else if (waits("exit for boot")) k = 0x1C;
    else if (waits("f1") && (waits("to continue") || waits("to resume"))) k = 0x3B;
    else if (waits("any key to continue")) k = 0x39;
    else if (waits("no rom basic") || waits("insert boot disk") || waits("no boot device") || waits("boot failure") || waits("system not found") || waits("non-system disk")) {
        done();
        pidos_no_boot();
        return;
    }
    if (!k) return;
    presses++;
    press(k);
    if (k != 0x01) ours = 1;
    next = now + 2500000;
}
