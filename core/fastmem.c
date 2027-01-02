/* fastmem.c -- the PC's memory by the processor's own page tables (ARM64)

   Compiled code reaches the PC's linear address a at FAST_BASE + a, with one
   instruction. That window of 4 GB shows what readlookup2[] and writelookup2[]
   hold at the moment, page by page. Whatever is not in them (a page not asked for
   yet, a device, a page with compiled code in it) is not mapped, and the access
   faults. Every access has a slow way behind its block, the one it took before
   there was a window; the fault goes on there. An access that keeps faulting on
   pages that don't come in is a device's: it becomes a branch to its slow way. */
#if defined(__aarch64__)
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <86box/86box.h>
#include "cpu.h"
#include <86box/mem.h>
#include "codegen_public.h"
#include "codegen.h"
#include "codegen_allocator.h"
#include "pidos.h"

int        pidos_fast;                  /* the window is there */
extern int pidos_fast_off;              /* it is not to be */

extern uint8_t *codegen_allocator_base(void);

static uint8_t  *code;                  /* the compiled code, and for every instruction */
static uint32_t *slow_way[(size_t) MEM_BLOCK_NR * MEM_BLOCK_SIZE / (1 << 20) + 1];
                                        /* of it: its slow way, and how often it failed;
                                           in pieces for 1 MB of code, made when needed */
#define WAY(i)    slow_way[(i) >> 18][(i) & 0x3ffff]
#define WAY_BITS  26
#define WAY_MASK  ((1u << WAY_BITS) - 1)
#define BAD_MAX   3

static uint32_t changes;                /* pages taken away so far */
static struct { uint32_t i, insn, page, changes; int write, set; } last;
unsigned pidos_fast_faults, pidos_fast_patched, pidos_fast_flushes;

/* ---------------- the pages ---------------- */

#if defined(__linux__)                  /* tests: a file in memory, seen twice */
#define _GNU_SOURCE
#include <sys/mman.h>
#include <signal.h>
#include <ucontext.h>
extern int    pidos_memfd(const void *p, uint64_t *offset);
#define WINDOW ((uint8_t *) 0x7000000000ull)
static uint64_t pte[1 << 20];
static int  table_init(void) { return mmap(WINDOW, 1ull << 32, PROT_NONE, MAP_ANON | MAP_PRIVATE | MAP_NORESERVE | MAP_FIXED, -1, 0) == WINDOW; }
static int  batch;
static uint64_t
entry(uintptr_t host, int write)
{
    uint64_t o;
    return host && pidos_memfd((void *) host, &o) >= 0 ? host | 1 | (write ? 2 : 0) : 0;
}
static void
set_entry(uint32_t page, uint64_t e)
{
    uint64_t o = 0;
    pte[page] = e;
    if (e) {
        int fd = pidos_memfd((void *) (uintptr_t) (e & ~4095ull), &o);
        mmap(WINDOW + ((uint64_t) page << 12), 4096, PROT_READ | (e & 2 ? PROT_WRITE : 0), MAP_SHARED | MAP_FIXED, fd, o);
    } else
        mmap(WINDOW + ((uint64_t) page << 12), 4096, PROT_NONE, MAP_ANON | MAP_PRIVATE | MAP_NORESERVE | MAP_FIXED, -1, 0);
}
static void sync_table(void) { }
static void sync_code(void *p) { __builtin___clear_cache(p, (char *) p + 4); }
static int  may_write(uint64_t e) { return (e & 2) != 0; }

#else                                   /* the Pi: TTBR1 of this core, pages of 4 KB */
int             pidos_fast_off;         /* for tests */
int             pidos_fast_plain;       /* kernel/guard5.cpp: take no chances with the TLB */
static uint64_t pte[1 << 20] __attribute__((aligned(4096)));
static uint64_t level2[2048] __attribute__((aligned(4096)));
static uint64_t level1[512] __attribute__((aligned(4096)));
static uint32_t gone[1024];
static int      gone_n, batch, came;
static uint64_t tcr_set;
static int
this_core(void)                         /* its number: in the second byte on newer cores (Pi 5), bit 24 says so */
{
    uint64_t mpidr;

    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(mpidr));
    return (mpidr >> (mpidr & 1 << 24 ? 8 : 0)) & 0xff;
}
static int      pc_core = -1;          /* the only core that walks these tables (TCR.EPD1 on the others) */

#define PTE_BASE (3ull | 0ull << 2 /* write-back */ | 3ull << 8 /* inner shareable */ | 1ull << 10 /* used */ \
                  | 1ull << 11 /* not global */ | 3ull << 53 /* no code */)
