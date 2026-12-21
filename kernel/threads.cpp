//
// threads.cpp
//
#include "threads.h"
#include "../core/pidos.h"
#include <circle/alloc.h>
#include <circle/multicore.h>
#include <circle/spinlock.h>
#include <circle/timer.h>
#include <circle/util.h>

#define STACK_PC	(4 * 1024 * 1024)
#define STACK_HELPER	(512 * 1024)

extern "C" void ThreadSwitch (void **ppOldSP, void *pNewSP);

struct TThread
{
	void *pSP;
	void *pTLS;
	void (*pFunction) (void *);
	void *pParam;
	u8 *pStack;
	TThread *pNext;			// ring of one core
	volatile bool bDone, bDetached;
};

static TThread s_Idle[CORES];		// the core's own stack
static TThread *s_pCurrent[CORES];
static volatile unsigned s_nWaits[CORES];	// turns in a row in which nobody could go on
static unsigned s_nThreads[CORES];
static CSpinLock s_Lock (TASK_LEVEL);

static inline void SetTLS (void *p) { asm volatile ("msr tpidr_el0, %0" : : "r" (p)); }

// 64 pointers for the __thread variables of the core, see glue.c
static void *NewTLS (void) { return calloc (64, sizeof (void *)); }

static void SwitchTo (unsigned nCore, TThread *pNew)
{
	TThread *pOld = s_pCurrent[nCore];
	if (pNew == pOld) return;
	s_pCurrent[nCore] = pNew;
	SetTLS (pNew->pTLS);
	ThreadSwitch (&pOld->pSP, pNew->pSP);
}

static void Entry (void)
{
	TThread *t = s_pCurrent[CMultiCoreSupport::ThisCore ()];
	(*t->pFunction) (t->pParam);
	t->bDone = true;
	DataSyncBarrier ();
	asm volatile ("sev");
	for (;;) pidos_yield ();		// is taken out of the ring by the idle loop
}

static TThread *NewThread (unsigned nCore, void (*pFunction) (void *), void *pParam, size_t nStack)
{
	TThread *t = (TThread *) malloc (sizeof (TThread));
	memset (t, 0, sizeof *t);
	t->pFunction = pFunction;
	t->pParam = pParam;
	t->pTLS = NewTLS ();
	t->pStack = (u8 *) malloc (nStack);
	u64 *pSP = (u64 *) ((((uintptr) t->pStack + nStack - 64) & ~15ul) - 176);
	memset (pSP, 0, 176);
	pSP[11] = (u64) (uintptr) Entry;	// x30
	t->pSP = pSP;

	s_Lock.Acquire ();
	TThread *pIdle = &s_Idle[nCore];
	t->pNext = pIdle->pNext;
	DataMemBarrier ();
	pIdle->pNext = t;
	s_nThreads[nCore]++;
	s_Lock.Release ();
	DataSyncBarrier ();
	asm volatile ("sev");
	return t;
}

void ThreadsStart (void)
{
	for (unsigned i = 0; i < CORES; i++)
	{
		s_Idle[i].pTLS = NewTLS ();
		s_Idle[i].pNext = &s_Idle[i];
		s_pCurrent[i] = &s_Idle[i];
	}
	SetTLS (s_Idle[0].pTLS);
}

void ThreadsStartPC (void (*pFunction) (void *))
{
	NewThread (PC_CORE, pFunction, 0, STACK_PC);
}

void ThreadsRun (unsigned nCore)
{
	SetTLS (s_Idle[nCore].pTLS);
	// wfe ends at the latest after about 40 us, for waits with a time limit
	u64 nControl;
	asm volatile ("mrs %0, cntkctl_el1" : "=r" (nControl));
	nControl = (nControl & ~0xFCul) | 10 << 4 | 1 << 2;
	asm volatile ("msr cntkctl_el1, %0" : : "r" (nControl));
	for (;;)
	{
		TThread *pIdle = &s_Idle[nCore];
		for (TThread *p = pIdle; p->pNext != pIdle; p = p->pNext)
		{
			TThread *t = p->pNext;
			if (!t->bDone || !t->bDetached) continue;
			s_Lock.Acquire ();
			bool bOK = p->pNext == t;
			if (bOK) { p->pNext = t->pNext; s_nThreads[nCore]--; }
			s_Lock.Release ();
			if (bOK) { free (t->pStack); free (t->pTLS); free (t); }
			break;
		}
		if (s_nWaits[nCore] > s_nThreads[nCore]) asm volatile ("wfe");
		pidos_yield ();
	}
}

