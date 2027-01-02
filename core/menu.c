/*
 * menu.c -- the menus, in the manner of the file managers DOS had: two blue
 * panels, the areas on the left, their settings on the right, and what the
 * function keys do in the last line. The PC waits while a menu is open.
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "pidos.h"
#include "menu.h"
#include "pad.h"
#include "../kernel/net/wlan.h"
#include "../kernel/net/update.h"
#include "hdmi.h"
#include "settings.h"
#include "image.h"
#include "default_cfg.h"

#ifndef PIDOS_VERSION
#    define PIDOS_VERSION "test"
#endif

extern const unsigned char pidos_font[256 * 16];
pidos_options options = { 1, 1, 0, SND_AUTO, 8, SHAPE_AUTO, 2, 1, RATE_AUTO, 0, 1, 0, 0, 0, 1, 0, 1,
    { 1, 2, 3, 4, 0x21D, 0x239, 0x238, 5, 0x201, 0x21C, 0, 0, 6 }, .mousespeed = 100, .midivol = 5 };                    /* as in pad.c */

#define T(de, en) (options.language ? (en) : (de))
/* the colours of a VGA text screen */
#define BLACK  0x000000
#define BLUE   0x0000AA
#define CYAN   0x00AAAA
#define RED    0xAA0000
#define GREY   0xAAAAAA
#define DARK   0x555555
#define LIGHT  0x55FFFF
#define YELLOW 0xFFFF55
#define WHITE  0xFFFFFF
#define COLS   80
#define ROWS   30
#define LEFT   22                           /* width of the left panel */
#define PANEL  (ROWS - 2)                   /* height of both; below: the command line and the keys */
#define LINES  (PANEL - 5)                  /* entries in a panel */
#define SPLIT  45                           /* between names and values */

static const pidos_options defaults = { 1, 1, 0, SND_AUTO, 8, SHAPE_AUTO, 2, 1, RATE_AUTO, 0, 1, 0, 0, 0, 1, 0, 1,
    { 1, 2, 3, 4, 0x21D, 0x239, 0x238, 5, 0x201, 0x21C, 0, 0, 6 }, .mousespeed = 100, .midivol = 5 };                    /* as in pad.c */

/* ---------------- sys/pidos.ini ---------------- */

static char *root_path(const char *p, char *buf, size_t n) { snprintf(buf, n, "%s/%s", pidos_root(), p); return buf; }

static const struct { const char *name; int *v; int max; } ini[] = {
    { "language", &options.language, 1 }, { "hotkeys", &options.hotkeys, 1 }, { "showspeed", &options.speed, 1 },
    { "output", &options.sound, SND_COUNT - 1 }, { "volume", &options.volume, 10 },
    { "shape", &options.shape, SHAPE_COUNT - 1 }, { "border", &options.border, 2 },
    { "turbo", &options.turbo, 2 }, { "rate", &options.rate, RATE_COUNT - 1 }, { "rateset", &options.rateset, 1 }, { "follow", &options.follow, 1 }, { "followok", &options.followok, 3 }, { "ratetest", &options.ratetest, 2 }, { "monitor", &options.monitor, 65535 },
    { "bluetooth", &options.bluetooth, 1 }, { "gpiojoy", &options.gpiojoy, 2 }, { "cdfirst", &options.cdfirst, 1 }, { "netlan", &options.netlan, 1 }, { "filter", &options.filter, FILTER_COUNT }, { "overlay", &options.overlay, OVER_COUNT - 1 }, { "midivolume", &options.midivol, 10 }, { "paddir", &options.paddir, 1 }, { "padrate", &options.padrate, 3 }, { "mousespeed", &options.mousespeed, 200 },
    { "pada", &options.pad[0], 0x3FF }, { "padb", &options.pad[1], 0x3FF }, { "padc", &options.pad[2], 0x3FF }, { "padd", &options.pad[3], 0x3FF }, { "pade", &options.pad[4], 0x3FF }, { "padf", &options.pad[5], 0x3FF }, { "padg", &options.pad[6], 0x3FF }, { "padh", &options.pad[7], 0x3FF }, { "padi", &options.pad[8], 0x3FF }, { "padj", &options.pad[9], 0x3FF }, { "padk", &options.pad[10], 0x3FF }, { "padl", &options.pad[11], 0x3FF }, { "padm", &options.pad[12], 0x3FF },
    { "pfn0", &options.padfn[0], 31 }, { "pfn1", &options.padfn[1], 31 }, { "pfn2", &options.padfn[2], 31 }, { "pfn3", &options.padfn[3], 31 }, { "pfn4", &options.padfn[4], 31 }, { "pfn5", &options.padfn[5], 31 }, { "pfn6", &options.padfn[6], 31 }, { "pfn7", &options.padfn[7], 31 }, { "pfn8", &options.padfn[8], 31 }, { "pfn9", &options.padfn[9], 31 }, { "pfna", &options.padfn[10], 31 }
};

void
options_load(void)
{
    char  line[100], name[40], path[300];
    int   v;
    FILE *f = fopen(root_path("sys/pidos.ini", path, sizeof path), "r");
    if (!f) return;
    while (fgets(line, sizeof line, f))
        if (!strncmp(line, "controller = ", 13)) {
            line[strcspn(line, "\r\n")] = 0;
            snprintf(options.padname, sizeof options.padname, "%.31s", line + 13);
        } else if (!strncmp(line, "soundfont = ", 12)) {
            line[strcspn(line, "\r\n")] = 0;
            snprintf(options.sf2, sizeof options.sf2, "%.63s", line + 12);
        } else if (sscanf(line, "%39[a-z0-9] = %d", name, &v) == 2)
            for (unsigned i = 0; i < sizeof ini / sizeof *ini; i++)
                if (!strcmp(name, ini[i].name) && v >= 0 && v <= ini[i].max) *ini[i].v = v;
    fclose(f);
    if (options.filter == FILTER_COUNT) { options.filter = FILTER_SHARP; options.overlay = OVER_LINES; }    /* up to v0.52 the scanlines were a filter */
    options.mousespeed = options.mousespeed / 10 * 10;
    if (options.mousespeed < 10) options.mousespeed = 100;
}

void
options_save(void)
{
    char  path[300];
    FILE *f = fopen(root_path("sys/pidos.ini", path, sizeof path), "w");
    if (!f) return;
    for (unsigned i = 0; i < sizeof ini / sizeof *ini; i++) fprintf(f, "%s = %d\n", ini[i].name, *ini[i].v);
    fprintf(f, "controller = %s\n", options.padname);
    fprintf(f, "soundfont = %s\n", options.sf2);
    fclose(f);
}

/* ---------------- drawing ---------------- */

static uint32_t *px;

/* one character of the 80 x 30 */
static void
put(int x, int y, unsigned char ch, uint32_t c, uint32_t bg)
{
    if (x < 0 || x >= COLS || y < 0 || y >= ROWS) return;
    for (int r = 0; r < 16; r++) {
        uint32_t *p = px + (y * 16 + r) * MENU_W + x * 8;
        for (int b = 0; b < 8; b++) p[b] = pidos_font[ch * 16 + r] & 0x80 >> b ? c : bg;
    }
}

static void
fill(int x, int y, int w, int h, uint32_t bg)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) put(i, j, ' ', bg, bg);
}

/* UTF-8 in, at most max characters; returns how many */
static int
print(int x, int y, const char *s, uint32_t c, uint32_t bg, int max)
{
    int n = 0;
    for (; *s && n < max; s++, n++) {
        unsigned char ch = *s;
        if (ch == 0xC3 && s[1]) {
            static const unsigned char map[][2] = { { 0xA4, 0x84 }, { 0xB6, 0x94 }, { 0xBC, 0x81 }, { 0x9F, 0xE1 },
                                                    { 0x84, 0x8E }, { 0x96, 0x99 }, { 0x9C, 0x9A }, { 0xA9, 0x82 } };
            ch = '?';
            s++;
            for (unsigned i = 0; i < sizeof map / 2; i++) if ((unsigned char) *s == map[i][0]) ch = map[i][1];
        } else if ((ch & 0xE0) == 0xE0 || (ch & 0xE0) == 0xC0) {        /* not in the font */
            ch = '?';
            while ((s[1] & 0xC0) == 0x80) s++;
        }
        if (n == max - 1 && s[1]) ch = 0xAF;            /* >>: goes on */
        put(x + n, y, ch, c, bg);
    }
    return n;
}

static int
width(const char *s)
{
    int n = 0;
    for (; *s; s++) n += (*s & 0xC0) != 0x80;
    return n;
}

static void
centre(int x, int y, int w, const char *s, uint32_t c, uint32_t bg)
{
    int n = width(s);
    print(x + (n < w ? (w - n) / 2 : 0), y, s, c, bg, w);
}

/* a line as a bar of w characters */
static void
bar(int x, int y, int w, const char *s, uint32_t c, uint32_t bg)
{
    fill(x, y, w, 1, bg);
    print(x + 1, y, s, c, bg, w - 2);
}

static void
frame(int x, int y, int w, int h, uint32_t c, uint32_t bg)
{
    fill(x, y, w, h, bg);
    for (int i = 1; i < w - 1; i++) { put(x + i, y, 0xCD, c, bg); put(x + i, y + h - 1, 0xCD, c, bg); }
    for (int j = 1; j < h - 1; j++) { put(x, y + j, 0xBA, c, bg); put(x + w - 1, y + j, 0xBA, c, bg); }
    put(x, y, 0xC9, c, bg);
    put(x + w - 1, y, 0xBB, c, bg);
    put(x, y + h - 1, 0xC8, c, bg);
    put(x + w - 1, y + h - 1, 0xBC, c, bg);
}

/* a thin line across */
static void
rule(int x, int y, int w, uint32_t c, uint32_t bg)
{
    put(x, y, 0xC7, c, bg);
    for (int i = 1; i < w - 1; i++) put(x + i, y, 0xC4, c, bg);
    put(x + w - 1, y, 0xB6, c, bg);
}

/* what lies behind a window: black, its characters grey */
static void
shadow(int x, int y, int w, int h)
{
    for (int j = y * 16; j < (y + h) * 16 && j < MENU_H_; j++)
        for (int i = x * 8; i < (x + w) * 8 && i < MENU_W; i++) {
            uint32_t *p = &px[j * MENU_W + i];
            *p = *p == BLUE || *p == CYAN || *p == GREY || *p == RED || *p == BLACK ? BLACK : DARK;
        }
}

/* window for w x h characters in the middle; returns their place */
static void
window(int w, int h, const char *title, uint32_t c, uint32_t bg, int *x, int *y)
{
    char b[90];
    *x = (COLS - w) / 2;
    *y = (PANEL - h) / 2;
    shadow(*x + w + 2, *y, 2, h + 2);
    shadow(*x, *y + h + 1, w + 2, 1);
    frame(*x - 2, *y - 1, w + 4, h + 2, c, bg);
    snprintf(b, sizeof b, " %s ", title);
    centre(*x, *y - 1, w, b, c, bg);
}

/* a panel; on: the keys go there */
static void
panel(int x, int w, const char *title, int on)
{
    char b[90];
    frame(x, 0, w, PANEL, LIGHT, BLUE);
    rule(x, PANEL - 3, w, LIGHT, BLUE);
    snprintf(b, sizeof b, " %s ", title);
    centre(x + 2, 0, w - 4, b, on ? BLACK : LIGHT, on ? CYAN : BLUE);
}

/* there is more above, below */
static void
more(int x, int y, int h, int t, int n, uint32_t c, uint32_t bg)
{
    if (t) put(x, y, 0x1E, c, bg);
    if (n > t + h) put(x, y + h - 1, 0x1F, c, bg);
}

/* ---------------- what is on the screen ---------------- */

enum { NONE, SETUP, LIST, FILES, OPTS, ASK, HELP, NAME, RESET, READY, RATE, RATE_OK, NETS, NETPW, SURE, UPDATE };
static int screen[8], depth;                /* screens on top of each other */
static int dirty;
static int area, in_rows, at;

enum { A_PC, A_VIDEO, A_SOUND, A_DISKS, A_FLOPPIES, A_MOUSE, A_PAD, A_NET, A_MENU, AREAS,
       A_APPLY = AREAS, A_CAD, A_RESET, A_RESTART, A_OFF, A_CLOSE, A_HELP, A_END };

