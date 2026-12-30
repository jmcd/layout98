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

/* Pictures: see image.c. */
#ifndef image_h
#define image_h
#include "lo_ele.h"

typedef struct { char key; LO_Color c; } IconColor;
typedef struct { int number, w, h; const char *const *rows; } Icon;	/* a key for each pixel, ' ' for none */
/* Both end with zeros. */
extern const IconColor icon_colors[];
extern const Icon icons[];

extern void image_start(MWContext *cx);
extern void image_background(MWContext *cx);	/* the page's colour changed */
#endif
