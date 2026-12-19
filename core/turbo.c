/*
 * turbo.c -- two ways to go beyond the timing of the real PC
 *
 * Turbo 1: every instruction takes one cycle and the video card never makes the
 * CPU wait, at the clock that is set. Turbo 2: the same, and the clock goes as
 * high as the Pi can follow. Both go below the clock that is set when the Pi
 * would be too slow, so the PC always runs in real time and nothing stutters.
 * The buses and all devices keep their speed, so sound, timers and games that
 * wait for them are not changed.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <86box/86box.h>
#include "cpu.h"
#include <86box/mem.h>
#include <86box/timer.h>
#include <86box/plat.h>
#include <86box/video.h>
#include <86box/runctl.h>
#include "codegen.h"
#include "pidos.h"

#define WINDOW   200000         /* us between two looks at the load */
#define MHZ      1000000u
#define LOWEST   (25 * MHZ)
#define HIGHEST  (400 * MHZ)
#define T386     16             /* sixteenths of the time of a 486 that come on top */

extern void    cpu_update_clock(void);
extern int64_t pidos_passed_ns;                 /* runctl.c */

int      pidos_turbo;           /* 0, 1, 2; only changed by the PC's thread */
uint32_t pidos_clock;           /* Hz, 0: what the CPU is made for */
uint64_t pidos_idle;            /* us the PC's thread had nothing to do (plat.c) */

static volatile int load = 0;   /* percent of its time the Pi needs for the PC */

/* ---------------- one cycle per instruction ---------------- */

extern int codegen_block_cycles;
static void t_none(void) { }
static void t_prefix(UNUSED(uint8_t p), UNUSED(uint32_t f)) { }
static void t_opcode(UNUSED(uint8_t o), UNUSED(uint32_t f), UNUSED(int op32), UNUSED(uint32_t pc)) { codegen_block_cycles++; }
codegen_timing_t codegen_timing_turbo = { t_none, t_prefix, t_opcode, t_none, t_none, NULL, NULL, NULL };

/* ---------------- a 386 in compiled code ---------------- */

/* 86Box interprets it, which is too slow on the Pi. The times of the 486, for
   every instruction as much again: Doom at 40 MHz then makes 5 to 6 pictures. */
extern codegen_timing_t codegen_timing_486;
static void t386_start(void) { codegen_timing_486.start(); }
static void t386_prefix(uint8_t p, uint32_t f) { codegen_timing_486.prefix(p, f); }
static void
t386_opcode(uint8_t o, uint32_t f, int op32, uint32_t pc)
{
    int was = codegen_block_cycles;
    codegen_timing_486.opcode(o, f, op32, pc);
    codegen_block_cycles += (codegen_block_cycles - was) * T386 / 16;
}
static void t386_block_start(void) { codegen_timing_486.block_start(); }
static void t386_block_end(void) { codegen_timing_486.block_end(); }
codegen_timing_t codegen_timing_386 = { t386_start, t386_prefix, t386_opcode, t386_block_start, t386_block_end, NULL, NULL, NULL };

static void
set_clock(uint32_t hz)
{
    pidos_clock = hz;
    cpu_update_clock();
}

static void
set_turbo(void *arg)
{
    int n = (int) (intptr_t) arg;
    if (n == pidos_turbo) return;
    pidos_turbo = n;
    set_clock(0);               /* from here on as the Pi can follow */
    codegen_timing_set(NULL);
    codegen_reset();            /* the compiled code holds the old costs */
    video_update_timing();
}

/* The Voodoo is too slow and the PC has to wait, as a real one does on its bus. That
   is no load of the PC's core, and its time goes on meanwhile: the game makes fewer
   pictures, but clock and sound stay right. */
void
pidos_waited(uint64_t *since)
{
    static uint32_t owed;                       /* us */
    uint64_t        now = pidos_micros();

    owed += now - *since > 50000 ? 50000 : now - *since;
    *since = now;
    if (owed < 200 || !cpu_s) return;
    pidos_idle += owed;
    pidos_passed_ns += owed * 1000ll;           /* the pacing has this time behind it */
    runctl_thread_quantum_done(owed);
    tsc += (uint64_t) owed * (cpu_s->rspeed / 1000) / 1000;
    owed = 0;
    if (TIMER_VAL_LESS_THAN_VAL(timer_target, tsc))
        timer_process();                        /* sound, retrace ... */
}

void core_set_turbo(int n) { if (n != pidos_turbo) runctl_call_wait(set_turbo, (void *) (intptr_t) n); }
int  pidos_core_load(void) { return load; }
int  pidos_core_mhz(void)  { return cpu_s ? (cpu_s->rspeed + MHZ / 2) / MHZ : 0; }

/* by the PC's thread, after every piece of work */
void
turbo_pass(void)
{
    static uint64_t     last, idle;
    static run_status_t was;
    static int          calm;                   /* windows before it may go up again */
    uint64_t            now = pidos_micros();
    run_status_t        is;

    if (now - last < WINDOW) return;
    runctl_status(&is);
    uint64_t time = now - last, rest = pidos_idle - idle, emu = is.emu_us - was.emu_us;
    int      fine = last && is.state == RUN_RUNNING && was.state == RUN_RUNNING && is.epoch == was.epoch && emu > WINDOW / 20;
    last = now;
    idle = pidos_idle;
    was  = is;
    if (!fine) { calm = 2; return; }            /* the menu was open: the last value stays */

    uint64_t busy = time > rest ? time - rest : 0;
    int      l    = busy * 100 / emu;           /* above 100: the Pi does not follow */
    load = l > 999 ? 999 : l;
    if (!pidos_turbo || !cpu_s) return;

    uint32_t rated = cpu_f->cpus[cpu_effective].rspeed;
    double   top   = pidos_turbo == 1 ? rated : HIGHEST, hz = cpu_s->rspeed, want = hz * 93 / (l < 5 ? 5 : l);
    if (l > 98) {                               /* too much: down at once */
        calm = 8;
        if (want < hz / 3) want = hz / 3;
    } else if (l < 86) {                        /* room: up, step by step */
        if (calm) { calm--; return; }
        if (want > hz * 1.25) want = hz * 1.25;
    } else return;
    if (want < LOWEST) want = LOWEST;
    if (want >= top) {
        if (hz != top) set_clock(pidos_turbo == 1 ? 0 : HIGHEST);
        return;
    }
    if (want > hz * 0.98 && want < hz * 1.04) return;
    set_clock((uint32_t) (want / MHZ) * MHZ);
}

/* ---------------- what that is like ---------------- */

/* The real processor that is about as fast as the turbo now. Measured with the
   demo of Doom: one MHz of turbo gives 0.95 pictures per second, a 486DX2/66 in
   its own time 26.9, a DX4/100 32.5, a Pentium 75 39.2; those above by clock. */
const char *
pidos_core_like(void)
{
    static const struct { int mhz; const char *name; } t[] = {
        { 12, "386DX-40" }, { 21, "486DX-33" }, { 31, "486DX2-66" }, { 38, "486DX4-100" }, { 45, "Pentium 75" }, { 52, "Pentium 90" },
        { 60, "Pentium 100" }, { 67, "Pentium 120" }, { 77, "Pentium 133" }, { 95, "Pentium 166" }, { 120, "Pentium 200" }
    };
    int speed = runctl_speed(), mhz;

    if (!pidos_turbo || speed <= 0) return "";
    mhz = pidos_core_mhz() * (speed > 100 ? 100 : speed) / 100;
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
        if (mhz < t[i].mhz) return t[i].name;
    return "Pentium 200+";
}
