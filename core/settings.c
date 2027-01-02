/*
 * settings.c -- what the settings dialog of 86Box does, without a dialog.
 *
 * Runs on core 0 while the PC is paused; only set_apply() and the changes of
 * media are handed to the thread of the PC.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <wchar.h>
#include <86box/86box.h>
#include "cpu.h"
#include <86box/ini.h>
#include <86box/config.h>
#include <86box/device.h>
#include <86box/machine.h>
#include <86box/timer.h>
#include <86box/fdd.h>
#include <86box/hdd.h>
#include <86box/hdc.h>
#include <86box/hdc_ide.h>
#include <86box/cdrom.h>
#include <86box/media.h>
#include <86box/mem.h>
#include <86box/rom.h>
#include <86box/mouse.h>
#include <86box/nvr.h>
#include <86box/runctl.h>
#include <86box/plat_unused.h>
#include <86box/sound.h>
#include <86box/thread.h>
#include <86box/video.h>
#include "pidos.h"
#include "settings.h"
#include "menu.h"
#include <86box/keyboard.h>
#include <86box/midi.h>
#include <86box/network.h>
#include <dirent.h>

extern void config_save(void);

#define MAXLIST 400
typedef struct { int n, at; int id[MAXLIST]; } list_t;
static list_t list[SET_COUNT];
static int    val[SET_COUNT], old[SET_COUNT];           /* ids, not places in the list */
static char   disk[SET_DISKS][512], old_disk[SET_DISKS][512];
static int    touched;                                  /* an option of a device was changed */
static char   text[160];
static signed char board_ok[1024];

static const device_t *
device_of(int row)
{
    switch (row) {
        case SET_MACHINE: return machine_get_device(val[SET_MACHINE]);
        case SET_VIDEO:   return val[row] == VID_INTERNAL ? machine_get_vid_device(val[SET_MACHINE]) : video_card_getdevice(val[row]);
        case SET_VOODOO:  return val[row] ? &voodoo_device : NULL;
        case SET_SOUND:
        case SET_SOUND2:  return val[row] == 1 ? machine_get_snd_device(val[SET_MACHINE]) : sound_card_getdevice(val[row]);
        case SET_MOUSE:   return mouse_get_device(val[row]);
        case SET_NET:     return val[row] ? network_card_getdevice(val[row]) : NULL;
        default:          return NULL;
    }
}

int pidos_pi_speed = 100;       /* percent of a Pi 400; the kernel says 200 on a Pi 5 and 33 on a Pi 3, neither is measured */
int pidos_ram_max = 1 << 30;    /* KB for the PC at most; less on a Pi with 1 GB */

/* Whether a Pi 400 can run it at full speed; what it can not is offered with a remark. A 486 does less per cycle than a
   Pentium, so it may have a higher clock. Measured with Doom and Quake. */
static int
fits(const CPU *c)
{
    uint32_t mhz = 10000 * pidos_pi_speed;

    if (!(c->cpu_flags & CPU_SUPPORTS_DYNAREC)) return c->rspeed <= 17 * mhz;       /* only interpreted */
    if (c->cpu_type < CPU_WINCHIP) return c->rspeed <= 101 * mhz;
    return c->rspeed <= 76 * mhz;
}

static int
family_there(const cpu_family_t *f, int m)
{
    for (int i = 0; f->cpus[i].cpu_type; i++)
        if (cpu_is_eligible(f, i, m)) return 1;
    return 0;
}

static int
any_cpu(int m)
{
    for (int i = 0; cpu_families[i].package; i++)
        if (family_there(&cpu_families[i], m)) return 1;
    return 0;
}

static int
board_available(int m)
{
    if (m >= (int) sizeof(board_ok))
        return 1;
    if (!board_ok[m])
        board_ok[m] = any_cpu(m) && machine_available(m) ? 1 : -1;
    return board_ok[m] > 0;
}

static void add(int row, int id) { if (list[row].n < MAXLIST) list[row].id[list[row].n++] = id; }

/* the list is complete: find the chosen entry, or take the first */
static void
settle(int row)
{
    list_t *l = &list[row];
    l->at     = 0;
    for (int i = 0; i < l->n; i++)
        if (l->id[i] == val[row]) {
            l->at = i;
            return;
        }
    val[row] = l->n ? l->id[0] : 0;
}

static int
pidos_board(int m)
{
    return !strcmp(machine_get_internal_name_ex(m), "pidos");
}

/* The BIOS of our own board puts RAM over the place where the BIOS of an ISA or VLB card is, and
   looks for the card on the PCI bus alone: the PC would run without a picture. */
static int
video_shows(int v, int m)
{
    return v <= VID_EXTERNAL || !pidos_board(m) || (video_card_getdevice(v)->flags & (DEVICE_PCI | DEVICE_AGP)) != 0;
}

/* the first PCs: many of their BIOSes do not know a VGA */
static int
xt_board(int m)
{
    int t = machine_get_type(m);
    return t == MACHINE_TYPE_8088 || t == MACHINE_TYPE_8086 || t == MACHINE_TYPE_186;
}

