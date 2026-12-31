/* pi5tree.h -- what PiDOS needs from the device tree of a Pi 5 or 500: the picture the
   firmware has set up (/chosen/framebuffer@...) and the addresses of the radio. No part
   of Circle here, so that a PC can test it (tests/pi5). */
#ifndef _pi5tree_h
#define _pi5tree_h
#include <stdint.h>
#include <string.h>

struct pi5_fb { uint64_t base; uint32_t w, h, pitch; int bytes; };	/* bytes of a pixel: 2 or 4 */

static inline uint32_t dt_be(const void *p) { const uint8_t *b = (const uint8_t *) p; return (uint32_t) b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }

/* a property of the first node whose path begins with these names ("/chosen/framebuffer"):
   the names before the @ count. 0: none. n: its length; nth: that many nodes are passed over. */
static inline const uint8_t *
dt_prop(const void *tree, const char *path, const char *name, uint32_t *n, int nth)
{
	const uint8_t *t = (const uint8_t *) tree, *p, *end;
	const char    *strings;
	uint32_t       total, tok;
	int            depth = -1, good = 0;	/* so many parts of the path fit up to here */
	const char    *part[8];
	int            len[8], parts = 0;

	if (!t || dt_be(t) != 0xd00dfeed) return 0;
	total = dt_be(t + 4);
	if (total < 40 || dt_be(t + 8) >= total || dt_be(t + 12) >= total) return 0;
	for (const char *s = path; *s && parts < 8;) {
		s++;					/* the / */
		part[parts] = s;
		while (*s && *s != '/') s++;
		len[parts] = (int) (s - part[parts]);
		parts++;
	}
	p = t + dt_be(t + 8);
	end = t + total;
	strings = (const char *) t + dt_be(t + 12);
	while (p + 4 <= end) {
		tok = dt_be(p);
		p += 4;
		if (tok == 1) {				/* a node begins */
			const char *s = (const char *) p;
			size_t      l = 0;

			while (s + l < (const char *) end && s[l]) l++;
			if (s + l == (const char *) end) return 0;
			depth++;
			if (depth > 0 && good == depth - 1 && depth <= parts && !strncmp(s, part[depth - 1], len[depth - 1])
			    && (s[len[depth - 1]] == 0 || s[len[depth - 1]] == '@')) good = depth;
			p += (l + 4) & ~3u;
		} else if (tok == 2) {			/* ends */
			if (good == depth && depth == parts && --nth < 0) return 0;
			if (good == depth) good--;
			if (--depth < 0) return 0;
		} else if (tok == 3) {			/* a property */
			uint32_t l = dt_be(p), o = dt_be(p + 4);

			if (l > total || p + 8 + l > end || dt_be(t + 12) + o >= total) return 0;
			if (good == depth && depth == parts && nth == 0 && !strcmp(strings + o, name)) { *n = l; return p + 8; }
			p += 8 + ((l + 3) & ~3u);
		} else if (tok != 4)
			return 0;
	}
	return 0;
}

static inline int
dt_framebuffer(const void *tree, struct pi5_fb *f)
{
	for (int i = 0; i < 4; i++) {
		uint32_t       n = 0, w = 0, h = 0, s = 0, m = 0;
		const uint8_t *reg = dt_prop(tree, "/chosen/framebuffer", "reg", &n, i);
		const uint8_t *pw = dt_prop(tree, "/chosen/framebuffer", "width", &w, i), *ph = dt_prop(tree, "/chosen/framebuffer", "height", &h, i);
		const uint8_t *ps = dt_prop(tree, "/chosen/framebuffer", "stride", &s, i), *pf = dt_prop(tree, "/chosen/framebuffer", "format", &m, i);

		if (!reg || n < 8 || w != 4 || h != 4 || s != 4 || !pf || !m) continue;
		f->base  = n >= 12 ? (uint64_t) dt_be(reg) << 32 | dt_be(reg + 4) : dt_be(reg);
		f->w     = dt_be(pw);
		f->h     = dt_be(ph);
		f->pitch = dt_be(ps);
		f->bytes = m >= 6 && !memcmp(pf, "r5g6b5", 6) ? 2 : 4;
		if (f->base < 0x1000000 || f->base + (uint64_t) f->pitch * f->h > 0x40000000ull) continue;
		if (f->w < 320 || f->h < 200 || f->w > 4096 || f->h > 4096 || f->pitch < f->w * (uint32_t) f->bytes) continue;
		return 1;
	}
	return 0;
}
#endif