/* rows: a list of settings.c, or one of these */
enum { R_DISK = 100, R_OPTS = 200, R_MEDIA = 300, R_LANG = 400, R_KEYS, R_SPEED, R_OUT, R_VOL, R_SHAPE, R_TONE, R_BORDER, R_TURBO, R_DEFAULT, R_READY, R_RATE, R_FOLLOW,
       R_BT, R_BTSTATE, R_BTSCAN, R_BTDEV, R_BTPAIRED = R_BTDEV + 6, R_PADDEV, R_PADDIR, R_PADF0, R_PADFLAST = R_PADF0 + PADFN_COUNT - 1, R_PADRATE, R_PADHELD, R_GPIOJOY,
       R_WLAN, R_NETNAME, R_NETSTATE, R_NETIP, R_SHARE, R_SHAREPW, R_MOUSE, R_NEWDIR, R_NEWDISK, R_NEWFLOPPY, R_UPDATE, R_BEFORE, R_LOG, R_CDFIRST, R_NETLAN, R_FILTER, R_OVER, R_MIDIVOL };
static int  rows[40], nrows, rtop;
static char message[100];

static void
build_rows(void)
{
    static const int pc[]    = { SET_TYPE, SET_MACHINE, R_OPTS + SET_MACHINE, SET_CPU, SET_SPEED, R_TURBO, SET_FPU, SET_MEM, SET_JIT, -1 };
    static const int video[] = { SET_VIDEO, R_OPTS + SET_VIDEO, SET_VOODOO, R_OPTS + SET_VOODOO, R_RATE, R_FOLLOW, R_SHAPE, R_BORDER, R_FILTER, R_OVER, R_SPEED, -1 };
    static const int sound[] = { SET_SOUND, R_OPTS + SET_SOUND, SET_SOUND2, R_OPTS + SET_SOUND2, SET_MIDI, SET_FONT, R_MIDIVOL, R_OUT, R_VOL, R_TONE, -1 };
    static const int hd[]    = { R_DISK, R_DISK + 1, R_DISK + 2, R_NEWDIR, R_NEWDISK, -1 };
    static const int fd[]    = { SET_FDD_A, R_MEDIA, SET_FDD_B, R_MEDIA + 1, R_NEWFLOPPY, SET_CD, R_MEDIA + 2, R_CDFIRST, -1 };
    static const int mou[]   = { SET_MOUSE, R_OPTS + SET_MOUSE, R_MOUSE, -1 };
    static const int men[]   = { R_LANG, R_KEYS, R_READY, R_DEFAULT, R_UPDATE, R_BEFORE, R_LOG, -1 };
    static int       pad[40];
    static const int net[]   = { R_WLAN, R_NETNAME, R_NETSTATE, R_NETIP, R_SHARE, R_SHAREPW, SET_NET, R_OPTS + SET_NET, R_NETLAN, -1 };
    static const int *const all[] = { pc, video, sound, hd, fd, mou, pad, net, men };

    nrows = 0;
    if (area >= AREAS) return;
    if (area == A_PAD) {
        int n = 0, was = pad[at < 39 ? at : 39];
        pad[n++] = R_PADDEV; pad[n++] = R_PADDIR;
        for (int f = 0; f < PADFN_COUNT; f++) pad[n++] = R_PADF0 + f;
        pad[n++] = R_PADRATE; pad[n++] = R_PADHELD;
        pad[n++] = R_GPIOJOY;
        pad[n++] = R_BT;
        if (options.bluetooth) {
            pad[n++] = R_BTSTATE;
            pad[n++] = R_BTSCAN;
            for (int i = 0; !bt_scanning() && i < bt_found() && i < 6; i++) pad[n++] = R_BTDEV + i;
            pad[n++] = R_BTPAIRED;
        }
        pad[n] = -1;
        for (int i = 0; i < n; i++) if (pad[i] == was) at = i;         /* the cursor stays on its row */
    }
    for (const int *r = all[area]; *r >= 0; r++)
        if (*r == R_BEFORE ? bm_upd_previous()[0] : *r == SET_FONT || *r == R_MIDIVOL ? set_count(SET_FONT) : *r == R_NETLAN ? set_get(SET_NET) : *r < R_OPTS || *r >= R_MEDIA || opt_open(*r - R_OPTS) > 0)
            rows[nrows++] = *r;
    if (at >= nrows) at = nrows ? nrows - 1 : 0;
}

static const char *
row_label(int r)
{
    if (r >= R_PADF0 && r <= R_PADFLAST) {                  /* as in Pi4000: what the input does */
        static const char *const jde[PADFN_COUNT] = { "  Joystick-Knopf 1", "  Joystick-Knopf 2", "  Joystick-Knopf 3", "  Joystick-Knopf 4", "  hoch", "  runter", "  links", "  rechts", "  Dauerfeuer", "  Taste Esc", "  PiDOS-Menü" };
        static const char *const jen[PADFN_COUNT] = { "  joystick button 1", "  joystick button 2", "  joystick button 3", "  joystick button 4", "  up", "  down", "  left", "  right", "  autofire", "  key Esc", "  PiDOS menu" };
        static const char *const kde[4] = { "  Taste Strg", "  Taste Alt", "  Leertaste", "  Taste Enter" }, *const ken[4] = { "  key Ctrl", "  key Alt", "  key Space", "  key Enter" };
        int f = r - R_PADF0;
        if (options.paddir == 1) { if (f < 4) return T(kde, ken)[f]; if (f >= PADFN_UP && f <= PADFN_RIGHT) { static const char *const ade[4] = { "  Pfeil hoch", "  Pfeil runter", "  Pfeil links", "  Pfeil rechts" }, *const aen[4] = { "  arrow up", "  arrow down", "  arrow left", "  arrow right" }; return T(ade, aen)[f - PADFN_UP]; } }
        return T(jde, jen)[f];
    }
    static char b[24];
    if (r >= R_BTDEV && r < R_BTPAIRED) return T("  gefunden", "  found");
    if (r >= R_OPTS && r < R_MEDIA) return T("  Einstellungen ...", "  options ...");
    if (r >= R_DISK && r < R_OPTS) { snprintf(b, sizeof b, "%s %d", T("Platte", "Disk"), r - R_DISK + 1); return b; }
    switch (r) {
        case SET_TYPE:    return T("Bauart", "Type");
        case SET_MACHINE: return "Board";
        case SET_CPU:     return T("Prozessor", "Processor");
        case SET_SPEED:   return T("Takt", "Speed");
        case SET_FPU:     return "FPU";
        case SET_MEM:     return T("Speicher", "Memory");
        case SET_JIT:     return T("Recompiler", "Recompiler");
        case SET_VIDEO:   return T("Grafikkarte", "Video card");
        case SET_VOODOO:  return "Voodoo";
        case SET_SOUND:   return T("Soundkarte 1", "Sound card 1");
        case SET_SOUND2:  return T("Soundkarte 2", "Sound card 2");
        case SET_MIDI:    return "MIDI";
        case SET_FONT:    return "  SoundFont";
        case SET_NET:     return T("Karte im PC", "Card in the PC");
        case R_NETLAN:    return T("  Der PC ist", "  the PC is");
        case R_FILTER:    return T("Bildfilter", "Picture filter");
        case R_OVER:      return T("Röhreneffekt", "Tube effect");
        case R_MIDIVOL:   return T("  Lautstärke", "  volume");
        case SET_MOUSE:   return T("Maus", "Mouse");
        case R_MOUSE:     return T("Geschwindigkeit", "Speed");
        case SET_FDD_A:   return T("Laufwerk A:", "Drive A:");
        case SET_FDD_B:   return T("Laufwerk B:", "Drive B:");
        case SET_CD:      return T("CD-Laufwerk", "CD drive");
        case R_MEDIA:
        case R_MEDIA + 1: return T("  Diskette", "  disk");
        case R_MEDIA + 2: return "  CD";
        case R_NEWDIR:    return T("Neuer Ordner", "New folder");
        case R_NEWDISK:   return T("Neues Image", "New image");
        case R_NEWFLOPPY: return T("Neue Diskette", "New floppy");
        case R_LANG:      return T("Sprache", "Language");
        case R_UPDATE:    return "Update";
        case R_BEFORE:    return T("Version davor", "Version before");
        case R_LOG:       return T("Log-Datei", "Log file");
        case R_CDFIRST:   return T("CD ist immer D:", "CD is always D:");
        case R_KEYS:      return T("Tasten Strg+Esc usw.", "Keys Ctrl+Esc etc.");
        case R_SPEED:     return T("Pi-Tempo zeigen", "Show Pi speed");
        case R_OUT:       return T("Ausgang", "Output");
        case R_WLAN:      return "WLAN";
        case R_NETNAME:   return T("  Netz", "  network");
        case R_NETSTATE:  return T("  Zustand", "  state");
        case R_NETIP:     return T("  Im Browser", "  in a browser");
        case R_SHARE:     return T("  Freigabe", "  share");
        case R_SHAREPW:   return T("  Kennwort dafür", "  its password");
        case R_BT:        return "Bluetooth";
        case R_BTSTATE:   return T("  Zustand", "  state");
        case R_BTSCAN:    return T("  Controller suchen", "  search");
        case R_BTPAIRED:  return T("  Gekoppelt", "  paired");
        case R_PADDEV:    return "Controller";
        case R_PADDIR:    return T("  Steuerung", "  works as");
        case R_PADRATE:   return T("  Dauerfeuer-Tempo", "  autofire speed");
        case R_PADHELD:   return T("  Gedrückt", "  held");
        case R_GPIOJOY:   return T("Atari an GPIO", "Atari via GPIO");
        case R_FOLLOW:    return T("Frequenz folgt PC", "Rate follows PC");
        case R_RATE:      return T("Bildfrequenz", "Picture rate");
        case R_SHAPE:     return T("Monitorform", "Monitor shape");
        case R_DEFAULT:   return T("Auf Standard", "Set to defaults");
        case R_READY:     return T("Fertige PCs", "Ready-made PCs");
        case R_TURBO:     return "Turbo";
        case R_BORDER:    return T("Rand", "Border");
        case R_TONE:      return T("Testton", "Test tone");
        case R_VOL:       return T("Lautstärke", "Volume");
        default:          return "";
    }
}

static const char *onoff(int v) { return v ? T("An", "On") : T("Aus", "Off"); }
static const char *
word(const char *s, int row)
{
    if (s && *s == 1) return T("An", "On");
    if (s) return s;
    return row == SET_JIT || row == SET_VOODOO || row < 0 ? T("Aus", "Off") : T("Keine", "None");
}
static const char *
base(const char *p)
{
    const char *s = strrchr(p, '/');
    return *p ? s ? s + 1 : p : T("(leer)", "(empty)");
}

static const char *
rate_name(int r)
{
    static const char *const n[] = { "Auto", "50 Hz", "60 Hz", "70 Hz", "75 Hz" };
    return n[r];
}

static int plearn;                          /* waiting for an input for this function (+ 1) */

static const char *
pad_input_name(int in)
{
    static char b[24];
    static const char *const de[4] = { "Kreuz hoch", "Kreuz runter", "Kreuz links", "Kreuz rechts" }, *const en[4] = { "cross up", "cross down", "cross left", "cross right" };
    if (in >= 1 && in <= PAD_BUTTONS) { snprintf(b, sizeof b, T("Taste %d", "button %d"), in); return b; }
    if (in >= 14 && in <= 17) return T(de, en)[in - 14];
    return T("keine", "none");
}

static const char *
net_state(void)
{
    char ip[16];
    const char *e = bm_wlan_error();
    switch (bm_wlan_state()) {
        case BM_WLAN_OFF:       return T("aus", "off");
        case BM_WLAN_STARTING:  return T("startet ...", "starting ...");
        case BM_WLAN_READY:     return e[0] ? e : bm_wlan_scanning() ? T("sucht ...", "searching ...") : T("nicht verbunden", "not connected");
        case BM_WLAN_JOINING:   return T("verbindet ...", "connecting ...");
        case BM_WLAN_CONNECTED: return bm_net_ip(ip) ? T("verbunden", "connected") : T("holt Adresse ...", "getting an address ...");
        default:                return e[0] ? e : T("Fehler", "error");
    }
}

static int bt_sure;                         /* Gekoppelt: the second Enter forgets them */

