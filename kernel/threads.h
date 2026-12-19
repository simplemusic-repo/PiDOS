//
// threads.h -- threads for the emulator core. Core 1 belongs to the PC alone;
// cores 2 and 3 run the helpers (picture, Voodoo, CD). On one core the threads
// take turns: each one goes on until it has to wait.
//
#ifndef _threads_h
#define _threads_h

#define PC_CORE		1

void ThreadsStart (void);			// on core 0, before the other cores
void ThreadsRun (unsigned nCore);		// on cores 1..3, does not return
void ThreadsStartPC (void (*pFunction) (void *));

#endif
