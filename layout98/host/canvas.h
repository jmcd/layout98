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

/*
 * A pixel buffer and the few shapes the front end draws.  Everything goes
 * through the clip, which is the compositor's region cut down to one rectangle
 * while a painter is being called for that rectangle: antialiased edges must
 * land once, as blending the same pixel twice makes it darker.
 */
#ifndef canvas_h
#define canvas_h
#include "xp_core.h"
#include "fe_rgn.h"
#include "lo_ele.h"

typedef struct { int w, h; uint8 *px; } Canvas;		/* RGBA rows, top first */
extern Canvas *canvas;				/* what the rest draw on */

extern int  canvas_resize(Canvas *c, int w, int h);	/* 0 if out of memory */
extern void canvas_clip(FE_Region region);		/* NULL for none */
extern const XP_Rect *canvas_window(const XP_Rect *r);	/* returns the old one */

extern void canvas_fill(int x, int y, int w, int h, LO_Color c);
extern void canvas_stipple(int x, int y, int w, int h, LO_Color c); /* every other pixel */
extern void canvas_mask(int x, int y, int w, int h, const uint8 *coverage, LO_Color c);
extern void canvas_ellipse(int x, int y, int w, int h, LO_Color c, int outline);

/* A picture as big as it is to be drawn: rows of RGBA whose A means nothing, and
   perhaps a row of bits for each, first pixel highest, 1 where it is not clear. */
typedef struct { int w, h; const uint8 *px; int row; const uint8 *mask; int mask_row; } Picture;
/* Draw what is in a rectangle of it, repeating it beyond its edges.  x and y are
   where its corner is, wherever the rectangle is. */
extern void canvas_picture(int x, int y, int left, int top, int w, int h, const Picture *p);

/* region.c */
typedef struct { int n, max; XP_Rect *r; } Region;	/* rectangles never overlap */
#endif
