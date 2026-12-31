//
// profile.cpp
//
// 100 times a second core 0 interrupts the others and notes where they were.
//
#include "profile.h"
#include <circle/logger.h>
#include <circle/multicore.h>
#include <circle/string.h>
#include <circle/timer.h>
#include <circle/util.h>

#define SAMPLES	1200
#define STEP	64			// bytes of code that count as one place
#define PLACES	14

extern "C" u8 _start, _etext;

static u32 s_Where[CORES][SAMPLES];
static volatile unsigned s_nUsed[CORES];
static volatile bool s_bOn;

static void Tick (void)
{
	if (!s_bOn) return;
	for (unsigned i = 1; i < CORES; i++) CMultiCoreSupport::SendIPI (i, IPI_PROFILE);
}

void ProfileStart (void)
{
	static bool s_bRegistered;
	if (!s_bRegistered) CTimer::Get ()->RegisterPeriodicHandler (Tick);
	s_bRegistered = true;
	s_bOn = true;
}

void ProfileStop (void)
{
	s_bOn = false;
}

void ProfileSample (unsigned nCore)		// in the interrupt, on the core itself
{
	u64 nPC;
	asm volatile ("mrs %0, elr_el1" : "=r" (nPC));
	unsigned n = s_nUsed[nCore];
	if (n >= SAMPLES) return;
	s_Where[nCore][n] = nPC < 0x100000000ul ? (u32) nPC : ~0u;
	DataMemBarrier ();
	s_nUsed[nCore] = n + 1;
}

// "core 1: 1000, compiled 61.0 %, 8a3c40 5.1 ...": tools/profile.py gives the names
void ProfileLog (CLogger *pLogger)
{
	s_bOn = false;				// the last samples arrive while core 1 is written
	for (unsigned nCore = 1; nCore < CORES; nCore++)
	{
		static u32 Place[SAMPLES];
		static u16 Count[SAMPLES];
		unsigned n = s_nUsed[nCore], nPlaces = 0, nCompiled = 0;
		for (unsigned i = 0; i < n; i++)
		{
			u32 p = s_Where[nCore][i];
			if (p < (uintptr) &_start || p >= (uintptr) &_etext) { nCompiled++; continue; }
			p &= ~(STEP - 1);
			unsigned k = 0;
			while (k < nPlaces && Place[k] != p) k++;
			if (k == nPlaces) { Place[nPlaces] = p; Count[nPlaces++] = 0; }
			Count[k]++;
		}
		CString Line, Part;
		Line.Format ("core %u: %u, compiled %u", nCore, n, nCompiled);
		for (unsigned j = 0; j < PLACES; j++)
		{
			unsigned nBest = 0;
			for (unsigned k = 1; k < nPlaces; k++) if (Count[k] > Count[nBest]) nBest = k;
			if (!nPlaces || Count[nBest] < 5) break;
			Part.Format (" %x:%u", Place[nBest], (unsigned) Count[nBest]);
			Line.Append (Part);
			Count[nBest] = 0;
		}
		pLogger->Write ("profile", LogNotice, "%s", (const char *) Line);
		s_nUsed[nCore] = 0;
	}
	s_bOn = true;
}