static const char *
row_value(int r)
{
    if (r >= R_PADF0 && r <= R_PADFLAST) {
        if (plearn == r - R_PADF0 + 1) return T("Taste drücken ...", "press a button ...");
        return pad_input_name(pad_source(r - R_PADF0));
    }
    static char b[80];
    if (r >= R_BTDEV && r < R_BTPAIRED) return bt_found_name(r - R_BTDEV);
    if (r < SET_COUNT) return word(set_name(r, set_get(r)), r);
    if (r >= R_DISK && r < R_OPTS) return base(set_disk(r - R_DISK));
    if (r >= R_MEDIA && r < R_LANG) return base(media_path(r - R_MEDIA));
    switch (r) {
        case R_LANG:  return options.language ? "English" : "Deutsch";
        case R_KEYS:  return onoff(options.hotkeys);
        case R_SPEED: return onoff(options.speed);
        case R_LOG:   return onoff(menu_log());
        case R_CDFIRST: return onoff(options.cdfirst);
        case R_NETLAN:  return options.netlan ? T("selbst im Heimnetz", "in the home network") : T("hinter dem Pi", "behind the Pi");
        case R_FILTER: {
            static const char *const de[] = { "Scharf", "Weich" }, *const en[] = { "Sharp", "Smooth" };
            return T(de, en)[options.filter];
        }
        case R_OVER: {
            static const char *const de[] = { "Aus", "Bildzeilen", "Lochmaske", "Zeilen und Maske" }, *const en[] = { "Off", "Scanlines", "CRT mask", "Scanlines and mask" };
            return T(de, en)[options.overlay];
        }
        case R_FOLLOW: return onoff(options.follow);
        case R_WLAN:  return onoff(bm_wlan_cfg_on());
        case R_NETNAME: {
            char pw[65];
            snprintf(b, sizeof b, "%s", bm_wlan_ssid());
            if (!b[0] && !bm_wlan_cfg_saved(b, pw)) return T("wählen ...", "choose ...");
            return b;
        }
        case R_NETSTATE: return net_state();
        case R_NETIP: {
            char ip[16];
            if (!bm_net_ip(ip)) return "-";
            snprintf(b, sizeof b, "http://%s", ip);
            return b;
        }
        case R_SHARE: return "\\\\PIDOS\\pidos";
        case R_SHAREPW: return bm_net_smb_password();
        case R_GPIOJOY:
            return options.gpiojoy == 1 ? T("einer: BCM 17 18 27 22 23", "one: BCM 17 18 27 22 23")
                 : options.gpiojoy == 2 ? T("zwei: dazu BCM 5 6 12 13 19", "two: also BCM 5 6 12 13 19") : T("aus", "off");
        case R_BT:    return onoff(options.bluetooth);
        case R_BTSTATE: bt_status(b, options.language); return b;
        case R_BTSCAN:
            if (!bt_scanning()) return T("Enter: starten", "Enter: start");
            snprintf(b, sizeof b, T("sucht noch %d s", "%d s left"), bt_scan_left());
            return b;
        case R_BTPAIRED:
            if (bt_sure) return T("Enter: alle vergessen", "Enter: forget them all");
            snprintf(b, sizeof b, "%d", bt_paired());
            return b;
        case R_PADDEV:
            if (!options.padname[0]) return T("keiner", "nothing");
            if (pad_chosen_there()) return options.padname;
            snprintf(b, sizeof b, "%.16s %s", options.padname, T("(nicht da)", "(not there)"));
            return b;
        case R_PADDIR: return options.paddir ? T("Tastatur", "keyboard") : "Joystick";
        case R_PADRATE: {
            static const int n[] = { 5, 8, 12, 20 };
            snprintf(b, sizeof b, T("%d mal pro Sekunde", "%d a second"), n[options.padrate & 3]);
            return b;
        }
        case R_PADHELD: {
            uint32_t h = pad_held();
            int      n = 0;
            if (!pad_there()) return T("kein Controller", "no controller");
            b[0] = 0;
            for (int in = 1; in < PADIN_COUNT; in++) {
                static const uint32_t dir[4] = { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT };
                int is = in <= PAD_BUTTONS ? (int) (h >> (in - 1) & 1) : !!(h & dir[in - 14]);
                if (is && n < 44) n += snprintf(b + n, sizeof b - n, "%s%s", n ? ", " : "", pad_input_name(in));
            }
            return b[0] ? b : "-";
        }
        case R_OUT: {
            static const char *const n[] = { "Auto", "HDMI", "USB" };
            return options.sound < SND_JACK ? n[options.sound] : options.sound == SND_JACK ? T("Klinke", "Headphones") : T("Aus", "Off");
        }
        case R_RATE:  return rate_name(options.rate);
        case R_SHAPE: {
            static const char *const n[] = { "Auto", "4:3", "5:4", "16:10", "16:9" };
            return n[options.shape];
        }
        case R_NEWDIR: return T("als Festplatte anlegen ...", "make one as a hard disk ...");
        case R_NEWDISK: return T("leere Festplatte anlegen ...", "make an empty hard disk ...");
        case R_NEWFLOPPY: return T("leeres Image anlegen ...", "make an empty image ...");
        case R_READY: return T("vom 286 bis zum Pentium ...", "from 286 to Pentium ...");
        case R_DEFAULT: return T("alles zurücksetzen ...", "reset everything ...");
        case R_UPDATE: return T("neue Version suchen ...", "look for a new version ...");
        case R_BEFORE: snprintf(b, sizeof b, T("zurück zu v%s ...", "back to v%s ..."), bm_upd_previous()); return b;
        case R_TURBO: {
            static const char *const de[] = { "Aus", "1: eingestellter Takt", "2: so schnell es geht" }, *const en[] = { "Off", "1: at the clock set", "2: as fast as it goes" };
            return T(de, en)[options.turbo];
        }
        case R_BORDER: {
            static const char *const de[] = { "Aus", "Schmal", "Breit" }, *const en[] = { "Off", "Narrow", "Wide" };
            return T(de, en)[options.border];
        }
        case R_TONE:  return menu_sound();
        case R_MIDIVOL: snprintf(b, sizeof b, "%d", options.midivol); return b;
        case R_VOL:   snprintf(b, sizeof b, "%d", options.volume); return b;
        case R_MOUSE: snprintf(b, sizeof b, "%d %%", options.mousespeed); return b;
        default:      return "";
    }
}

/* ---------------- lists and files ---------------- */

typedef struct { char name[200]; int dir; unsigned long size; } file_t;
static file_t *files;
static int     nfiles;
static char    folder[300];                 /* below the root, without "/" at the end */
static int     target;                      /* row that gets the file */
static int     lrow, lopt, lat, ltop;       /* list: of a row, or of option lopt */
static int     oat, otop;                   /* options */
static int     question;
static int     disks_only;                  /* opened with Ctrl+Tab */
static char    typed[24];                   /* name of a new folder or image */
static int     making;                      /* what the name is for: R_NEWDIR, R_NEWDISK, R_NEWFLOPPY */
static int     for_row;                     /* row that gets it, 0: the first empty one */
static int     hd_size = 5, fd_size = 3;    /* of a new image */
static int     sure;                        /* what the question is for: A_RESET, A_RESTART */
static int     busy;                        /* 1: say that it is being made, 2: make it */

/* lines before the files: empty, and what can be made */
static int for_disk(void) { return target < R_MEDIA; }
static int fixed(void)    { return for_disk() ? 3 : target < R_MEDIA + 2 ? 2 : 1; }

static int
by_name(const void *a, const void *b)
{
    const file_t *x = a, *y = b;
    return x->dir != y->dir ? y->dir - x->dir : strcasecmp(x->name, y->name);
}

static int
wanted(const char *n)
{
    static const char *const fd[] = { "img", "ima", "vfd", "flp", "imd", "td0", "fdi", "86f", "dsk", NULL };
    static const char *const cd[] = { "iso", "cue", "bin", "img", "mds", "nrg", NULL };
    static const char *const hd[] = { "img", "ima", "hdd", "dsk", "bin", NULL };
    const char *const *l = target == R_MEDIA + 2 ? cd : target >= R_MEDIA ? fd : hd;
    const char *e = strrchr(n, '.');
    for (; e && *l; l++) if (!strcasecmp(e + 1, *l)) return 1;
    return 0;
}

static void
read_folder(void)
{
    char path[600];
    DIR *d = opendir(root_path(folder, path, sizeof path));
    struct dirent *e;

    if (!files) files = malloc(1000 * sizeof *files);
    nfiles = 0;
    while (d && (e = readdir(d)) && nfiles < 1000) {
        if (e->d_name[0] == '.') continue;
        struct stat st;
        char        full[900];
        snprintf(full, sizeof full, "%s/%s", path, e->d_name);
        int dir = stat(full, &st) == 0 && S_ISDIR(st.st_mode);
        if (!dir && !wanted(e->d_name)) continue;
        snprintf(files[nfiles].name, sizeof files[0].name, "%s", e->d_name);
        files[nfiles].size = dir ? 0 : (unsigned long) st.st_size;
        files[nfiles++].dir = dir;
    }
    if (d) closedir(d);
    qsort(files, nfiles, sizeof *files, by_name);
    lat = ltop = 0;
}

static void push(int s) { if (depth < 7) screen[++depth] = s; message[0] = 0; }
static int  top(void)   { return depth ? screen[depth] : NONE; }

static void
open_files(int r)
{
    target = r;
    strcpy(folder, r == R_MEDIA + 2 ? "cd" : r >= R_MEDIA ? "fdd" : "hdd");
    read_folder();
    push(FILES);
}

static void
open_list(int r, int o)
{
    lrow = r;
    lopt = o;
    lat  = o >= 0 ? opt_get(o) : set_get(r);
    ltop = 0;
    push(LIST);
}

static int         lcount(void)     { return lopt >= 0 ? opt_count(lopt) : set_count(lrow); }
static const char *lname(int i)     { return lopt >= 0 ? word(opt_name(lopt, i), -1) : word(set_name(lrow, i), lrow); }

/* ---------------- opening and closing ---------------- */

static void
close_all(void)
{
    depth = 0;
    busy  = 0;
    options_save();
    core_pause(0);
}

static void
open_menu(int s)
{
    core_pause(1);
    depth      = 0;
    message[0] = 0;
    disks_only = s == FILES;
    if (s == FILES) open_files(R_MEDIA);
    else {
        in_rows = 0;
        set_begin();
        build_rows();
        push(SETUP);
    }
}

static void
apply(void)
{
    if (set_problem()) {
        snprintf(message, sizeof message, "%s", T("Keine Grafikkarte passt zu diesem Board.", "No video card fits this board."));
        return;
    }
    depth = 0;
    options_save();
    set_apply();
    options_save();                                         /* the SoundFont is one of its own */
    core_pause(0);
}

static void
leave_setup(void)
{
    if (set_changed()) { question = 0; push(ASK); }
    else close_all();
}

static void
action(int a)
{
    switch (a) {
        case A_APPLY:   if (set_changed()) apply(); else close_all(); break;
        case A_CAD:     close_all(); core_reset(0); break;
        case A_RESET:   core_reset(1); close_all(); break;
        case A_RESTART: core_save(); options_save(); menu_action(ACT_RESTART_PI); break;
        case A_OFF:     core_save(); options_save(); menu_action(ACT_POWER_OFF); break;
        case A_CLOSE:   leave_setup(); break;
        case A_HELP:    push(HELP); break;
    }
}

static int
wrap(int v, int n) { return n < 1 ? 0 : v < 0 ? n - 1 : v >= n ? 0 : v; }

/* All settings as on a fresh card, also those of the BIOS. Files, disks and
   the language stay. The Pi starts again, so nothing old is written back. */
static void
set_defaults(void)
{
    static char    names[200][100];
    char           path[700], file[900];
    int            n = 0, language = options.language;
    DIR           *d;
    struct dirent *e;
    FILE          *f;

    core_sync();                                            /* folders as disks: what DOS has saved */
    if ((d = opendir(root_path("nvr", path, sizeof path)))) {
        while (n < 200 && (e = readdir(d)))
            if (e->d_name[0] != '.') snprintf(names[n++], sizeof names[0], "%s", e->d_name);
        closedir(d);
    }
    while (n) {
        snprintf(file, sizeof file, "%s/nvr/%s", pidos_root(), names[--n]);
        unlink(file);
    }
    options          = defaults;
    options.language = language;
    options_save();
    if ((f = fopen(root_path("pidos.cfg", path, sizeof path), "w"))) {
        fputs(default_cfg, f);
        fclose(f);
    }
    menu_action(ACT_RESTART_PI);
}

static char     net_ssid[33], net_pw[65];              /* typed */
static int      net_share;                          /* the password is the one of the share */
static int ready_ok[16];
static int      new_rate;
static uint64_t rate_until;
static int      follow_hz;                          /* asked for this one; 0: for options.rate */

static void
set_rate(int rate, int test)
{
    options.rate     = rate;
    options.ratetest = test;
    options_save();
    core_sync();                                            /* folders as disks: what DOS has saved */
    menu_action(ACT_RATE);
}

/* called once, when the PC runs after a start with a new rate */
void
menu_ask_rate(void)
{
    rate_until = pidos_micros() + 20000000;
    question   = 1;
    core_pause(1);
    follow_hz  = 0;
    push(RATE_OK);
}

