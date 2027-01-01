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
#define RESERVE  3000           /* us the PC may be behind before its time goes on by itself */
#define RESERVE0 10000          /* without Turbo 2: only if the Pi is really too slow; the sound has 50 ms in store */
#define T386     16             /* sixteenths of the time of a 486 that come on top */

extern void    cpu_update_clock(void);
extern int64_t pidos_passed_ns;                 /* runctl.c */

int      pidos_turbo;           /* 0, 1, 2; only changed by the PC's thread */
uint32_t pidos_clock;           /* Hz, 0: what the CPU is made for */
uint64_t pidos_idle;            /* us the PC's thread had nothing to do (plat.c) */

int      pidos_measure;         /* there is a log: count what the core does */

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

void turbo_now(int n) { set_turbo((void *) (intptr_t) n); }     /* PC's thread only */

/* The Voodoo is too slow and the PC has to wait, as a real one does on its bus. That
   is no load of the PC's core, and its time goes on meanwhile: the game makes fewer
   pictures, but clock and sound stay right. */
static uint64_t waited;         /* us in all */

void
pidos_waited(uint64_t *since)
{
    static uint32_t owed;                       /* us */
    uint64_t        now = pidos_micros();

    owed += now - *since > 50000 ? 50000 : now - *since;
    *since = now;
    if (owed < 200 || !cpu_s) return;
    pidos_idle += owed;
    waited += owed;
    pidos_passed_ns += owed * 1000ll;           /* the pacing has this time behind it */
    runctl_thread_quantum_done(owed);
    tsc += (uint64_t) owed * (cpu_s->rspeed / 1000) / 1000;
    owed = 0;
    if (TIMER_VAL_LESS_THAN_VAL(timer_target, tsc))
        timer_process();                        /* sound, retrace ... */
}

/* After every 100 us of the PC. With Turbo 2 its clock is set a little higher than the
   Pi can do: so the Pi always has something to do, and whatever it is slower than
   that, the PC's time goes on by here, in steps too small to lose a tick of a timer.
   For the programs that is a processor whose speed changes a little all the time.
   Without it the same helps where the Pi cannot follow the PC that was chosen: the
   game gets slower, but not the clock and the sound cards, which would crackle. */
static uint64_t skipped;        /* us in all */

void
pidos_slice(void)
{
    extern int64_t  pidos_debt_ns;
    extern uint64_t pidos_began_us, pidos_began_tsc;
    double          mhz = cpuclock / 1e6;               /* an 8088 counts other ticks than its own */
    int64_t         behind = pidos_debt_ns / 1000 + (int64_t) (pidos_micros() - pidos_began_us) - (int64_t) ((double) (tsc - pidos_began_tsc) / mhz);

    behind -= pidos_turbo == 2 ? RESERVE : RESERVE0;                          /* so much stays, or the PC's thread would go to sleep */
    if (behind < 20) return;
    if (behind > 2000) behind = 2000;
    skipped += behind;
    pidos_passed_ns += behind * 1000;           /* the pacing has this time behind it */
    runctl_thread_quantum_done(behind);
    tsc += (uint64_t) (behind * mhz);
    if (TIMER_VAL_LESS_THAN_VAL(timer_target, tsc))
        timer_process();
}

void core_set_turbo(int n) { if (n != pidos_turbo) runctl_call_wait(set_turbo, (void *) (intptr_t) n); }
int  pidos_core_load(void) { return load > 100 ? 100 : load; }
int  pidos_core_mhz(void)       /* what comes out, not what is set */
{
    if (!cpu_s) return 0;
    return (cpu_s->rspeed / 100.0 * (load > 100 ? 10000.0 / load : 100) + MHZ / 2) / MHZ;
}

/* ---------------- what the Pi's core does, for the log ---------------- */

/* cycles and, per cycle or per 1000 instructions: instructions, branches guessed
   wrong, code and data that were not in the first cache, data not in the second */
