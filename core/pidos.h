/* pidos.h -- between the emulator core (C) and the Pi kernel or the test program */
#ifndef PIDOS_H
#define PIDOS_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* the host gives */
const char *pidos_root(void);                       /* data partition, without "/" at the end */
uint64_t    pidos_micros(void);
void        pidos_sleep_ms(unsigned ms);
void       *pidos_alloc(size_t size, int executable);
void        pidos_free(void *ptr, size_t size);
void        pidos_message(int fatal, const char *title, const char *text);
void        pidos_log(const char *fmt, ...);
void        pidos_power_off(void);
void       *pidos_audio_open(int rate);
void        pidos_audio_close(void *src);
void        pidos_audio(void *src, const void *buf, int frames, int gain);
/* to the USB-MIDI cable, whole messages; never waits */
void        pidos_midi(const uint8_t *msg, int n);
const char *pidos_midi_cable(void);                 /* its name, NULL: none plugged in */
/* a finished picture, 0xXXRRGGBB; must be copied before it returns */
void        pidos_picture(const uint32_t *pixels, unsigned pitch, unsigned w, unsigned h);

/* Pi only: memory, files and threads for the C library of the core (glue.c) */
void       *pidos_malloc(size_t size);
void        pidos_mfree(void *ptr);
size_t      pidos_mem_left(size_t n);               /* bytes free for blocks of n bytes, n above 512 KB (all hosts) */
void        pidos_yield(void);
void        pidos_nap(void);                        /* about 20 us with nothing to do */
int         pidos_open(const char *path, int write, int create, int trunc);  /* -1: no */
int         pidos_close(int fd);
long        pidos_read(int fd, void *buf, size_t n);
long        pidos_write(int fd, const void *buf, size_t n);
int64_t     pidos_seek(int fd, int64_t pos);        /* new position, -1: error */
int64_t     pidos_size(int fd);
int         pidos_truncate(int fd, int64_t size);
int         pidos_sync(int fd);
int         pidos_stat(const char *path, int64_t *size, int *is_dir, uint32_t *time);
int         pidos_mkdir(const char *path);
int         pidos_unlink(const char *path);
void        pidos_utime(const char *path, uint32_t stamp);  /* date << 16 | time, as in FAT */
int         pidos_rename(const char *from, const char *to);
void       *pidos_opendir(const char *path);
int         pidos_readdir(void *dir, char *name, size_t max, int *is_dir);   /* 0: end */
void        pidos_closedir(void *dir);

/* the core gives */
void keyboard_input(int down, uint16_t scan);
void pidos_mouse(int dx, int dy, int wheel, int buttons);
int  pidos_font_state(void);                        /* core/midiout.c */
int  pidos_core_init(void);                         /* settings, ROMs, hard reset; 0: no */
void pidos_core_run(void);                          /* the PC, until it is switched off */
int  pidos_core_load(void);                         /* percent of the time of one core of the Pi the PC needs */
void pidos_rest(void);                               /* in long work: the other threads of this core get their turn */
uint32_t pidos_unix(void);                          /* local time in seconds, 0: not known */
int  pidos_in_use(const char *path);                 /* "hdd/x.img": 1: the PC works with it, 2: it lies in a folder that is a disk of the PC */
extern int pidos_folder_mounts;                      /* counts up when folders are read as disks */
void       pidos_video_check(void);                     /* settings.c: a PC without a graphics card gets one */
int  pidos_core_refresh(void);                      /* picture rate of the video card in thousandths of Hz, 0: not known */
int  pidos_core_mhz(void);                          /* clock of the PC now */
const char *pidos_core_like(void);                  /* the real processor that is about as fast, "" without turbo */
extern int pidos_measure;                              /* 1: there is a log, count for it */
void pidos_core_perf(char *text, size_t max);         /* how it runs since the last call, a line for the log */
int  pidos_core_speed(void);                        /* percent of real time, -1: not known */
#ifdef __cplusplus
}
#endif
#endif
