#include <inttypes.h>
#include <iostream>
#include "assert.h"

#define TRUE true
#define FALSE false

#ifndef USE_RDTSC 
#define USE_RDTSC
#endif

#ifndef TIME_GLOBAL
#define TIME_GLOBAL
#endif

#define TIMESPEC_NSEC(ts) ((ts)->tv_sec * 1e9 + (ts)->tv_nsec)

#define TRR_THRESH 800

#ifndef PARAMS
#define PARAMS
inline int ROW_SIZE = 0; 
inline int ROW_TRAVERSE_SIZE = 0;
inline int NUM_ROWS = 0;// 1GB / # banks / size of row
inline int NUM_BANKS = 0; 
#endif
