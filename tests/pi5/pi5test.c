/* A stand-in for a Raspberry Pi 5 / 500, only as much of it as PiDOS touches (tests/pi5):
 * four Cortex-A76 numbered as on the chip, GIC-400, PSCI, mailbox, SD controller, picture
 * unit (both steppings), HDMI and pixel valve registers, PCIe port with an RP1 and its two
 * USB controllers. Every other access is kept and written to the log. */
#include "qemu/osdep.h"
#include "qapi/error.h"
#include "qemu/log.h"
#include "qemu/units.h"
#include "qemu/error-report.h"
#include "qemu/timer.h"
#include "cpu.h"
#include "hw/arm/boot.h"
#include "hw/boards.h"
#include "hw/irq.h"
#include "sysemu/reset.h"
#include "hw/loader.h"
#include "hw/sysbus.h"
#include "hw/qdev-properties.h"
#include "hw/qdev-properties-system.h"
#include "hw/intc/arm_gic.h"
#include "hw/sd/sdhci.h"
#include "hw/sd/sd.h"
#include "hw/usb/hcd-dwc3.h"
#include "sysemu/sysemu.h"
#include "sysemu/blockdev.h"
#include "sysemu/block-backend.h"
#include "sysemu/runstate.h"
#include "ui/console.h"
#include "chardev/char-fe.h"
#include "hw/char/serial.h"
#include "exec/address-spaces.h"
#include "target/arm/cpu.h"

#define FB_AT   (fb_h == 2160 ? 0x3e800000u : 0x3f800000u)
#define GSPI(n) (n)

typedef struct { MemoryRegion mr; const char *name; uint64_t base; uint32_t *r; uint8_t *seen; size_t size; } Store;
static Store axi, soc, rp1, hvs, vid, pcie, sdcfg, aon;
static MemoryRegion mbox, uart, rio;
static qemu_irq gic_in[512];
static uint32_t resp[16]; static int resp_n;
static int chip_c, fb_w = 1920, fb_h = 1080, fb_bytes = 2, no_fb, hvs_dead, spill;
static QemuConsole *con;
static CharBackend ser;
static uint64_t rp1_lines, rp1_on, rp1_pend;
static qemu_irq rp1_out;
static int64_t frame0; static uint32_t hvs_active, last_frame;

static uint64_t st_read(void *o, hwaddr a, unsigned n)
{
    Store *s = o;
    uint64_t v = 0;
    memcpy(&v, (uint8_t *) s->r + a, n);
    if (!s->seen[a >> 2]) { s->seen[a >> 2] = 1; qemu_log_mask(LOG_UNIMP, "%s: read  %09" PRIx64 " (%" PRIx64 ")\n", s->name, s->base + a, v); }
    return v;
}
static void st_write(void *o, hwaddr a, uint64_t v, unsigned n)
{
    Store *s = o;
    memcpy((uint8_t *) s->r + a, &v, n);
    if (s->seen[a >> 2] < 8) { s->seen[a >> 2]++; qemu_log_mask(LOG_UNIMP, "%s: write %09" PRIx64 " = %" PRIx64 "\n", s->name, s->base + a, v); }
}
static const MemoryRegionOps st_ops = { .read = st_read, .write = st_write, .valid = { .min_access_size = 1, .max_access_size = 8 }, .impl = { .min_access_size = 1, .max_access_size = 8 } };
static void store(Store *s, const char *name, uint64_t base, size_t size, const MemoryRegionOps *ops, int prio)
{
    s->name = name; s->base = base; s->size = size; s->r = g_malloc0(size); s->seen = g_malloc0(size / 4);
    memory_region_init_io(&s->mr, NULL, ops, s, name, size);
    memory_region_add_subregion_overlap(get_system_memory(), base, &s->mr, prio);
}

/* ---- PCIe port ---- */
static uint64_t pcie_read(void *o, hwaddr a, unsigned n)
{
    uint64_t v = st_read(o, a, n);
    if (a == 0x4068) v = 0xb0;                                  /* link up */
    if (a == 0x406c) v = 0x0777;
    if (a == 8) v = (pcie.r[0x43c / 4] & 0xffffff) << 8;        /* the port's own class */
    if (a == 0xe) v = 1;
    if (a == 0x1104) v &= 0x7fffffff;
    if (a == 0xac) v = 0x10;
    if (a == 0x8008) v = 0x02000000;                            /* the RP1 */
    if (a == 0x800e) v = 0;
    if (a == 0x803d) v = 1;
    return v;
}
static const MemoryRegionOps pcie_ops = { .read = pcie_read, .write = st_write, .valid = { .min_access_size = 1, .max_access_size = 4 }, .impl = { .min_access_size = 1, .max_access_size = 4 } };

