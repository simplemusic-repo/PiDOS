/*
 * lines.c -- paints the lines of the video card on another core
 *
 * svga_poll() on the PC's core still counts the lines and keeps all registers,
 * only the pixels are made here. Every line goes into a queue with what changes
 * from line to line; the registers the painters read go along as a copy when
 * they differ from those of the line before, and the palette as well. So a
 * change in the middle of the picture shows at its own line, as before.
 * What needs the card itself (hardware cursor, overlays, painters of single
 * cards, sleeping monitors) is painted at once, after the queue is empty.
 * When the PC has to wait for the queue it paints along instead of waiting.
 */
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <86box/86box.h>
#include <86box/device.h>
#include <86box/mem.h>
#include <86box/plat_unused.h>
#include <86box/thread.h>
#include <86box/timer.h>
#include <86box/video.h>
#include <86box/vid_svga.h>
#include <86box/vid_svga_render.h>
#include "lines.h"

#define LINES   1024            /* powers of two */
#define STATES  8
#define COLOURS 4
#define WAKE    16              /* lines until the painter is woken */

/* what a painter reads and the registers rarely change (vid_svga_render.c) */
#define FIELDS(X) X(render) X(remap_func) X(vram) X(changedvram) X(monitor) X(conv_16to32)                 \
    X(vram_display_mask) X(vram_mask) X(charseta) X(charsetb) X(cursoraddr) X(overscan_color)              \
    X(hdisp) X(left_overscan) X(packed_4bpp) X(ati_4color) X(cursoron) X(force_old_addr) X(remap_required) \
    X(lut_map) X(packed_chain4) X(force_dword_mode) X(disable_blink) X(force_shifter_bypass)               \
    X(crtc[0x14]) X(crtc[0x17]) X(gdcreg[5]) X(seqregs[1]) X(attrregs[0x10]) X(attrregs[0x14])             \
    X(plane_mask) X(dac_mask) X(fb_only) X(ibm_vga) X(scrblank)

#define SIZE(f) + sizeof(((svga_t *) 0)->f)
typedef struct { _Alignas(8) uint8_t b[(0 FIELDS(SIZE) SIZE(egapal) + 7) & ~7]; } regs_t;

typedef struct {
    uint32_t memaddr;
    int16_t  displine, y_add, x_add, offset;
    uint8_t  scanline, scrollcache, half_pixel, fullchange, cursorvisible, blink, state, colours;
} line_t;

static line_t           line[LINES];
static regs_t          state[STATES];
static uint32_t         colours[COLOURS][512];
static uint32_t         state_last[STATES], colours_last[COLOURS];     /* the last line that uses it + 1 */
static _Atomic uint32_t head, tail;     /* lines put in, lines painted */
static atomic_flag      painting = ATOMIC_FLAG_INIT;
static _Atomic int      asleep;
static event_t         *wake;
static thread_t        *painter;
static svga_t          *owner;
static unsigned         cur_state, cur_colours;

static svga_t   card;                   /* the painter's copy of the card */
static int      card_state = -1;
static uint32_t card_colours;
static uint32_t colours_count[COLOURS], colours_all;    /* a number for every palette there was */

int pidos_lines_colours;                /* the palette was changed */
int pidos_lines_off;                    /* for tests */

static void
paint(uint32_t n)
{
    const line_t *l = &line[n & (LINES - 1)];

    if (card_state != l->state) {
        const uint8_t *b = state[l->state].b;
#define GET(f) memcpy(&card.f, b, sizeof card.f); b += sizeof card.f;
        FIELDS(GET) GET(egapal)
        card_state = l->state;
    }
    if (card_colours != colours_count[l->colours]) {
        memcpy(card.pallook, colours[l->colours], sizeof card.pallook);
        card_colours = colours_count[l->colours];
    }
    card.map8               = card.pallook;
    card.memaddr            = l->memaddr;
    card.displine           = l->displine;
    card.y_add              = l->y_add;
    card.x_add              = l->x_add;
    card.render_line_offset = l->offset;
    card.scanline           = l->scanline;
    card.scrollcache        = l->scrollcache;
    card.half_pixel         = l->half_pixel;
    card.fullchange         = l->fullchange;
    card.cursorvisible      = l->cursorvisible;
    card.blink              = l->blink;

    if (card.scrblank)
        svga_render_blank(&card);
    else
        card.render(&card);
    card.x_add = card.left_overscan;
    svga_render_overscan_left(&card);
    svga_render_overscan_right(&card);
}

