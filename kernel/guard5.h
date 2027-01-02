// guard5.h -- Pi 5 / 500: the program in the memory stays as it was loaded (guard5.cpp)
#ifndef _guard5_h
#define _guard5_h
#include <circle/types.h>
#include <circle/string.h>
#include <circle/util.h>
void GuardStart (void);					// before the other cores start
void GuardOwnTable (void);				// on the core of the PC, before it runs
unsigned GuardCount (void);				// how often an instruction had to be done again
void GuardCheck (void);					// once a second, a piece each time
bool GuardReport (char *pText, size_t nSize);		// true: there is something new to tell
#endif
