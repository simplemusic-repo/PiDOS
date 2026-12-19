/*
 * vdbench.c -- VDBENCH.COM: shows and measures the 3dfx Voodoo of the PC
 *
 * Own code from the card's registers on, without Glide: a room with turning
 * cubes, textured with perspective and bilinear filter, shaded, with a z buffer,
 * then smoke (alpha blending) over the whole screen. "VDBENCH /T" draws a few
 * fixed pictures and waits for a key after each one, for comparing.
 * Real mode with 4 GB segments, so not with EMM386. build.sh
 */
typedef unsigned int  u32;
typedef unsigned char u8;
asm(".code16gcc\n.section .text.begin,\"ax\"\n.globl _start\n_start: jmp start16\n.text\n");

/* ---------------- DOS and BIOS ---------------- */

static void putch(char c) { asm volatile("int $0x21" : : "a"(0x0200), "d"(c) : "cc"); }
static void print(const char *s) { for (; *s; s++) { if (*s == '\n') putch('\r'); putch(*s); } }
static void number(u32 n) { char b[12]; int i = 11; b[i] = 0; do b[--i] = '0' + n % 10; while (n /= 10); print(b + i); }
static void tenths(u32 n) { number(n / 10); putch('.'); putch('0' + n % 10); }
static int key(void) { int r; asm volatile("int $0x16\n setnz %%al\n movzbl %%al, %%eax" : "=a"(r) : "a"(0x0100) : "cc"); return r; }
static int getkey(void) { int r; asm volatile("int $0x16" : "=a"(r) : "a"(0) : "cc"); return r & 0xFF; }
static u32 ticks(void) { u32 t; asm volatile("push %%fs\n xor %%ax, %%ax\n mov %%ax, %%fs\n addr32 mov %%fs:0x46C, %0\n pop %%fs" : "=r"(t) : : "eax"); return t; }
static void video(int m) { asm volatile("int $0x10" : : "a"(m) : "cc"); }

static u32 pci(int fn, int bdf, int reg, u32 v)
{
    asm volatile("int $0x1A\n jnc 1f\n mov $-1, %%ecx\n1:" : "+a"(fn), "+b"(bdf), "+c"(v) : "D"(reg) : "edx", "cc");
    return v;
}
static int find(void)
{
    int  bdf = 0;
    u32  a;
    for (int dev = 1; dev <= 2; dev++) {                        /* Voodoo Graphics, Voodoo 2 */
        asm volatile("int $0x1A\n setc %%al\n movzbl %%al, %%eax" : "=a"(a), "=b"(bdf) : "a"(0xB102), "c"(dev), "d"(0x121A), "S"(0) : "cc");
        if (!a) return bdf & 0xFFFF;
    }
    return -1;
}

/* ---------------- the card ---------------- */

static u32 base;
static void big(void)                                           /* fs reaches 4 GB */
{
    static struct { unsigned short limit; u32 at; } __attribute__((packed)) gdt;
    static u32 table[4] = { 0, 0, 0x0000FFFF, 0x00CF9200 };
    u32 ds;
    asm volatile("xor %0, %0\n mov %%ds, %w0" : "=r"(ds));
    gdt.limit = 15;
    gdt.at    = ds * 16 + (u32) table;
    asm volatile("cli\n lgdtl %0\n mov %%cr0, %%eax\n or $1, %%al\n mov %%eax, %%cr0\n jmp 1f\n1: mov $8, %%bx\n mov %%bx, %%fs\n"
                 " and $0xFE, %%al\n mov %%eax, %%cr0\n jmp 2f\n2: xor %%bx, %%bx\n mov %%bx, %%fs\n sti" : : "m"(gdt) : "eax", "ebx");
}
static inline void w(u32 reg, u32 v) { asm volatile("addr32 movl %1, %%fs:(%0)" : : "r"(base + reg), "r"(v)); }
static inline u32  r(u32 reg) { u32 v; asm volatile("addr32 movl %%fs:(%1), %0" : "=r"(v) : "r"(base + reg)); return v; }
static inline void wf(u32 reg, float f) { union { float f; u32 i; } u; u.f = f; w(reg, u.i); }
static void idle(void) { for (int n = 0; n < 3; n++) while (r(0) & 0x380) ; }