/* the same while the PC runs, the first time the monitor follows it */
void
menu_ask_follow(int hz)
{
    menu_ask_rate();
    follow_hz = hz;
}

static void
rate_answer(int ok)
{
    rate_until = 0;
    if (!follow_hz && !ok) { set_rate(RATE_AUTO, 0); return; }
    if (!follow_hz) options.ratetest = 0;
    else if (ok) options.followok |= follow_hz < 55 ? 1 : 2;
    else options.follow = 0;
    options_save();
    close_all();
}

static void ask_name(int what, int row);
static int  utop, upd_back;                  /* the update: first line shown; the question is about going back */

static void
change(int r, int d)
{
    if (r == R_RATE || r == R_UPDATE || r == R_BEFORE) {    /* the Pi starts again for these */
        if (set_changed()) {
            snprintf(message, sizeof message, "%s", T("Bitte zuerst die anderen Änderungen speichern.", "Please save the other changes first."));
            return;
        }
        if (r != R_RATE) {
            utop     = 0;
            upd_back = r == R_BEFORE;
            if (!upd_back && bm_upd_state() != BM_UPD_NEW && bm_upd_state() != BM_UPD_FULL) bm_upd_ask_check();
            push(UPDATE);
            return;
        }
        new_rate = options.rate;
        push(RATE);
        return;
    }
    if (r >= R_BTDEV && r < R_BTPAIRED) { bt_pair(r - R_BTDEV); return; }
    if (r == R_NETNAME) {
        if (!bm_wlan_cfg_on()) bm_wlan_cfg_set_on(1);
        else if (!bm_wlan_count()) bm_wlan_request_scan();
        lat = ltop = 0;
        push(NETS);
        return;
    }
    if (r == R_SHAREPW) { net_share = 1; snprintf(net_pw, sizeof net_pw, "%s", bm_net_smb_password()); push(NETPW); return; }
    if (r >= R_PADF0 && r <= R_PADFLAST) {                  /* <>: the next input; Enter: wait for one */
        int f = r - R_PADF0;
        if (d == 0) { plearn = plearn == f + 1 ? 0 : f + 1; return; }
        pad_set_source(f, wrap(pad_source(f) + d, PADIN_COUNT));
        return;
    }
    if (r == R_BTPAIRED) { if (bt_sure) bt_forget(); bt_sure = !bt_sure && bt_paired(); return; }
    if (r == R_READY) {
        for (int i = ready_count(); i--;) ready_ok[i] = ready_there(i);
        lat = 0;
        push(READY);
        return;
    }
    if (r == R_NEWDIR || r == R_NEWDISK || r == R_NEWFLOPPY) { strcpy(folder, r == R_NEWFLOPPY ? "fdd" : "hdd"); ask_name(r, 0); return; }
    if (r == R_DEFAULT) { push(RESET); question = 1; return; }
    if (r < SET_COUNT) { set_choose(r, wrap(set_get(r) + d, set_count(r))); build_rows(); }
    else switch (r) {
        case R_LANG:  options.language ^= 1; break;
        case R_KEYS:  options.hotkeys ^= 1; break;
        case R_SPEED: options.speed ^= 1; break;
        case R_CDFIRST:
            options.cdfirst ^= 1;
            snprintf(message, sizeof message, "%s", T("Gilt nach dem Neustart des PCs. Platten ab D: rücken einen Buchstaben weiter.", "From the next start of the PC on. Hard disks from D: on move up one letter."));
            break;
        case R_LOG: {
            int on = !menu_log();
            menu_action(ACT_LOG);
            snprintf(message, sizeof message, "%s", menu_log() != on ? T("Das geht nicht: Die Karte lässt sich nicht beschreiben.", "Not possible: the card cannot be written.")
                     : on ? T("Ab jetzt steht alles in sys/log.txt auf PIDOS.", "From now on everything is in sys/log.txt on PIDOS.")
                     : T("Aus. Das Log ist jetzt sys/log-old.txt auf PIDOS.", "Off. The log is now sys/log-old.txt on PIDOS."));
            break;
        }
        case R_WLAN:  bm_wlan_cfg_set_on(!bm_wlan_cfg_on()); break;
        case R_BT:    options.bluetooth ^= 1; build_rows(); break;
        case R_GPIOJOY: options.gpiojoy = wrap(options.gpiojoy + d, 3); break;
        case R_BTSCAN: if (bt_ready()) bt_scan(); break;
        case R_PADRATE: options.padrate = (options.padrate + d) & 3; break;
        case R_PADDEV: pad_choose(d); break;
        case R_PADDIR: options.paddir ^= 1; break;
        case R_FOLLOW: options.follow ^= 1; options.followok = 0; break;
        case R_OUT:   options.sound = wrap(options.sound + d, SND_COUNT); break;
        case R_TONE:
            menu_action(ACT_TONE);
            snprintf(message, sizeof message, "%s", T("Jetzt sollte eine Sekunde lang ein Ton zu hören sein.", "You should hear a tone for one second now."));
            break;
        case R_TURBO: options.turbo = wrap(options.turbo + d, 3); core_set_turbo(options.turbo); break;
        case R_BORDER: options.border = wrap(options.border + d, 3); break;
        case R_FILTER: options.filter = wrap(options.filter + d, FILTER_COUNT); break;
        case R_OVER:  options.overlay = wrap(options.overlay + d, OVER_COUNT); break;
        case R_MIDIVOL: options.midivol += d; if (options.midivol < 0) options.midivol = 0; if (options.midivol > 10) options.midivol = 10; break;
        case R_NETLAN: options.netlan ^= 1; break;
        case R_MOUSE: options.mousespeed += 10 * d; if (options.mousespeed < 10) options.mousespeed = 10; if (options.mousespeed > 200) options.mousespeed = 200; break;
        case R_SHAPE: options.shape = wrap(options.shape + d, SHAPE_COUNT); break;
        case R_VOL:   options.volume += d; if (options.volume < 0) options.volume = 0; if (options.volume > 10) options.volume = 10; break;
    }
    for (int i = 0; i < nrows; i++) if (rows[i] == r) at = i;
}

/* the new disk must not be, contain or lie in one that is used already */
static int
in_use(const char *path)
{
    for (int i = 0; path[0] && i < SET_DISKS; i++) {
        const char *o = set_disk(i);
        size_t      n = strlen(path), m = strlen(o);
        if (i == target - R_DISK || !m) continue;
        if (!strncasecmp(o, path, n < m ? n : m) && (n == m || (n < m ? o[n] : path[m]) == '/')) return 1;
    }
    return 0;
}

static void
use_disk(const char *path)
{
    if (in_use(path)) {
        snprintf(message, sizeof message, "%s", T("Diese Platte ist schon eingebaut.", "This disk is in use already."));
        return;
    }
    set_disk_choose(target - R_DISK, path);
    depth--;
}

static void
enter_folder(void)
{
    size_t n = strlen(folder);
    if (lat < fixed() || !files[lat - fixed()].dir) return;
    snprintf(folder + n, sizeof folder - n, "/%s", files[lat - fixed()].name);
    read_folder();
}

static void
ask_name(int what, int row)
{
    typed[0] = 0;
    making   = what;
    for_row  = row;
    push(NAME);
}

/* makes what was asked for and uses it: in the row it was asked for, or else in the
   first empty one */
static void
make_it(void)
{
    char        path[900];
    struct stat st;
    int         row = for_row, floppy = making == R_NEWFLOPPY;

    while (typed[0] && typed[strlen(typed) - 1] == ' ') typed[strlen(typed) - 1] = 0;
    snprintf(path, sizeof path, "%s/%s/%s%s", pidos_root(), folder, typed, making == R_NEWDIR ? "" : ".img");
    if (stat(path, &st) == 0) { snprintf(message, sizeof message, "%s", T("Diesen Namen gibt es schon.", "This name exists already.")); return; }
    if (making == R_NEWDIR) {
        if (mkdir(path, 0777)) { snprintf(message, sizeof message, "%s", T("Der Ordner läßt sich nicht anlegen.", "The folder can not be made.")); return; }
    } else if (!image_make(path, floppy, floppy ? image_kb[fd_size] : image_mb[hd_size])) {
        snprintf(message, sizeof message, "%s", T("Das geht nicht: Reicht der Platz auf der Karte?", "That failed: is there enough room on the card?"));
        return;
    }
    depth--;                                                /* back to where it was asked for */
    if (!row && floppy) {
        for (int i = 1; i >= 0; i--) if (set_get(SET_FDD_A + i) && !media_path(i)[0]) row = R_MEDIA + i;
    } else if (!row)
        for (int i = SET_DISKS - 1; i >= 0; i--) if (!set_disk(i)[0]) row = R_DISK + i;
    if (!row) {
        snprintf(message, sizeof message, "%s", floppy ? T("Angelegt. Einlegen: bei Laufwerk A: oder B: auswählen.", "Made. To insert it, choose it at drive A: or B:.")
                                                       : T("Angelegt. Alle Platten sind belegt: bei einer davon auswählen.", "Made. All disks are in use: choose it at one of them."));
        return;
    }
    target = row;
    if (floppy) {
        if (!media_insert(row - R_MEDIA, path)) { snprintf(message, sizeof message, "%s", T("Das Image läßt sich nicht einlegen.", "This image can not be used.")); return; }
        if (disks_only) { close_all(); return; }
        if (for_row) depth--;
        snprintf(message, sizeof message, T("Angelegt und in Laufwerk %c: eingelegt.", "Made, and it is in drive %c: now."), 'A' + row - R_MEDIA);
        return;
    }
    set_disk_choose(row - R_DISK, path);
    if (for_row) depth--;
    snprintf(message, sizeof message, T("Angelegt als Platte %d. Mit \"Speichern\" wird sie eingebaut.", "Made as disk %d. \"Save\" puts it into the PC."), row - R_DISK + 1);
}

static void
choose_file(void)
{
    char path[900];

    if (lat == 0) path[0] = 0;                              /* empty */
    else if (lat < fixed()) { ask_name(!for_disk() ? R_NEWFLOPPY : lat == 1 ? R_NEWDIR : R_NEWDISK, target); return; }
    else {
        file_t *f = &files[lat - fixed()];
        if (f->dir && !for_disk()) { enter_folder(); return; }
        snprintf(path, sizeof path, "%s/%s/%s", pidos_root(), folder, f->name);
    }
    if (for_disk()) { use_disk(path); return; }
    if (!media_insert(target - R_MEDIA, path)) {
        snprintf(message, sizeof message, "%s", T("Das Image läßt sich nicht einlegen.", "This image can not be used."));
        return;
    }
    if (disks_only) close_all();
    else depth--;
}

/* ---------------- keys ---------------- */

enum { K_UP = 0x148, K_DOWN = 0x150, K_LEFT = 0x14B, K_RIGHT = 0x14D, K_PGUP = 0x149, K_PGDN = 0x151,
       K_HOME = 0x147, K_END = 0x14F, K_ENTER = 0x1C, K_ESC = 0x01, K_TAB = 0x0F, K_BACK = 0x0E, K_F1 = 0x3B, K_F2, K_F3, K_F4, K_F5, K_F7 = 0x41, K_F9 = 0x43, K_F10, K_F11 = 0x57, K_F12 = 0x58 };

static int
move(int v, int n, int k)
{
    switch (k) {
        case K_UP:   return wrap(v - 1, n);
        case K_DOWN: return wrap(v + 1, n);
        case K_PGUP: return v < 15 ? 0 : v - 15;
        case K_PGDN: return v + 15 >= n ? n - 1 : v + 15;
        case K_HOME: return 0;
        case K_END:  return n - 1;
    }
    return v;
}

static int shift, altgr;

/* a letter jumps to the next entry that starts with it */
static char
letter(unsigned k)
{
    static const char l1[] = "1234567890", l2[] = "QWERTZUIOP", l3[] = "ASDFGHJKL", l4[] = "YXCVBNM";
    if (k >= 0x02 && k <= 0x0B) return l1[k - 0x02];
    if (options.language && (k == 0x15 || k == 0x2C)) return k == 0x15 ? 'Y' : 'Z';
    if (k >= 0x10 && k <= 0x19) return l2[k - 0x10];
    if (k >= 0x1E && k <= 0x26) return l3[k - 0x1E];
    if (k >= 0x2C && k <= 0x32) return l4[k - 0x2C];
    return 0;
}

