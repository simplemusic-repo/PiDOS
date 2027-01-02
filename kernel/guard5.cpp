//
// guard5.cpp -- Raspberry Pi 5 / 500: keeps an eye on the program itself
//
// On a real Pi 5 v0.49 stopped at an instruction that was in order on the card, so what
// the processor got from the memory at that moment was not what had been loaded. Until it
// is known where that comes from: the program lies in the memory twice. Its pages are
// read-only for all cores. Where it is not as it was loaded, it is repaired and the
// instruction is done again, and everything found goes into the log.
//
// v0.51 stopped the same way in code of the recompiler. Both times (0x770600, 0x42360640)
// it was the first instruction of a line of 64 bytes: a whole line in the instruction
// cache was wrong. So compiled code gets the same: the line is fetched again.
//
// v0.52 did that 20 times in ten seconds, then the processor found no page for the program
// (0x5E7D68), though it is always there. All that happened on the core of the PC, the only
// one with two kinds of page tables: 64 KB for everything (Circle), 4 KB for the window of
// fastmem.c. No usual system mixes them on one core. So this core gets a table for
// everything with 4 KB, too (GuardOwnTable()). What goes wrong all the same is done again,
// the window is then flushed in the plainest way, and in the end the clock goes down.
//
#if RASPPI >= 5
#include "guard5.h"
#include <circle/armv8mmu.h>
#include <circle/synchronize.h>
#include <circle/sysconfig.h>
#include <circle/memory.h>
#include <circle/machineinfo.h>
#include <circle/logger.h>

#define PLAIN	__attribute__ ((target ("general-regs-only")))	// called from exceptions: no SIMD register

extern "C" u8 _etext;
static u64 *s_pCopy;
static uintptr s_nEnd;
static volatile int s_nLock;
static volatile unsigned s_nRepaired, s_nAgain, s_nRefused;		// how often
static u64 s_Repaired[3], s_Refused[2], s_nAgainAt;			// the first ones: address, found, right; from, to
static volatile unsigned s_nCompiled;					// the same in compiled code
static u64 s_nCompiledAt;
static u32 s_Compiled[4];						// what the memory says there
static volatile unsigned s_nNoPage;					// no page for a piece of the program or compiled code
static u64 s_nNoPageAt;
static volatile unsigned s_Core[4];					// which core all that happened on
extern "C" int pidos_fast_plain;					// core/fastmem.c: flush the whole TLB
static volatile u64 *s_pTable;						// Circle's table, level 2
static volatile unsigned s_nZero, s_nZeroStays;				// writelookup2[] said 0 and did not in memory; and did there, too
extern "C" uintptr writelookup2[];					// mem.c of 86Box: page of the PC -> where it is
static volatile u64 *s_pFine;						// 4 KB pages of the first MBs in the table of the PC's core
#define FINE		8						// that many pieces of 2 MB
extern "C" int pidos_is_code (uintptr nPC);				// core/fastmem.c
static const uintptr Start = MEM_KERNEL_START;

PLAIN static void Take (void) { while (__atomic_exchange_n (&s_nLock, 1, __ATOMIC_ACQUIRE)) ; }
PLAIN static void Drop (void) { __atomic_store_n (&s_nLock, 0, __ATOMIC_RELEASE); }

// the pages (64 KB) that hold nothing but code
PLAIN static void ReadOnly (bool bOn)
{
	for (uintptr a = Start & ~0xFFFFul; a + 0x10000 <= ((uintptr) &_etext & ~0xFFFFul); a += 0x10000)
	{
		if (a < Start) continue;
		volatile u64 *pPage = (volatile u64 *) (s_pTable[a >> 29] & 0xFFFFFFFF0000ul) + (a >> 16 & 0x1FFF);
		*pPage = (*pPage & ~(3ul << 6)) | (u64) (bOn ? ATTRIB_AP_RO_EL1 : ATTRIB_AP_RW_EL1) << 6;
		if (!s_pFine) continue;
		for (unsigned i = 0; i < 16; i++)
		{
			volatile u64 *p = s_pFine + (a >> 12) + i;
			*p = (*p & ~(3ul << 6)) | (*pPage & 3ul << 6);
		}
	}
	asm volatile ("dsb ish\n\ttlbi vmalle1is\n\tdsb ish\n\tisb");
}

