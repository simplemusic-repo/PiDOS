/* host.c -- runs the PC on a Linux computer without a window, for tests.
   host <root> step...   step: seconds, shot:FILE.ppm, key:XX[,XX..] (hex scan codes), speed */
#include <math.h>
#include <stdarg.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
#include "pidos.h"
#include "menu.h"
#include "settings.h"
static const char *s_root;
static uint32_t    pic[2048 * 2048];
static unsigned    pic_w, pic_h, pics;
static double      loud;
const char *pidos_root(void) { return s_root; }
uint64_t pidos_micros(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000ull + t.tv_nsec / 1000; }
void pidos_sleep_ms(unsigned ms) { usleep(ms * 1000); }
void *pidos_alloc(size_t n, int x) { void *p = mmap(0, n, PROT_READ | PROT_WRITE | (x ? PROT_EXEC : 0), MAP_ANON | MAP_PRIVATE, -1, 0); return p == MAP_FAILED ? 0 : p; }
void pidos_free(void *p, size_t n) { munmap(p, n); }
void pidos_message(int f, const char *a, const char *b) { printf("[message%s] %s: %s\n", f ? " fatal" : "", a, b); }
void pidos_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
void pidos_utime(const char *p, uint32_t s) { struct tm m = { .tm_year = (s >> 25) + 80, .tm_mon = (s >> 21 & 15) - 1, .tm_mday = s >> 16 & 31, .tm_hour = s >> 11 & 31, .tm_min = s >> 5 & 63, .tm_sec = (s & 31) * 2 };
  struct utimbuf u; u.actime = u.modtime = timegm(&m); utime(p, &u); }
void pidos_yield(void) { usleep(100); }
void pidos_power_off(void) { printf("[power off]\n"); }
/* "audio": frames per second of every source since the last time; stays at its rate if the time is right */
static struct { int rate, used; long frames; } src[12];
void *pidos_audio_open(int rate)
{ for (int i = 0; i < 12; i++) if (!src[i].used) { src[i].rate = rate; src[i].used = 1; src[i].frames = 0; return &src[i]; } return 0; }
void pidos_audio_close(void *s) { if (s) memset(s, 0, sizeof src[0]); }
void pidos_audio(void *s, const void *b, int n, int g)
{ if (s) ((int *) 0, ((typeof(&src[0])) s)->frames += n); for (int i = 0; i < n * 2; i++) { double v = fabs(((const short *) b)[i] / 32768.0); if (v > loud) loud = v; } }
void pidos_picture(const uint32_t *p, unsigned pitch, unsigned w, unsigned h)
{ for (unsigned y = 0; y < h; y++) memcpy(pic + y * w, p + y * pitch, w * 4); pic_w = w; pic_h = h; pics++; }
static void key_to_pc(int d, unsigned k) { if (!menu_key(d, k)) keyboard_input(d, k); }
void menu_action(int a) { printf("[action %d]\n", a); }
const char *menu_sound(void) { return "Monitor nimmt keinen Ton an"; }
void menu_info(char *t, unsigned n) { snprintf(t, n, "Raspberry Pi 400   1800 MHz   48 C   PC %d %%", pidos_core_speed()); }
static void *run(void *x) { pidos_core_run(); return 0; }
int main(int argc, char **argv)
{
    setvbuf(stdout, 0, _IOLBF, 0);
    s_root = argv[1];
    options_load();
    if (!pidos_core_init()) { printf("init failed\n"); return 1; }
    pthread_t t; pthread_create(&t, 0, run, 0);
    for (int i = 2; i < argc; i++) {
        char *s = argv[i];
        if (!strncmp(s, "shot:", 5)) {
            if (menu_is_open()) { menu_draw(pic); pic_w = MENU_W; pic_h = MENU_H_; }
            FILE *f = fopen(s + 5, "wb"); fprintf(f, "P6 %u %u 255\n", pic_w, pic_h);
            for (unsigned n = 0; n < pic_w * pic_h; n++) { fputc(pic[n] >> 16, f); fputc(pic[n] >> 8, f); fputc(pic[n], f); }
            fclose(f); printf("%s: %ux%u, %u pictures\n", s + 5, pic_w, pic_h, pics);
        } else if (!strncmp(s, "key:", 4)) {
            unsigned k[8], n = 0; for (char *p = strtok(s + 4, ","); p && n < 8; p = strtok(0, ",")) k[n++] = strtoul(p, 0, 16);
            for (unsigned j = 0; j < n; j++) { key_to_pc(1, k[j]); usleep(40000); }
            while (n) { key_to_pc(0, k[--n]); usleep(40000); }
        } else if (!strcmp(s, "audio")) {
            static uint64_t was; uint64_t now = pidos_micros();
            for (int k = 0; k < 12; k++) if (src[k].used) { printf("%d:%.0f ", src[k].rate, src[k].frames * 1e6 / (now - was)); src[k].frames = 0; }
            printf("| %d %% %d MHz\n", pidos_core_speed(), pidos_core_mhz()); was = now;
        } else if (!strcmp(s, "save")) core_save(); else if (!strcmp(s, "speed")) printf("speed %d %%, load %d %%, %d MHz, loudest sample %.3f\n", pidos_core_speed(), pidos_core_load(), pidos_core_mhz(), loud);
        else { uint64_t end = pidos_micros() + (uint64_t) (atof(s) * 1e6); while (pidos_micros() < end) usleep(end - pidos_micros() + 1); }
    }
    _exit(0);
}
