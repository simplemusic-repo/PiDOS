/* the kernel round bluetooth.c, for the tests: its radio (tx) and its clock (now_ms) are the test's */
#include "bluetooth_host.c"
#include <stdio.h>
#include <stdarg.h>
static uint32_t want_[14], R; static uint16_t J; static int X, Y;
#define WANT(c) want_[4 + ((c) - conns)]
void pad_set(int slot, int there, uint32_t bits, int x, int y)
{
    want_[slot] = there ? bits : 0; X = x; Y = y;
    /* core/pad.c takes the stick for directions as well */
    bits |= (x < -16000 ? PAD_LEFT : 0) | (x > 16000 ? PAD_RIGHT : 0) | (y < -16000 ? PAD_UP : 0) | (y > 16000 ? PAD_DOWN : 0);
    int l = !!(bits & PAD_LEFT), r = !!(bits & PAD_RIGHT), u = !!(bits & PAD_UP), d = !!(bits & PAD_DOWN);
    R = bits & 0x1fff; J = (uint16_t)((l ? 0x200 : 0) | (l ^ u ? 0x100 : 0) | (r ? 2 : 0) | (r ^ d ? 1 : 0));
}
void pad_set_name(int slot, const char *name) { }
static char file_[2100]; static int filen_ = -1, saves;
int bt_load(const char *n, void *to, int max) { if (strcmp(n, "bluetooth.txt") || filen_ < 0) return -1; int l = filen_ < max ? filen_ : max; memcpy(to, file_, l); return l; }
int bt_save(const char *n, const void *d, int l) { if (l >= 2100) return -1; memcpy(file_, d, l); file_[l] = 0; filen_ = l; saves++; return 0; }
uint64_t bt_micros(void) { return 0; }
void bt_critical(int e) { } void bt_take_uart(void) { }
int bt_gpio(uint32_t g, uint32_t v) { return 0; }
uint32_t bt_uart_clock(void) { return 48000000; }
void kprintf(const char *f, ...) { if (getenv("LOG")) { va_list v; va_start(v, f); vprintf(f, v); va_end(v); } }