/* ---------------- SoundFonts ---------------- */

#define FONTS 100
static char fonts[FONTS][64];                   /* 0: the one that comes with PiDOS */
static int  nfonts;
static int  font_cmp(const void *a, const void *b) { return strcasecmp(a, b); }
static void
find_fonts(void)
{
    char           path[600];
    struct dirent *e;
    DIR           *d;

    snprintf(path, sizeof path, "%s/soundfonts", pidos_root());
    fonts[0][0] = 0;
    nfonts      = 1;
    mkdir(path, 0777);                          /* cards from before v0.51 do not have it */
    if ((d = opendir(path))) {
        while (nfonts < FONTS && (e = readdir(d))) {
            const char *x = strrchr(e->d_name, '.');
            if (e->d_name[0] != '.' && x && !strcasecmp(x, ".sf2") && strlen(e->d_name) < sizeof fonts[0]) strcpy(fonts[nfonts++], e->d_name);
        }
        closedir(d);
    }
    qsort(fonts + 1, nfonts - 1, sizeof fonts[0], font_cmp);
    val[SET_FONT] = 0;
    for (int i = 1; i < nfonts; i++) if (!strcmp(fonts[i], options.sf2)) val[SET_FONT] = i;
}
static int midi_is(const char *name) { return !strcmp(midi_out_device_get_internal_name(val[SET_MIDI]), name); }

static int want_mem;                            /* what was chosen last, for boards that can have it */

/* a card that fits nearly everywhere, instead of the first one in the list */
static void
prefer(int row, const char *const *names)
{
    for (int i = 0; i < list[row].n; i++)
        if (list[row].id[i] == val[row]) return;
    for (; *names; names++)
        for (int i = 0; i < list[row].n; i++)
            if (!strcmp(row == SET_VIDEO ? video_get_internal_name(list[row].id[i]) : mouse_get_internal_name(list[row].id[i]), *names)) {
                val[row] = list[row].id[i];
                return;
            }
}

