/* host_regs.c -- "regs" of tests/host.c: where the processor is and what the interrupt controllers say */
#include <stdio.h>
#include <stdint.h>
#include <86box/86box.h>
#include "cpu.h"
#include <86box/device.h>
#include <86box/timer.h>
#include <86box/pic.h>
#include <86box/mem.h>
void show_regs(void)
{
    extern uint8_t *ram;
    uint32_t a = (CS << 4) + cpu_state.pc;
    printf("%04x:%04x flags %04x  AX %04x BX %04x CX %04x DX %04x SS:SP %04x:%04x DS %04x ES %04x | pic irr %02x isr %02x imr %02x |", CS, cpu_state.pc & 0xFFFF, cpu_state.flags, AX, BX, CX, DX, SS, SP, DS, ES, pic.irr, pic.isr, pic.imr);
    for (int i = -8; i < 16; i++) printf("%s%02x", i ? " " : " >", a + i < 0xA0000 ? ram[a + i] : 0xFF);
    printf("\n");
}