#if defined(__aarch64__) && !defined(__linux__)
static uint64_t counted[6];
static void
count(void)
{
    static const uint32_t event[5] = { 0x08, 0x10, 0x01, 0x03, 0x17 };
    static uint64_t       ticks;
    static uint32_t       old[5];
    static int            on;
    uint64_t              v;

    if (!on) {
        for (uint64_t i = 0; i < 5; i++) {
            __asm__ volatile("msr pmselr_el0, %0\n\tisb\n\tmsr pmxevtyper_el0, %1" : : "r"(i), "r"((uint64_t) event[i]));
        }
        __asm__ volatile("msr pmccfiltr_el0, xzr\n\tmsr pmcntenset_el0, %0\n\tmsr pmcr_el0, %1\n\tisb" : : "r"(0x8000001Full), "r"(0x47ull));
        on = 1;
    }
    __asm__ volatile("isb\n\tmrs %0, pmccntr_el0" : "=r"(v));
    counted[0] += v - ticks;
    ticks = v;
    for (uint64_t i = 0; i < 5; i++) {
        __asm__ volatile("msr pmselr_el0, %1\n\tisb\n\tmrs %0, pmxevcntr_el0" : "=r"(v) : "r"(i));
        counted[i + 1] += (uint32_t) v - old[i];        /* they have 32 bits */
        old[i] = v;
    }
}
static int
count_text(char *out, size_t max)
{
    static uint64_t last[6];
    uint64_t        d[6];
    unsigned        x[5];

    for (int i = 0; i < 6; i++) { d[i] = counted[i] - last[i]; last[i] += d[i]; }
    if (!d[0] || d[1] < 1000) return 0;
    x[0] = d[1] * 100 / d[0];
    for (int i = 1; i < 5; i++) x[i] = d[i + 1] * 100000 / d[1];
    return snprintf(out, max, "; core: %u Mcycles, %u.%02u instructions each, per 1000: wrong branches %u.%02u, misses code %u.%02u data %u.%02u L2 %u.%02u",
                    (unsigned) (d[0] / 1000000), x[0] / 100, x[0] % 100, x[1] / 100, x[1] % 100, x[2] / 100, x[2] % 100, x[3] / 100, x[3] % 100, x[4] / 100, x[4] % 100);
}
#else
static void count(void) { }
static int  count_text(UNUSED(char *out), UNUSED(size_t max)) { return 0; }
#endif