void
set_lists(void)
{
    static const char *const cards[] = { "bochs_svga", "s3_trio64_pci", "s3_86c805_vlb", "et4000ax", "vga", NULL };
    static const char *const xt_cards[] = { "cga", "vga", NULL };
    static const char *const compaq[] = { "compaq_cga", "cga", NULL };       /* its monitor has more lines */
    static const char *const mice[]  = { "ps2", "msserial", NULL };

    int m, i, type;

    for (i = 0; i < SET_COUNT; i++)
        list[i].n = 0;

    /* kinds of boards that are there */
    for (type = 1; type < MACHINE_TYPE_MAX; type++)
        for (m = 0; m < machine_count(); m++)
            if (machine_get_type(m) == type && board_available(m)) {
                add(SET_TYPE, type);
                break;
            }
    settle(SET_TYPE);
    for (m = 0; m < machine_count(); m++)
        if (machine_get_type(m) == val[SET_TYPE] && board_available(m))
            add(SET_MACHINE, m);
    settle(SET_MACHINE);
    m = val[SET_MACHINE];

    for (i = 0; cpu_families[i].package; i++)
        if (family_there(&cpu_families[i], m))
            add(SET_CPU, i);
    settle(SET_CPU);
    const cpu_family_t *f = &cpu_families[val[SET_CPU]];
    for (i = 0; f->cpus[i].cpu_type; i++)
        if (cpu_is_eligible(f, i, m))
            add(SET_SPEED, i);
    settle(SET_SPEED);
    int socket = !machine_has_flags(m, MACHINE_NO_FPU_SOCKET);
    for (i = 0; fpu_get_name_from_index(f, val[SET_SPEED], i); i++) {
        type = fpu_get_type_from_index(f, val[SET_SPEED], i);
        if (socket || type == FPU_NONE || type == FPU_INTERNAL)
            add(SET_FPU, type);
    }
    settle(SET_FPU);

    /* memory in KB: the usual sizes */
    int min = machine_get_min_ram(m), max = machine_get_max_ram(m), step = machine_get_ram_granularity(m);
    if (max > 262144) max = 262144;
    if (max > pidos_ram_max) max = pidos_ram_max;
    for (i = 64; i < 1024 && i <= max && min < 1024; i += 64)
        if (i >= min && (i <= 256 || i % 128 == 0) && (i - min) % (step ? step : 1) == 0)
            add(SET_MEM, i);
    for (i = 1024; i <= max; i += i < 8192 ? 1024 : i < 32768 ? 4096 : i < 65536 ? 16384 : 65536)
        if (i >= min && (i - min) % (step ? step : 1) == 0)
            add(SET_MEM, i);
    if (!list[SET_MEM].n)
        add(SET_MEM, min);
    for (i = 0, type = 0; i < list[SET_MEM].n; i++)     /* the next smaller one, if this is not possible */
        if (list[SET_MEM].id[i] <= val[SET_MEM] || !type)
            type = list[SET_MEM].id[i];
    val[SET_MEM] = type;
    settle(SET_MEM);

    i = f->cpus[val[SET_SPEED]].cpu_flags;
    if (i & CPU_SUPPORTS_DYNAREC) add(SET_JIT, 1);
    if (!(i & CPU_REQUIRES_DYNAREC)) add(SET_JIT, 0);
    settle(SET_JIT);

    for (i = VID_INTERNAL; video_card_getdevice(i); i++) {
        if (i == VID_EXTERNAL) continue;
        /* made for SeaBIOS: the BIOS of a real board shows nothing with it */
        if (i != VID_INTERNAL && !pidos_board(m) && !strcmp(video_get_internal_name(i), "bochs_svga")) continue;
        if (!video_shows(i, m)) continue;
        if (!video_card_can_select(m, (int[GFXCARD_MAX]) { i }, 0, i) || (i != VID_INTERNAL && !video_card_available(i)))
            continue;
        add(SET_VIDEO, i);
    }
    prefer(SET_VIDEO, !strcmp(machine_get_internal_name_ex(m), "portable") || !strcmp(machine_get_internal_name_ex(m), "deskpro") ? compaq : xt_board(m) ? xt_cards : cards);
    settle(SET_VIDEO);
    add(SET_VOODOO, 0);
    if (machine_has_bus(m, MACHINE_BUS_PCI)) add(SET_VOODOO, 1);
    settle(SET_VOODOO);

    for (int row = SET_SOUND; row <= SET_SOUND2; row++) {
        add(row, 0);
        for (i = 1; sound_card_getdevice(i); i++) {
            const device_t *d = sound_card_getdevice(i);
            if (i == 1 ? row == SET_SOUND2 || !machine_has_flags(m, MACHINE_SOUND) || !machine_get_snd_device(m)
                       : !sound_card_available(i) || !device_is_valid(d, m))
                continue;
            add(row, i);
        }
        settle(row);
    }
    for (i = 0; midi_out_device_getdevice(i); i++)
        if (midi_out_device_available(i)) add(SET_MIDI, i);
    settle(SET_MIDI);
    for (i = 0; i < nfonts && midi_is("pidos_sf2"); i++) add(SET_FONT, i);
    type = val[SET_FONT];
    settle(SET_FONT);
    if (!list[SET_FONT].n) val[SET_FONT] = type;            /* kept while it is not in use */
    add(SET_NET, 0);
    static const char *const easy[] = { "ne2k", "ne2k8", "ne2kpci", "rtl8139c+", "pcnetpci" };     /* every system has drivers for these */
    for (int k = 0; k < 6; k++)
        for (i = 2; network_card_getdevice(i); i++) {
            int e = 0;
            while (e < 5 && strcmp(network_card_get_internal_name(i), easy[e])) e++;
            if (e == k && network_card_available(i) && device_is_valid(network_card_getdevice(i), m)) add(SET_NET, i);
        }
    settle(SET_NET);
    for (i = 0; i < mouse_get_ndev(); i++)
        if (i != 1 || machine_has_flags(m, MACHINE_MOUSE))
            if (device_is_valid(mouse_get_device(i), m))
                add(SET_MOUSE, i);
    prefer(SET_MOUSE, mice);
    settle(SET_MOUSE);

    for (i = 0; fdd_getname(i) && fdd_getname(i)[0]; i++) {
        add(SET_FDD_A, i);
        add(SET_FDD_B, i);
        if (!strcmp(fdd_get_internal_name(i), "35_2ed")) break;
    }
    settle(SET_FDD_A);
    settle(SET_FDD_B);
    add(SET_CD, 0);
    for (i = 4; i <= 48; i += i < 8 ? 4 : i < 24 ? 8 : 24) add(SET_CD, i);
    settle(SET_CD);
}

int set_count(int row) { return list[row].n; }
int set_get(int row)   { return list[row].at; }

const char *
set_name(int row, int i)
{
    if (i < 0 || i >= list[row].n) return "-";
    int id = list[row].id[i];
    const device_t *d;

    switch (row) {
        case SET_TYPE:    return machine_types[id].name;
        case SET_MACHINE: return machine_getname(id);
        case SET_CPU:     snprintf(text, sizeof text, "%s %s", cpu_families[id].manufacturer, cpu_families[id].name); return text;
        case SET_SPEED:   snprintf(text, sizeof text, fits(&cpu_families[val[SET_CPU]].cpus[id]) ? "%s MHz" : options.language ? "%s MHz (Pi too slow)" : "%s MHz (Pi zu langsam)", cpu_families[val[SET_CPU]].cpus[id].name); return text;
        case SET_FPU:     return fpu_get_name_from_index(&cpu_families[val[SET_CPU]], val[SET_SPEED], i);
        case SET_MEM:     snprintf(text, sizeof text, id % 1024 ? "%d KB" : "%d MB", id % 1024 ? id : id / 1024); return text;
        case SET_VIDEO:
            if (id == VID_INTERNAL) d = machine_get_vid_device(val[SET_MACHINE]);
            else d = video_card_getdevice(id);
            return d ? d->name : options.language ? "on the board" : "auf dem Board";
        case SET_SOUND:
        case SET_SOUND2:
            if (id == 0) return NULL;
            d = id == 1 ? machine_get_snd_device(val[SET_MACHINE]) : sound_card_getdevice(id);
            return d ? d->name : "-";
        case SET_MIDI:
            if (!id) return NULL;
            if (!strcmp(midi_out_device_get_internal_name(id), "pidos_usbmidi") && !pidos_midi_cable()) return options.language ? "USB-MIDI (not plugged in)" : "USB-MIDI (nicht eingesteckt)";
            return midi_out_device_getdevice(id)->name;
        case SET_FONT:
            if (id) return fonts[id];
            return options.language ? "comes with PiDOS" : "von PiDOS";
        case SET_NET:     return id == 0 ? NULL : network_card_getdevice(id)->name;
        case SET_MOUSE:   return id == 0 ? NULL : mouse_get_device(id)->name;
        case SET_FDD_A:
        case SET_FDD_B:   return id == 0 ? NULL : fdd_getname(id);
        case SET_CD:      if (!id) return NULL; snprintf(text, sizeof text, "%dx", id); return text;
        default:          return id ? "\1" : NULL;      /* on, off: the menu has words for it */
    }
}