static int start(void)
{
    int bdf = find();
    if (bdf < 0) return 0;
    base = pci(0xB10A, bdf, 0x10, 0) & 0xFFFFFFF0;
    pci(0xB10B, bdf, 4, 2);                                     /* memory on */
    pci(0xB10D, bdf, 0x40, 3);                                  /* the init registers can be written */
    w(0x214, r(0x214) | 0x100);                                 /* video off */
    w(0x22C, 0x0600 | 0x50); w(0x22C, 0x0400);                  /* DAC: 16 bits, pixel clock 25.3 MHz */
    w(0x22C, 0x0500 | 104); w(0x22C, 0x0500 | 2 << 5 | 13);
    w(0x208, 33 << 16 | 46);
    w(0x20C, 480 << 16 | 639);
    w(0x220, 703 << 16 | 95);
    w(0x224, 523 << 16 | 2);
    w(0x218, 0x80000040 | 150 << 11);                           /* 640 x 480 x 2 bytes per buffer */
    w(0x214, 0x00201002 | 10 << 4);
    for (u32 i = 0; i < 33; i++) { u32 v = i * 8 > 255 ? 255 : i * 8; w(0x228, i << 24 | v << 16 | v << 8 | v); }
    w(0x210, 0x411 | 2);
    w(0x210, 0x411);                                            /* the monitor shows the Voodoo */
    w(0x118, 640); w(0x11C, 480);
    return 1;
}
static void stop(void) { idle(); w(0x210, 0x410); }

/* ---------------- drawing ---------------- */

typedef struct { float x, y, p[8]; } vertex;                    /* p: r g b z a s/w t/w 1/w */
static const unsigned short start_reg = 0xA0;

static void triangle(const vertex *a, const vertex *b, const vertex *c)
{
    const vertex *t;
    if (b->y < a->y) { t = a; a = b; b = t; }
    if (c->y < a->y) { t = a; a = c; c = t; }
    if (c->y < b->y) { t = b; b = c; c = t; }
    float bx = b->x - a->x, by = b->y - a->y, cx = c->x - a->x, cy = c->y - a->y, area = bx * cy - cx * by;
    if (area > -0.5f && area < 0.5f) return;
    float f = 1.0f / area;
    wf(0x88, a->x); wf(0x8C, a->y); wf(0x90, b->x); wf(0x94, b->y); wf(0x98, c->x); wf(0x9C, c->y);
    for (int i = 0; i < 8; i++) wf(start_reg + i * 4, a->p[i]);
    for (int i = 0; i < 8; i++) wf(0xC0 + i * 4, ((b->p[i] - a->p[i]) * cy - (c->p[i] - a->p[i]) * by) * f);
    for (int i = 0; i < 8; i++) wf(0xE0 + i * 4, ((c->p[i] - a->p[i]) * bx - (b->p[i] - a->p[i]) * cx) * f);
    wf(0x100, area);
}

static void sincos(float a, float *s, float *c) { asm("fsincos" : "=t"(*c), "=u"(*s) : "0"(a)); }
static void clear(void) { w(0x130, 0xFFFF); w(0x148, 0x101828); w(0x124, 0); }

#define CLIP 1
#define Z_LESS (1 << 4 | 1 << 5)
#define WRITE (1 << 9 | 1 << 10)
#define BACK 0x4000
static void mode(int blend)
{
    w(0x104, 1 | 1 << 10 | 1 << 13 | 2 << 2 | 1 << 19 | 1 << 22 | 1 << 26 | 1 << 27);     /* texture x colour */
    w(0x108, 0);
    w(0x10C, blend ? 1 << 4 | 1 << 8 | 5 << 12 : 0);                                    /* source alpha, 1 - source alpha */
    w(0x110, CLIP | Z_LESS | 1 << 8 | BACK | (blend ? 1 << 9 : WRITE));
    w(0x300, 1 | 1 << 1 | 1 << 2 | 10 << 8 | 0x00241000);
    w(0x304, 0);
    w(0x30C, 0);
    w(0x148, 0x60000000);
}
static void texture(void)
{
    mode(0);
    for (u32 y = 0; y < 256; y++)
        for (u32 x = 0; x < 256; x += 2) {
            u32 v = 0;
            for (u32 i = 0; i < 2; i++) {
                u32 m = x + i, n = (m ^ y) & 255, edge = (m & 63) < 3 || (y & 63) < 3;
                u32 c = edge ? 0x2104 : ((m >> 6 ^ y >> 6) & 1) ? (16 + (n >> 4)) << 11 | (30 + (n >> 3)) << 5 | 8 : 4 << 11 | (20 + (n >> 3)) << 5 | (16 + (n >> 4));
                v |= (c & 0xFFFF) << i * 16;
            }
            w(0x800000 + y * 512 + x * 2, v);
        }
}