// Circle's table says that there is memory up to 4 GB, on a Pi with 2 GB, too, and it lets everyone
// into the first 512 KB, where the firmware has its own program (Linux: "atf@0, no-map"), and into
// the last 4 MB of the first GB, which the firmware leaves out as well. Nothing in here
// goes there, but the processor may look ahead there, as it does on a wrong guess, and what comes
// back then is not memory. What v0.49 to v0.53 stumbled over on a Pi 5 with 2 GB looked like lines
// of zeros. So: nothing where nothing is, and a page of our own in place of the firmware's.
static void OnlyWhatIsThere (void)
{
	static u8 s_Empty[0x10000] __attribute__ ((aligned (0x10000)));
	u64 nTop = (u64) CMachineInfo::Get ()->GetRAMSize () << 20;
	unsigned nGone = 0;
	if (nTop < 0x40000000) return;					// not known
	for (u64 a = 0; a < 0x100000000ul; a += 0x10000)
	{
		volatile u64 *pPages = (volatile u64 *) (s_pTable[a >> 29] & 0xFFFFFFFF0000ul);
		volatile u64 *pPage = pPages + (a >> 16 & 0x1FFF);
		bool bFirmware = a < 0x80000;
		if (!bFirmware && !(a >= 0x3FC00000 && a < 0x40000000) && a < nTop) continue;
		u64 nOld = *pPage;
		*pPage = 0;
		if (bFirmware)
		{
			asm volatile ("dsb ish\n\ttlbi vmalle1is\n\tdsb ish\n\tisb");
			*pPage = (nOld & ~0xFFFFFFFF0000ul) | (uintptr) s_Empty | 1ul << 53;	// no code
		}
		nGone++;
	}
	asm volatile ("dsb ish\n\ttlbi vmalle1is\n\tdsb ish\n\tisb");
	CLogger::Get ()->Write ("guard", LogNotice, "memory ends at %u MB, %u MB without memory are not reachable any more", (unsigned) (nTop >> 20), nGone / 16);
}

