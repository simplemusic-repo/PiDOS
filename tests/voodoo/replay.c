/* Replays triangles (voodoo_params_t, as queued by voodoo_queue_triangle) through vid_voodoo_render.c for ARM64 under
   qemu-aarch64, with the recompiler or the interpreter, and writes a checksum for each: h FILE interp|jit OUT.
   EVERY=n takes every n-th one, BENCH=1 only draws (for counting instructions), MUT=1 changes random mode bits. Build: aarch64-linux-gnu-gcc -static -DRENDER=\"...\" */
#include <stdio.h>
#include RENDER
#include <stdio.h>
#include <sys/mman.h>
#include <time.h>
int tris; rgba8_t rgb565[0x10000];
void fatal(const char *f, ...) { puts(f); abort(); }
void pidos_rest(void) { }
void *plat_mmap(size_t n, uint8_t x, uint8_t *l) { void *p = mmap(0, n, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return p; }
void plat_munmap(void *p, size_t n) { munmap(p, n); }
uint64_t plat_timer_read(void) { return 0; }
void thread_reset_event(event_t *e) { } void thread_set_event(event_t *e) { } int thread_wait_event(event_t *e, int t) { return 0; }
void voodoo_use_texture(voodoo_t *v, voodoo_params_t *p, int t) { }
static uint64_t seed = 88172645463325252ull; static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed >> 16; }
int main(int c, char **a)
{
    static voodoo_t v; static voodoo_params_t p; FILE *f = fopen(a[1], "rb"), *o = fopen(a[3], "wb"); int n = 0, kinds = 0; static uint32_t last[600][8]; unsigned skip = getenv("EVERY") ? atoi(getenv("EVERY")) : 1; uint64_t px = 0;
    v.fb_mem = aligned_alloc(64, 8 << 20); v.fb_mask = (4 << 20) - 1; v.use_recompiler = !strcmp(a[2], "jit"); v.bilinear_enabled = 1; v.dithersub_enabled = getenv("DSUB") != 0; v.type = getenv("V2") ? VOODOO_2 : VOODOO_1; v.dual_tmus = getenv("V2") != 0; v.render_threads = 2; v.odd_even_mask = 1; v.v_disp = 480; v.set = calloc(1, sizeof(voodoo_set_t)); v.set->nr_cards = 1; v.set->voodoos[0] = &v;
    for (int i = 0; i < 0x10000; i++) { int r = i >> 11, g = i >> 5 & 63, b = i & 31; rgb565[i].r = r << 3 | r >> 2; rgb565[i].g = g << 2 | g >> 4; rgb565[i].b = b << 3 | b >> 2; rgb565[i].a = 0xff; }
    uint32_t *tx = malloc(4 * (256 * 256 * 2)); for (int i = 0; i < 256 * 256 * 2; i++) tx[i] = rnd();
    for (int t = 0; t < 2; t++) for (int i = 0; i < TEX_CACHE_MAX; i++) v.texture_cache[t][i].data = tx;
    voodoo_codegen_init(&v);
    while (fread(&p, sizeof p, 1, f) == 1) {
        if (n++ % skip) continue;
        uint32_t *w = (uint32_t *) v.fb_mem; seed = 88172645463325252ull + n * 7919ull + (getenv("SEED") ? atoi(getenv("SEED")) * 104729ull : 0); rnd(); rnd(); rnd(); if (!getenv("BENCH") || n == 1) for (int i = 0; i < (1 << 20); i += 16) { uint64_t q = (uint64_t) rnd() << 32 | rnd(); for (int j = 0; j < 16; j += 2) { *(uint64_t *) (w + i + j) = q; q = q * 6364136223846793005ull + 1442695040888963407ull; } }
        if (getenv("MUT")) for (int mm = getenv("MUTN") ? atoi(getenv("MUTN")) : 1; mm; mm--) { uint32_t m = rnd(); if (m & 1) p.alphaMode ^= 1 << (rnd() % 24); if (m & 2) p.fbzColorPath ^= 1 << (rnd() % 26); if (m & 4) p.fogMode ^= 1 << (rnd() % 6); if (m & 8) p.fbzMode ^= 1 << (rnd() % 20); if (m & 16) p.textureMode[0] ^= 1 << (rnd() % 30);
            if (m & 64) p.tLOD[0] ^= 1 << (18 + rnd() % 12); if (m & 128) p.textureMode[1] = p.textureMode[0] ^ 1 << (rnd() % 30); for (int i = 0; i < 64; i++) { p.fogTable[i].fog = rnd(); p.fogTable[i].dfog = rnd(); } p.fogColor.r = rnd(); p.zaColor = rnd(); p.color0 = rnd(); p.color1 = rnd(); p.tmu[1] = p.tmu[0]; p.tLOD[1] = p.tLOD[0]; memcpy(p.tex_w_mask[1], p.tex_w_mask[0], sizeof p.tex_w_mask[0]); memcpy(p.tex_h_mask[1], p.tex_h_mask[0], sizeof p.tex_h_mask[0]); memcpy(p.tex_lod[1], p.tex_lod[0], sizeof p.tex_lod[0]); memcpy(p.tex_shift[1], p.tex_shift[0], sizeof p.tex_shift[0]); p.fbzMode &= ~(1 << 17); }
        v.params = p; for (int e = 0; e < 2; e++) voodoo_triangle(&v, &p, e);
        if (getenv("BENCH")) { px = v.pixel_count[0] + v.pixel_count[1]; continue; }
        uint64_t h = 14695981039346656037ull; for (int i = 0; i < (1 << 19); i++) h = (h ^ ((uint64_t *) v.fb_mem)[i]) * 1099511628211ull;
        uint32_t now = v.pixel_count[0] + v.pixel_count[1]; uint32_t r[10] = { n, h, h >> 32, now - (uint32_t) px, p.fbzMode, p.fbzColorPath, p.alphaMode, p.fogMode, p.textureMode[0], p.textureMode[1] }; px = now; fwrite(r, sizeof r, 1, o);
        if (getenv("FBDUMP") && atoi(getenv("FBDUMP")) == n) { FILE *g = fopen(getenv("FBFILE"), "wb"); fwrite(v.fb_mem, 1, 4 << 20, g); fclose(g); }
    }
#ifdef __aarch64__
    if (c > 4) for (int i = 0; i < BLOCK_NUM; i++) { voodoo_arm64_data_t *d = (voodoo_arm64_data_t *) v.codegen_data + i; if (!d->valid) continue; char nm[300]; sprintf(nm, "%s/%02d_%08x_%08x_%08x_%08x_%08x_%d.bin", a[4], i, d->fbzMode, d->fbzColorPath, d->alphaMode, d->fogMode, d->textureMode[0], d->xdir); FILE *g = fopen(nm, "wb"); fwrite(d->code_block, 1, BLOCK_SIZE, g); fclose(g); }
#endif
    printf("%s: %d triangles, %llu pixels\n", a[2], n, (unsigned long long) px); return 0;
}
#ifdef VF_FAST
__attribute__((destructor)) static void vfdump(void) { if (!getenv("VFDIR")) return; for (int i = 0; i < VF_BLOCKS; i++) { vf_block_t *b = &vf_blocks[0][i]; if (!b->valid) continue; char nm[300]; sprintf(nm, "%s/%02d_%08x_%08x_%08x_%08x.bin", getenv("VFDIR"), i, b->key[0], b->key[1], b->key[2], b->key[3]); FILE *g = fopen(nm, "wb"); fwrite(b->code, 1, VF_SIZE, g); fclose(g); } }
#endif