/* what a key types: German layout, with English menus the US one */
static const char *
typed_char(unsigned k)
{
    static const char *const de[2][0x3A] = { {
        "","","1","2","3","4","5","6","7","8","9","0","\xC3\x9F","","","", "q","w","e","r","t","z","u","i","o","p","\xC3\xBC","+","","",
        "a","s","d","f","g","h","j","k","l","\xC3\xB6","\xC3\xA4","^","","#", "y","x","c","v","b","n","m",",",".","-","","*",""," " }, {
        "","","!","\"","\xC2\xA7","$","%","&","/","(",")","=","?","`","","", "Q","W","E","R","T","Z","U","I","O","P","\xC3\x9C","*","","",
        "A","S","D","F","G","H","J","K","L","\xC3\x96","\xC3\x84","\xC2\xB0","","'", "Y","X","C","V","B","N","M",";",":","_","","*",""," " } };
    static const char *const us[2][0x3A] = { {
        "","","1","2","3","4","5","6","7","8","9","0","-","=","","", "q","w","e","r","t","y","u","i","o","p","[","]","","",
        "a","s","d","f","g","h","j","k","l",";","'","`","","\\", "z","x","c","v","b","n","m",",",".","/","","*",""," " }, {
        "","","!","@","#","$","%","^","&","*","(",")","_","+","","", "Q","W","E","R","T","Y","U","I","O","P","{","}","","",
        "A","S","D","F","G","H","J","K","L",":","\"","~","","|", "Z","X","C","V","B","N","M","<",">","?","","*",""," " } };
    static const char pad[] = "789-456+1230.";

    if (k >= 0x47 && k <= 0x53) { static char b[2]; b[0] = pad[k - 0x47]; return b; }
    if (k == 0x56) return options.language ? shift ? "|" : "\\" : altgr ? "|" : shift ? ">" : "<";
    if (k >= 0x3A) return "";
    if (altgr && !options.language)
        switch (k) {
            case 0x10: return "@";  case 0x12: return "\xE2\x82\xAC"; case 0x32: return "\xC2\xB5"; case 0x03: return "\xC2\xB2"; case 0x04: return "\xC2\xB3";
            case 0x08: return "{";  case 0x09: return "[";  case 0x0A: return "]";  case 0x0B: return "}";  case 0x0C: return "\\"; case 0x1B: return "~";
            default:   return "";
        }
    return (options.language ? us : de)[shift][k];
}

/* what F1 to F10 do here, for the last line; NULL: nothing */
static const char *
fkey(int f)
{
    int files = top() == FILES, setup = top() == SETUP;
    switch (f) {
        case 1:  return top() == HELP || top() == RATE_OK || top() == UPDATE ? NULL : T("Hilfe", "Help");
        case 2:  return setup ? T("Speich", "Save") : NULL;
        case 3:  return setup ? T("Liste", "List") : NULL;
        case 4:  return setup || (files && for_disk()) ? T("Ordner", "Folder") : NULL;
        case 5:  return setup || (files && target != R_MEDIA + 2) ? "Image" : NULL;
        case 7:  return setup ? "Reset" : NULL;
        case 9:  return setup ? T("Neust", "Restrt") : NULL;
        case 10: return bm_upd_busy() ? NULL : T("Ende", "Quit");
    }
    return NULL;
}

/* returns the key that is left to do */
static unsigned
function_key(unsigned k)
{
    int f = k - K_F1 + 1;

    if (f < 1 || f > 10 || !fkey(f)) return k;
    if (f == 10) return K_ESC;
    if (f == 1) { push(HELP); return 0; }
    if (top() == FILES) { ask_name(f == 4 ? R_NEWDIR : for_disk() ? R_NEWDISK : R_NEWFLOPPY, target); return 0; }
    plearn = 0;
    switch (f) {
        case 2: action(A_APPLY); break;
        case 3:
            if (area >= AREAS) break;
            if (!in_rows) { in_rows = 1; break; }
            f = rows[at];
            if (f < SET_COUNT) open_list(f, -1);
            else if ((f >= R_DISK && f < R_LANG) || f == R_RATE || f == R_UPDATE || f == R_BEFORE || f == R_READY || f == R_NETNAME) return K_ENTER;
            else snprintf(message, sizeof message, "%s", T("Hier gibt es keine Liste: mit links und rechts ändern.", "There is no list here: left and right change it."));
            break;
        case 4: change(R_NEWDIR, 0); break;
        case 5: change(area == A_FLOPPIES ? R_NEWFLOPPY : R_NEWDISK, 0); break;
        case 7:
        case 9: sure = f == 7 ? A_RESET : A_RESTART; question = 0; push(SURE); break;
    }
    return 0;
}

static void
key(unsigned k)
{
    int n;

    message[0] = 0;
    if (busy) return;
    if (bm_upd_busy()) { if (bm_upd_state() == BM_UPD_DONE && k == K_ENTER) bm_upd_ask_restart(); return; }
    if (top() == HELP) { depth--; return; }
    if (!(k = function_key(k))) return;
    switch (top()) {
        case SETUP:
            if (plearn) { plearn = 0; if (k == K_ESC || k == K_ENTER) break; }
            if (k == K_ESC) { if (in_rows) in_rows = 0; else leave_setup(); break; }
            if (!in_rows) {
                area = move(area, A_END, k);
                at   = 0;
                build_rows();
                if (area < AREAS) { if (k == K_RIGHT || k == K_ENTER) in_rows = 1; }
                else if (k == K_ENTER) action(area);
                break;
            }
            at = move(at, nrows, k);
            if (rows[at] != R_BTPAIRED) bt_sure = 0;
            n  = rows[at];
            if (k == K_TAB || k == K_BACK) in_rows = 0;
            else if (n >= R_OPTS && n < R_MEDIA) {
                if (k == K_ENTER || k == K_RIGHT) { opt_open(n - R_OPTS); oat = otop = 0; push(OPTS); }
            } else if ((n >= R_DISK && n < R_OPTS) || (n >= R_MEDIA && n < R_LANG)) {
                if (k == K_ENTER || k == K_RIGHT) open_files(n);
            } else if (k == K_LEFT) change(n, -1);
            else if (k == K_RIGHT) change(n, 1);
            else if (k == K_ENTER) { if (n < SET_COUNT && set_count(n) > 2) open_list(n, -1); else change(n, n >= R_PADF0 && n <= R_PADFLAST ? 0 : 1); }
            break;
        case LIST:
            n = lcount();
            if (k == K_ESC || k == K_BACK) { depth--; break; }
            if (k == K_ENTER) {
                depth--;
                if (lopt >= 0) opt_choose(lopt, lat);
                else { set_choose(lrow, lat); n = lrow; build_rows(); for (int i = 0; i < nrows; i++) if (rows[i] == n) at = i; }
                break;
            }
            lat = move(lat, n, k);
            if (letter(k))
                for (int i = 1; i <= n; i++) {
                    const char *s = lname((lat + i) % n);
                    if (*s == '[' && strchr(s, ']')) s = strchr(s, ']') + 2;        /* [chipset] name */
                    if (strncasecmp(s, (char[]) { letter(k), 0 }, 1) == 0) { lat = (lat + i) % n; break; }
                }
            break;
        case OPTS:
            n = opt_open(rows[at] - R_OPTS);
            if (k == K_ESC || k == K_BACK) { depth--; break; }
            oat = move(oat, n, k);
            if (k == K_LEFT || k == K_RIGHT) opt_choose(oat, wrap(opt_get(oat) + (k == K_RIGHT ? 1 : -1), opt_count(oat)));
            if (k == K_ENTER) { if (opt_count(oat) > 2) open_list(-1, oat); else opt_choose(oat, wrap(opt_get(oat) + 1, opt_count(oat))); }
            break;
        case FILES:
            n = nfiles + fixed();
            if (k == K_ESC) { if (disks_only) close_all(); else depth--; break; }
            if (k == K_BACK) {
                char *s = strrchr(folder, '/');
                if (s) { *s = 0; read_folder(); }
                break;
            }
            if (disks_only && (k == K_LEFT || k == K_RIGHT || k == K_TAB)) {
                n = wrap(target - R_MEDIA + (k == K_LEFT ? -1 : 1), 3);
                depth--;
                open_files(R_MEDIA + n);
                break;
            }
            if (k == K_RIGHT && for_disk()) { enter_folder(); break; }
            if (k == K_ENTER) { choose_file(); break; }
            lat = move(lat, n, k);
            if (letter(k))
                for (int i = 1; i <= nfiles; i++) {
                    int j = lat < fixed() ? i - 1 : (lat - fixed() + i) % nfiles;
                    if (strncasecmp(files[j].name, (char[]) { letter(k), 0 }, 1) == 0) { lat = j + fixed(); break; }
                }
            break;
        case NAME: {
            size_t l = strlen(typed);
            char   c = letter(k);
            if (k == 0x39 || k == 0x35) c = k == 0x39 ? ' ' : '-';          /* blank, minus */
            if (k == K_ESC) depth--;
            else if (k == K_ENTER) { if (typed[0]) busy = 1; else snprintf(message, sizeof message, "%s", T("Bitte erst einen Namen eintippen.", "Please type a name first.")); }
            else if (making != R_NEWDIR && (k == K_LEFT || k == K_RIGHT || k == K_UP || k == K_DOWN)) {
                int d = k == K_RIGHT || k == K_DOWN ? 1 : -1;
                if (making == R_NEWDISK) hd_size = wrap(hd_size + d, IMAGE_SIZES);
                else fd_size = wrap(fd_size + d, IMAGE_FLOPPIES);
            }
            else if (k == K_BACK) { if (l) typed[l - 1] = 0; }
            else if (c && (l || c != ' ') && l < sizeof typed - 2) {
                int big = shift || l == 0 || typed[l - 1] == ' ';
                typed[l] = big || c < 'A' ? c : c + 32;
                typed[l + 1] = 0;
            }
            break;
        }
        case ASK:
            if (k == K_ESC) { depth--; break; }
            question = move(question, 3, k);
            if (k == K_LEFT || k == K_RIGHT) question = wrap(question + (k == K_RIGHT ? 1 : -1), 3);
            if (k != K_ENTER) break;
            depth--;
            if (question == 0) apply();
            else if (question == 1) close_all();
            break;
        case RESET:
            if (k == K_ESC) { depth--; break; }
            question = move(question, 2, k);
            if (k == K_LEFT || k == K_RIGHT) question ^= 1;
            if (k != K_ENTER) break;
            depth--;
            if (question == 0) set_defaults();
            break;
        case RATE:
            if (k == K_ESC || k == K_BACK) { depth--; break; }
            new_rate = move(new_rate, RATE_COUNT, k);
            if (k != K_ENTER) break;
            if (new_rate != RATE_AUTO && !(menu_rates() >> new_rate & 0x101)) {
                snprintf(message, sizeof message, "%s", T("Das geht mit dieser Auflösung nicht.", "Not possible at this resolution."));
                break;
            }
            if (new_rate == options.rate) { depth--; break; }
            set_rate(new_rate, new_rate != RATE_AUTO);
            break;
        case RATE_OK:
            question = move(question, 2, k);
            if (k == K_ESC) question = 1;
            if (k != K_ENTER && k != K_ESC) break;
            rate_answer(!question);
            break;
        case NETS:
            if (k == K_ESC || k == K_BACK) { depth--; break; }
            lat = move(lat, bm_wlan_count() + 1, k);
            if (k != K_ENTER) break;
            if (!lat) { bm_wlan_request_scan(); break; }
            {
                const bm_wlan_net_t *w = bm_wlan_net(lat - 1);
                char ssid[33], pw[65];
                if (!w) break;
                snprintf(net_ssid, sizeof net_ssid, "%s", w->ssid);
                net_pw[0] = 0;
                depth--;
                if (!w->secure) { bm_wlan_cfg_save(net_ssid, ""); bm_wlan_request_join(net_ssid, "", 0); break; }
                if (bm_wlan_cfg_saved(ssid, pw) && !strcmp(ssid, net_ssid)) snprintf(net_pw, sizeof net_pw, "%s", pw);
                net_share = 0;
                push(NETPW);
            }
            break;
        case NETPW:
            if (k == K_ESC) { depth--; break; }
            n = strlen(net_pw);
            if (k == K_BACK) {
                while (n && (net_pw[n - 1] & 0xC0) == 0x80) n--;
                net_pw[n ? n - 1 : 0] = 0;
            } else if (k == K_ENTER) {
                if (net_share ? n < 1 : n < 8) break;
                if (net_share) bm_net_set_smb_password(net_pw);
                else { bm_wlan_cfg_save(net_ssid, net_pw); bm_wlan_request_join(net_ssid, net_pw, 1); }
                depth--;
            } else {
                const char *c = typed_char(k);
                if (n + strlen(c) <= 63) strcat(net_pw, c);
            }
            break;
        case READY:
            if (k == K_ESC || k == K_BACK) { depth--; break; }
            lat = move(lat, ready_count(), k);
            if (k != K_ENTER) break;
            if (!ready_ok[lat] || !ready_take(lat)) {
                snprintf(message, sizeof message, "%s", T("Dafür fehlt das ROM-Paket im Ordner roms.", "The ROM set in the folder roms is needed for this."));
                break;
            }
            options.turbo = ready_turbo(lat);
            core_set_turbo(options.turbo);
            apply();
            break;
        case UPDATE:
            if (k == K_ESC || k == K_BACK) { depth--; break; }
            if (k == K_UP) utop--;
            if (k == K_DOWN) utop++;
            if (k == K_PGUP) utop -= 10;
            if (k == K_PGDN) utop += 10;
            if (k != K_ENTER) break;
            if (upd_back) { upd_back = 0; core_sync(); bm_upd_ask_back(); }
            else if (bm_upd_state() == BM_UPD_NEW) { core_sync(); bm_upd_ask_start(); }
            else if (bm_upd_state() == BM_UPD_FAILED) bm_upd_ask_check();
            else if (bm_upd_state() == BM_UPD_NONE || bm_upd_state() == BM_UPD_FULL) depth--;
            break;
        case SURE:
            if (k == K_ESC) { depth--; break; }
            question = move(question, 2, k);
            if (k == K_LEFT || k == K_RIGHT) question ^= 1;
            if (k != K_ENTER) break;
            depth--;
            if (question == 0) action(sure);
            break;
    }
}

