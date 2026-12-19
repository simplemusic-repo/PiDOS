/*
 * m_pidos.c -- the PiDOS PC: a board with the free SeaBIOS.
 *
 * Intel 440FX and PIIX3, laid out like the PC of QEMU, because that is the
 * board SeaBIOS knows. The processor is free to choose (486 to Pentium).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <86box/86box.h>
#include "cpu.h"
#include <86box/plat_unused.h>
#include <86box/mem.h>
#include <86box/io.h>
#include <86box/rom.h>
#include <86box/pci.h>
#include <86box/device.h>
#include <86box/chipset.h>
#include <86box/timer.h>
#include <86box/fdd.h>
#include <86box/fdc.h>
#include <86box/keyboard.h>
#include <86box/sio.h>
#include <86box/hdc.h>
#include <86box/machine.h>
#include "pidos.h"

static void
cmos_write(uint8_t reg, uint8_t val)
{
    outb(0x70, reg);
    outb(0x71, val);
}

/* what SeaBIOS expects to find in the CMOS (the registers of Bochs) */
static void *
pidos_cmos_init(UNUSED(const device_t *info))
{
    uint32_t ext  = mem_size > 1024 ? mem_size - 1024 : 0;    /* KB above 1 MB */
    uint32_t ext2 = mem_size > 16384 ? (mem_size - 16384) / 64 : 0;

    if (ext > 0xfc00)
        ext = 0xfc00;
    cmos_write(0x15, 640 & 0xff);
    cmos_write(0x16, 640 >> 8);
    cmos_write(0x17, ext & 0xff);
    cmos_write(0x18, ext >> 8);
    cmos_write(0x30, ext & 0xff);
    cmos_write(0x31, ext >> 8);
    cmos_write(0x34, ext2 & 0xff);
    cmos_write(0x35, ext2 >> 8);

    cmos_write(0x10, 0x40 | (drives[1].type ? 0x04 : 0x00));  /* 1.44 MB drives */
    cmos_write(0x0f, 0x00);
    cmos_write(0x38, 0x31);                                     /* third: CD; no signature check */
    cmos_write(0x3d, drives[0].image_path[0] ? 0x21 : 0x12);     /* no disk in A: hard disk first */
    cmos_write(0x39, 0x55);                                     /* big disks: LBA */
    cmos_write(0x3a, 0x55);
    cmos_write(0x5f, 0x00);                                     /* one processor */
    return (void *) 1;
}

static void
pidos_cmos_close(UNUSED(void *priv))
{
}

static const device_t pidos_cmos_device = {
    .name          = "PiDOS CMOS setup",
    .internal_name = "pidos_cmos",
    .init          = pidos_cmos_init,
    .close         = pidos_cmos_close
};

/* text of SeaBIOS and SeaVGABIOS, port 402h */
static void
debug_write(UNUSED(uint16_t port), uint8_t val, UNUSED(void *priv))
{
    static char line[200];
    static int  n;

    if (val == '\n' || n == (int) sizeof(line) - 1) {
        line[n] = 0;
        pidos_log("bios: %s", line);
        n = 0;
    } else if (val >= ' ')
        line[n++] = val;
}

static uint8_t
debug_read(UNUSED(uint16_t port), UNUSED(void *priv))
{
    return 0xe9;
}

/* the clock of the Pi in microseconds, port 404h (dos/pdbench.asm) */
static uint32_t
clock_read(UNUSED(uint16_t port), UNUSED(void *priv))
{
    return (uint32_t) pidos_micros();
}

int
machine_pidos_init(const machine_t *model)
{
    int ret = bios_load_linear("roms/pidos/bios.bin", 0x000e0000, 131072, 0);

    if (bios_only || !ret)
        return ret;

    machine_at_common_init(model);

    pci_init(PCI_CONFIG_TYPE_1);
    pci_register_slot(0x00, PCI_CARD_NORTHBRIDGE, 0, 0, 0, 0);
    pci_register_slot(0x01, PCI_CARD_SOUTHBRIDGE, 1, 2, 3, 4);
    pci_register_slot(0x02, PCI_CARD_NORMAL,      2, 3, 4, 1);
    pci_register_slot(0x03, PCI_CARD_NORMAL,      3, 4, 1, 2);
    pci_register_slot(0x04, PCI_CARD_NORMAL,      4, 1, 2, 3);
    pci_register_slot(0x05, PCI_CARD_NORMAL,      1, 2, 3, 4);

    io_sethandler(0x0402, 1, debug_read, NULL, NULL, debug_write, NULL, NULL, NULL);

    io_sethandler(0x0404, 4, NULL, NULL, clock_read, NULL, NULL, NULL, NULL);

    device_add(&i440fx_device);
    device_add(&piix3_device);
    device_add_params(machine_get_kbc_device(machine), (void *) model->kbc_params);
    device_add(&fdc_at_device);
    device_add(&pidos_cmos_device);

    return ret;
}