static int
table_init(void)
{
    uint64_t tcr;

    for (int i = 0; i < 2048; i++) level2[i] = (uintptr_t) &pte[i * 512] | 3;
    for (int i = 0; i < 4; i++) level1[i] = (uintptr_t) &level2[i * 512] | 3;
    __asm__ volatile("dsb ish\n\tmrs %0, tcr_el1" : "=r"(tcr));
    tcr &= ~(0xffull << 24 | 0x3full << 16 | 1ull << 23);
    tcr |= 2ull << 30 | 3ull << 28 | 1ull << 26 | 1ull << 24 | 32ull << 16;     /* 4 KB, shareable, write-back, 4 GB */
    tcr_set = tcr;                      /* pidos_fast_core() on the core of the PC */
    return 1;
}
static uint64_t entry(uintptr_t host, int write) { return host && !(host & 4095) ? PTE_BASE | host | (write ? 0 : 2ull << 6) : 0; }
static void
sync_table(void)
{
    if (batch) return;
    if (gone_n) {
        __asm__ volatile("dsb ishst");
        if (this_core() != pc_core) {             /* a device's thread: the PC's core has to hear it */
            for (int i = 0; i < gone_n; i++)
                __asm__ volatile("tlbi vaae1is, %0" : : "r"((0xFFFFFFFF00000000ull >> 12 & 0xFFFFFFFFFFFull) | gone[i]));
            __asm__ volatile("dsb ish\n\tisb");
        } else {
            /* only this core has them; many at once: all pages of the window,
               which alone are not global (the kernel's stay) */
            if (pidos_fast_plain)
                __asm__ volatile("tlbi vmalle1");
            else if (gone_n > 4)
                __asm__ volatile("tlbi aside1, xzr");
            else
                for (int i = 0; i < gone_n; i++)
                    __asm__ volatile("tlbi vaae1, %0" : : "r"((0xFFFFFFFF00000000ull >> 12 & 0xFFFFFFFFFFFull) | gone[i]));
            __asm__ volatile("dsb nsh\n\tisb");
        }
    } else if (came)
        __asm__ volatile("dsb ishst\n\tisb");
    gone_n = came = 0;
}
static void
set_entry(uint32_t page, uint64_t e)
{
    if (pte[page]) {
        if (gone_n == 1024) { int b = batch; batch = 0; sync_table(); batch = b; }
        gone[gone_n++] = page;
    } else
        came = 1;
    *(volatile uint64_t *) &pte[page] = e;
}
static void
sync_code(void *p)
{
    __asm__ volatile("dc cvau, %0\n\tdsb ish\n\tic ivau, %0\n\tdsb ish\n\tisb" : : "r"(p));
}
static int may_write(uint64_t e) { return e && !(e & 2ull << 6); }
#endif

/* A page that may be written: does reading it find the same memory? What is not
   in the PC's RAM is a frame buffer (svga_direct_page()) and can be read. */
static int
reads_the_same(uintptr_t host)
{
    uintptr_t a = host - (uintptr_t) ram;

    return a >= mem_ram_size()
           || (_mem_exec[a >> MEM_GRANULARITY_BITS] && _mem_exec[a >> MEM_GRANULARITY_BITS] + (a & MEM_GRANULARITY_MASK) == (uint8_t *) host);
}

/* A flush may come from a device thread (mem.c) */
static volatile int lock;
static void take(void) { while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE)) ; }
static void drop(void) { __atomic_store_n(&lock, 0, __ATOMIC_RELEASE); }

/* readlookup2[page] or writelookup2[page] changed */
static void map(uint32_t page);
void
pidos_map(uint32_t page)
{
    if (!pidos_fast) return;
    take();
    map(page);
    drop();
}

static void
map(uint32_t page)
{
    uint64_t  e = 0;
    uintptr_t v, r, w;

    page &= 0xfffff;
    if (page == 0xfffff) return;        /* nothing may run over the end of the window */
    v = (uintptr_t) page << 12;
    r = readlookup2[page];
    w = writelookup2[page];
    if (w != (uintptr_t) LOOKUP_INV && (w == r || (r == (uintptr_t) LOOKUP_INV && reads_the_same(w + v))))
        e = entry(w + v, 1);
    else if (r != (uintptr_t) LOOKUP_INV)
        e = entry(r + v, 0);
    if (e == pte[page]) return;
    if (pte[page]) {
        changes++;
        if (e && (e ^ pte[page]) & 0xfffffffff000ull) {         /* another page: first none, for everyone to see */
            int b = batch;

            set_entry(page, 0);
            batch = 0;
            sync_table();
            batch = b;
        }
    }
    set_entry(page, e);
    sync_table();
}

void pidos_map_begin(void) { __atomic_add_fetch(&batch, 1, __ATOMIC_RELAXED); }
void pidos_map_end(void)   { pidos_fast_flushes++; __atomic_sub_fetch(&batch, 1, __ATOMIC_RELAXED); if (pidos_fast) { take(); sync_table(); drop(); } }

void
pidos_map_reset(void)
{
    if (!pidos_fast) return;
    pidos_map_begin();
    take();
    for (uint32_t p = 0; p < 1 << 20; p++)
        if (pte[p]) set_entry(p, 0);
    drop();
    changes++;
    pidos_map_end();
}

/* ---------------- the accesses ---------------- */

