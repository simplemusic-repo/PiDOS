//
// guard5.cpp -- Raspberry Pi 5 / 500: keeps an eye on the program itself
//
// On a real Pi 5 v0.49 stopped at an instruction that was in order on the card, so what
// the processor got from the memory at that moment was not what had been loaded. Until it
// is known where that comes from: the program lies in the memory twice. Its pages are
// read-only for all cores. Where it is not as it was loaded, it is repaired and the
// instruction is done again, and everything found goes into the log.
//
#if RASPPI >= 5
#include "guard5.h"
#include <circle/armv8mmu.h>
#include <circle/synchronize.h>
#include <circle/sysconfig.h>
#include <circle/memory.h>

#define PLAIN	__attribute__ ((target ("general-regs-only")))	// called from exceptions: no SIMD register

extern "C" u8 _etext;
static u64 *s_pCopy;
static uintptr s_nEnd;
static volatile int s_nLock;
static volatile unsigned s_nRepaired, s_nAgain, s_nRefused;		// how often
static u64 s_Repaired[3], s_Refused[2], s_nAgainAt;			// the first ones: address, found, right; from, to
static const uintptr Start = MEM_KERNEL_START;

PLAIN static void Take (void) { while (__atomic_exchange_n (&s_nLock, 1, __ATOMIC_ACQUIRE)) ; }
PLAIN static void Drop (void) { __atomic_store_n (&s_nLock, 0, __ATOMIC_RELEASE); }

// the pages (64 KB) that hold nothing but code
PLAIN static void ReadOnly (bool bOn)
{
	u64 nTable;
	asm volatile ("mrs %0, ttbr0_el1" : "=r" (nTable));
	volatile u64 *pLevel2 = (volatile u64 *) (nTable & 0xFFFFFFFF0000ul);
	for (uintptr a = Start & ~0xFFFFul; a + 0x10000 <= ((uintptr) &_etext & ~0xFFFFul); a += 0x10000)
	{
		if (a < Start) continue;
		volatile u64 *pPage = (volatile u64 *) (pLevel2[a >> 29] & 0xFFFFFFFF0000ul) + (a >> 16 & 0x1FFF);
		*pPage = (*pPage & ~(3ul << 6)) | (u64) (bOn ? ATTRIB_AP_RO_EL1 : ATTRIB_AP_RW_EL1) << 6;
	}
	asm volatile ("dsb ish\n\ttlbi vmalle1is\n\tdsb ish\n\tisb");
}

void GuardStart (void)
{
	s_nEnd = (uintptr) &_etext & ~63ul;
	size_t nSize = s_nEnd - Start;
	u64 *pCopy = (u64 *) CMemorySystem::HeapAllocate (nSize, HEAP_ANY);
	if (!pCopy) return;
	for (size_t i = 0; i < nSize / 8; i++) pCopy[i] = ((volatile u64 *) Start)[i];
	s_pCopy = pCopy;
	DataSyncBarrier ();
	ReadOnly (true);
}

// true: something was wrong in this piece, and is right now. The lock is held.
PLAIN static bool Repair (uintptr nFrom, uintptr nTo)
{
	bool bFound = false;
	for (uintptr a = nFrom; a < nTo; a += 8)
	{
		u64 nRight = s_pCopy[(a - Start) / 8], nFound = *(volatile u64 *) a;
		if (nFound == nRight) continue;
		if (!bFound) ReadOnly (false);
		bFound = true;
		if (s_nRepaired++ == 0) { s_Repaired[0] = a; s_Repaired[1] = nFound; s_Repaired[2] = nRight; }
		*(volatile u64 *) a = nRight;
		asm volatile ("dc civac, %0\n\tdsb ish" : : "r" (a));
	}
	if (bFound) ReadOnly (true);
	asm volatile ("dsb ish\n\tic ialluis\n\tdsb ish\n\tisb");
	return bFound;
}

void GuardCheck (void)
{
	static uintptr s_nAt = Start;
	if (!s_pCopy) return;
	uintptr nTo = s_nAt + 0x200000 < s_nEnd ? s_nAt + 0x200000 : s_nEnd;
	bool bWrong = false;
	for (uintptr a = s_nAt; a < nTo && !bWrong; a += 8) bWrong = *(volatile u64 *) a != s_pCopy[(a - Start) / 8];
	if (bWrong)
	{
		u64 nFlags;
		asm volatile ("mrs %0, daif\n\tmsr daifset, #3" : "=r" (nFlags));	// an interrupt may want the lock, too
		Take ();
		Repair (s_nAt, nTo);
		Drop ();
		asm volatile ("msr daif, %0" : : "r" (nFlags));
	}
	s_nAt = nTo < s_nEnd ? nTo : Start;
}

bool GuardReport (char *pText, size_t nSize)
{
	static unsigned s_nTold;
	unsigned nNow = s_nRepaired + s_nAgain + s_nRefused;
	if (nNow == s_nTold) return false;
	s_nTold = nNow;
	CString Text;
	Text.Format ("repaired %u (first %lX: %lX, right %lX), again %u (%lX), refused %u (%lX to %lX)",
		     s_nRepaired, s_Repaired[0], s_Repaired[1], s_Repaired[2], s_nAgain, s_nAgainAt, s_nRefused, s_Refused[0], s_Refused[1]);
	strncpy (pText, Text, nSize - 1);
	pText[nSize - 1] = 0;
	return true;
}

// exceptionstub64.S: an unknown instruction at nPC; where to go on, 0: it stays an error
extern "C" PLAIN uintptr pidos_undefined (uintptr nPC)
{
	static uintptr s_nLast;
	static unsigned s_nTimes;
	if (!s_pCopy || nPC < Start || nPC >= s_nEnd) return 0;
	Take ();
	u64 nNow;
	asm volatile ("mrs %0, cntpct_el0" : "=r" (nNow));
	static u64 s_nWhen;
	if (nPC != s_nLast || nNow - s_nWhen > 54000000) s_nTimes = 0;		// a second
	s_nLast = nPC;
	s_nWhen = nNow;
	bool bAgain = ++s_nTimes <= 5;
	if (bAgain && !Repair (Start, s_nEnd) && s_nAgain++ == 0) s_nAgainAt = nPC;
	Drop ();
	return bAgain ? nPC : 0;
}

// a write to the program: it is left out
extern "C" PLAIN uintptr pidos_refuse (uintptr nPC, uintptr nAddress, u64 nESR)
{
	if (!s_pCopy || nAddress < Start || nAddress >= s_nEnd || !(nESR & 1 << 6) || (nESR & 0x3C) != 0x0C) return 0;
	if (s_nRefused >= 1000) return 0;
	if (__atomic_fetch_add (&s_nRefused, 1, __ATOMIC_RELAXED) == 0) { s_Refused[0] = nPC; s_Refused[1] = nAddress; }
	return nPC + 4;
}
#endif
