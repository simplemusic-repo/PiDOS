//
// profile.h -- where the cores 1 to 3 spend their time, for the log
//
#ifndef _profile_h
#define _profile_h

#include <circle/logger.h>
#include <circle/multicore.h>

#define IPI_PROFILE	IPI_USER

void ProfileStart (void);		// only with sys/log.txt
void ProfileStop (void);
void ProfileSample (unsigned nCore);
void ProfileLog (CLogger *pLogger);	// and starts again

#endif