/* ---- RP1: interrupts at 0x108000, the rest is kept ---- */
static void rp1_update(void)
{
    qemu_set_irq(rp1_out, (rp1_pend & rp1_on) != 0);
}
static void rp1_line(void *o, int n, int level)
{
    uint64_t b = 1ull << n;
    if (level && !(rp1_lines & b)) rp1_pend |= b;
    if (level) rp1_lines |= b; else rp1_lines &= ~b;
    rp1_update();
}
static uint64_t rp1_read(void *o, hwaddr a, unsigned n)
{
    if (a == 0x108108) { uint64_t v = (uint32_t) (rp1_pend); rp1_pend &= ~0xffffffffull; rp1_pend |= 0; rp1_update(); return v; }
    if (a == 0x10810c) { uint64_t v = rp1_pend >> 32; rp1_pend &= 0xffffffffull; rp1_update(); return v; }
    if (a == 0) return 0x20001927;
    return st_read(o, a, n);
}
static void rp1_write(void *o, hwaddr a, uint64_t v, unsigned n)
{
    if (a >= 0x108800 && a < 0x108900) { if (v & 1) rp1_on |= 1ull << ((a - 0x108808) / 4); rp1_update(); }
    if (a >= 0x108c00 && a < 0x108d00) { if (v & 1) rp1_on &= ~(1ull << ((a - 0x108c08) / 4)); rp1_update(); }
    st_write(o, a, v, n);
}
static const MemoryRegionOps rp1_ops = { .read = rp1_read, .write = rp1_write, .valid = { .min_access_size = 1, .max_access_size = 8 }, .impl = { .min_access_size = 1, .max_access_size = 8 } };

/* ---- picture unit ---- */
static int ch(void) { return 0; }
static uint32_t H(uint32_t c, uint32_t d) { return chip_c ? 0x30 + ch() * 0x20 + c : 0x100 + ch() * 0x40 + d; }
static double frame_ns(void)
{
    uint32_t pv = vid.r[0x410010 / 4 - 0x400000 / 4], a = vid.r[(0x7014ec - 0x400000) / 4];
    double total = 2200 - 88 + (pv >> 16) * 2, clock = 148.5e6;
    if ((a >> 16 & 0x1fff) != (pv >> 16) * 2) return 1e18;       /* the two do not fit: no picture */
    return total * 1125 / clock * 1e9;
}
static void hvs_tick(uint32_t *line)
{
    int64_t t = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    double f = frame_ns();
    uint32_t n;
    static double pos; static int64_t before;
    pos += (t - before) / f; before = t;
    n = (uint32_t) pos;
    if (n != last_frame) { last_frame = n; if (!hvs_dead) hvs_active = hvs.r[H(0x0c, 0x10) / 4] & 0xfff; }
    *line = (uint32_t) ((pos - n) * (fb_h == 2160 ? 2250 : 1125));
    if (*line > (uint32_t) fb_h) *line = fb_h;
}
static uint64_t hvs_read(void *o, hwaddr a, unsigned n)
{
    uint32_t l;
    hvs_tick(&l);
    if (a == 0) return chip_c ? 0x53 : 0x54;
    if (a == H(0x14, 0x18)) return 2u << 13 | l;
    if (a == H(0x18, 0x1c)) return hvs_active;
    return st_read(o, a, n);
}
static void hvs_write(void *o, hwaddr a, uint64_t v, unsigned n) { uint32_t l; hvs_tick(&l); st_write(o, a, v, n); }
static const MemoryRegionOps hvs_ops = { .read = hvs_read, .write = hvs_write, .valid = { .min_access_size = 4, .max_access_size = 4 } };

