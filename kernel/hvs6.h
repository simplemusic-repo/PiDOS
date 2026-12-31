/* hvs6.h -- the display lists of the Pi 5's picture unit (HVS, generation 6).
   Both steppings of the chip: C (the first Pi 5) and D (newer Pi 5, Pi 500). Words and
   registers as in Linux (vc4_plane.c, vc4_regs.h); for D they are the ones Pi4000 shows
   on a real Pi 500. No part of Circle here: a PC tests it (tests/pi5). */
#ifndef _hvs6_h
#define _hvs6_h
#include <stdint.h>

#define HVS6_BASE	0x107C580000ull
#define HVS6_LISTS	0x4000			/* 4096 words, the firmware uses the first 32 */
#define HVS6_VERSION_C	0x53
#define HVS6_VERSION_D	0x54

/* registers of output n */
static inline uint32_t hvs6_ctrl0(int d, int n) { return d ? 0x100 + n * 0x40u : 0x30 + n * 0x20u; }	/* 31: on, 28:16 width - 1, 12:0 lines - 1 */
static inline uint32_t hvs6_ctrl1(int d, int n) { return hvs6_ctrl0(d, n) + 4; }			/* 8: background on */
static inline uint32_t hvs6_bgnd(int d, int n)  { return hvs6_ctrl0(d, n) + 8; }			/* D: a second word behind it */
static inline uint32_t hvs6_next(int d, int n)  { return hvs6_ctrl0(d, n) + (d ? 0x10 : 0x0C); }	/* 11:0: the list from the next picture on */
static inline uint32_t hvs6_status(int d, int n) { return hvs6_ctrl0(d, n) + (d ? 0x18 : 0x14); }	/* 12:0: the line */
static inline uint32_t hvs6_now(int d, int n)   { return hvs6_ctrl0(d, n) + (d ? 0x1C : 0x18); }	/* 11:0: the list that is shown */

#define HVS6_WORDS	24			/* of one list, at most */
#define HVS6_KERNEL	11

/* Mitchell-Netravali, for a picture that is made larger */
static const uint32_t hvs6_kernel[HVS6_KERNEL] = {
	0x07f40000, 0x07e7f1fa, 0x00600ffd, 0x01fcb035, 0x036988a4, 0x0001c6e3, 0x036988a4, 0x01fcb035, 0x00600ffd, 0x07e7f1fa, 0x07f40000
};

/* n points of memory on to points of the screen */
static inline uint32_t
hvs6_ppf(uint32_t n, uint32_t to)
{
	uint32_t src = n << 16, scale = src / to & ~1u;
	int32_t  phase = -32 + ((int32_t) (src - to * scale) >> 10 >> 1);

	return 1u << 30 | (scale & 0x1FFFF) << 8 | (phase & 0x7F);
}

/* one opaque plane over the whole output, w x h of memory (0x00RRGGBB) on sw x sh;
   returns the number of words, with the end of the list */
static inline unsigned
hvs6_list(uint32_t *l, int d, uint64_t memory, uint32_t pitch, uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, uint32_t kernel)
{
	unsigned n = 1;
	int      scaled = w != sw || h != sh;

	l[n++] = 0;							/* x and y */
	l[n++] = 0xFFFu << 4 | (d ? 0 : 1u << 30);			/* opaque: here on C, in the first word on D */
	if (scaled) l[n++] = (sh - 1) << 16 | (sw - 1);
	l[n++] = (h - 1) << 16 | (w - 1);
	l[n++] = 0xC0C0C0C0;						/* its own */
	l[n++] = 256u << 16 | 8u << 10 | (uint32_t) (memory >> 32 & 0xFF);	/* line memory from unit 256 (the firmware's is at 0), handle 8, 2 lines */
	l[n++] = (uint32_t) memory;
	l[n++] = pitch & 0x1FFFF;
	if (scaled) {
		l[n++] = 0;						/* line memory for scaling: the only plane */
		l[n++] = hvs6_ppf(w, sw);
		l[n++] = hvs6_ppf(h, sh);
		l[n++] = 0xC0C0C0C0;
		for (int i = 0; i < 4; i++) l[n++] = kernel;
	}
	/* valid, length, opaque, not scaled, bytes B G R x, 32 bit */
	l[0] = 1u << 30 | n << 24 | (d ? 3u << 18 : 0) | (scaled ? 0 : 1u << 15) | 2u << 13 | 7;
	l[n++] = 1u << 31;
	return n;
}

/* the address the first plane of a list shows; 0: not a list */
static inline uint64_t
hvs6_shows(const uint32_t *l)
{
	unsigned k = l[0] & 1u << 15 ? 5 : 6;

	if ((l[0] >> 30) != 1) return 0;
	return (uint64_t) (l[k] & 0xFF) << 32 | l[k + 1];
}
#endif