void GuardStart (void)
{
	u64 nTable;
	asm volatile ("mrs %0, ttbr0_el1" : "=r" (nTable));
	s_pTable = (volatile u64 *) (nTable & 0xFFFFFFFF0000ul);
	OnlyWhatIsThere ();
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

// On the core of the PC, once: the same pages as in Circle's table, which the other cores keep,
// with 2 MB at once where nothing differs in them, else 4 KB.
void GuardOwnTable (void)
{
	static const u64 Address = 0xFFFFFFFF0000ul;
	const unsigned GBS = 128;						// 37 bits, as Circle has it
	if (!s_pTable || s_pFine || (uintptr) &_etext > FINE * 0x200000ul) return;
	unsigned nTables = 1 + FINE;
	for (int nPass = 0; nPass < 2; nPass++)
	{
		static u64 *s_pNext;
		u64 *pLevel1 = 0, *pFine = 0;
		if (nPass)
		{
			u8 *p = (u8 *) CMemorySystem::HeapAllocate ((nTables + 1) * 4096, HEAP_ANY);
			if (!p) return;
			p = (u8 *) (((uintptr) p + 4095) & ~4095ul);
			memset (p, 0, nTables * 4096);
			pLevel1 = (u64 *) p;
			pFine = pLevel1 + 512;					// in one piece
			s_pNext = pFine + FINE * 512;
		}
		for (unsigned g = 0; g < GBS; g++)
		{
			if (!(s_pTable[g * 2] & 1) && !(s_pTable[g * 2 + 1] & 1)) continue;
			u64 *pLevel2 = 0;
			if (!nPass) nTables++;
			else { pLevel2 = s_pNext; s_pNext += 512; pLevel1[g] = (uintptr) pLevel2 | 3; }
			for (unsigned m = 0; m < 512; m++)			// 2 MB each: 32 pages of Circle
			{
				u64 nHalf = s_pTable[g * 2 + m / 256];
				if (!(nHalf & 1)) continue;
				volatile u64 *pPages = (volatile u64 *) (nHalf & Address) + (m % 256) * 32;
				bool bFine = g == 0 && m < FINE, bSame = !bFine;
				for (unsigned i = 0; i < 32 && bSame; i++) bSame = pPages[i] == pPages[0] + i * 0x10000ul;
				if (bSame && !(pPages[0] & 0x1FFFFF & Address) && pPages[0] & 1)
				{
					if (nPass) pLevel2[m] = pPages[0] & ~2ul;	// a block
					continue;
				}
				bool bNone = !bFine;
				for (unsigned i = 0; i < 32 && bNone; i++) bNone = !(pPages[i] & 1);
				if (bNone) continue;
				if (!nPass) { if (!bFine) nTables++; continue; }
				u64 *pLevel3 = bFine ? pFine + m * 512 : s_pNext;
				if (!bFine) s_pNext += 512;
				for (unsigned i = 0; i < 512; i++) pLevel3[i] = pPages[i / 16] & 1 ? pPages[i / 16] + (i % 16) * 4096ul : 0;
				pLevel2[m] = (uintptr) pLevel3 | 3;
			}
		}
		if (!nPass) continue;
		u64 nTCR, nSCTLR, nFlags;
		asm volatile ("mrs %0, tcr_el1" : "=r" (nTCR));
		asm volatile ("mrs %0, sctlr_el1" : "=r" (nSCTLR));
		nTCR &= ~TCR_EL1_TG0__MASK;					// 4 KB
		// no memory is used in here, and addresses are the same without the MMU
		asm volatile (
			"mrs	%0, daif\n\t"
			"msr	daifset, #15\n\t"
			"dsb	sy\n\tisb\n\t"
			"msr	sctlr_el1, %4\n\tisb\n\t"
			"msr	ttbr0_el1, %1\n\t"
			"msr	tcr_el1, %2\n\tisb\n\t"
			"tlbi	vmalle1\n\tic iallu\n\tdsb nsh\n\tisb\n\t"
			"msr	sctlr_el1, %3\n\tisb\n\t"
			"msr	daif, %0"
			: "=&r" (nFlags) : "r" ((uintptr) pLevel1), "r" (nTCR), "r" (nSCTLR), "r" (nSCTLR & ~(u64) SCTLR_EL1_M) : "memory");
		s_pFine = pFine;
		CLogger::Get ()->Write ("guard", LogNotice, "the PC's core has a table of its own, %u KB", nTables * 4);
	}
}

unsigned GuardCount (void) { return s_nAgain + s_nCompiled + s_nNoPage; }

// on the core where it happened, the lock is held
PLAIN static void Note (void)
{
	u64 nMPIDR;
	asm volatile ("mrs %0, mpidr_el1" : "=r" (nMPIDR));
	s_Core[nMPIDR >> 8 & 3]++;
	pidos_fast_plain = 1;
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
	unsigned nNow = s_nRepaired + s_nAgain + s_nRefused + s_nCompiled + s_nNoPage;
	if (nNow == s_nTold) return false;
	s_nTold = nNow;
	CString Text;
	Text.Format ("repaired %u (first %lX: %lX, right %lX), again %u (%lX), refused %u (%lX to %lX), compiled %u (%lX: %08X %08X %08X %08X), no page %u (%lX), zeros %u and %u, cores %u %u %u %u",
		     s_nRepaired, s_Repaired[0], s_Repaired[1], s_Repaired[2], s_nAgain, s_nAgainAt, s_nRefused, s_Refused[0], s_Refused[1],
		     s_nCompiled, s_nCompiledAt, s_Compiled[0], s_Compiled[1], s_Compiled[2], s_Compiled[3],
		     s_nNoPage, s_nNoPageAt, s_nZero, s_nZeroStays, s_Core[0], s_Core[1], s_Core[2], s_Core[3]);
	strncpy (pText, Text, nSize - 1);
	pText[nSize - 1] = 0;
	return true;
}

// exceptionstub64.S: an unknown instruction at nPC; where to go on, 0: it stays an error
extern "C" PLAIN uintptr pidos_undefined (uintptr nPC)
{
	static uintptr s_nLast;
	static unsigned s_nTimes;
	bool bProgram = s_pCopy && nPC >= Start && nPC < s_nEnd;
	if (!bProgram && ((nPC & 3) || !pidos_is_code (nPC))) return 0;
	Take ();
	u64 nNow;
	asm volatile ("mrs %0, cntpct_el0" : "=r" (nNow));
	static u64 s_nWhen;
	if (nPC != s_nLast || nNow - s_nWhen > 54000000) s_nTimes = 0;		// a second
	s_nLast = nPC;
	s_nWhen = nNow;
	bool bAgain = ++s_nTimes <= 5;
	Note ();
	if (!bProgram)
	{
		uintptr nLine = nPC & ~63ul;
		asm volatile ("dc civac, %0\n\tdsb ish\n\tic ialluis\n\tdsb ish\n\tisb" : : "r" (nLine));
		if (s_nCompiled++ == 0 || !bAgain)		// the first one, and the one that stays
		{
			s_nCompiledAt = nPC;
			for (unsigned i = 0; i < 4; i++) s_Compiled[i] = ((volatile u32 *) (nPC & ~15ul))[i];
		}
	}
	else if (bAgain && !Repair (Start, s_nEnd) && s_nAgain++ == 0) s_nAgainAt = nPC;
	Drop ();
	return bAgain ? nPC : 0;
}

// no page for the instruction at nPC, where there always is one
extern "C" PLAIN uintptr pidos_no_page (uintptr nPC, u64 nESR)
{
	static uintptr s_nLast;
	static unsigned s_nTimes;
	static u64 s_nWhen;
	if ((nESR & 0x3C) != 0x04 || (nPC & 3)) return 0;			// a translation fault
	if (!(s_pCopy && nPC >= Start && nPC < s_nEnd) && !pidos_is_code (nPC)) return 0;
	Take ();
	u64 nNow;
	asm volatile ("mrs %0, cntpct_el0" : "=r" (nNow));
	if (nPC != s_nLast || nNow - s_nWhen > 54000000) s_nTimes = 0;
	s_nLast = nPC;
	s_nWhen = nNow;
	bool bAgain = ++s_nTimes <= 5;
	Note ();
	if (s_nNoPage++ == 0) s_nNoPageAt = nPC;
	asm volatile ("dsb ish\n\ttlbi vmalle1\n\tic iallu\n\tdsb nsh\n\tisb");
	Drop ();
	return bAgain ? nPC : 0;
}

// a write to the program: it is left out
extern "C" PLAIN uintptr pidos_refuse (uintptr nPC, uintptr nAddress, u64 nESR)
{
	if (!s_pCopy || nAddress < Start || nAddress >= s_nEnd || !(nESR & 1 << 6) || (nESR & 0x3C) != 0x0C) return 0;
	if (pidos_is_code (nPC))
	{
		// where the PC writes comes from writelookup2[]: with a 0 in there the PC's address is taken
		// as ours. Is it there, or has only the cache a wrong line?
		volatile uintptr *p = &writelookup2[nAddress >> 12];
		if (*p == 0)
		{
			asm volatile ("dc civac, %0\n\tdsb ish" : : "r" (p));
			if (*p) s_nZero++;
			else { s_nZeroStays++; *p = (uintptr) -1; }		// not looked up yet
			pidos_fast_plain = 1;
		}
	}
	if (s_nRefused >= 1000) return 0;
	if (__atomic_fetch_add (&s_nRefused, 1, __ATOMIC_RELAXED) == 0) { s_Refused[0] = nPC; s_Refused[1] = nAddress; }
	return nPC + 4;
}
#endif
