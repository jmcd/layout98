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