/* the access at insn goes on at way when it faults */
void
pidos_fast_site(const void *insn, const void *way)
{
    uint32_t i = (uint32_t) (((const uint8_t *) insn - code) >> 2), w = (uint32_t) (((const uint8_t *) way - code) >> 2);

    if (!slow_way[i >> 18] && pidos_mem_left(1 << 20) > (80 << 20)) slow_way[i >> 18] = calloc(1 << 18, 4);
    if (slow_way[i >> 18]) WAY(i) = w;
    else *(uint32_t *) (uintptr_t) insn = 0x14000000u | ((w - i) & 0x3ffffff);      /* no memory left: always the slow way */
}

static int
there(uint32_t page, int write)
{
    return write ? may_write(pte[page]) : pte[page] != 0;
}

/* where to go on after the fault at pc, 0: it is none of ours */
uintptr_t
pidos_fast_fault(uintptr_t pc, uintptr_t address, int write)
{
    uint32_t i = (uint32_t) ((pc - (uintptr_t) code) >> 2), way;

    if (!pidos_fast || pc < (uintptr_t) code || i >= (uint32_t) MEM_BLOCK_NR * MEM_BLOCK_SIZE / 4) return 0;
    if (!slow_way[i >> 18]) return 0;
    way = WAY(i);
    if (!(way & WAY_MASK)) return 0;
    pidos_fast_faults++;
    /* did the one before bring its page in? */
    if (last.set && last.changes == changes && !there(last.page, last.write)) {
        uint32_t *insn = (uint32_t *) (code + last.i * 4ull);

        if (*insn == last.insn && (WAY(last.i) >> WAY_BITS) < BAD_MAX) {
            WAY(last.i) += 1u << WAY_BITS;
            if (WAY(last.i) >> WAY_BITS == BAD_MAX) {
                *insn = 0x14000000u | (((WAY(last.i) & WAY_MASK) - last.i) & 0x3ffffff);
                sync_code(insn);
                pidos_fast_patched++;
            }
        }
    }
    last.i       = i;
    last.insn    = *(uint32_t *) pc;
    last.page    = address >> 12 & 0xfffff;
    last.write   = write;
    last.changes = changes;
    last.set     = 1;
    return (uintptr_t) (code + (way & WAY_MASK) * 4ull);
}

#if defined(__linux__)
static void
fault(int sig, siginfo_t *si, void *x)
{
    ucontext_t *u = x;
    uintptr_t   a = (uintptr_t) si->si_addr, to = 0;
    uint32_t    insn;

    if (a >= (uintptr_t) WINDOW && a < (uintptr_t) WINDOW + (1ull << 32)) {
        insn = *(uint32_t *) u->uc_mcontext.pc;
        to = pidos_fast_fault(u->uc_mcontext.pc, a, !(insn >> 22 & 1));        /* bit 22: a load */
    }
    if (!to) { fprintf(stderr, "fault at %llx, address %lx\n", (unsigned long long) u->uc_mcontext.pc, a); fprintf(stderr, "x18 %llx\n", (unsigned long long) u->uc_mcontext.regs[18]); for (int k = -24; k < 4; k++) fprintf(stderr, "%08x\n", ((uint32_t *) u->uc_mcontext.pc)[k]); signal(sig, SIG_DFL); return; }
    u->uc_mcontext.pc = to;
}
#endif

#if !defined(__linux__)
/* exceptionstub64.S, for a data abort taken by this processor: where to go on
   after it, 0: it is none of ours */
uintptr_t
pidos_fast_abort(uintptr_t pc, uintptr_t address, uint64_t esr)
{
    if (address < 0xFFFFFFFF00000000ull) return 0;
    return pidos_fast_fault(pc, address, esr >> 6 & 1);
}

/* on the core that runs the PC */
void
pidos_fast_core(void)
{
    if (!pidos_fast) return;
    uint64_t tcr;
    pc_core = this_core();
    __asm__ volatile("mrs %0, tcr_el1" : "=r"(tcr));
    tcr_set = (tcr_set & ~0xffffull) | (tcr & 0xffff);      /* the lower half as it is: GuardOwnTable() */
    __asm__ volatile("msr ttbr1_el1, %0\n\tisb\n\tmsr tcr_el1, %1\n\tisb\n\ttlbi vmalle1\n\tdsb nsh\n\tisb" : : "r"((uintptr_t) level1), "r"(tcr_set));
}
#else
void pidos_fast_core(void) { }
#endif

#if !defined(__linux__)
/* kernel/guard5.cpp, from an exception: is there compiled code? */
__attribute__((target("general-regs-only"))) int
pidos_is_code(uintptr_t pc)
{
    return code && pc >= (uintptr_t) code && pc < (uintptr_t) code + (size_t) MEM_BLOCK_NR * MEM_BLOCK_SIZE;
}
#endif

/* by the thread of the PC, once, before anything is compiled */
void
pidos_fast_init(void)
{
    if (pidos_fast || pidos_fast_off) return;
    code = codegen_allocator_base();
    if (!table_init()) return;
#if defined(__linux__)
    struct sigaction s = { .sa_sigaction = fault, .sa_flags = SA_SIGINFO | SA_NODEFER };
    sigaction(SIGSEGV, &s, 0);
    sigaction(SIGBUS, &s, 0);
#endif
    pidos_fast = 1;
}
#else                                   /* other hosts: no window */
void pidos_fast_core(void) { }
#endif