extern "C" {

// the next thread of this core gets its turn
void pidos_yield (void)
{
	unsigned nCore = CMultiCoreSupport::ThisCore ();
	if (nCore == 0) return;
	s_nWaits[nCore]++;
	SwitchTo (nCore, s_pCurrent[nCore]->pNext);
}

void pidos_rest (void) { pidos_yield (); s_nWaits[CMultiCoreSupport::ThisCore ()] = 0; }

// wfe: the event stream wakes the core after 40 us at the latest (ThreadsRun)
void pidos_nap (void)
{
	u64 nEnd = pidos_micros () + 20;
	do { pidos_rest (); asm volatile ("wfe"); } while (pidos_micros () < nEnd);
}

static inline void GoOn (void) { s_nWaits[CMultiCoreSupport::ThisCore ()] = 0; }

void pidos_sleep_ms (unsigned ms)
{
	u64 nEnd = CTimer::GetClockTicks64 () + ms * 1000ull;
	while (CTimer::GetClockTicks64 () < nEnd)
	{
		if (CMultiCoreSupport::ThisCore () == 0) asm volatile ("yield");
		else pidos_yield ();
	}
	GoOn ();
}

u64 pidos_micros (void) { return CTimer::GetClockTicks64 (); }

// ---------------- the thread functions of 86Box ----------------

void *thread_create_named (void (*pFunction) (void *), void *pParam, const char *pName)
{
	static unsigned s_nNext;
	unsigned nCore = 2 + (s_nNext++ & 1);
	// the lines of the video card apart from the work that takes long at a time
	if (!strcmp (pName, "svga_lines") || !strcmp (pName, "ide-read")) nCore = 3;
	if (!strcmp (pName, "blit_thread") || !strcmp (pName, "snd_worker") || !strcmp (pName, "voodoo_lines")) nCore = 2;
	// the Voodoo: each painter has its core, the one that reads the commands is
	// beside the painter that has no sound to share with
	if (!strcmp (pName, "voodoo_render_thread_1")) nCore = 2;
	if (!strcmp (pName, "voodoo_render_thread_2") || !strcmp (pName, "voodoo_fifo_thread")) nCore = 3;
	pidos_log ("thread %s on core %u", pName, nCore);
	return NewThread (nCore, pFunction, pParam, STACK_HELPER);
}

int thread_wait (void *pThread)
{
	TThread *t = (TThread *) pThread;
	if (!t) return 0;
	while (!t->bDone) pidos_yield ();
	GoOn ();
	t->bDetached = true;
	return 0;
}

void thread_detach (void *pThread) { if (pThread) ((TThread *) pThread)->bDetached = true; }

struct TEvent { volatile int nState; };

void *thread_create_event (void) { return calloc (1, sizeof (TEvent)); }
void thread_destroy_event (void *p) { free (p); }

void thread_set_event (void *p)
{
	__atomic_store_n (&((TEvent *) p)->nState, 1, __ATOMIC_SEQ_CST);
	DataSyncBarrier ();
	asm volatile ("sev");
}

void thread_reset_event (void *p) { __atomic_store_n (&((TEvent *) p)->nState, 0, __ATOMIC_SEQ_CST); }

int thread_wait_event (void *p, int nTimeout)
{
	TEvent *e = (TEvent *) p;
	u64 nEnd = nTimeout >= 0 ? CTimer::GetClockTicks64 () + nTimeout * 1000ull : 0;
	while (!__atomic_load_n (&e->nState, __ATOMIC_ACQUIRE))
	{
		if (nTimeout >= 0 && CTimer::GetClockTicks64 () >= nEnd) { GoOn (); return 1; }
		pidos_yield ();
	}
	GoOn ();
	return 0;
}

struct TMutex { volatile int nLocked; };

void *thread_create_mutex (void) { return calloc (1, sizeof (TMutex)); }
void thread_close_mutex (void *p) { free (p); }

int thread_test_mutex (void *p)
{
	return p && !__atomic_exchange_n (&((TMutex *) p)->nLocked, 1, __ATOMIC_ACQUIRE);
}

int thread_wait_mutex (void *p)
{
	if (!p) return 0;
	while (!thread_test_mutex (p)) pidos_yield ();
	GoOn ();
	return 1;
}

int thread_release_mutex (void *p)
{
	if (!p) return 0;
	__atomic_store_n (&((TMutex *) p)->nLocked, 0, __ATOMIC_RELEASE);
	DataSyncBarrier ();
	asm volatile ("sev");
	return 1;
}

}