/* by the PC's thread, after every piece of work */
void
turbo_pass(void)
{
    static uint64_t     last, idle, waits, skips;
    static run_status_t was;
    static int          calm;                   /* windows before it may go up again */
    uint64_t            now = pidos_micros();
    run_status_t        is;

    if (now - last < WINDOW) return;
    if (pidos_measure) count();
    runctl_status(&is);
    uint64_t time = now - last, rest = pidos_idle - idle, emu = is.emu_us - was.emu_us, stood = waited - waits + skipped - skips;
    int      fine = last && is.state == RUN_RUNNING && was.state == RUN_RUNNING && is.epoch == was.epoch && emu > WINDOW / 20;
    last = now;
    idle = pidos_idle;
    waits = waited;
    skips = skipped;
    was  = is;
    if (!fine) { calm = 2; return; }            /* the menu was open: the last value stays */

    uint64_t busy = time > rest ? time - rest : 0;
    if (emu < stood + WINDOW / 50) {            /* nearly all of it waiting for the Voodoo: says nothing */
        load = busy * 100 / time;
        return;
    }
    int      l    = busy * 100 / (emu - stood); /* above 100: the Pi does not follow */
    load = l > 999 ? 999 : l;
    if (!pidos_turbo || !cpu_s) return;

    uint32_t rated = cpu_f->cpus[cpu_effective].rspeed;
    double   top   = pidos_turbo == 1 ? rated : HIGHEST, hz = cpu_s->rspeed, want = hz * (pidos_turbo == 2 ? 120 : 95) / (l < 5 ? 5 : l);
    if (pidos_turbo == 2) {                     /* pidos_slice() takes care of what is too much */
        if (l > 105 && l < 140) return;
        if (want > hz * 2) want = hz * 2;
        if (want < hz / 3) want = hz / 3;
    } else
    if (l > 100) {                              /* too much: down at once */
        calm = 4;
        if (want < hz / 3) want = hz / 3;
    } else if (l < 91) {                        /* room: up, step by step */
        if (calm) { calm--; return; }
        if (want > hz * 1.5) want = hz * 1.5;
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

/* ---------------- for the log ---------------- */

/* the names of the programs in the PC's memory, from DOS' list of memory blocks */
static void
programs(char *out, size_t max)
{
    out[0] = 0;
    if (!ram || mem_size < 640) return;
    for (uint32_t first = 0x50; first < 0x1000; first++) {
        uint32_t seg = first;
        int      n   = 0;
        while (seg < 0xA000 && ram[seg * 16] == 'M' && n < 500) { seg += 1 + (ram[seg * 16 + 3] | ram[seg * 16 + 4] << 8); n++; }
        if (n < 4 || seg >= 0xA000 || ram[seg * 16] != 'Z') continue;
        for (seg = first; seg < 0xA000; ) {
            const uint8_t *m = ram + seg * 16;
            if ((uint32_t) (m[1] | m[2] << 8) == seg + 1 && m[16] == 0xCD && m[17] == 0x20) {      /* a program owns itself */
                char   name[10];
                size_t l = 0, have = strlen(out);
                while (l < 8 && m[8 + l] > 32 && m[8 + l] < 127) { name[l] = m[8 + l]; l++; }
                name[l] = 0;
                if (l && have + l + 2 < max) snprintf(out + have, max - have, "%s%s", have ? " " : "", name);
            }
            if (*m != 'M') return;
            seg += 1 + (m[3] | m[4] << 8);
        }
        return;
    }
}

/* by core 0 every few seconds: how it has run since the last time */
void
pidos_core_perf(char *out, size_t max)
{
    extern int      pidos_voodoo_stats(uint32_t *frames, uint32_t *tris, uint64_t *pixels, uint32_t *busy);
    extern uint32_t pidos_compiled;
    static uint64_t last, idle, pixels, passed;
    static uint32_t compiled, frames, tris, busy[2];
    uint64_t        now = pidos_micros(), us = now - last, px = 0;
    uint32_t        f = 0, t = 0, b[2] = { 0, 0 }, c = pidos_compiled;
    uint64_t        i = pidos_idle;
    uint64_t        p = waited;
    char            dos[64];
    int             n, card = pidos_voodoo_stats(&f, &t, &px, b);

    if (!us) us = 1;
    if (f < frames) { frames = tris = busy[0] = busy[1] = 0; pixels = 0; }         /* a new card after a reset */
    programs(dos, sizeof dos);
    n = snprintf(out, max, "PC %d %%, Pi %d %%, %d MHz, Turbo %d, idle %d %%, compiled %u/s", runctl_speed(), pidos_core_load(), pidos_core_mhz(), pidos_turbo,
                 (int) ((i - idle) * 100 / us), (unsigned) ((uint64_t) (c - compiled) * 1000000 / us));
    if (card && n < (int) max)
        n += snprintf(out + n, max - n, "; Voodoo %u.%u pictures/s, %u triangles/s, %u.%u Mpixel/s, painters %u+%u %%, PC waits %d %%",
                      (unsigned) ((uint64_t) (f - frames) * 1000000 / us), (unsigned) ((uint64_t) (f - frames) * 10000000 / us % 10),
                      (unsigned) ((uint64_t) (t - tris) * 500000 / us),                   /* each painter counts them */
                      (unsigned) ((uint32_t) (px - pixels) / us), (unsigned) ((uint64_t) (uint32_t) (px - pixels) * 10 / us % 10),
                      (unsigned) ((uint64_t) (b[0] - busy[0]) * 100 / us), (unsigned) ((uint64_t) (b[1] - busy[1]) * 100 / us),
                      (int) ((p - passed) * 100 / us));
    if (n < (int) max) n += count_text(out + n, max - n);
#if defined(__aarch64__)
    {
        extern unsigned pidos_fast_faults, pidos_fast_patched, pidos_fast_flushes;      /* fastmem.c */
        static unsigned f, fl;

        if (n < (int) max) n += snprintf(out + n, max - n, "; window: %u faults, %u flushes, %u accesses given up", pidos_fast_faults - f, pidos_fast_flushes - fl, pidos_fast_patched);
        f = pidos_fast_faults;
        fl = pidos_fast_flushes;
    }
#endif
    if (n < (int) max) snprintf(out + n, max - n, "; DOS: %s", dos);
    last = now; idle = i; compiled = c; frames = f; tris = t; pixels = px; busy[0] = b[0]; busy[1] = b[1]; passed = p;
}