static void show(void *o)
{
    DisplaySurface *s = qemu_console_surface(con);
    uint32_t l, *w, i = 0, k, c, y, x;
    hvs_tick(&l);
    if (surface_width(s) != fb_w || surface_height(s) != fb_h) { qemu_console_resize(con, fb_w, fb_h); s = qemu_console_surface(con); }
    w = hvs.r + 0x4000 / 4 + hvs_active;
    c = w[0];
    if (c >> 30 != 1) { qemu_log("hvs: no list at %u\n", hvs_active); return; }
    int unity = c >> 15 & 1, fmt = c & 31, order = c >> 13 & 3;
    i = 1;
    uint32_t pos = w[i++], ctl2 = w[i++], dst = unity ? 0 : w[i++], src = w[i++]; i++;
    uint32_t p0 = w[i++], p1 = w[i++], pitch = w[i++];
    uint32_t sw = (src & 0x1fff) + 1, sh = (src >> 16 & 0x1fff) + 1, dw = unity ? sw : (dst & 0x1fff) + 1, dh = unity ? sh : (dst >> 16 & 0x1fff) + 1;
    uint64_t at = (uint64_t) (p0 & 0xff) << 32 | p1;
    int opaque = chip_c ? ctl2 >> 30 == 1 : (c >> 18 & 3) == 3;
    k = (c >> 24 & 63);
    if (!unity) i += 8;
    if (k != i || w[i] >> 31 != 1) { qemu_log("hvs: list %u: length %u, counted %u, end %08x\n", hvs_active, k, i, w[i]); return; }
    if (pos || (fmt == 7 && order != 2) || (fmt != 7 && fmt != 4) || dw != fb_w || dh != fb_h || (fmt == 7 && !opaque)) { qemu_log("hvs: list %u: wrong words %08x %08x %08x\n", hvs_active, c, pos, ctl2); return; }
    uint8_t *line = g_malloc(pitch);
    for (y = 0; y < fb_h; y++) {
        uint32_t *t = (uint32_t *) ((uint8_t *) surface_data(s) + y * surface_stride(s)), sy = (uint64_t) y * sh / dh;
        cpu_physical_memory_read(at + (uint64_t) sy * pitch, line, pitch);
        for (x = 0; x < fb_w; x++) {
            uint32_t sx = (uint64_t) x * sw / dw;
            if (fmt == 7) t[x] = ((uint32_t *) line)[sx];
            else { uint32_t p = ((uint16_t *) line)[sx]; t[x] = (p & 0xf800) << 8 | (p & 0x7e0) << 5 | (p & 31) << 3; }
        }
    }
    g_free(line);
    dpy_gfx_update_full(con);
}
static const GraphicHwOps gfx = { .gfx_update = show };

/* ---- mailbox ---- */
static uint64_t mb_read(void *o, hwaddr a, unsigned n)
{
    if (a == 0x18) return resp_n ? 0 : 0x40000000;
    if (a == 0x00) { uint32_t v = resp[0]; if (resp_n) { resp_n--; memmove(resp, resp + 1, sizeof resp - 4); } return v; }
    return 0;
}
static void mb_write(void *o, hwaddr a, uint64_t v, unsigned n)
{
    if (a != 0x20) return;
    uint32_t p = v & ~15u & 0x3fffffff, size, tag, len, i, b[64];
    cpu_physical_memory_read(p, &size, 4);
    for (i = 8; i + 12 <= size;) {
        cpu_physical_memory_read(p + i, &tag, 4);
        if (!tag) break;
        cpu_physical_memory_read(p + i + 4, &len, 4);
        memset(b, 0, sizeof b);
        cpu_physical_memory_read(p + i + 12, b, MIN(len, sizeof b));
        uint32_t out = len, ok = 1;
        switch (tag) {
        case 0x00010005: b[0] = 0; b[1] = 0x3fc00000; break;
        case 0x00010006: b[0] = 0x3fc00000; b[1] = 0x400000; break;
        case 0x00010002: b[0] = 0xd04171; break;
        case 0x00030002: case 0x00030047: b[1] = b[0] == 3 ? 2400000000u : b[0] == 1 ? 200000000u : b[0] == 9 ? (getenv("PI5_594") ? 594000000u : 148500000u) : b[0] == 14 ? 0 : 500000000u; break;
        case 0x00030004: b[1] = 2400000000u; break;
        case 0x00030007: b[1] = 1500000000u; break;
        case 0x00030006: b[1] = 52000; break;
        case 0x0003000a: b[1] = 85000; break;
        case 0x00030020: memset(b, 0, sizeof b); break;          /* EDID: all zero, as seen */
        case 0x00040013: b[0] = 1; break;
        case 0x00040003: if (getenv("PI5_NOPIC")) { b[0] = b[1] = 0; break; } b[0] = fb_w; b[1] = fb_h; break;
        case 0x00048003: case 0x00048004: case 0x00048005: case 0x00048009: break;
        case 0x00040001: if (no_fb && !getenv("PI5_NOPIC")) { b[0] = FB_AT; b[1] = fb_w * fb_h * fb_bytes; } else b[0] = b[1] = 0; break;
        case 0x00040008: b[0] = fb_w * fb_bytes; break;
        case 0x00060001: b[0] = 0x7f5; break;
        default: qemu_log_mask(LOG_UNIMP, "mailbox: tag %08x\n", tag); ok = tag == 0x00038002 || tag == 0x00048013;
        }
        cpu_physical_memory_write(p + i + 12, b, MIN(len, sizeof b));
        out |= 0x80000000u;
        if (ok) cpu_physical_memory_write(p + i + 8, &out, 4);
        i += 12 + ((len + 3) & ~3u);
    }
    tag = 0x80000000; cpu_physical_memory_write(p + 4, &tag, 4);
    if (resp_n < 16) resp[resp_n++] = v;
}
static const MemoryRegionOps mb_ops = { .read = mb_read, .write = mb_write };