int menu_is_open(void) { return depth > 0; }
int
menu_dirty(void)
{
    static int was;
    int        d = dirty, now = top() == UPDATE ? bm_upd_state() * 1000 + bm_upd_percent() : 0;
    dirty = 0;
    if (now != was) { was = now; d = 1; }
    return d && depth;
}

int
menu_key(int down, unsigned scan)
{
    static int           ctrl, gui;
    static unsigned char eaten[512];

    scan &= 0x1FF;
    if (scan == 0x1D || scan == 0x11D) ctrl = down;
    if (scan == 0x15B || scan == 0x15C) gui = down;
    if (scan == 0x2A || scan == 0x36) shift = !!down;
    if (scan == 0x138) altgr = !!down;
    if (!down) {
        int e = eaten[scan];
        eaten[scan] = 0;
        return e;                               /* the PC gets the release of every key it has seen */
    }
    int want = (scan == K_F11 && ctrl) || (scan == K_ESC && (gui || (ctrl && options.hotkeys))) ? SETUP
             : (scan == K_F12 && ctrl) || (scan == K_TAB && (gui || (ctrl && options.hotkeys))) ? FILES : NONE;
    if (want) {
        if (!eaten[scan] && !bm_upd_busy()) {
            if (!depth) open_menu(want);
            else if (screen[1] == FILES || want == SETUP) { if (screen[1] == SETUP && !set_changed()) close_all(); else if (screen[1] == FILES) close_all(); }
        }
    } else if (!depth) return 0;
    else if (scan != 0x1D && scan != 0x11D && scan != 0x15B && scan != 0x15C) key(scan);
    else return 0;
    eaten[scan] = 1;
    dirty = 1;
    return 1;
}

void
menu_open_setup(void)
{
    if (depth) return;
    open_menu(SETUP);
    dirty = 1;
}

/* the pad in the menus; where its buttons are set up, a button goes to its row */
void
menu_pad(uint32_t hit)
{
    if (!depth) return;
    dirty = 1;
    if (top() == SETUP && plearn) {                     /* the input for the function that waits */
        int in = pad_input(hit);
        if (in) { pad_set_source(plearn - 1, in); plearn = 0; }
        return;
    }
    if (hit & PAD_UP) key(K_UP);
    if (hit & PAD_DOWN) key(K_DOWN);
    if (hit & PAD_LEFT) key(K_LEFT);
    if (hit & PAD_RIGHT) key(K_RIGHT);
    if (hit & 1) key(K_ENTER);
    if (hit & 2) key(K_ESC);
}

/* ---------------- the pictures ---------------- */

static void
scroll(int *t, int cur, int n, int h)
{
    if (cur < *t) *t = cur;
    if (cur >= *t + h) *t = cur - h + 1;
    if (*t > n - h) *t = n > h ? n - h : 0;
    if (*t < 0) *t = 0;
}

/* left and right change this row */
static int
turns(int r)
{
    if (r >= R_OPTS && r < R_LANG) return 0;
    if (r >= R_DISK && r < R_OPTS) return 0;
    if (r >= R_BTDEV && r <= R_BTPAIRED) return 0;
    switch (r) {
        case R_DEFAULT: case R_READY: case R_RATE: case R_TONE: case R_BTSTATE: case R_BTSCAN: case R_PADHELD: case R_NETNAME: case R_NETSTATE:
        case R_NETIP: case R_SHARE: case R_SHAREPW: case R_NEWDIR: case R_NEWDISK: case R_NEWFLOPPY: case R_UPDATE: case R_BEFORE: return 0;
    }
    return r >= SET_COUNT || set_count(r) > 1;
}

/* the head of a panel with two columns */
static void
columns(int x, int w, int split, const char *a, const char *b)
{
    for (int j = 1; j < PANEL - 3; j++) put(split, j, 0xB3, LIGHT, BLUE);
    centre(x + 1, 1, split - x - 1, a, YELLOW, BLUE);
    centre(split + 1, 1, x + w - split - 2, b, YELLOW, BLUE);
}

static void
draw_setup(void)
{
    static const char *const de[] = { "PC", "Grafik", "Ton", "Festplatten", "Disketten, CD", "Maus", "Controller", "Netzwerk", "System", "Speichern", "Strg+Alt+Entf", "PC-Neustart",
                                      "Pi neu starten", "Ausschalten", "Schließen", "Hilfe" };
    static const char *const en[] = { "PC", "Graphics", "Sound", "Hard disks", "Floppies, CD", "Mouse", "Controller", "Network", "System", "Save", "Ctrl+Alt+Del", "Reset PC",
                                      "Restart Pi", "Power off", "Close", "Help" };
    char info[100];
    int  w = COLS - LEFT;

    if (area == A_PAD) build_rows();        /* found controllers come and go */
    panel(0, LEFT, "PiDOS", !in_rows);
    centre(1, 1, LEFT - 2, T("Einstellungen", "Settings"), YELLOW, BLUE);
    rule(0, 2 + AREAS, LEFT, LIGHT, BLUE);
    for (int i = 0; i < A_END; i++) {
        int sel = i == area && !in_rows;
        bar(1, 2 + i + (i >= AREAS), LEFT - 2, T(de, en)[i], sel ? BLACK : i == area ? YELLOW : i < AREAS ? LIGHT : WHITE, sel ? CYAN : BLUE);
    }
    print(2, PANEL - 2, PIDOS_VERSION, LIGHT, BLUE, 7);
    if (set_changed()) print(LEFT - 2 - width(T("* geändert", "* changed")), PANEL - 2, T("* geändert", "* changed"), YELLOW, BLUE, 10);

    panel(LEFT, w, T(de, en)[area], in_rows);
    menu_info(info, sizeof info);
    print(LEFT + 2, PANEL - 2, info, LIGHT, BLUE, w - 4);
    if (area >= AREAS) {
        static const char *const hd[] = { "Änderungen speichern und den PC damit neu starten.", "Drei Tasten für den PC.", "Der PC startet neu, wie mit dem Reset-Knopf.",
                                          "Alles speichern und den Raspberry Pi neu starten.", "Alles speichern und ausschalten.", "Zurück zum PC.", "Tasten und Ordner." };
        static const char *const he[] = { "Save the changes and restart the PC with them.", "Three keys for the PC.", "Restarts the PC, like its reset button.",
                                          "Save everything and restart the Raspberry Pi.", "Save everything and switch off.", "Back to the PC.", "Keys and folders." };
        print(LEFT + 2, 2, T(hd, he)[area - AREAS], WHITE, BLUE, w - 4);
        return;
    }
    columns(LEFT, w, SPLIT, "Name", T("Wert", "Value"));
    scroll(&rtop, at, nrows, LINES);
    more(COLS - 1, 2, LINES, rtop, nrows, YELLOW, BLUE);
    for (int i = rtop; i < nrows && i < rtop + LINES; i++) {
        int         y = 2 + i - rtop, sel = in_rows && i == at, r = rows[i], n;
        const char *v = r >= R_OPTS && r < R_MEDIA ? "" : row_value(r);
        uint32_t    bg = sel ? CYAN : BLUE;
        fill(LEFT + 1, y, w - 2, 1, bg);
        print(LEFT + 2, y, row_label(r), sel ? BLACK : LIGHT, bg, SPLIT - LEFT - 2);
        put(SPLIT, y, 0xB3, sel ? BLACK : LIGHT, bg);
        n = print(SPLIT + 2, y, v, sel ? BLACK : WHITE, bg, COLS - SPLIT - 3);
        if (sel && turns(r)) {
            put(SPLIT + 1, y, 0x11, BLACK, bg);
            if (n < COLS - SPLIT - 5) put(SPLIT + 3 + n, y, 0x10, BLACK, bg);
        }
    }
}

static void
draw_list(void)
{
    int  x, y, n = lcount(), h = n < 21 ? n : 21, w = 64;
    char c[24], t[80];

    snprintf(c, sizeof c, "%d / %d", lat + 1, n);
    snprintf(t, sizeof t, "%s", lopt >= 0 ? opt_label(lopt) : row_label(lrow));
    window(w, h, t, BLACK, CYAN, &x, &y);
    print(x + w - 1 - (int) strlen(c), y + h, c, BLACK, CYAN, 20);
    scroll(&ltop, lat, n, h);
    more(x + w + 1, y, h, ltop, n, BLACK, CYAN);
    for (int i = ltop; i < n && i < ltop + h; i++) bar(x - 1, y + i - ltop, w + 2, lname(i), i == lat ? WHITE : BLACK, i == lat ? BLACK : CYAN);
}

static void
draw_opts(void)
{
    int x, y, n = opt_open(rows[at] - R_OPTS), h = n < 21 ? n : 21, w = 70;

    window(w, h, opt_title(), BLACK, CYAN, &x, &y);
    scroll(&otop, oat, n, h);
    more(x + w + 1, y, h, otop, n, BLACK, CYAN);
    for (int i = otop; i < n && i < otop + h; i++) {
        int      yy = y + i - otop, sel = i == oat;
        uint32_t c = sel ? WHITE : BLACK, bg = sel ? BLACK : CYAN;
        bar(x - 1, yy, w + 2, "", c, bg);
        print(x, yy, opt_label(i), c, bg, 34);
        put(x + 35, yy, 0xB3, c, bg);
        int k = print(x + 38, yy, word(opt_name(i, opt_get(i)), -1), c, bg, 30);
        if (!sel) continue;
        put(x + 37, yy, 0x11, c, bg);
        put(x + 39 + k, yy, 0x10, c, bg);
    }
}

static void
draw_files(void)
{
    int      n = nfiles + fixed(), w = COLS - LEFT, split = COLS - 14;
    char     b[320];

    if (disks_only) {
        static const char *const d[] = { "A:", "B:", "CD" };
        panel(0, LEFT, "PiDOS", 0);
        centre(1, 1, LEFT - 2, T("Laufwerke", "Drives"), YELLOW, BLUE);
        for (int i = 0; i < 3; i++) {
            print(2, 2 + i * 3, d[i], i == target - R_MEDIA ? BLACK : LIGHT, i == target - R_MEDIA ? CYAN : BLUE, 2);
            print(2, 3 + i * 3, base(media_path(i)), WHITE, BLUE, LEFT - 4);
        }
        print(2, PANEL - 2, PIDOS_VERSION, LIGHT, BLUE, LEFT - 4);
    }
    snprintf(b, sizeof b, "%s", folder);
    for (char *p = b; *p; p++) if (*p == '/') *p = '\\';
    panel(LEFT, w, b, 1);
    columns(LEFT, w, split, "Name", T("Größe", "Size"));
    const char *l = disks_only ? target == R_MEDIA + 2 ? "CD" : target == R_MEDIA ? "A:" : "B:" : row_label(target);
    while (*l == ' ') l++;
    snprintf(b, sizeof b, "%s: %s", l[1] == ':' ? target == R_MEDIA ? "A" : "B" : l, base(target >= R_MEDIA ? media_path(target - R_MEDIA) : set_disk(target - R_DISK)));
    print(LEFT + 2, PANEL - 2, b, LIGHT, BLUE, w - 4);
    scroll(&ltop, lat, n, LINES);
    more(COLS - 1, 2, LINES, ltop, n, YELLOW, BLUE);
    for (int i = ltop; i < n && i < ltop + LINES; i++) {
        int      y = 2 + i - ltop, sel = i == lat;
        uint32_t bg = sel ? CYAN : BLUE, c = sel ? BLACK : i < fixed() ? YELLOW : WHITE;
        file_t  *f = i < fixed() ? NULL : &files[i - fixed()];
        if (i == 0) snprintf(b, sizeof b, "%s", T("< leer / auswerfen >", "< empty / eject >"));
        else if (!f) snprintf(b, sizeof b, "%s", for_disk() && i == 1 ? T("< neuer Ordner als Festplatte ... >", "< new folder as a hard disk ... >") : T("< neues leeres Image ... >", "< new empty image ... >"));
        else snprintf(b, sizeof b, "%s", f->name);
        fill(LEFT + 1, y, w - 2, 1, bg);
        print(LEFT + 2, y, b, c, bg, split - LEFT - 2);
        put(split, y, 0xB3, sel ? BLACK : LIGHT, bg);
        if (!f) continue;
        if (f->dir) { put(split + 2, y, 0x10, c, bg); print(split + 3, y, T("ORDNER", "FOLDER"), c, bg, 9); put(split + 9, y, 0x11, c, bg); continue; }
        snprintf(b, sizeof b, "%11lu", f->size);
        print(split + 1, y, b, c, bg, 12);
    }
    if (!nfiles) print(LEFT + 2, 3 + fixed(), T("Hier liegen keine passenden Dateien.", "No files that fit in here."), LIGHT, BLUE, split - LEFT - 2);
}