/* up to max lines; 0 if there was nothing to do or another core is at it */
static int
paint_some(int max)
{
    int n = 0;

    if (atomic_flag_test_and_set_explicit(&painting, memory_order_acquire))
        return 0;
    uint32_t t = atomic_load_explicit(&tail, memory_order_relaxed);
    while (n < max && t != atomic_load_explicit(&head, memory_order_acquire)) {
        paint(t++);
        n++;
        atomic_store_explicit(&tail, t, memory_order_release);
    }
    atomic_flag_clear_explicit(&painting, memory_order_release);
    return n;
}

static void
paint_thread(UNUSED(void *priv))
{
    for (;;) {
        while (paint_some(8))
            ;
        thread_reset_event(wake);
        atomic_store(&asleep, 1);
        if (atomic_load(&tail) == atomic_load(&head))
            thread_wait_event(wake, -1);
        atomic_store(&asleep, 0);
    }
}

static void
wait_for(uint32_t t)
{
    while ((int32_t) (atomic_load_explicit(&tail, memory_order_acquire) - t) < 0)
        paint_some(8);
}

void
pidos_lines_finish(void)
{
    wait_for(atomic_load_explicit(&head, memory_order_relaxed));
}

/* the card goes away or another one takes over */
void
pidos_lines_forget(svga_t *svga)
{
    pidos_lines_finish();
    if (owner == svga)
        owner = NULL;
}

static int
known(void (*f)(svga_t *))
{
    static void (*const t[])(svga_t *) = {
        svga_render_text_40, svga_render_text_80, svga_render_2bpp_lowres, svga_render_2bpp_highres,
        svga_render_4bpp_lowres, svga_render_4bpp_highres, svga_render_8bpp_lowres, svga_render_8bpp_highres,
        svga_render_8bpp_clone_lowres, svga_render_8bpp_clone_highres, svga_render_8bpp_tseng_lowres, svga_render_8bpp_tseng_highres,
        svga_render_15bpp_lowres, svga_render_15bpp_highres, svga_render_16bpp_lowres, svga_render_16bpp_highres,
        svga_render_24bpp_lowres, svga_render_24bpp_highres, svga_render_32bpp_lowres, svga_render_32bpp_highres,
        svga_render_2bpp_s3_lowres, svga_render_2bpp_s3_highres, svga_render_4bpp_tseng_highres
    };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
        if (t[i] == f) return 1;
    return 0;
}

#ifdef LINES_CHECK               /* every line twice, here and there; tells which ones differ */
static uint32_t check_was[2048], check_new[2048];
static uint32_t *check_line;
static int       check_kind;
int              pidos_lines_checked, pidos_lines_wrong;
static void
check_before(svga_t *svga)
{
    static char said[32];
    if (check_line) {
        static int seen[33];
        seen[check_kind & 31]++;
        if (!(++pidos_lines_checked % 500000)) { printf("lines checked:"); for (int i = 0; i < 33; i++) if (seen[i]) printf(" kind %d: %d", i, seen[i]); printf("\n"); }
        if (memcmp(check_line, check_new, sizeof check_new)) {
            pidos_lines_wrong++;
            if (said[check_kind & 31]++ < 3) { int x = 0; while (check_line[x] == check_new[x]) x++; printf("LINE DIFFERS kind %d x %d: %x there, %x here; y %d mem %x full %d hdisp %d half %d scroll %d x_add %d pal0 %x/%x pal15 %x/%x\n", check_kind, x, check_new[x], check_line[x], (int) (card.displine), line[(atomic_load(&head) - 1) & (LINES - 1)].memaddr, card.fullchange, card.hdisp, card.half_pixel, card.scrollcache, card.x_add, card.pallook[0], svga->pallook[0], card.pallook[15], svga->pallook[15]); for (int i = 8; i < 24; i++) printf("%x/%x ", check_new[i], check_line[i]); printf("\n"); }
        }
        if (check_line[100] == 0x12345678) memcpy(check_line, check_was, sizeof check_was);
        check_line = NULL;
    }
    int y = svga->displine + svga->y_add;
    if (y < 0 || y >= 2048) return;
    check_line = svga->monitor->target_buffer->line[y];
    memcpy(check_was, check_line, sizeof check_was);
    for (int i = 0; i < 2048; i++) check_line[i] = 0x12345678;
}
#endif

