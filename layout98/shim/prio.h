#ifndef shim_prio_h
#define shim_prio_h
/* Layout never does I/O itself: only the names have to exist. */
#include "prtypes.h"
#include "prlong.h"
#include "prtime.h"
typedef struct PRFileDesc PRFileDesc;
typedef struct PRFileInfo PRFileInfo;
typedef struct PRDir PRDir;
typedef struct PRPollDesc PRPollDesc;
typedef struct PRIOMethods PRIOMethods;
#endif