static float ca, sa, cb, sb;
static void put(vertex *v, float x, float y, float z, float px, float py, float pz, float s, float t, int light, int turn)
{
    float u, k;
    if (turn) { u = x * ca + z * sa; z = z * ca - x * sa; x = u; u = y * cb - z * sb; z = y * sb + z * cb; y = u; }
    x += px; y += py; z += pz;
    k       = 1.0f / z;
    v->x    = 320.0f + x * 420.0f * k;
    v->y    = 240.0f + y * 420.0f * k;
    v->p[0] = v->p[1] = v->p[2] = light;
    v->p[3] = 65000.0f - 60000.0f * k;
    v->p[4] = 96;
    v->p[5] = s * k; v->p[6] = t * k; v->p[7] = k;
}
static void quad(vertex *v)
{
    float o = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y);
    if (o <= 0) return;                                         /* seen from behind */
    triangle(&v[0], &v[1], &v[2]);
    triangle(&v[0], &v[2], &v[3]);
}
static const signed char corner[6][4][3] = {
    { { -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 } }, { { 1, -1, 1 }, { -1, -1, 1 }, { -1, 1, 1 }, { 1, 1, 1 } },
    { { 1, -1, -1 }, { 1, -1, 1 }, { 1, 1, 1 }, { 1, 1, -1 } },     { { -1, -1, 1 }, { -1, -1, -1 }, { -1, 1, -1 }, { -1, 1, 1 } },
    { { -1, -1, 1 }, { 1, -1, 1 }, { 1, -1, -1 }, { -1, -1, -1 } }, { { -1, 1, -1 }, { 1, 1, -1 }, { 1, 1, 1 }, { -1, 1, 1 } } };
static const unsigned char light[6] = { 255, 120, 190, 150, 220, 90 };