static uint64_t u_read(void *o, hwaddr a, unsigned n) { return a == 0x18 ? 0x90 : 0; }
static void u_write(void *o, hwaddr a, uint64_t v, unsigned n) { uint8_t c = v; if (a == 0) qemu_chr_fe_write_all(&ser, &c, 1); }
static const MemoryRegionOps u_ops = { .read = u_read, .write = u_write };

/* the watchdog and PSCI end the test */
static void pm_write(void *o, hwaddr a, uint64_t v, unsigned n) { if (a == 0x1c && (v & 0x20)) qemu_system_reset_request(SHUTDOWN_CAUSE_GUEST_RESET); }
static uint64_t pm_read(void *o, hwaddr a, unsigned n) { return 0; }
static const MemoryRegionOps pm_ops = { .read = pm_read, .write = pm_write };

static uint64_t vid_read(void *o, hwaddr a, unsigned n) { return st_read(o, a == 0x3014cc ? 0x3014c4 : a, n); }	/* the packets sent are those switched on */
static const MemoryRegionOps vid_ops = { .read = vid_read, .write = st_write, .valid = { .min_access_size = 1, .max_access_size = 8 }, .impl = { .min_access_size = 1, .max_access_size = 8 } };
static struct arm_boot_info binfo;
static uint8_t *dtb; static gsize dtb_n;
static void pi5_reset(void *o)
{
    ARMCPU *c = o; CPUState *cs = CPU(c);
    cpu_reset(cs);
    if (cs == first_cpu) { uint32_t at = 0x2efe0000; cpu_set_pc(cs, 0x80000); cpu_physical_memory_write(at, dtb, dtb_n); cpu_physical_memory_write(0xf8, &at, 4); c->env.xregs[0] = at;
        hvs_active = 8; resp_n = 0; rp1_on = rp1_pend = 0;
        vid.r[(0x410010 - 0x400000) / 4] = 0x002c03c0; vid.r[(0x7014ec - 0x400000) / 4] = 0x0058c780; vid.r[(0x7014f0 - 0x400000) / 4] = 0x0094002c;
        vid.r[(0x7014c4 - 0x400000) / 4] = vid.r[(0x7014cc - 0x400000) / 4] = 0x10014; vid.r[(0x7014c0 - 0x400000) / 4] = 0x21000403;
        uint32_t *av = vid.r + (0x703800 + 0x48 - 0x400000) / 4; av[0] = 0x000d0282; av[1] = 0x80a81027; av[2] = 0x10;
        memset(hvs.r, 0, hvs.size);
        hvs.r[H(0, 0) / 4] = 1u << 31 | (fb_w - 1) << 16 | (fb_h - 1); hvs.r[H(0x0c, 0x10) / 4] = 8;
        uint32_t *l = hvs.r + 0x4000 / 4 + 8; l[0] = 1u << 30 | 9 << 24 | 1u << 15 | (fb_bytes == 2 ? 4 : 7 | 2 << 13) | (chip_c ? 0 : 3 << 18); l[1] = 0; l[2] = 0xfff0 | (chip_c ? 1u << 30 : 0); l[3] = (fb_h - 1) << 16 | (fb_w - 1); l[4] = 0xc0c0c0c0; l[5] = 0; l[6] = FB_AT; l[7] = fb_w * fb_bytes; l[8] = 0; l[9] = 1u << 31;
        l[0] = (l[0] & ~(63u << 24)) | 8 << 24; l[8] = 1u << 31;
    }
}