void
set_choose(int row, int i)
{
    if (i < 0 || i >= list[row].n) return;
    int xt = xt_board(val[SET_MACHINE]);

    val[row] = list[row].id[i];
    if (row == SET_MEM) want_mem = val[row];
    if (row == SET_TYPE || row == SET_MACHINE) val[SET_MEM] = want_mem;
    if (row == SET_TYPE && pidos_board(val[SET_MACHINE]) && val[SET_VIDEO] > VID_EXTERNAL) val[SET_VIDEO] = -1;
    if (row == SET_MACHINE && pidos_board(val[SET_MACHINE])) val[SET_VIDEO] = -1;       /* back to the one that always works */
    set_lists();
    if (xt != xt_board(val[SET_MACHINE]) && val[SET_VIDEO] != VID_INTERNAL) {
        val[SET_VIDEO] = -1;
        set_lists();
    }
}

void
set_begin(void)
{
    val[SET_TYPE]    = machine_get_type(machine);
    val[SET_MACHINE] = machine;
    val[SET_CPU]     = (int) (cpu_f - cpu_families);
    val[SET_SPEED]   = cpu;
    val[SET_FPU]     = fpu_type;
    val[SET_MEM]     = want_mem = mem_size;
    val[SET_JIT]     = cpu_use_dynarec;
    val[SET_VIDEO]   = gfxcard[0];
    val[SET_VOODOO]  = voodoo_enabled;
    val[SET_SOUND]   = sound_card_current[0];
    val[SET_SOUND2]  = sound_card_current[1];
    val[SET_MIDI]    = midi_output_device_current;
    val[SET_NET]     = net_cards_conf[0].device_num;
    find_fonts();
    val[SET_MOUSE]   = mouse_type;
    val[SET_FDD_A]   = drives[0].type;
    val[SET_FDD_B]   = drives[1].type;
    val[SET_CD]      = cdrom[0].bus_type == CDROM_BUS_DISABLED ? 0 : cdrom[0].speed;
    for (int i = 0; i < SET_DISKS; i++)
        snprintf(disk[i], sizeof disk[i], "%s", hdd[i].bus_type != HDD_BUS_DISABLED ? hdd[i].fn : "");
    memcpy(old_disk, disk, sizeof disk);
    touched = 0;
    memset(board_ok, 0, sizeof board_ok);       /* the user may have copied ROMs */
    set_lists();
    memcpy(old, val, sizeof val);
}

const char *set_disk(int n) { return disk[n]; }
void        set_disk_choose(int n, const char *path) { snprintf(disk[n], sizeof disk[n], "%s", path); }
int         set_changed(void) { return touched || memcmp(old, val, sizeof val) || memcmp(old_disk, disk, sizeof disk); }

const char *
set_problem(void)
{
    if (!list[SET_MACHINE].n || !list[SET_CPU].n) return "CPU";
    if (!list[SET_VIDEO].n) return "VGA";
    return NULL;
}

static void
put_disk(int n)
{
    struct stat st;

    memset(hdd[n].fn, 0, sizeof hdd[n].fn);
    hdd[n].bus_type = HDD_BUS_DISABLED;
    if (!disk[n][0] || stat(disk[n], &st) != 0 || (!S_ISDIR(st.st_mode) && st.st_size < 1024 * 1024))
        return;
    snprintf(hdd[n].fn, sizeof hdd[n].fn, "%s", disk[n]);
    hdd[n].bus_type     = HDD_BUS_IDE;
    hdd[n].ide_channel  = n < 2 ? n : 3;        /* the CD is on 1:0 */
    hdd[n].spt          = 63;
    hdd[n].hpc          = 16;
    hdd[n].tracks       = S_ISDIR(st.st_mode) ? 1023 : st.st_size / 512 / (63 * 16);    /* folder: set when it is opened */
    hdd[n].speed_preset = hdd_preset_get_from_internal_name("ramdisk");
    hdd[n].wp           = 0;
}

