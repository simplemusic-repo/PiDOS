/* sndfile.h -- compressed audio tracks on CDs are not supported yet */
#ifndef SNDFILE_STUB_H
#define SNDFILE_STUB_H
#include <stdint.h>
typedef void SNDFILE;
typedef int64_t sf_count_t;
typedef struct { sf_count_t frames; int samplerate, channels, format, sections, seekable; } SF_INFO;
#define SFM_READ 0x10
static inline SNDFILE    *sf_open(const char *p, int m, SF_INFO *i) { (void) p; (void) m; (void) i; return 0; }
static inline int         sf_close(SNDFILE *f) { (void) f; return 0; }
static inline sf_count_t  sf_seek(SNDFILE *f, sf_count_t n, int w) { (void) f; (void) n; (void) w; return -1; }
static inline sf_count_t  sf_readf_short(SNDFILE *f, short *b, sf_count_t n) { (void) f; (void) b; (void) n; return 0; }
static inline const char *sf_strerror(SNDFILE *f) { (void) f; return "not supported"; }
#endif
