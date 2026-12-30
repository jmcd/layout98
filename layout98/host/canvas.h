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
extern Canvas canvas;

extern int  canvas_resize(int w, int h);		/* 0 if out of memory */
extern void canvas_clip(FE_Region region);		/* NULL for none */
extern const XP_Rect *canvas_window(const XP_Rect *r);	/* returns the old one */

extern void canvas_fill(int x, int y, int w, int h, LO_Color c);
extern void canvas_stipple(int x, int y, int w, int h, LO_Color c); /* every other pixel */
extern void canvas_mask(int x, int y, int w, int h, const uint8 *coverage, LO_Color c);
extern void canvas_ellipse(int x, int y, int w, int h, LO_Color c, int outline);

/* region.c */
typedef struct { int n, max; XP_Rect *r; } Region;	/* rectangles never overlap */
#endif
