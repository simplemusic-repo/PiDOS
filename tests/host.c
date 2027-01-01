/* host.c -- runs the PC on a Linux computer without a window, for tests.
   host <root> step...   step: seconds, shot:FILE.ppm, key:XX[,XX..] (hex scan codes), mouse:DX,DY,CLICKS, speed */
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
#include "pad.h"
extern const uint8_t *video_text_memory(void);
static const char *s_root;
static uint32_t    pic[2048 * 2048];
static unsigned    pic_w, pic_h, pics, news, gaps[100];
static double      loud;
const char *pidos_root(void) { return s_root; }
static int times = 1;          /* TIMES=n: n times as fast as real time */
uint64_t pidos_micros(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (t.tv_sec * 1000000ull + t.tv_nsec / 1000) * times; }
void pidos_sleep_ms(unsigned ms) { usleep(ms * 1000 / times); }
void *pidos_alloc(size_t n, int x) { void *p = mmap(0, n, PROT_READ | PROT_WRITE | (x ? PROT_EXEC : 0), MAP_ANON | MAP_PRIVATE, -1, 0); return p == MAP_FAILED ? 0 : p; }
void pidos_free(void *p, size_t n) { munmap(p, n); }
void pidos_message(int f, const char *a, const char *b) { printf("[message%s] %s: %s\n", f ? " fatal" : "", a, b); }
void pidos_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
void pidos_utime(const char *p, uint32_t s) { struct tm m = { .tm_year = (s >> 25) + 80, .tm_mon = (s >> 21 & 15) - 1, .tm_mday = s >> 16 & 31, .tm_hour = s >> 11 & 31, .tm_min = s >> 5 & 63, .tm_sec = (s & 31) * 2 };
  struct utimbuf u; u.actime = u.modtime = timegm(&m); utime(p, &u); }
void pidos_nap(void) { usleep(20); }
void pidos_yield(void) { usleep(100); }
size_t pidos_mem_left(size_t n) { const char *m = getenv("MEMLEFT"); return m ? (size_t) atoll(m) : (size_t) 1 << 30; }
/* SLOWV=us: a slow Pi painting for the Voodoo */
void pidos_rest(void) { static int us = -1; if (us < 0) us = getenv("SLOWV") ? atoi(getenv("SLOWV")) : 0; if (us) usleep(us); }
void pidos_power_off(void) { printf("[power off]\n"); }
/* "audio": frames per second of every source since the last time; stays at its rate if the time is right */
static struct { int rate, used; long frames; } src[12];
void *pidos_audio_open(int rate)
{ if (getenv("SOUNDS")) printf("[open %d]\n", rate); for (int i = 0; i < 12; i++) if (!src[i].used) { src[i].rate = rate; src[i].used = 1; src[i].frames = 0; return &src[i]; } return 0; }
void pidos_audio_close(void *s) { if (getenv("SOUNDS")) printf("[close %d]\n", s ? (int) ((typeof(&src[0])) s - src) : -1); if (s) memset(s, 0, sizeof src[0]); }
void pidos_audio(void *s, const void *b, int n, int g)
{ if (s) ((int *) 0, ((typeof(&src[0])) s)->frames += n);
  /* SOUNDS=dir: every source into a file of its own, 16 bit stereo */
  static FILE *raw[12]; const char *dir = getenv("SOUNDS"); int k = s ? (int) ((typeof(&src[0])) s - src) : 12;
  if (dir && k < 12) { if (!raw[k]) { char f[300]; snprintf(f, sizeof f, "%s/%d-%d.raw", dir, k, src[k].rate); raw[k] = fopen(f, "wb"); } if (raw[k]) fwrite(b, 4, n, raw[k]); }
  for (int i = 0; i < n * 2; i++) { double v = fabs(((const short *) b)[i] / 32768.0); if (v > loud) loud = v; } }