/* The controller for the hard disks: the one on the board, or else a card. The
   XT-IDE card has a BIOS of its own that finds the disks without any setup. */
#define XT_ROM "roms/hdd/xtide/ide_xt.bin"
#define AT_ROM "roms/hdd/xtide/ide_at.bin"
static int
pick_hdc(int m)
{
    const char *n = "none";

    if (machine_has_flags_64(m, MACHINE_IDE_PRI)) return HDC_INTERNAL;
    if (machine_has_bus(m, MACHINE_BUS_ISA16)) n = rom_present(AT_ROM) ? "xtide_at" : "ide_isa_2ch";
    else if (machine_has_bus(m, MACHINE_BUS_ISA) && rom_present(XT_ROM)) n = "xtide";
    else if (machine_has_flags_64(m, MACHINE_HDC)) return HDC_INTERNAL;
    return hdc_get_from_internal_name((char *) n);
}

/* the keyboard that belongs to a board, as config.c of 86Box chooses it */
static int
pick_keyboard(int m)
{
    const device_t *k = machine_get_kbd_device(m);

    if (k == &keyboard_pc_xt_device) return KEYBOARD_TYPE_PC_XT;
    if (k == &keyboard_ps55_device) return KEYBOARD_TYPE_PS55;
    if (k == &keyboard_ax_device) return KEYBOARD_TYPE_AX;
    if (k == &keyboard_lk250_device || k == &keyboard_mindset_device) return KEYBOARD_TYPE_INTERNAL;
    if (machine_has_bus(m, MACHINE_BUS_PS2_PORTS)) return KEYBOARD_TYPE_PS2;
    return machine_has_bus(m, MACHINE_BUS_ISA16) || machine_has_bus(m, MACHINE_BUS_PCI) ? KEYBOARD_TYPE_AT : KEYBOARD_TYPE_PC_XT;
}

static int  start_again;                        /* the BIOS has not seen the disk yet */
static int  tries;                              /* how often since the board was chosen */
static void try_again(void) { if (tries < 2) { tries++; start_again = 1; } }

static int
on_board(void)
{
    return hdc_current[0] == HDC_INTERNAL && !pidos_board(machine) && machine_has_bus(machine, MACHINE_BUS_ISA16)
        && machine_has_flags_64(machine, MACHINE_IDE_PRI);
}

/* Boards before the 486 know only a few kinds of disks by number. The BIOS of the
   XT-IDE card finds the disks on the controller of the board just as well. */
static int
old_board(void)
{
    int t = machine_get_type(machine);
    return (t == MACHINE_TYPE_286 || t == MACHINE_TYPE_386SX || t == MACHINE_TYPE_386DX) && rom_present(AT_ROM);
}

/* A BIOS that has found nothing to boot gets the same help from the next start on,
   a file next to its CMOS keeps that in mind. */
static char *rom_mark(void)
{
    static char path[700];
    snprintf(path, sizeof path, "%s/nvr/%s.xt", pidos_root(), machine_get_internal_name_ex(machine));
    return path;
}
/* the entries for hard disks in the CMOS as it is in the file */
static int
disk_kinds(void)
{
    char  path[700];
    int   k = 0;
    FILE *f;

    snprintf(path, sizeof path, "%s/nvr/%s.nvr", pidos_root(), machine_get_internal_name_ex(machine));
    if ((f = fopen(path, "rb"))) {
        if (fseek(f, 0x12, SEEK_SET) == 0) k = fgetc(f);
        fclose(f);
    }
    return k;
}
/* not any more when a disk was entered in the setup meanwhile: it would be there twice */
static int
with_rom(void)
{
    int   k = -1;
    FILE *f = fopen(rom_mark(), "r");

    if (!f) return 0;
    if (fscanf(f, "%d", &k) != 1) k = -1;
    fclose(f);
    return k == disk_kinds() && rom_present(AT_ROM);
}
void
pidos_no_boot(void)
{
    FILE *f;
    if (!on_board() || old_board() || with_rom() || hdd[0].bus_type != HDD_BUS_IDE) return;
    nvr_save();
    if (!(f = fopen(rom_mark(), "w"))) return;
    fprintf(f, "%d\n", disk_kinds());
    fclose(f);
    try_again();
}

/* bios.c: the BIOS of this board does not get along with the turbo */
int
pidos_board_slow(int mark)
{
    char  path[700];
    FILE *f;

    snprintf(path, sizeof path, "%s/nvr/%s.slow", pidos_root(), machine_get_internal_name_ex(machine));
    if ((f = fopen(path, mark ? "w" : "r"))) fclose(f);
    if (mark) {
        pidos_log("bios: black screen, once more without the turbo");
        start_again = 1;
    }
    return f != NULL;
}

extern void bios_reset(int watch);
static rom_t disk_rom;

/* at every hard reset, after the controllers */
void
pidos_disk_rom(void)
{
    bios_reset(!pidos_board(machine));
    if (on_board() && (old_board() || with_rom()))
        rom_init(&disk_rom, AT_ROM, 0xc8000, 0x2000, 0x1fff, 0, MEM_MAPPING_EXTERNAL);
}


