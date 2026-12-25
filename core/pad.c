/*
 * pad.c -- game controllers for the PC
 *
 * All pads together are one joystick with two axes and four buttons, as most DOS
 * games know it, and some keys. options.pad says what each button does.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <86box/86box.h>
#include <86box/device.h>
#include <86box/timer.h>
#include <86box/gameport.h>
#include <86box/keyboard.h>
#include "pidos.h"
#include "menu.h"
#include "pad.h"

#define HOLD_US 60000           /* a short press lasts at least so long: the game looks once a picture */
#define K(scan) (PADDO_KEY + (scan))

static const int presets[2][PAD_BUTTONS] = {
    { 1, 2, 3, 4, K(0x1D), K(0x39), K(0x38), PADDO_AUTO, K(0x01), K(0x1C), 0, 0, PADDO_MENU },
    { K(0x1D), K(0x38), K(0x39), K(0x1C), K(0x2A), K(0x0F), K(0x33), PADDO_AUTO, K(0x01), K(0x1C), 0, 0, PADDO_MENU }
};

void pad_preset(int keys)    { memcpy(options.pad, presets[!!keys], sizeof options.pad); }
int  pad_is_preset(int keys) { return !memcmp(options.pad, presets[!!keys], sizeof options.pad); }

static struct { int there, x, y; uint32_t bits; char name[32]; } pads[PAD_SLOTS];
static uint32_t held;

void
pad_set(int slot, int there, uint32_t bits, int x, int y)
{
    if (slot < 0 || slot >= PAD_SLOTS) return;
    pads[slot].x     = x;
    pads[slot].y     = y;
    pads[slot].bits  = there ? bits : 0;
    pads[slot].there = there;
}

uint32_t pad_held(void) { return held; }

/* what a slot is called (the device's own name); "" forgets it */
void
pad_set_name(int slot, const char *name)
{
    if (slot < 0 || slot >= PAD_SLOTS) return;
    int i = 0;
    for (; name && name[i] && i < 31; i++) pads[slot].name[i] = name[i];
    pads[slot].name[i] = 0;
}

/* the names of the controllers there, one after another */
const char *
pad_names(void)
{
    static char b[80];
    int n = 0;
    b[0] = 0;
    for (int i = 0; i < PAD_SLOTS && n < 60; i++) {
        if (!pads[i].there) continue;
        const char *nm = pads[i].name[0] ? pads[i].name : "?";
        int dup = 0;                                    /* a twin adapter is one name for two pads */
        for (int j = 0; j < i; j++) if (pads[j].there && !strcmp(pads[j].name[0] ? pads[j].name : "?", nm)) dup = 1;
        if (!dup) n += snprintf(b + n, sizeof b - n, "%s%s", n ? ", " : "", nm);
    }
    return b;
}
int      pad_there(void) { for (int i = 0; i < PAD_SLOTS; i++) if (pads[i].there) return 1; return 0; }

/* the pads together; opposite directions at once do not exist */
static uint32_t
collect(int *x, int *y)
{
    static uint64_t since[20];
    uint64_t now = pidos_micros();
    uint32_t want = 0, on, was = held;

    *x = *y = 0;
    for (int i = 0; i < PAD_SLOTS; i++) {
        if (!pads[i].there) continue;
        want |= pads[i].bits;
        if (abs(pads[i].x) > abs(*x)) *x = pads[i].x;
        if (abs(pads[i].y) > abs(*y)) *y = pads[i].y;
    }
    if (*x < -16000) want |= PAD_LEFT;
    if (*x > 16000) want |= PAD_RIGHT;
    if (*y < -16000) want |= PAD_UP;
    if (*y > 16000) want |= PAD_DOWN;
    on = want & ~was;
    if (on & PAD_LEFT) was &= ~(PAD_RIGHT & ~want);
    if (on & PAD_RIGHT) was &= ~(PAD_LEFT & ~want);
    if (on & PAD_UP) was &= ~(PAD_DOWN & ~want);
    if (on & PAD_DOWN) was &= ~(PAD_UP & ~want);
    for (int b = 0; b < 20; b++) {
        uint32_t m = 1u << b;
        if (on & m) { was |= m; since[b] = now; }
        else if ((was & m) && !(want & m) && now - since[b] >= HOLD_US) was &= ~m;
    }
    return held = was;
}

/* presses the keys of the list that are not down yet and releases the others */
static void
keys_out(const unsigned *want, int n)
{
    static unsigned down[24];
    static int      ndown;

    for (int i = 0; i < ndown; i++) {
        int still = 0;
        for (int k = 0; k < n; k++) still |= want[k] == down[i];
        if (!still) keyboard_input(0, down[i]);
    }
    for (int k = 0; k < n; k++) {
        int is = 0;
        for (int i = 0; i < ndown; i++) is |= want[k] == down[i];
        for (int i = 0; i < k; i++) is |= want[k] == want[i];
        if (!is) keyboard_input(1, want[k]);
    }
    memcpy(down, want, n * sizeof *want);
    ndown = n;
}

