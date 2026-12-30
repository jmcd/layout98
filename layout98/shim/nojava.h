#ifndef shim_nojava_h
#define shim_nojava_h
/*
 * What lib/libmocha/lm_taint.c needs to compile without Java and without the
 * security library, which was stripped from the 1998 release.  Signed scripts
 * do not work; the rule that a script may only touch pages of its own origin
 * does.
 */
#include "jri.h"
typedef struct ZIG ZIG;
typedef struct zip_t zip_t;
#define zip_open(name) ((zip_t *)NULL)
#define zip_close(zip) ((void)0)
#define LJ_JSJ_CurrentEnv(cx) ((JRIEnv *)NULL)
#define LJ_LoadFromZipFile(zip, name) ((char *)NULL)
#define PrintToConsole(text) ((void)0)
#endif