static void picture(int f, int smoke)
{
    vertex v[4];
    float  r1 = f * 0.02f;
    static const float uv[4][2] = { { 0, 0 }, { 256, 0 }, { 256, 256 }, { 0, 256 } };

    big();                                                      /* the BIOS may have taken it back */
    mode(0);                                                    /* clearing uses its write masks */
    clear();
    w(0x148, 0x60000000);
    for (int side = 0; side < 2; side++) {                      /* floor and ceiling, then the walls */
        float h = side ? -3.0f : 3.0f, m = f * 2 & 255;
        for (int i = 0; i < 8; i++) {
            float z0 = 1.2f + i * 1.6f, z1 = z0 + 1.6f, t0 = z0 * 64 + m, t1 = z1 * 64 + m;
            int   l0 = 250 - i * 28, l1 = l0 - 28;
            put(&v[0], -5, h, z1, 0, 0, 0, 0, t1, l1, 0); put(&v[1], 5, h, z1, 0, 0, 0, 640, t1, l1, 0);
            put(&v[2], 5, h, z0, 0, 0, 0, 640, t0, l0, 0); put(&v[3], -5, h, z0, 0, 0, 0, 0, t0, l0, 0);
            if (side) { vertex x = v[0]; v[0] = v[1]; v[1] = x; x = v[2]; v[2] = v[3]; v[3] = x; }
            quad(v);
            h = -h;
            put(&v[0], h / 3 * 5, -3, side ? z0 : z1, 0, 0, 0, side ? t0 : t1, 0, side ? l0 : l1, 0);
            put(&v[1], h / 3 * 5, -3, side ? z1 : z0, 0, 0, 0, side ? t1 : t0, 0, side ? l1 : l0, 0);
            put(&v[2], h / 3 * 5, 3, side ? z1 : z0, 0, 0, 0, side ? t1 : t0, 384, side ? l1 : l0, 0);
            put(&v[3], h / 3 * 5, 3, side ? z0 : z1, 0, 0, 0, side ? t0 : t1, 384, side ? l0 : l1, 0);
            if ((v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y) < 0) { vertex x = v[0]; v[0] = v[1]; v[1] = x; x = v[2]; v[2] = v[3]; v[3] = x; }
            quad(v);
            h = -h;
        }
    }
    for (int c = 0; c < 24; c++) {
        float s, t;
        sincos(r1 + c * 0.7f, &sa, &ca);
        sincos(r1 * 1.3f + c, &sb, &cb);
        sincos(r1 * 0.5f + c * 0.2618f, &s, &t);
        for (int q = 0; q < 6; q++) {
            for (int i = 0; i < 4; i++)
                put(&v[i], corner[q][i][0] * 0.42f, corner[q][i][1] * 0.42f, corner[q][i][2] * 0.42f, s * 3.1f, t * 1.9f, 4.2f + (c & 3) * 1.1f, uv[i][0], uv[i][1], light[q], 1);
            quad(v);
        }
    }
    if (smoke) {
        mode(1);
        for (int i = 0; i < 3; i++) {
            float m = f * (i + 1) & 255, z = 1.6f - i * 0.1f;
            put(&v[0], -2, -2, z, 0, 0, 0, m, 0, 120, 0); put(&v[1], 2, -2, z, 0, 0, 0, m + 256, 0, 250, 0);
            put(&v[2], 2, 2, z, 0, 0, 0, m + 256, 256, 120, 0); put(&v[3], -2, 2, z, 0, 0, 0, m, 256, 250, 0);
            quad(v);
        }
    }
}

static u32 run(int smoke, int seconds)                          /* tenths of pictures per second */
{
    u32 t = ticks(), t0, n = 0, d;
    while (ticks() == t) ;
    t0 = ticks();
    do {
        picture(n++, smoke);
        w(0x128, 0);                                            /* without waiting for the monitor */
        while ((r(0) >> 28) > 2) ;                              /* not more than two pictures ahead */
        d = ticks() - t0;
    } while (d < (u32) seconds * 182 / 10 && !key());
    idle();
    d = ticks() - t0;
    return d ? n * 1820 / (d * 10) : 0;
}

void start16(void) __attribute__((noreturn, section(".text.start16")));
void start16(void)
{
    const volatile u8 *arg = (const volatile u8 *) 0x81;
    u32 msw, a, b;
    int test = 0;

    for (int i = 0; i < 20 && arg[i] != 13; i++) if ((arg[i] | 32) == 't') test = 1;
    asm volatile("fninit");
    asm volatile("smsw %%ax\n movzwl %%ax, %%eax" : "=a"(msw));
    print("VDBENCH: 3dfx Voodoo\n");
    if (msw & 1) print("Bitte ohne EMM386 starten (Startmenue: 1).\nPlease start without EMM386.\n");
    else {
        big();
        if (!start()) print("Keine Voodoo gefunden. Menue, Bild, Voodoo: An.\nNo Voodoo found.\n");
        else {
            texture();
            if (test) for (int i = 0; i < 4; i++) { picture(i * 37 + 5, i & 1); w(0x128, 1); idle(); getkey(); }
            else {
                a = run(0, 10);
                b = key() ? 0 : run(1, 10);
            }
            stop();
            video(3);
            if (!test) {
                print("VDBENCH: 3dfx Voodoo, 640 x 480\n\nRaum und Wuerfel: "); tenths(a); print(" Bilder/s\nMit Rauch:        "); tenths(b); print(" Bilder/s\n");
                while (key()) getkey();
            }
        }
    }
    asm volatile("int $0x21" : : "a"(0x4C00));
    for (;;) ;
}
