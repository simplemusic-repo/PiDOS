/* stubs_pi.c -- left out on the Pi only: floppy noises, qcow2, modem, ... */
#define NONE(f) void *f(void) { return 0; }
NONE(fdd_audio_callback) NONE(fdd_audio_get_profile_by_internal_name)
double fdd_audio_get_seek_time(void *d, int tracks, int down) { (void) d; (void) tracks; (void) down; return 0; }
NONE(fdd_audio_init) NONE(fdd_audio_load_profiles) NONE(fdd_audio_play_multi_track_seek)
NONE(fdd_audio_set_motor_enable)
const char *fdd_audio_get_profile_internal_name(int id) { (void) id; return "none"; }
NONE(qcow2_close) NONE(qcow2_create) NONE(qcow2_discard) NONE(qcow2_file_is_qcow2) NONE(qcow2_flush)
NONE(qcow2_get_backing) NONE(qcow2_get_backing_name) NONE(qcow2_get_backing_path) NONE(qcow2_get_info)
NONE(qcow2_get_read_only_reason) NONE(qcow2_get_size) NONE(qcow2_grow) NONE(qcow2_open) NONE(qcow2_open_ex)
NONE(qcow2_read) NONE(qcow2_set_backing) NONE(qcow2_strerror) NONE(qcow2_sync) NONE(qcow2_sync_stream)
NONE(qcow2_write) NONE(qcow2_write_zeroes)
NONE(mkfifo) NONE(xtce_core_in_vector_fetch) NONE(xtce_core_queue_peek)
long iconv_open(const char *to, const char *from) { (void) to; (void) from; return -1; }
NONE(iconv) NONE(iconv_close)
#define DEVICE(d) const void *const d[16] = { "not available", "none" };
DEVICE(char_fujinet_com_device) DEVICE(char_modem_device) DEVICE(char_stdio_com_device)
char *trim(char *s)
{
    char *e = s;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    for (char *p = e = s; *p; p++) if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') e = p + 1;
    *e = 0;
    return s;
}

/* Functions of the C library compiled to use X18, which holds where the PC's
   memory is seen (fastmem.c): it is put back after them */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
struct _reent;
extern int __real__svfprintf_r(struct _reent *, FILE *, const char *, va_list);
extern int __real__vfprintf_r(struct _reent *, FILE *, const char *, va_list);
int
__wrap__svfprintf_r(struct _reent *r, FILE *f, const char *format, va_list a)
{
    uint64_t x18;
    int      n;

    __asm__ volatile("mov %0, x18" : "=r"(x18));
    n = __real__svfprintf_r(r, f, format, a);
    __asm__ volatile("mov x18, %0" : : "r"(x18));
    return n;
}
int
__wrap__vfprintf_r(struct _reent *r, FILE *f, const char *format, va_list a)
{
    uint64_t x18;
    int      n;

    __asm__ volatile("mov %0, x18" : "=r"(x18));
    n = __real__vfprintf_r(r, f, format, a);
    __asm__ volatile("mov x18, %0" : : "r"(x18));
    return n;
}
extern long double __real___multf3(long double, long double);
long double
__wrap___multf3(long double a, long double b)
{
    uint64_t    x18;
    long double n;

    __asm__ volatile("mov %0, x18" : "=r"(x18));
    n = __real___multf3(a, b);
    __asm__ volatile("mov x18, %0" : : "r"(x18));
    return n;
}
