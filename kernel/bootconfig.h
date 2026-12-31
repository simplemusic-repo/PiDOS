// bootconfig.h -- config.txt of a card that has only been updated. An update never
// replaces that file, it may hold the user's settings. What a new version needs in it is
// added here instead: the section for the Pi 5 / 500 (v0.47) and the quick start.
// Everything that is there stays as it is. No Circle in here: tests/pi5/config.c
#ifndef _bootconfig_h
#define _bootconfig_h

#include <string.h>

// the start of the first (or last) line that begins with pWord, or null
static inline const char *config_line (const char *pText, const char *pWord, int bLast)
{
	const char *pFound = 0;
	size_t n = strlen (pWord);
	for (const char *p = pText; p && *p; )
	{
		const char *q = p;
		while (*q == ' ' || *q == '\t') q++;
		if (!strncmp (q, pWord, n)) { pFound = p; if (!bLast) break; }
		p = strchr (p, '\n');
		if (p) p++;
	}
	return pFound;
}

static inline int config_insert (char *pText, size_t nMax, const char *pAt, const char *pWhat)
{
	size_t nText = strlen (pText), n = strlen (pWhat), nAt = (size_t) (pAt - pText);
	if (nText + n + 1 > nMax) return 0;
	memmove (pText + nAt + n, pText + nAt, nText - nAt + 1);
	memcpy (pText + nAt, pWhat, n);
	return 1;
}

// completes the text in pText. 1: it has changed, 0: nothing to do, -1: no room, leave the file alone
static inline int config_complete (char *pText, size_t nMax)
{
	int bChanged = 0;
	if (!config_line (pText, "[pi5]", 0) && !strstr (pText, "kernel_2712.img"))
	{
		static const char Section[] =
			"# Pi 5, 500 (beta): the picture as the firmware leaves it for the kernel\n"
			"[pi5]\nkernel=kernel_2712.img\nos_check=0\nmax_framebuffers=2\nframebuffer_depth=16\n";
		const char *pAll = config_line (pText, "[all]", 1);
		if (!pAll)				// at the end, and what is added later counts for all again
		{
			size_t n = strlen (pText);
			if (n && pText[n - 1] != '\n' && !config_insert (pText, nMax, pText + n, "\n")) return -1;
			pAll = pText + strlen (pText);
			if (!config_insert (pText, nMax, pAll, "[all]\n")) return -1;
		}
		if (!config_insert (pText, nMax, pAll, Section)) return -1;
		bChanged = 1;
	}
	const char *pFirst = config_line (pText, "[", 0);
	if (pFirst && !config_line (pText, "boot_delay", 0) && !config_line (pText, "force_eeprom_read", 0))
	{
		if (!config_insert (pText, nMax, pFirst, "# quick start\nboot_delay=0\nforce_eeprom_read=0\n\n")) return -1;
		bChanged = 1;
	}
	return bChanged;
}

#endif