void pidos_midi(const uint8_t *m, int n) { printf("[midi"); for (int i = 0; i < n && i < 40; i++) printf(" %02X", m[i]); printf("]\n"); }
const char *pidos_midi_cable(void) { return NULL; }
static char watch_dir[200]; static volatile int watch_n;
void pidos_picture(const uint32_t *p, unsigned pitch, unsigned w, unsigned h)
{ int n = w != pic_w || h != pic_h; unsigned lines = 0;
  for (unsigned y = 0; y < h; y++) { if (memcmp(pic + y * w, p + y * pitch, w * 4)) { n = 1; lines++; memcpy(pic + y * w, p + y * pitch, w * 4); } }
  if (watch_dir[0] && lines && watch_n < 2000) {                  /* watch: every new picture, a quarter of its size */
      char f[300]; snprintf(f, sizeof f, "%s/%04d.ppm", watch_dir, watch_n++); FILE *o = fopen(f, "wb");
      if (o) { fprintf(o, "P6 %u %u 255\n", w / 4, h / 4); for (unsigned y = 0; y < h / 4 * 4; y += 4) for (unsigned x = 0; x < w / 4 * 4; x += 4) { uint32_t c = p[y * pitch + x]; fputc(c >> 16, o); fputc(c >> 8, o); fputc(c, o); } fclose(o); } }
  pic_w = w; pic_h = h; pics++; if (n) news++;
  static uint64_t was; uint64_t t = pidos_micros(); if (n) { unsigned d = (t - was) / 1000; gaps[d > 99 ? 99 : d]++; was = t; } }
