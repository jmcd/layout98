/*
 * The contents of this file are subject to the Netscape Public License
 * Version 1.0 (the "License"); you may not use this file except in
 * compliance with the License. You may obtain a copy of the License at
 * http://www.mozilla.org/NPL/
 *
 * Software distributed under the License is distributed on an "AS IS"
 * basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the
 * License for the specific language governing rights and limitations
 * under the License.
 *
 * The Original Code is Mozilla Communicator client code, released March
 * 31, 1998.
 *
 * The Initial Developer of the Original Code is Netscape Communications
 * Corporation. Portions created by Netscape are Copyright (C) 1998
 * Netscape Communications Corporation. All Rights Reserved.
 *
 * Contributor(s): jmcd.
 */

/* The few NSPR runtime entry points the single-threaded engine links against. */
#include <stdio.h>
#include <stdlib.h>
#include "prtypes.h"
#include "prlog.h"
#include "prlock.h"
#include "prmem.h"
#include "prbit.h"

void PR_Assert(const char *s, const char *file, PRIntn ln)
{
    fprintf(stderr, "Assertion failure: %s, at %s:%d\n", s, file, ln);
    abort();
}
PRLock *PR_NewLock(void) { static char dummy; return (PRLock *)&dummy; }
void PR_DestroyLock(PRLock *l) { (void)l; }
void PR_Lock(PRLock *l) { (void)l; }
PRStatus PR_Unlock(PRLock *l) { (void)l; return PR_SUCCESS; }

void *PR_Malloc(PRUint32 n) { return malloc(n); }
void *PR_Calloc(PRUint32 n, PRUint32 size) { return calloc(n, size); }
void *PR_Realloc(void *p, PRUint32 n) { return realloc(p, n); }
void PR_Free(void *p) { free(p); }

/* Smallest i such that 1 << i >= n. */
PRIntn PR_CeilingLog2(PRUint32 n)
{
    return n <= 1 ? 0 : 32 - __builtin_clz(n - 1);
}

/* js98: leaks are not checked natively either (ASAN_OPTIONS in the tests). */
#if defined(__EMSCRIPTEN__) && defined(__SANITIZE_ADDRESS__)
int __lsan_is_turned_off(void) { return 1; }
#endif