extern uint32_t svga_conv_16to32(svga_t *svga, uint16_t color, uint8_t bpp);
extern bool     svga_render_is_vga_remap(const svga_t *svga);

/* 1: the line is in the queue. 0: the caller paints it, everything before is done */
int
pidos_lines_put(svga_t *svga)
{
    static void (*good)(svga_t *);
    static uint32_t (*good_remap)(svga_t *, uint32_t);
    uint32_t h = atomic_load_explicit(&head, memory_order_relaxed);

#ifdef LINES_CHECK
    check_before(svga);
#endif
    if (svga->hwcursor_on || svga->dac_hwcursor_on || svga->overlay_on || svga->override || svga->render_override
        || svga->plasma || svga->map8 != svga->pallook || svga->conv_16to32 != svga_conv_16to32 || !(svga->crtc[0x17] & 0x80) || pidos_lines_off)
        goto at_once;
    if (svga->render != good) {
        if (!known(svga->render)) goto at_once;
        good = svga->render;
    }
    if (svga->remap_func != good_remap) {
        if (!svga_render_is_vga_remap(svga)) goto at_once;
        good_remap = svga->remap_func;
    }
    if (owner != svga) {
        pidos_lines_finish();
        if (!painter) {
            wake    = thread_create_event();
            painter = thread_create_named(paint_thread, NULL, "svga_lines");
        }
        owner = svga;
        for (int i = 0; i < STATES; i++) state_last[i] = h;
        for (int i = 0; i < COLOURS; i++) colours_last[i] = h;
        cur_state = cur_colours = 0;
        card_state = -1;                /* the painter has nothing to do here */
        memset(&state[0], 0xff, sizeof state[0]);
        memcpy(colours[0], svga->pallook, sizeof colours[0]);
        colours_count[0] = ++colours_all;
    }

    regs_t  s;
    uint8_t *b = s.b;
    memset(&s.b[sizeof s.b - 8], 0, 8);
#define PUT(f) memcpy(b, &svga->f, sizeof svga->f); b += sizeof svga->f;
    FIELDS(PUT) PUT(egapal)
    if (memcmp(&s, &state[cur_state], sizeof s)) {
        cur_state = (cur_state + 1) % STATES;
        wait_for(state_last[cur_state]);
        state[cur_state] = s;
    }
    /* a change of the palette sets fullchange or pidos_lines_colours; a look at the first line finds the rest */
    if ((svga->fullchange || pidos_lines_colours || svga->firstline == svga->displine) && memcmp(colours[cur_colours], svga->pallook, sizeof svga->pallook)) {
        cur_colours = (cur_colours + 1) % COLOURS;
        wait_for(colours_last[cur_colours]);
        memcpy(colours[cur_colours], svga->pallook, sizeof svga->pallook);
        colours_count[cur_colours] = ++colours_all;
    }
    pidos_lines_colours = 0;
    if (h - atomic_load_explicit(&tail, memory_order_acquire) >= LINES)
        wait_for(h + 1 - LINES);

    line[h & (LINES - 1)] = (line_t) {
        .memaddr = svga->memaddr, .displine = svga->displine, .y_add = svga->y_add, .x_add = svga->x_add,
        .offset = svga->render_line_offset, .scanline = svga->scanline, .scrollcache = svga->scrollcache,
        .half_pixel = svga->half_pixel, .fullchange = !!svga->fullchange, .cursorvisible = !!svga->cursorvisible,
        .blink = svga->blink, .state = cur_state, .colours = cur_colours
    };
    state_last[cur_state] = colours_last[cur_colours] = h + 1;
    atomic_store(&head, h + 1);
    if (!((h + 1) & (WAKE - 1)) && atomic_load_explicit(&asleep, memory_order_relaxed))
        thread_set_event(wake);
#ifdef LINES_CHECK
    pidos_lines_finish();
    if (check_line) {
        memcpy(check_new, check_line, sizeof check_new);
        for (int i = 0; i < 2048; i++) check_line[i] = 0x12345678;
        check_kind = svga->render == svga_render_text_80 ? 1 : svga->render == svga_render_text_40 ? 2 : svga->bpp > 31 ? 31 : svga->bpp;
    }
    return 0;
#endif
    return 1;

at_once:
#ifdef LINES_CHECK
    if (check_line) { memcpy(check_line, check_was, sizeof check_was); check_line = NULL; }
#endif
    pidos_lines_finish();
    pidos_lines_colours = 1;            /* the queue missed what happened meanwhile */
    return 0;
}
