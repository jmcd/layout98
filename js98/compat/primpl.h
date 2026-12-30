/* Stand-in for NSPR's private header: only what prprf, prdtoa and prlong need. */
#ifndef primpl_h___
#define primpl_h___
#include <stdlib.h>
#include <string.h>
#include "prtypes.h"
#include "prlog.h"
#include "prlong.h"
#include "prlock.h"
#include "prmem.h"
#include "prprf.h"
/* The engine never reads NSPR error state. */
#define PR_SetError(code, oserr) ((void)0)
#define _pr_initialized 1
#define _PR_ImplicitInitialization() ((void)0)
#endif