static void
draw_nets(void)
{
    int  x, y, n = bm_wlan_count() + 1, h = 20, w = 60;
    char b[80];

    window(w, h, T("Netze in der Nähe", "Networks around"), BLACK, CYAN, &x, &y);
    snprintf(b, sizeof b, " %s ", net_state());
    centre(x, y + h, w, b, BLACK, CYAN);
    if (lat >= n) lat = n - 1;
    scroll(&ltop, lat, n, h);
    more(x + w + 1, y, h, ltop, n, BLACK, CYAN);
    for (int i = ltop; i < n && i < ltop + h; i++) {
        const bm_wlan_net_t *q = i ? bm_wlan_net(i - 1) : NULL;
        uint32_t c = i == lat ? WHITE : BLACK, bg = i == lat ? BLACK : CYAN;
        if (!i) snprintf(b, sizeof b, "%s", bm_wlan_scanning() ? T("< sucht ... >", "< searching ... >") : T("< neu suchen >", "< search again >"));
        else if (q) snprintf(b, sizeof b, "      %s", q->ssid);
        else break;
        bar(x - 1, y + i - ltop, w + 2, b, c, bg);
        for (int k = 0; q && k < 4; k++) put(x + k, y + i - ltop, k < (q->rssi >= -55 ? 4 : q->rssi >= -65 ? 3 : q->rssi >= -75 ? 2 : 1) ? 0xFE : 0xFA, c, bg);
        if (q && !q->secure) print(x + 50, y + i - ltop, T("offen", "open"), c, bg, 9);
    }
}

static void
draw_netpw(void)
{
    int  x, y, n;
    char b[80];

    if (net_share) snprintf(b, sizeof b, "%s", T("Kennwort der Freigabe \\\\PIDOS\\pidos", "Password of the share \\\\PIDOS\\pidos"));
    else snprintf(b, sizeof b, T("Kennwort für %s", "Password for %s"), net_ssid);
    window(68, 5, b, BLACK, GREY, &x, &y);
    bar(x, y + 1, 68, "", WHITE, BLUE);
    n = print(x + 1, y + 1, net_pw, WHITE, BLUE, 65);
    put(x + 1 + n, y + 1, 0xDC, YELLOW, BLUE);
    print(x, y + 3, net_share ? T("Der Benutzername ist egal.", "Any user name will do.") : strlen(net_pw) < 8 ? T("Mindestens 8 Zeichen.", "At least 8 characters.") : "", BLACK, GREY, 68);
}

static void
draw_name(void)
{
    int  x, y, n, img = making != R_NEWDIR;
    char b[40];

    if (busy == 2) {                                        /* the screen says so by now */
        busy  = 0;
        dirty = 1;
        make_it();
        return;
    }
    window(62, img ? 8 : 6, making == R_NEWDIR ? T("Neuer Ordner als Festplatte", "New folder as a hard disk") : making == R_NEWDISK ? T("Neue leere Festplatte als Image", "New empty hard disk as an image")
                                                                                                  : T("Neue leere Diskette als Image", "New empty floppy as an image"), BLACK, GREY, &x, &y);
    print(x, y + 1, "Name:", BLACK, GREY, 10);
    bar(x + 7, y + 1, 26, "", WHITE, BLUE);
    n = print(x + 8, y + 1, typed, WHITE, BLUE, 24);
    put(x + 8 + n, y + 1, 0xDC, YELLOW, BLUE);
    if (img) {
        print(x + 34, y + 1, ".img", BLACK, GREY, 4);
        if (making == R_NEWDISK) snprintf(b, sizeof b, "%d MB", image_mb[hd_size]);
        else snprintf(b, sizeof b, fd_size > 1 ? "%d.%02d MB" : "%d KB", fd_size > 1 ? 1 : image_kb[fd_size], fd_size == 2 ? 20 : 44);
        print(x, y + 3, T("Größe:", "Size:"), BLACK, GREY, 10);
        fill(x + 7, y + 3, 14, 1, CYAN);
        put(x + 7, y + 3, 0x11, BLACK, CYAN);
        centre(x + 8, y + 3, 12, b, BLACK, CYAN);
        put(x + 20, y + 3, 0x10, BLACK, CYAN);
    }
    y += img ? 5 : 3;
    print(x, y, !img ? T("Der PC sieht den Ordner als Festplatte. Auf der Karte", "The PC sees the folder as a hard disk. On the card")
                     : T("Fertig formatiert (FAT), DOS kann sie gleich benutzen.", "Already formatted (FAT), DOS can use it at once."), BLACK, GREY, 62);
    print(x, y + 1, !img ? T("bleiben es normale Dateien, auch was DOS dort speichert.", "they stay normal files, also what DOS saves there.")
                         : making == R_NEWDISK ? T("Als Platte 1 startet DOS davon erst, wenn es installiert ist.", "As disk 1 it starts DOS only after DOS is installed on it.") : "", BLACK, GREY, 62);
    if (busy) { busy = 2; dirty = 1; }
}

/* a line to choose in a window */
static void
choice(int x, int y, int w, int i, const char *s, uint32_t c, uint32_t bg)
{
    bar(x, y, w, s, question == i ? BLACK : c, question == i ? bg == RED ? GREY : CYAN : bg);
}

static void
draw_reset(void)
{
    int x, y;
    window(58, 7, T("Alles auf Standard zurücksetzen?", "Set everything to its default?"), WHITE, RED, &x, &y);
    print(x, y + 1, T("PC, Grafik, Ton, Laufwerke, System und BIOS werden wieder", "PC, graphics, sound, drives, system and BIOS become as"), WHITE, RED, 58);
    print(x, y + 2, T("wie am Anfang. Sprache und Dateien bleiben erhalten.", "they were at first. Language and files stay."), WHITE, RED, 58);
    choice(x, y + 4, 58, 0, T("Ja, zurücksetzen und den Pi neu starten", "Yes, reset and restart the Pi"), WHITE, RED);
    choice(x, y + 5, 58, 1, T("Nein, zurück", "No, go back"), WHITE, RED);
}

static void
draw_sure(void)
{
    int x, y;
    window(48, 6, sure == A_RESET ? "Reset" : T("Pi neu starten", "Restart the Pi"), WHITE, RED, &x, &y);
    print(x, y + 1, sure == A_RESET ? T("Was in DOS nicht gespeichert ist, geht verloren.", "What is not saved in DOS will be lost.")
                                    : T("Was in DOS nicht gespeichert ist, geht verloren.", "What is not saved in DOS will be lost."), WHITE, RED, 48);
    choice(x, y + 3, 48, 0, sure == A_RESET ? T("Ja, den PC neu starten", "Yes, restart the PC") : T("Ja, den Raspberry Pi neu starten", "Yes, restart the Raspberry Pi"), WHITE, RED);
    choice(x, y + 4, 48, 1, T("Nein, zurück", "No, go back"), WHITE, RED);
}

/* a text of the update, broken at the blanks; its rows from "from" on, n of them, are drawn. Returns how many it has */
static int
upd_rows(const char *l, int cols, int x, int y, int from, int n)
{
    int  row = 0, in = *l == '-' ? 2 : 0;
    char b[100];
    for (l++;; row++) {
        int len = strlen(l), k = len;
        if (k > cols - in) {
            for (k = cols - in; k > cols / 2 && l[k] != ' '; k--) ;
            if (l[k] != ' ') k = cols - in;
        }
        if (row >= from && row < from + n) {
            snprintf(b, sizeof b, "%.*s", k, l);
            if (in && !row) put(x, y + row - from, 0xFE, BLACK, GREY);
            print(x + in, y + row - from, b, in ? BLACK : BLUE, GREY, cols - in);
        }
        l += k;
        while (*l == ' ') l++;
        if (!*l) return row + 1;
    }
}

static void
draw_update(void)
{
    static const char *const ede[] = { "", "Keine Verbindung: WLAN im Menü unter Netzwerk einschalten.", "Keine Verbindung zu GitHub.", "Keine sichere Verbindung zu GitHub.", "GitHub antwortet nicht wie erwartet.",
                                       "Zu wenig Speicher.", "Die Karte läßt sich nicht lesen oder schreiben.", "Die Uhrzeit aus dem Internet fehlt.", "Das Paket ist beschädigt.",
                                       "Auf der Karte ist zu wenig Platz.", "Der Wechsel wurde nicht fertig. Bitte den Pi neu starten." };
    static const char *const een[] = { "", "No connection: switch WLAN on in the menu, Network.", "No connection to GitHub.", "No safe connection to GitHub.", "GitHub does not answer as expected.",
                                       "Not enough memory.", "The card can not be read or written.", "The time from the internet is missing.", "The package is damaged.",
                                       "Not enough room on the card.", "The change was not finished. Please restart the Pi." };
    int         x, y, st = bm_upd_state(), w = 70, h = 22, big = !upd_back && (st == BM_UPD_NEW || st == BM_UPD_FULL);
    const char *l;
    char        b[100];

    window(w, big ? h : 8, T("PiDOS-Update", "PiDOS update"), BLACK, GREY, &x, &y);
    if (upd_back) {
        snprintf(b, sizeof b, T("Zurück zu v%s?", "Back to v%s?"), bm_upd_previous());
        print(x, y + 1, b, BLACK, GREY, w);
        print(x, y + 3, T("Einstellungen, Platten und Spiele bleiben. Danach startet der Pi neu.", "Settings, disks and games stay. The Pi restarts after it."), BLACK, GREY, w);
        print(x, y + 5, T("Enter: ja   Esc: nein", "Enter: yes   Esc: no"), BLUE, GREY, w);
        return;
    }
    if (big) {
        int all = 0, at = 0, rows = h - 6;
        snprintf(b, sizeof b, T("v%s ist da. Neu seit %s:", "v%s is there. New since %s:"), bm_upd_version(), PIDOS_VERSION);
        print(x, y, b, BLACK, GREY, w);
        for (int i = 0; (l = bm_upd_line(i)); i++) all += upd_rows(l, w - 2, 0, 0, 0, 0);
        if (utop > all - rows) utop = all - rows;
        if (utop < 0) utop = 0;
        for (int i = 0; (l = bm_upd_line(i)); i++) {
            int from = utop > at ? utop - at : 0, row = at > utop ? at - utop : 0;
            if (row >= rows) break;
            at += upd_rows(l, w - 2, x, y + 2 + row, from, rows - row);
        }
        more(x + w, y + 2, rows, utop, all, BLACK, GREY);
        if (st == BM_UPD_FULL) {
            print(x, y + h - 3, T("Diese Version geht nicht von hier aus:", "This version can not be installed from here:"), RED, GREY, w);
            print(x, y + h - 2, T("Bitte das volle Image auf die Karte schreiben.", "please write the full image to the card."), RED, GREY, w);
        } else if (bm_upd_settings_lost()) {
            print(x, y + h - 3, T("ACHTUNG: Die Einstellungen passen danach nicht mehr.", "ATTENTION: the settings do not fit any more after it."), RED, GREY, w);
        }
        if (st == BM_UPD_NEW) print(x, y + h - 2, T("Enter: installieren. Einstellungen, Platten und Spiele bleiben.", "Enter: install. Settings, disks and games stay."), BLUE, GREY, w);
        return;
    }
    if (st == BM_UPD_NONE) {
        snprintf(b, sizeof b, T("%s ist die neueste Version.", "%s is the newest version."), PIDOS_VERSION);
        print(x, y + 2, b, BLACK, GREY, w);
    } else if (st == BM_UPD_FAILED) {
        int e = bm_upd_error();
        print(x, y + 1, T(ede, een)[e > 0 && e < (int) (sizeof ede / sizeof *ede) ? e : 0], RED, GREY, w);
        if (e != BM_UPDE_HALF) print(x, y + 3, T("Auf der Karte ist alles wie vorher.", "Everything on the card is as it was."), BLACK, GREY, w);
        if (e == BM_UPDE_WLAN) print(x, y + 4, T("Ohne WLAN: PiDOSvX.XX-update.zip auf das Laufwerk PIDOS kopieren.", "Without WLAN: copy PiDOSvX.XX-update.zip to the drive PIDOS."), BLACK, GREY, w);
        print(x, y + 6, T("Enter: nochmal   Esc: zurück", "Enter: try again   Esc: back"), BLUE, GREY, w);
    } else if (st == BM_UPD_DONE) {
        snprintf(b, sizeof b, T("v%s ist installiert.", "v%s is installed."), bm_upd_version());
        print(x, y + 2, b, BLACK, GREY, w);
        print(x, y + 4, T("Enter: den Pi neu starten", "Enter: restart the Pi"), BLUE, GREY, w);
    } else if (bm_upd_busy()) {
        int n = st == BM_UPD_QUIET ? 0 : bm_upd_percent();
        snprintf(b, sizeof b, "v%s: %s", bm_upd_version(), st == BM_UPD_LOAD ? T("wird heruntergeladen", "downloading") : T("wird installiert", "installing"));
        print(x, y + 1, b, BLACK, GREY, w);
        for (int i = 0; i < 60; i++) put(x + i, y + 3, i < n * 60 / 100 ? 0xDB : 0xB0, BLUE, GREY);
        snprintf(b, sizeof b, "%3d %%", n);
        print(x + 62, y + 3, b, BLACK, GREY, 6);
        print(x, y + 5, T("Bitte den Pi nicht ausschalten.", "Please do not switch the Pi off."), BLACK, GREY, w);
    } else print(x, y + 2, T("Frage bei GitHub nach ...", "Asking GitHub ..."), BLACK, GREY, w);
}