void
pad_poll(void)
{
    static uint32_t seen;
    static uint64_t again;
    static int      open;
    joystick_state_t *js = &joystick_state[0][0];
    unsigned keys[24];
    int      x, y, n = 0, button[4] = { 0, 0, 0, 0 };
    uint32_t bits = collect(&x, &y), hit = bits & ~seen;
    uint64_t now = pidos_micros();

    seen = bits;
    if (menu_is_open()) {
        const uint32_t dirs = PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN;
        if (hit & dirs) again = now + 400000;
        else if ((bits & dirs) && now >= again) { hit |= bits & dirs; again = now + 90000; }
        if (hit) menu_pad(hit);
        open = 1;
        keys_out(keys, 0);
        js->button[0] = js->button[1] = js->button[2] = js->button[3] = 0;
        js->axis[0] = js->axis[1] = 0;
        return;
    }
    if (open) { if (bits & 0x1FFF) return; open = 0; }      /* the press that has closed the menu is not for the game */

    static const int rates[4] = { 5, 8, 12, 20 };
    int pulse = now / (500000 / rates[options.padrate & 3]) & 1;
    for (int b = 0; b < PAD_BUTTONS; b++) {
        int what = options.pad[b];
        if (!(bits >> b & 1)) continue;
        if (what == PADDO_MENU) { if (hit >> b & 1) { menu_open_setup(); return; } continue; }
        if (what == PADDO_AUTO) { what = pulse ? options.pad[0] : 0; if (what == PADDO_AUTO || what == PADDO_MENU) what = 0; }
        if (what >= 1 && what <= 4) button[what - 1] = 1;
        else if (what > PADDO_KEY) keys[n++] = what - PADDO_KEY;
    }
    if (options.paddir == 1) {
        if (bits & PAD_LEFT) keys[n++] = 0x14B;
        if (bits & PAD_RIGHT) keys[n++] = 0x14D;
        if (bits & PAD_UP) keys[n++] = 0x148;
        if (bits & PAD_DOWN) keys[n++] = 0x150;
    }
    keys_out(keys, n);

    js->plat_joystick_nr = options.paddir == 0 && pad_there();
    js->axis[0] = bits & PAD_LEFT && x > -16000 ? -32767 : bits & PAD_RIGHT && x < 16000 ? 32767 : abs(x) > 5000 ? x : 0;
    js->axis[1] = bits & PAD_UP && y > -16000 ? -32767 : bits & PAD_DOWN && y < 16000 ? 32767 : abs(y) > 5000 ? y : 0;
    for (int i = 0; i < 4; i++) js->button[i] = button[i];
}

const char *
pad_key_name(int scan, int en)
{
    static const struct { short scan; const char *de, *en; } n[] = {
        { 0x01, "Esc", "Esc" }, { 0x0E, "Rücktaste", "Backspace" }, { 0x0F, "Tab", "Tab" }, { 0x1C, "Enter", "Enter" },
        { 0x1D, "Strg links", "left Ctrl" }, { 0x11D, "Strg rechts", "right Ctrl" }, { 0x2A, "Umschalt links", "left Shift" },
        { 0x36, "Umschalt rechts", "right Shift" }, { 0x38, "Alt", "Alt" }, { 0x138, "Alt Gr", "right Alt" }, { 0x39, "Leertaste", "Space" },
        { 0x3A, "Feststelltaste", "Caps Lock" }, { 0x148, "Pfeil hoch", "Up" }, { 0x150, "Pfeil runter", "Down" }, { 0x14B, "Pfeil links", "Left" },
        { 0x14D, "Pfeil rechts", "Right" }, { 0x147, "Pos1", "Home" }, { 0x14F, "Ende", "End" }, { 0x149, "Bild hoch", "Page Up" },
        { 0x151, "Bild runter", "Page Down" }, { 0x152, "Einfg", "Insert" }, { 0x153, "Entf", "Delete" }, { 0x57, "F11", "F11" }, { 0x58, "F12", "F12" },
        { 0x33, "Komma", "Comma" }, { 0x34, "Punkt", "Period" }, { 0x35, "Minus", "Slash" }, { 0x56, "<", "Backslash" }, { 0x11C, "Enter (Block)", "Enter (pad)" },
        { 0x1A, "Ü", "[" }, { 0x1B, "+", "]" }, { 0x27, "Ö", ";" }, { 0x28, "Ä", "'" }, { 0x2B, "#", "\\" }, { 0x0C, "ß", "-" }, { 0x0D, "´", "=" }, { 0x29, "^", "`" }
    };
    static const char de[] = "1234567890    QWERTZUIOP    ASDFGHJKL     YXCVBNM", us[] = "1234567890    QWERTYUIOP    ASDFGHJKL     ZXCVBNM";
    static char b[20];
    for (unsigned i = 0; i < sizeof n / sizeof *n; i++) if (n[i].scan == scan) return en ? n[i].en : n[i].de;
    if (scan >= 2 && scan < 2 + (int) sizeof de - 1 && (en ? us : de)[scan - 2] != ' ') snprintf(b, sizeof b, "%c", (en ? us : de)[scan - 2]);
    else if (scan >= 0x3B && scan <= 0x44) snprintf(b, sizeof b, "F%d", scan - 0x3A);
    else snprintf(b, sizeof b, "%s %X", en ? "Key" : "Taste", scan);
    return b;
}