static void pi5_init(MachineState *m)
{
    MemoryRegion *sys = get_system_memory();
    DeviceState *gic, *d; int i;
    const char *e;
    chip_c = getenv("PI5_C") != NULL; no_fb = getenv("PI5_NOFB") != NULL; hvs_dead = getenv("PI5_DEAD") != NULL;
    if ((e = getenv("PI5_4K"))) { fb_w = 3840; fb_h = 2160; }
    if (getenv("PI5_32")) fb_bytes = 4;
    memory_region_add_subregion(sys, 0, m->ram);
    gic = qdev_new(gic_class_name());
    qdev_prop_set_uint32(gic, "revision", 2); qdev_prop_set_uint32(gic, "num-cpu", 4); qdev_prop_set_uint32(gic, "num-irq", 352);
    sysbus_realize_and_unref(SYS_BUS_DEVICE(gic), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(gic), 0, 0x107fff9000ull); sysbus_mmio_map(SYS_BUS_DEVICE(gic), 1, 0x107fffa000ull);
    for (i = 0; i < 4; i++) {
        Object *c = object_new(m->cpu_type);
        object_property_set_int(c, "mp-affinity", 1 << 24 | i << 8, &error_abort);
        if (object_property_find(c, "has_el3")) object_property_set_bool(c, "has_el3", false, &error_abort);
        object_property_set_int(c, "psci-conduit", QEMU_PSCI_CONDUIT_SMC, &error_abort);
        object_property_set_int(c, "cntfrq", 54000000, &error_abort);
        if (i) object_property_set_bool(c, "start-powered-off", true, &error_abort);
        qdev_realize(DEVICE(c), NULL, &error_fatal);
        int ppi = 352 - 32 + i * 32;
        static const int id[4] = { 14, 11, 10, 13 }; static const int out[4] = { GTIMER_PHYS, GTIMER_VIRT, GTIMER_HYP, GTIMER_SEC };
        for (int k = 0; k < 4; k++) qdev_connect_gpio_out(DEVICE(c), out[k], qdev_get_gpio_in(gic, ppi + 16 + id[k]));
        sysbus_connect_irq(SYS_BUS_DEVICE(gic), i, qdev_get_gpio_in(DEVICE(c), ARM_CPU_IRQ)); sysbus_connect_irq(SYS_BUS_DEVICE(gic), i + 4, qdev_get_gpio_in(DEVICE(c), ARM_CPU_FIQ));
        qemu_register_reset(pi5_reset, c);
    }
    for (i = 0; i < 320; i++) gic_in[i] = qdev_get_gpio_in(gic, i);
    store(&axi, "axi", 0x1000000000ull, 0x2000000, &st_ops, -2);
    store(&soc, "soc", 0x107c000000ull, 0x4000000, &st_ops, -2);
    store(&vid, "vid", 0x107c400000ull, 0x400000, &vid_ops, -1);
    store(&hvs, "hvs", 0x107c580000ull, 0x1a000, &hvs_ops, 1);
    store(&pcie, "pcie", 0x1000120000ull, 0x9500, &pcie_ops, 1);
    store(&rp1, "rp1", 0x1f00000000ull, 0x600000, &rp1_ops, -1);
    axi.r[0x119508 / 4] = 1; axi.r[0x1504004 / 4] = chip_c ? 0x27120010 : 0x27120030;
    memory_region_init_io(&mbox, NULL, &mb_ops, NULL, "mbox", 0x40); memory_region_add_subregion_overlap(sys, 0x107c013880ull, &mbox, 1);
    memory_region_init_io(&uart, NULL, &u_ops, NULL, "uart10", 0x200); memory_region_add_subregion_overlap(sys, 0x107d001000ull, &uart, 1);
    memory_region_init_io(&rio, NULL, &pm_ops, NULL, "pm", 0x100); memory_region_add_subregion_overlap(sys, 0x107d200000ull, &rio, 1);
    /* the radio's port, with a radio on the second -serial (tests/btradio.py) */
    if (serial_hd(1)) serial_mm_init(sys, 0x107d50c000ull, 2, gic_in[276], 6000000, serial_hd(1), DEVICE_LITTLE_ENDIAN);
    qemu_chr_fe_init(&ser, serial_hd(0), &error_abort);

    d = qdev_new(TYPE_SYSBUS_SDHCI);
    qdev_prop_set_uint8(d, "sd-spec-version", 3); qdev_prop_set_uint64(d, "capareg", 0x052134b4); 
    sysbus_realize_and_unref(SYS_BUS_DEVICE(d), &error_fatal);
    memory_region_add_subregion_overlap(sys, 0x1000fff000ull, sysbus_mmio_get_region(SYS_BUS_DEVICE(d), 0), 1);
    DriveInfo *di = drive_get(IF_SD, 0, 0);
    if (di) { DeviceState *card = qdev_new(TYPE_SD_CARD); qdev_prop_set_drive_err(card, "drive", blk_by_legacy_dinfo(di), &error_fatal); qdev_realize_and_unref(card, qdev_get_child_bus(d, "sd-bus"), &error_fatal); }

    /* what the RP1's devices see: memory from 0x10_00000000 on */
    MemoryRegion *dma = g_new0(MemoryRegion, 1), *al = g_new0(MemoryRegion, 1);
    memory_region_init(dma, NULL, "rp1-dma", UINT64_MAX);
    memory_region_init_alias(al, NULL, "rp1-ram", m->ram, 0, m->ram_size);
    memory_region_add_subregion(dma, 0x1000000000ull, al);
    rp1_out = gic_in[229];
    qemu_irq *rl = qemu_allocate_irqs(rp1_line, NULL, 64);
    for (i = 0; i < 2; i++) {
        DeviceState *x = qdev_new(TYPE_USB_DWC3);
        object_property_set_link(OBJECT(&USB_DWC3(x)->sysbus_xhci), "dma", OBJECT(dma), &error_abort);
        qdev_prop_set_uint32(x, "slots", 64); qdev_prop_set_uint32(x, "intrs", 2);
        USB_DWC3(x)->sysbus_xhci.xhci.numports_2 = 2; USB_DWC3(x)->sysbus_xhci.xhci.numports_3 = 1;
        sysbus_realize_and_unref(SYS_BUS_DEVICE(x), &error_fatal);
        memory_region_add_subregion_overlap(sys, 0x1f00200000ull + i * 0x100000, sysbus_mmio_get_region(SYS_BUS_DEVICE(x), 0), 1);
        sysbus_connect_irq(SYS_BUS_DEVICE(&USB_DWC3(x)->sysbus_xhci), 0, rl[i ? 36 : 31]);
    }
    con = graphic_console_init(NULL, 0, &gfx, NULL);
    qemu_console_resize(con, fb_w, fb_h);
    if (!g_file_get_contents(m->dtb, (char **) &dtb, &dtb_n, NULL)) { error_report("-dtb?"); exit(1); }
    if (load_image_targphys(m->kernel_filename, 0x80000, 0x10000000) < 0) { error_report("-kernel?"); exit(1); }
    rom_add_blob_fixed("dummy", "", 1, 0x7ff00);
    (void) spill; (void) binfo; (void) sdcfg; (void) aon; (void) frame0;
}

static void pi5_class(MachineClass *mc)
{
    mc->desc = "PiDOS test: like a Raspberry Pi 5"; mc->init = pi5_init; mc->max_cpus = mc->min_cpus = mc->default_cpus = 4;
    mc->default_cpu_type = ARM_CPU_TYPE_NAME("cortex-a76"); mc->default_ram_size = 2 * GiB; mc->default_ram_id = "ram"; mc->block_default_type = IF_SD;
}
DEFINE_MACHINE("pi5test", pi5_class)