static void
apply(UNUSED(void *arg))
{
    pc_reset_hard_close();
    if (machine != val[SET_MACHINE]) tries = 0;
    machine         = val[SET_MACHINE];
    cpu_f           = (cpu_family_t *) &cpu_families[val[SET_CPU]];
    cpu             = val[SET_SPEED];
    fpu_type        = val[SET_FPU];
    mem_size        = val[SET_MEM];
    cpu_use_dynarec = val[SET_JIT];
    hdc_current[0]  = pick_hdc(machine);
    keyboard_type   = pick_keyboard(machine);
    /* COM1 and COM2 on a card, where the board has none */
    serial_board_type = pidos_board(machine) ? 0 : machine_has_bus(machine, MACHINE_BUS_ISA16) ? 1 : 2;
    gfxcard[0]      = val[SET_VIDEO];
    voodoo_enabled  = val[SET_VOODOO];
    sound_card_current[0] = val[SET_SOUND];
    sound_card_current[1] = val[SET_SOUND2];
    midi_output_device_current = val[SET_MIDI];
    snprintf(options.sf2, sizeof options.sf2, "%s", fonts[val[SET_FONT]]);
    net_cards_conf[0].device_num = val[SET_NET];
    net_cards_conf[0].net_type   = val[SET_NET] ? NET_TYPE_SLIRP : NET_TYPE_NONE;
    mouse_type      = val[SET_MOUSE];
    fdd_set_type(&drives[0], val[SET_FDD_A]);
    fdd_set_type(&drives[1], val[SET_FDD_B]);
    cdrom[0].bus_type = val[SET_CD] ? CDROM_BUS_ATAPI : CDROM_BUS_DISABLED;
    if (val[SET_CD]) {
        cdrom[0].speed       = val[SET_CD];
        cdrom[0].ide_channel = 2;
    }
    for (int i = 0; i < SET_DISKS; i++)
        if (strcmp(disk[i], old_disk[i])) put_disk(i);
    config_save();
    pc_reset_hard_init();
}

/* a whole PC by its names; 0: the ROMs for it are missing */
int
set_pc(const char *board, const char *family, int mhz, int mb, const char *video, const char *sound)
{
    int m = machine_get_machine_from_internal_name(board), f, i;

    if (m < 0 || strcmp(machine_get_internal_name_ex(m), board) || !board_available(m)) return 0;
    for (f = 0; cpu_families[f].package; f++)
        if (!strcmp(cpu_families[f].internal_name, family)) break;
    if (!cpu_families[f].package) return 0;
    i = video_get_video_from_internal_name((char *) video);
    if (i != VID_INTERNAL && (!video_card_available(i) || !device_is_valid(video_card_getdevice(i), m))) return 0;
    val[SET_TYPE]    = machine_get_type(m);
    val[SET_MACHINE] = m;
    val[SET_CPU]     = f;
    val[SET_VIDEO]   = i;
    for (i = 0; cpu_families[f].cpus[i].cpu_type; i++)
        if ((int) (cpu_families[f].cpus[i].rspeed / 1000000) == mhz && cpu_is_eligible(&cpu_families[f], i, m)) val[SET_SPEED] = i;
    val[SET_FPU]     = FPU_INTERNAL;
    val[SET_MEM]     = want_mem = mb ? mb * 1024 : 640;
    val[SET_JIT]     = 1;
    val[SET_VOODOO]  = 0;
    val[SET_SOUND]   = sound_card_get_from_internal_name((char *) sound);
    val[SET_SOUND2]  = 0;
    set_lists();
    return 1;
}

/* ---------------- ready-made PCs ---------------- */

#include "cmos.h"                               /* what their BIOS keeps, set up already */
static const struct { const char *name, *board, *family; int mhz, mb; const char *video, *sound; int turbo; const uint8_t *cmos; } ready[] = {
    { "8088    4.77 MHz, CGA, AdLib",       "ibmxt",      "8088",          4,  0, "cga",             "adlib", 0, NULL },
    { "8086    8 MHz, VGA, AdLib",          "deskpro",    "8086",          8,  0, "vga",             "adlib", 0, NULL },
    { "286     12 MHz, 4 MB",               "mr286",      "286",          12,  4, "et4000ax",        "sb16", 0, cmos_mr286 },
    { "386DX   40 MHz, 8 MB",               "award495",   "i386dx",       40,  8, "et4000ax",        "sb16", 0, cmos_award495 },
    { "486DX2  66 MHz, 16 MB",              "vli486sv2g", "i486dx2",      66, 16, "s3_86c805_vlb",   "sb16", 0, cmos_vli486sv2g },
    { "486DX4  100 MHz, 16 MB",             "vli486sv2g", "idx4",        100, 16, "s3_86c805_vlb",   "sb16", 0, cmos_vli486sv2g },
    { "Pentium 75 MHz, 16 MB",              "pt2000",     "pentium_p54c", 75, 16, "s3_trio64_pci",   "sb16", 0, cmos_pt2000 },
    { "PiDOS   Turbo 2, 64 MB",              "pidos",      "i486dx2",      66, 64, "bochs_svga",      "sb16", 2, NULL },
};