static void
draw_ready(void)
{
    int x, y, n = ready_count();
    window(60, n + 4, T("Fertige PCs, von langsam nach schnell", "Ready-made PCs, from slow to fast"), BLACK, GREY, &x, &y);
    for (int i = 0; i < n; i++) {
        uint32_t c = i == lat ? BLACK : ready_ok[i] ? BLACK : DARK, bg = i == lat ? CYAN : GREY;
        bar(x, y + 1 + i, 60, ready_name(i), c, bg);
        if (!ready_ok[i]) print(x + 43, y + 1 + i, T("ROMs benötigt", "ROMs needed"), c, bg, 16);
    }
    print(x, y + n + 2, T("Enter startet diesen PC. Platten und Disketten bleiben.", "Enter starts this PC. Disks stay as they are."), BLACK, GREY, 60);
}

static void
draw_rate(void)
{
    int x, y;
    window(60, RATE_COUNT + 5, T("Bildfrequenz des Monitors", "Picture rate of the monitor"), BLACK, GREY, &x, &y);
    for (int i = 0; i < RATE_COUNT; i++) {
        int      can = i == RATE_AUTO ? 1 : menu_rates() >> i & 0x101, ok = can & 1;
        uint32_t c = i == new_rate || ok ? BLACK : DARK, bg = i == new_rate ? CYAN : GREY;
        bar(x, y + 1 + i, 60, i ? rate_name(i) : T("Auto: was der Monitor am liebsten hat", "Auto: what the monitor likes best"), c, bg);
        if (!ok) print(x + 34, y + 1 + i, can ? T("nicht gemeldet, Versuch", "not reported, try it") : T("geht nicht", "not possible"), c, bg, 25);
        else if (i == options.rate) print(x + 50, y + 1 + i, T("jetzt", "now"), c, bg, 9);
    }
    print(x, y + RATE_COUNT + 2, T("Dafür startet der Pi neu. Die Auflösung bleibt gleich.", "The Pi restarts for this. The resolution stays the same."), BLACK, GREY, 60);
    print(x, y + RATE_COUNT + 3, T("Bleibt das Bild danach schwarz: eine Minute warten.", "If the screen stays black then: wait a minute."), BLACK, GREY, 60);
}

static void
draw_rate_ok(void)
{
    int      x, y;
    char     b[80];
    uint64_t now = pidos_micros();
    int      left = rate_until > now ? (int) ((rate_until - now + 999999) / 1000000) : 0;

    if (rate_until && !left) { rate_answer(0); return; }    /* nobody sees it */
    if (follow_hz) snprintf(b, sizeof b, T("Der PC nutzt %d Hz. Ist das Bild in Ordnung?", "The PC uses %d Hz. Is the picture fine?"), follow_hz);
    else snprintf(b, sizeof b, T("Ist das Bild mit %s in Ordnung?", "Is the picture fine at %s?"), rate_name(options.rate));
    window(52, 6, b, BLACK, GREY, &x, &y);
    choice(x, y + 1, 52, 0, T("Ja, so lassen", "Yes, keep it"), BLACK, GREY);
    choice(x, y + 2, 52, 1, follow_hz ? T("Nein, dem PC nicht mehr folgen", "No, do not follow the PC") : T("Nein, zurück auf Auto", "No, back to Auto"), BLACK, GREY);
    snprintf(b, sizeof b, T("Ohne Antwort geht es in %d Sekunden zurück.", "Without an answer it goes back in %d seconds."), left);
    print(x, y + 4, b, BLACK, GREY, 52);
}

static void
draw_ask(void)
{
    int x, y;
    window(46, 5, T("Änderungen speichern?", "Save the changes?"), BLACK, GREY, &x, &y);
    choice(x, y + 1, 46, 0, T("Ja, der PC startet damit neu", "Yes, restart the PC with them"), BLACK, GREY);
    choice(x, y + 2, 46, 1, T("Nein, verwerfen", "No, forget them"), BLACK, GREY);
    choice(x, y + 3, 46, 2, T("Zurück zum Menü", "Back to the menu"), BLACK, GREY);
}

static void
draw_help(void)
{
    static const char *const de[] = {
        "Strg+Esc, Himbeere+Esc, Strg+F11     Einstellungen", "Strg+Tab, Himbeere+Tab, Strg+F12     Disketten und CDs",
        "Druck                                Bildschirmfoto nach scr", "F1 bis F10 im Menü                   siehe unterste Zeile", "",
        "Braucht ein Programm diese Tasten selbst", "(Windows, Doom), im Menü unter \"System\" abschalten.", "",
        "Auf dem Laufwerk PIDOS der Karte:", "fdd   Disketten       hdd   Festplatten       cd   CDs",
        "roms  ROM-Paket von 86Box: Ordner machines, video, sound ...", "      Nur was dort liegt, steht in den Listen.", "",
        "Im DOS: Spiele in C:\\GAMES, Benchmarks in C:\\BENCH." };
    static const char *const en[] = {
        "Ctrl+Esc, Raspberry+Esc, Ctrl+F11    settings", "Ctrl+Tab, Raspberry+Tab, Ctrl+F12    floppies and CDs",
        "Print                                screenshot into scr", "F1 to F10 in the menu                see the last line", "",
        "If a program needs these keys itself", "(Windows, Doom), switch them off under \"System\".", "",
        "On the drive PIDOS of the card:", "fdd   floppies        hdd   hard disks        cd   CDs",
        "roms  ROM set of 86Box: folders machines, video, sound ...", "      Only what is there is offered in the lists.", "",
        "In DOS: games in C:\\GAMES, benchmarks in C:\\BENCH." };
    int x, y;
    window(62, 16, T("Hilfe", "Help"), BLACK, CYAN, &x, &y);
    for (unsigned i = 0; i < sizeof de / sizeof *de; i++) print(x, y + 1 + i, T(de, en)[i], BLACK, CYAN, 62);
}

/* the last two lines: the keys, or what there is to say; and F1 to F10 */
static void
draw_bottom(void)
{
    const char *s = "";
    char        b[8];

    switch (top()) {
        case SETUP: s = in_rows ? T("Links, rechts: Wert   Enter: Liste   Esc: zurück", "Left, right: value   Enter: list   Esc: back")
                                : T("Pfeile: Auswahl   Enter: öffnen   Esc: schließen", "Arrows: select   Enter: open   Esc: close"); break;
        case LIST:  s = T("Enter: wählen   Buchstabe: springen   Esc: zurück", "Enter: choose   letter: jumps   Esc: back"); break;
        case OPTS:  s = T("Links, rechts: Wert   Enter: Liste   Esc: zurück", "Left, right: value   Enter: list   Esc: back"); break;
        case FILES: s = disks_only ? T("Links, rechts: Laufwerk  Enter: einlegen  Rück: hoch  Esc: schließen", "Left, right: drive  Enter: insert  Backspace: up  Esc: close")
                      : for_disk() ? T("Enter: einbauen  Rechts: Ordner öffnen  Rück: hoch  Esc: zurück", "Enter: use  Right: open folder  Backspace: up  Esc: back")
                                   : T("Enter: wählen   Rück: hoch   Esc: zurück", "Enter: choose   Backspace: up   Esc: back"); break;
        case NAME:  s = busy ? T("Wird angelegt ...", "Being made ...") : making != R_NEWDIR ? T("Enter: anlegen und benutzen   Links, rechts: Größe   Esc: zurück", "Enter: make and use   Left, right: size   Esc: back")
                                                                                             : T("Enter: anlegen und benutzen   Esc: zurück", "Enter: make and use   Esc: back"); break;
        case NETS:  s = T("Enter: verbinden   Esc: zurück", "Enter: connect   Esc: back"); break;
        case NETPW: s = net_share ? T("Enter: speichern   Esc: zurück", "Enter: save   Esc: back") : T("Enter: verbinden   Esc: zurück", "Enter: connect   Esc: back"); break;
        case HELP:  s = T("Eine Taste: zurück", "Any key: back"); break;
        case UPDATE: s = bm_upd_state() == BM_UPD_DONE ? T("Enter: neu starten", "Enter: restart") : bm_upd_busy() ? T("Bitte warten ...", "Please wait ...")
                       : bm_upd_state() == BM_UPD_NEW && !upd_back ? T("Hoch, runter: lesen   Enter: installieren   Esc: zurück", "Up, down: read   Enter: install   Esc: back") : T("Esc: zurück", "Esc: back"); break;
        default:    s = T("Pfeile: Auswahl   Enter: nehmen   Esc: zurück", "Arrows: select   Enter: take   Esc: back"); break;
    }
    fill(0, ROWS - 2, COLS, 2, BLACK);
    print(0, ROWS - 2, "C:\\>", GREY, BLACK, 4);
    print(4, ROWS - 2, message[0] ? message : s, message[0] || busy ? YELLOW : GREY, BLACK, COLS - 4);
    for (int f = 1; f <= 10; f++) {
        int x = (f - 1) * 8, n = snprintf(b, sizeof b, "%d", f);
        print(x, ROWS - 1, b, GREY, BLACK, 2);
        fill(x + n, ROWS - 1, f < 10 ? 6 : 6, 1, CYAN);
        if (fkey(f)) print(x + n, ROWS - 1, fkey(f), BLACK, CYAN, 6);
    }
}

void
menu_draw(uint32_t *pixels)
{
    px = pixels;
    fill(0, 0, COLS, ROWS, BLACK);
    panel(0, LEFT, "PiDOS", 0);
    panel(LEFT, COLS - LEFT, "PC", 0);
    for (int i = 1; i <= depth; i++)
        switch (screen[i]) {
            case SETUP: draw_setup(); break;
            case LIST:  draw_list(); break;
            case OPTS:  draw_opts(); break;
            case FILES: draw_files(); break;
            case NAME:  draw_name(); break;
            case ASK:   draw_ask(); break;
            case RESET: draw_reset(); break;
            case SURE:  draw_sure(); break;
            case UPDATE: draw_update(); break;
            case READY: draw_ready(); break;
            case RATE:  draw_rate(); break;
            case RATE_OK: draw_rate_ok(); break;
            case HELP:  draw_help(); break;
            case NETS:  draw_nets(); break;
            case NETPW: draw_netpw(); break;
        }
    if (depth) draw_bottom();
}
