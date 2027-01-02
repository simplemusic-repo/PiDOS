/* core.c -- start and run the PC */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>
#include <86box/86box.h>
#include <86box/plat.h>
#include <86box/device.h>
#include <86box/timer.h>
#include <86box/video.h>
#include <86box/runctl.h>
#include <86box/mouse.h>
#include <86box/hdd.h>
#include <86box/io.h>
#include <86box/cdrom.h>
#include <86box/gameport.h>
#include <86box/mem.h>
#include <86box/rom.h>
#include <86box/vid_svga.h>
#include "pidos.h"
#include "menu.h"
#include "settings.h"

static void
blit(int x, int y, int w, int h, monitor_t *monitor)
{
    static int last_w, last_h, shown;
    bitmap_t  *b = monitor->target_buffer;

    if (x >= 0 && y >= 0 && w > 0 && h > 0 && w <= 2048 && h <= 2048 && b) {
        /* the first picture at another size is mostly one the mode changed in
           the middle of: the lines above are still the old mode. A monitor
           stays dark then, so this one is left out; not if sizes keep changing */
        int skip = (w != last_w || h != last_h) && (shown >= 10);
        shown = (w != last_w || h != last_h) ? 0 : shown + 1;
        last_w = w;
        last_h = h;
        if (!skip)
            pidos_picture(&b->line[y][x], (unsigned) (b->line[y + 1] - b->line[y]), w, h);
    }
    video_blit_complete_monitor(monitor);
}

/* a: "SD:/hdd/x.img" or "hdd/x.img"; b: the same or something below it */
static int
covers(const char *a, const char *b)
{
    if (strncasecmp(a, "SD:", 3) == 0) a += 3;
    while (*a == '/') a++;
    while (*b == '/') b++;
    size_t n = strlen(a);
    return !n || strncasecmp(a, b, n) ? 0 : b[n] == 0 ? 1 : b[n] == '/' ? 2 : 0;
}

int
pidos_in_use(const char *path)
{
    int r = 0;
    for (int i = 0; i < SET_DISKS && !r; i++) if (hdd[i].bus_type != HDD_BUS_DISABLED) r = covers(hdd[i].fn, path);
    for (int i = 0; i < 3 && !r; i++) r = covers(media_path(i), path);
    return r;
}

/* from the registers of the card, so right at once and at any speed of the PC */
int
pidos_core_refresh(void)
{
    extern int pidos_voodoo_rate;
    if (voodoo_enabled && pidos_voodoo_rate) return pidos_voodoo_rate;
    const svga_t *s = svga_get_pri();
    if (!s || s->vtotal < 100 || !TIMER_USEC) return 0;
    double us = (double) (s->dispontime + s->dispofftime) / (double) TIMER_USEC * s->vtotal;
    if (us < 8000 || us > 25000) return 0;
    return (int) (1e9 / us);
}

int
pidos_core_init(void)
{
    extern int   pidos_ram_max;
    extern int   pidos_turbo;
    static char *argv[] = { "pidos", "-C", "pidos.cfg", NULL };

    pidos_turbo = options.turbo;
    if (!pc_init(3, argv) || !pc_init_roms()) return 0;
    pidos_video_check();
    if (!pc_init_modules())
        return 0;
    if (mem_size > (uint32_t) pidos_ram_max)   /* the card comes from a larger Pi */
        mem_size = pidos_ram_max;
    extern int cpu_legacy_808x;
    cpu_legacy_808x = 1;                /* the exact 8088 of 86Box is not built in */
    joystick_type[0] = joystick_get_from_internal_name("2axis_4button");     /* what pad.c moves */
    video_setblit(blit);
    pc_reset_hard_init();
    is_quit = 0;
    runctl_thread_starting();
    return 1;
}

void turbo_pass(void);
void settings_pass(void);
void bios_pass(void);

static void
pass(void)
{
    static uint64_t last;
    uint64_t        now = pidos_micros();

    if (now - last >= RUNCTL_SPEED_TICK_MS * 1000) {
        last = now;
        pc_speed_tick();
    }
    turbo_pass();
    bios_pass();
    settings_pass();
}

extern void pidos_fast_core(void); /* fastmem.c */
void pidos_core_run(void)   { pidos_fast_core(); runctl_thread_run_loop(pass); }
int  pidos_core_speed(void) { return runctl_speed(); }

void
pidos_mouse(int dx, int dy, int wheel, int buttons)
{
    static int restx, resty;            /* hundredths of a step, so that slow moves are not lost */

    restx += dx * options.mousespeed;
    resty += dy * options.mousespeed;
    mouse_scale(restx / 100, resty / 100);
    restx %= 100;
    resty %= 100;
    if (wheel)
        mouse_set_z(wheel);
    mouse_set_buttons_ex(buttons);
}

/* What the programs in dos/ ask PiDOS: 5044h 'P', 5045h A0h, bit 0: the CD drive is to be D: (dos/cdfirst.asm) */
static uint8_t
ask_read(uint16_t port, UNUSED(void *priv))
{
    return port & 1 ? 0xA0 | (options.cdfirst && cdrom[0].bus_type != CDROM_BUS_DISABLED) : 'P';
}

/* on every board, at the end of pc_reset_hard_init() */
void
pidos_ports(void)
{
    io_sethandler(0x5044, 2, ask_read, NULL, NULL, NULL, NULL, NULL, NULL);
}