static void key_to_pc(int d, unsigned k) { if (!menu_key(d, k)) keyboard_input(d, k); }
void menu_action(int a) { printf("[action %d]\n", a); }
int menu_rates(void) { return 0x1A; }
int menu_log(void) { return 0; }
const char *menu_sound(void) { return "Monitor nimmt keinen Ton an"; }
void menu_info(char *t, unsigned n) { snprintf(t, n, "Raspberry Pi 400   1800 MHz   48 C   PC %d %%", pidos_core_speed()); }
/* a text on the screen, in the memory of a VGA in text mode */
static int text_there(const char *t)
{
    const uint8_t *v = video_text_memory(); int n = strlen(t), i, j;
    for (i = 0; v && i < 0x10000; i += 4) { for (j = 0; j < n && v[i + j * 8] == t[j]; j++) ; if (j == n) return 1; }
    return 0;
}
static void *poll_pads(void *x) { for (;;) { pad_poll(); usleep(2000); } return 0; }
static void *run(void *x) { pidos_core_run(); return 0; }
int main(int argc, char **argv)
{
    setvbuf(stdout, 0, _IOLBF, 0);
    s_root = argv[1];
    if (getenv("TIMES")) times = atoi(getenv("TIMES"));
    options_load();
    if (!pidos_core_init()) { printf("init failed\n"); return 1; }
    pthread_t t; pthread_create(&t, 0, run, 0); pthread_create(&t, 0, poll_pads, 0);
    for (int i = 2; i < argc; i++) {
        char *s = argv[i];
        if (!strncmp(s, "shot:", 5)) {
            if (menu_is_open()) { menu_draw(pic); pic_w = MENU_W; pic_h = MENU_H_; }
            FILE *f = fopen(s + 5, "wb"); fprintf(f, "P6 %u %u 255\n", pic_w, pic_h);
            for (unsigned n = 0; n < pic_w * pic_h; n++) { fputc(pic[n] >> 16, f); fputc(pic[n] >> 8, f); fputc(pic[n], f); }
            fclose(f); printf("%s: %ux%u, %u pictures\n", s + 5, pic_w, pic_h, pics);
        } else if (!strncmp(s, "down:", 5) || !strncmp(s, "up:", 3)) { key_to_pc(*s == 'd', strtoul(strchr(s, ':') + 1, 0, 16));
        } else if (!strncmp(s, "follow:", 7)) { menu_ask_follow(atoi(s + 7));
        } else if (!strncmp(s, "pad:", 4)) {                    /* pad:bits,x,y  as the pad now is; polled until the next step and after */
            unsigned b; int x = 0, y = 0; sscanf(s + 4, "%x,%d,%d", &b, &x, &y); pad_set(0, 1, b, x, y); usleep(100000);
        } else if (!strncmp(s, "mouse:", 6)) {                  /* mouse:dx,dy,clicks (left button) */
            int x = 0, y = 0, c = 0; sscanf(s + 6, "%d,%d,%d", &x, &y, &c);
            while (x || y) { int a = x > 20 ? 20 : x < -20 ? -20 : x, b = y > 20 ? 20 : y < -20 ? -20 : y; pidos_mouse(a, b, 0, 0); x -= a; y -= b; usleep(15000); }
            while (c--) { usleep(150000); pidos_mouse(0, 0, 0, 1); usleep(150000); pidos_mouse(0, 0, 0, 0); }
        } else if (!strncmp(s, "key:", 4)) {
            unsigned k[8], n = 0; for (char *p = strtok(s + 4, ","); p && n < 8; p = strtok(0, ",")) k[n++] = strtoul(p, 0, 16);
            for (unsigned j = 0; j < n; j++) { key_to_pc(1, k[j]); usleep(40000); }
            while (n) { key_to_pc(0, k[--n]); usleep(40000); }
        } else if (!strcmp(s, "audio")) {
            static uint64_t was; uint64_t now = pidos_micros();
            for (int k = 0; k < 12; k++) if (src[k].used) { printf("%d:%.0f ", src[k].rate, src[k].frames * 1e6 / (now - was)); src[k].frames = 0; }
            printf("| %d %% %d MHz\n", pidos_core_speed(), pidos_core_mhz()); was = now;
        } else if (!strncmp(s, "pc:", 3)) {                     /* pc:board,family,MHz,MB,video,sound */
            char b[60], c[60], v[60], d[60]; int mhz, mb;
            if (sscanf(s + 3, "%59[^,],%59[^,],%d,%d,%59[^,],%59s", b, c, &mhz, &mb, v, d) != 6) return 1;
            core_pause(1); set_begin();
            if (!set_pc(b, c, mhz, mb, v, d)) { printf("no ROMs: %s\n", s); return 2; }
            printf("mouse %s\n", set_name(SET_MOUSE, set_get(SET_MOUSE))); printf("%s / %s / %s / %s / %s\n", set_name(SET_MACHINE, set_get(SET_MACHINE)), strdup(set_name(SET_CPU, set_get(SET_CPU))), strdup(set_name(SET_SPEED, set_get(SET_SPEED))), strdup(set_name(SET_MEM, set_get(SET_MEM))), set_name(SET_VIDEO, set_get(SET_VIDEO)));
            set_apply(); core_pause(0);
        } else if (!strcmp(s, "boards")) {                      /* all that the menu offers */
            core_pause(1); set_begin();
            for (int k = 0; k < set_count(SET_TYPE); k++) { set_choose(SET_TYPE, k); for (int j = 0; j < set_count(SET_MACHINE); j++) printf("BOARD %s | %s\n", strdup(set_name(SET_TYPE, k)), set_name(SET_MACHINE, j)); }
            core_pause(0);
        } else if (!strncmp(s, "board:", 6)) {                  /* board:k,j,cpu,speed  numbers in the lists of the menu; -1 the last */
            int k = 0, j = 0, c = 0, m = 0; sscanf(s + 6, "%d,%d,%d,%d", &k, &j, &c, &m); core_pause(1); set_begin(); set_choose(SET_TYPE, k); set_choose(SET_MACHINE, j);
            set_choose(SET_CPU, c < 0 ? set_count(SET_CPU) - 1 : c); set_choose(SET_SPEED, m < 0 ? set_count(SET_SPEED) - 1 : m);
            printf("SET %s / %s", strdup(set_name(SET_MACHINE, set_get(SET_MACHINE))), strdup(set_name(SET_CPU, set_get(SET_CPU)))); printf(" / %s", set_name(SET_SPEED, set_get(SET_SPEED))); printf(" / %s", set_name(SET_MEM, set_get(SET_MEM))); printf(" / %s\n", set_problem() ? "PROBLEM" : set_name(SET_VIDEO, set_get(SET_VIDEO)));
            set_apply(); core_pause(0);
        } else if (!strncmp(s, "ready:", 6)) {                  /* ready:n, one of the ready-made PCs */
            int n = atoi(s + 6); core_pause(1); set_begin(); printf("%s: %s\n", ready_name(n), ready_there(n) && ready_take(n) ? "there" : "no ROMs");
            options.turbo = ready_turbo(n); core_set_turbo(options.turbo); set_apply(); core_pause(0);
        } else if (!strncmp(s, "fuzz:", 5)) {                   /* fuzz:n  random keys in the menu, each one drawn */
            static const unsigned short k[] = { 0x148, 0x150, 0x150, 0x150, 0x14B, 0x14D, 0x14D, 0x149, 0x151, 0x147, 0x14F, 0x1C, 0x1C, 0x1C, 0x1C, 0x01, 0x0F, 0x0E, 0x1E, 0x30, 0x12, 0x39,
                                                0x3B, 0x3D, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44 };
            srand(atoi(strchr(s, ',') ? strchr(s, ',') + 1 : "1"));
            for (int n = atoi(s + 5); n--; ) {
                if (!menu_is_open()) { menu_key(1, 0x1D); menu_key(1, rand() & 3 ? 0x01 : 0x0F); menu_key(0, 0x01); menu_key(0, 0x0F); menu_key(0, 0x1D); }
                unsigned c = k[rand() % (sizeof k / sizeof *k)]; menu_key(1, c); menu_key(0, c); if (rand() % 50 == 0) menu_pad(1u << rand() % 20); menu_draw(pic);
            }
            printf("fuzz: done, menu %d\n", menu_is_open());
        } else if (!strncmp(s, "watch:", 6)) {                  /* watch:dir,seconds  every new picture into dir */
            char d[200]; double t = 1; sscanf(s + 6, "%199[^,],%lf", d, &t); watch_n = 0; strcpy(watch_dir, d);
            usleep(t * 1e6); watch_dir[0] = 0; printf("watch: %d new pictures\n", watch_n);
        } else if (!strncmp(s, "fps:", 4)) {                    /* fps:seconds, pictures and how many of them are new */
            int n = atoi(s + 4); memset(gaps, 0, sizeof gaps); unsigned a = pics, b = news; uint64_t end = pidos_micros() + n * 1000000ull;
            while (pidos_micros() < end) usleep(1000);
            printf("%ux%u, card %.3f Hz, %.1f pictures/s, %.1f new/s, ms between new ones:", pic_w, pic_h, pidos_core_refresh() / 1000.0, (double) (pics - a) / n, (double) (news - b) / n);
            for (int k = 0; k < 100; k++) if (gaps[k]) printf(" %d:%u", k, gaps[k]); printf("\n");
        } else if (!strncmp(s, "mem:", 4)) {                    /* mem:address,bytes of the PC */
            extern uint8_t *ram; unsigned a, n; sscanf(s + 4, "%x,%u", &a, &n); printf("%05x:", a); while (n--) printf(" %02x", ram[a++]); printf("\n");
        } else if (!strcmp(s, "regs")) {                        /* five times the registers */
            extern void show_regs(void); for (int k = 0; k < 5; k++) { show_regs(); usleep(30000); }
        } else if (!strncmp(s, "dos:", 4)) {                    /* waits until FreeDOS is there */
            int found = 0; uint64_t end = pidos_micros() + atoi(s + 4) * 1000000ull;
            while (!found && pidos_micros() < end) { usleep(200000); found = text_there("Strg+Esc: Menue"); }
            printf("DOS: %s\n", found ? "yes" : "NO"); if (found) usleep(2000000 / times);
        } else if (!strcmp(s, "save")) core_save(); else if (!strcmp(s, "perf")) { char t[400]; pidos_core_perf(t, sizeof t); puts(t); } else if (!strcmp(s, "speed")) printf("speed %d %%, load %d %%, %d MHz (%s), loudest sample %.3f\n", pidos_core_speed(), pidos_core_load(), pidos_core_mhz(), pidos_core_like(), loud);
        else { uint64_t end = pidos_micros() + (uint64_t) (atof(s) * 1e6); while (pidos_micros() < end) usleep(end - pidos_micros() + 1); }
    }
    _exit(0);
}
/* Bluetooth as the kernel has it, with two controllers in the room */
#include "pad.h"
static uint64_t bt_until; static int bt_keys = 1;
void bt_status(char *t, int en) { strcpy(t, en ? "ready" : "bereit"); }
int  bt_ready(void) { return 1; }
int  bt_scanning(void) { return bt_until && pidos_micros() < bt_until; }
int  bt_scan_left(void) { return bt_scanning() ? (bt_until - pidos_micros()) / 1000000 + 1 : 0; }
int  bt_found(void) { return bt_until && !bt_scanning() ? 2 : 0; }
const char *bt_found_name(int i) { return i ? "Pro Controller" : "Wireless Controller"; }
int  bt_paired(void) { return bt_keys; }
void bt_scan(void) { bt_until = pidos_micros() + 3000000; }
void bt_pair(int i) { bt_keys++; printf("pair %d\n", i); }
void bt_forget(void) { bt_keys = 0; }
/* the WLAN as the kernel has it, with some networks */
#include "../kernel/net/wlan.h"
static int w_on; static char w_ssid[33], w_pw[65], w_smb[65] = "pidos";
static const bm_wlan_net_t nets[] = { { "Heimnetz", -50, 1, 6 }, { "FRITZ!Box 7590 Müller", -70, 1, 11 }, { "Gäste", -80, 0, 1 } };
int  bm_wlan_cfg_on(void) { return w_on; }
void bm_wlan_cfg_set_on(int on) { w_on = on; }
int  bm_wlan_cfg_saved(char *s, char *p) { strcpy(s, w_ssid); strcpy(p, w_pw); return w_ssid[0]; }
void bm_wlan_cfg_save(const char *s, const char *p) { strcpy(w_ssid, s); strcpy(w_pw, p); }
int  bm_wlan_state(void) { return !w_on ? BM_WLAN_OFF : w_ssid[0] ? BM_WLAN_CONNECTED : BM_WLAN_READY; }
int  bm_wlan_scanning(void) { return 0; }
int  bm_wlan_count(void) { return w_on ? 3 : 0; }
const bm_wlan_net_t *bm_wlan_net(int i) { return i >= 0 && i < 3 ? &nets[i] : 0; }
const char *bm_wlan_error(void) { return ""; }
const char *bm_wlan_ssid(void) { return w_ssid; }
void bm_wlan_request_scan(void) {}
void bm_wlan_request_join(const char *s, const char *p, int secure) { printf("join \"%s\" \"%s\" %d\n", s, p, secure); }
int  bm_net_ip(char *o) { strcpy(o, w_ssid[0] ? "192.168.178.40" : ""); return w_ssid[0]; }
const char *bm_net_smb_password(void) { return w_smb; }
void bm_net_set_smb_password(const char *s) { strcpy(w_smb, s); }
/* the update as net/update.c has it: UPD=new, none, full, failed, load, done */
#include "../kernel/net/update.h"
static int upd_st; static uint64_t upd_t; static int upd_back_;
int bm_upd_state(void) {
    static const char *const n[] = { "", "", "none", "new", "full", "failed" }; const char *e = getenv("UPD");
    if (upd_st == BM_UPD_CHECK && pidos_micros() > upd_t + 500000) { upd_st = BM_UPD_NEW; for (int i = 2; e && i < 6; i++) if (!strcmp(e, n[i])) upd_st = i; }
    if (upd_st == BM_UPD_LOAD && bm_upd_percent() >= 100) { upd_st = BM_UPD_INSTALL; upd_t = pidos_micros(); }
    if (upd_st == BM_UPD_INSTALL && bm_upd_percent() >= 100) upd_st = BM_UPD_DONE;
    return upd_st;
}
int bm_upd_percent(void) { int p = upd_st >= BM_UPD_LOAD ? (pidos_micros() - upd_t) / 20000 : 0; return p > 100 ? 100 : p; }
int bm_upd_busy(void) { return upd_st >= BM_UPD_QUIET; } int bm_upd_error(void) { return BM_UPDE_WLAN; }
const char *bm_upd_version(void) { return upd_back_ ? "0.45" : "0.47"; } const char *bm_upd_previous(void) { return "0.45"; }
int bm_upd_settings_lost(void) { return getenv("LOST") != 0; }
const char *bm_upd_line(int i) {
    static const char *const l[] = { "Vv0.47", "HMenu", "-The menu now looks like the file managers of the DOS days: two blue panels, settings on the right, and the function keys in the last line", "-The file lists show the size",
        "HUSB", "-A device goes on after a failed transfer", "-Keyboards that send reports of their own: 8BitDo with cable and receiver, and keyboards made with an Arduino (Leonardo, Pro Micro)", "HBluetooth", "-One", "-Two", "-Three", "-Four", "-Five", "Vv0.46", "HOther", "-Six", "-Seven", "-Eight is the last one" };
    return i < (int) (sizeof l / sizeof *l) ? l[i] : NULL; }
void bm_upd_ask_check(void) { upd_st = BM_UPD_CHECK; upd_t = pidos_micros(); } void bm_upd_ask_start(void) { upd_st = BM_UPD_LOAD; upd_t = pidos_micros(); upd_back_ = 0; }
void bm_upd_ask_back(void) { upd_st = BM_UPD_INSTALL; upd_t = pidos_micros(); upd_back_ = 1; } void bm_upd_ask_restart(void) { printf("[restart after the update]\n"); upd_st = 0; }
