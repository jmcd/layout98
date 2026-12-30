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

/* Text.  Measuring and drawing use the same glyphs, so they always agree. */
#ifndef font_h
#define font_h
#include "canvas.h"

typedef struct Font Font;
extern Font *font_for(LO_TextAttr *attr);
extern int font_pixels(LO_TextAttr *attr);
extern int font_pixels_of(Font *f);
extern int font_ascent(Font *f), font_descent(Font *f);
extern int font_width(Font *f, const char *s, int len);
extern int font_x_height(Font *f);
/* x is the left edge and y the baseline. */
extern void font_draw(Font *f, int x, int y, const char *s, int len, LO_Color c);
#endif