int         ready_count(void)     { return sizeof ready / sizeof ready[0]; }
const char *ready_name(int i)     { return ready[i].name; }
int         ready_turbo(int i)    { return ready[i].turbo; }

/* 1: all its ROMs are on the card */
int
ready_there(int i)
{
    int m = machine_get_machine_from_internal_name(ready[i].board), v = video_get_video_from_internal_name((char *) ready[i].video);
    return m >= 0 && !strcmp(machine_get_internal_name_ex(m), ready[i].board) && board_available(m) && video_card_available(v);
}

int
ready_take(int i)
{
    char        path[700];
    struct stat st;

    if (!set_pc(ready[i].board, ready[i].family, ready[i].mhz, ready[i].mb, ready[i].video, ready[i].sound)) return 0;
    if (ready[i].turbo == 2) {                           /* the PC as it comes has it, too */
        val[SET_VOODOO] = 1;
        set_lists();
    }
    snprintf(path, sizeof path, "%s/nvr/%s.nvr", pidos_root(), ready[i].board);
    if (ready[i].cmos && stat(path, &st) != 0) {        /* never over what the user has set up himself */
        FILE *f = fopen(path, "wb");
        if (f) {
            fwrite(ready[i].cmos, 1, 128, f);
            fclose(f);
        }
    }
    touched = 1;
    return 1;
}

void set_apply(void) { runctl_call_wait(apply, NULL); }

/* ---------------- options of a device ---------------- */

static const device_t        *opt_dev;
static device_context_t       opt_ctx;
static const device_config_t *opt[48];
static int                    opt_n;

static int
bios_there(const device_config_bios_t *b)
{
    for (int i = 0; i < b->files_no; i++)
        if (!rom_present(b->files[i])) return 0;
    return 1;
}

int
opt_open(int row)
{
    opt_dev = device_of(row);
    opt_n   = 0;
    if (!opt_dev || !opt_dev->config) return 0;
    device_set_context(&opt_ctx, opt_dev, row == SET_SOUND ? 1 : row == SET_SOUND2 ? 2 : row == SET_NET ? 1 : 0);
    for (const device_config_t *c = opt_dev->config; c->type != CONFIG_END && opt_n < 48; c++) {
        int t = c->type & CONFIG_TYPE_MASK;
        if (c->type & CONFIG_DEP) continue;
        if (t == CONFIG_BINARY || t == CONFIG_SELECTION || t == CONFIG_HEX16 || t == CONFIG_HEX20
            || t == CONFIG_SPINNER || t == CONFIG_BIOS) {
            opt[opt_n++] = c;
            if (opt_count(opt_n - 1) < 1) opt_n--;
        }
    }
    return opt_n;
}

const char *opt_title(void)      { return opt_dev ? opt_dev->name : ""; }
const char *opt_label(int i)     { return opt[i]->description; }
static int  opt_type(int i)      { return opt[i]->type & CONFIG_TYPE_MASK; }

int
opt_count(int i)
{
    const device_config_t *c = opt[i];
    int n = 0;

    switch (opt_type(i)) {
        case CONFIG_BINARY:  return 2;
        case CONFIG_SPINNER: return c->spinner.step ? (c->spinner.max - c->spinner.min) / c->spinner.step + 1 : 1;
        case CONFIG_BIOS:
            for (const device_config_bios_t *b = c->bios; b && b->name && b->internal_name && b->name[0] && b->files_no; b++)
                n += bios_there(b);
            return n;
        default:
            while (n < 64 && c->selection[n].description && c->selection[n].description[0]) n++;
            return n;
    }
}

static const device_config_bios_t *
bios_nr(int i, int k)
{
    for (const device_config_bios_t *b = opt[i]->bios; b && b->name && b->internal_name && b->name[0] && b->files_no; b++)
        if (bios_there(b) && k-- == 0) return b;
    return NULL;
}

const char *
opt_name(int i, int k)
{
    const device_config_bios_t *b;

    switch (opt_type(i)) {
        case CONFIG_BINARY:  return k ? "\1" : NULL;
        case CONFIG_SPINNER: snprintf(text, sizeof text, "%d", opt[i]->spinner.min + k * opt[i]->spinner.step); return text;
        case CONFIG_BIOS:    b = bios_nr(i, k); return b ? b->name : "-";
        default:             return k < opt_count(i) ? opt[i]->selection[k].description : "-";
    }
}

int
opt_get(int i)
{
    const device_config_t *c = opt[i];
    char *sec = opt_ctx.name, *name = (char *) c->name;
    int   v, n = opt_count(i);

    switch (opt_type(i)) {
        case CONFIG_BIOS: {
            const char *s = config_get_string(sec, name, (char *) c->default_string);
            for (int k = 0; k < n; k++)
                if (s && !strcmp(bios_nr(i, k)->internal_name, s)) return k;
            return 0;
        }
        case CONFIG_HEX16: v = config_get_hex16(sec, name, c->default_int); break;
        case CONFIG_HEX20: v = config_get_hex20(sec, name, c->default_int); break;
        default:           v = config_get_int(sec, name, c->default_int); break;
    }
    if (opt_type(i) == CONFIG_BINARY) return v != 0;
    if (opt_type(i) == CONFIG_SPINNER) return c->spinner.step ? (v - c->spinner.min) / c->spinner.step : 0;
    for (int k = 0; k < n; k++)
        if (c->selection[k].value == v) return k;
    return 0;
}

void
opt_choose(int i, int k)
{
    const device_config_t *c = opt[i];
    char *sec = opt_ctx.name, *name = (char *) c->name;

    if (k < 0 || k >= opt_count(i) || k == opt_get(i)) return;
    touched = 1;
    switch (opt_type(i)) {
        case CONFIG_BIOS:    config_set_string(sec, name, bios_nr(i, k)->internal_name); break;
        case CONFIG_HEX16:   config_set_hex16(sec, name, c->selection[k].value); break;
        case CONFIG_HEX20:   config_set_hex20(sec, name, c->selection[k].value); break;
        case CONFIG_BINARY:  config_set_int(sec, name, k); break;
        case CONFIG_SPINNER: config_set_int(sec, name, c->spinner.min + k * c->spinner.step); break;
        default:             config_set_int(sec, name, c->selection[k].value); break;
    }
}

/* ---------------- the running PC ---------------- */

const char *media_path(int drive) { return drive == 2 ? cdrom[0].image_path : drives[drive].image_path; }

static struct { int drive, ok; const char *path; } job;

static void
insert(UNUSED(void *arg))
{
    media_kind_t kind = job.drive == 2 ? MEDIA_CDROM : MEDIA_FLOPPY;
    int          id   = job.drive == 2 ? 0 : job.drive;

    if (job.path[0])
        job.ok = media_mount(kind, id, job.path, 0, NULL) == MEDIA_OK;
    else {
        media_eject(kind, id);
        job.ok = 1;
    }
    config_save();
}

int
media_insert(int drive, const char *path)
{
    static char copy[512];
    snprintf(copy, sizeof copy, "%s", path);    /* path may be the one that is about to change */
    job.drive = drive;
    job.path  = copy;
    runctl_call_wait(insert, NULL);
    return job.ok;
}

void core_pause(int on) { if (on) runctl_pause_wait(RUN_PAUSE_USER); else runctl_resume(RUN_PAUSE_USER); }

static void hard(UNUSED(void *arg)) { pc_reset_hard_close(); pc_reset_hard_init(); }
/* by the PC's thread between two pieces of work */
void
settings_pass(void)
{
    if (!start_again) return;
    start_again = 0;
    hard(NULL);
}
void
core_reset(int h)
{
    if (h) runctl_call_wait(hard, NULL);
    else pc_send_cad();
}

static void
save(UNUSED(void *arg))
{
    ide_wait_for_async_reads();
    hdd_image_sync_all();
    nvr_save();
    config_save();
}
static void
sync_disks(UNUSED(void *arg))
{
    ide_wait_for_async_reads();
    hdd_image_sync_all();
}
void core_sync(void) { runctl_call_wait(sync_disks, NULL); }
void core_save(void) { runctl_call_wait(save, NULL); }

/* before the PC is built: without a graphics card it runs, but nobody sees it. 86Box says "none"
   for a card it does not find in pidos.cfg (the line or the section is lost) or has no ROM for. */
void
pidos_video_check(void)
{
    static const char *const names[] = { "bochs_svga", "s3_trio64_pci", "s3_86c805_vlb", "et4000ax", "vga", "cga", "compaq_cga", NULL };
    const char *was = video_get_internal_name(gfxcard[0]);
    int         to  = -1;

    if (gfxcard[0] == VID_INTERNAL ? machine_has_flags(machine, MACHINE_VIDEO) != 0
                                   : gfxcard[0] > VID_INTERNAL && video_card_available(gfxcard[0]) && video_shows(gfxcard[0], machine)
                                     && device_is_valid(video_card_getdevice(gfxcard[0]), machine)) return;
    if (machine_has_flags(machine, MACHINE_VIDEO)) to = VID_INTERNAL;
    for (int i = 0; to < 0 && names[i]; i++) {
        int v = video_get_video_from_internal_name((char *) names[i]);

        if (v <= VID_INTERNAL || (!i && !pidos_board(machine)) || !video_card_available(v)) continue;
        if (device_is_valid(video_card_getdevice(v), machine) && video_shows(v, machine)) to = v;
    }
    for (int v = VID_EXTERNAL; to < 0 && video_card_getdevice(v); v++)
        if (v != VID_EXTERNAL && video_card_available(v) && video_shows(v, machine) && device_is_valid(video_card_getdevice(v), machine)) to = v;
    if (to < 0) { pidos_log("settings: no picture with this graphics card (%s), and no other one has its ROM in roms/video: install the update again", was ? was : "?"); return; }
    pidos_log("settings: no picture with this graphics card (%s), the PC gets %s", was ? was : "?", video_get_internal_name(to));
    gfxcard[0] = to;
    config_save();
}
