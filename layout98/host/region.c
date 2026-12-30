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
 * FE_*Region: sets of pixels, which Netscape took from the window system.
 * A region is a list of rectangles that do not overlap.
 */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "canvas.h"

static void add(Region *g, int32 left, int32 top, int32 right, int32 bottom)
{
    XP_Rect *r;

    if (left >= right || top >= bottom) return;
    if (g->n == g->max) {
	g->max = g->max ? g->max * 2 : 4;
	if (!(g->r = realloc(g->r, g->max * sizeof *g->r))) {
	    fprintf(stderr, "out of memory\n");
	    exit(1);
	}
    }
    r = &g->r[g->n++];
    r->left = left; r->top = top; r->right = right; r->bottom = bottom;
}

/* Results are built apart from their sources, which may be the same region. */
static void replace(Region *dst, Region *with)
{
    free(dst->r);
    *dst = *with;
}

static void append(Region *dst, const Region *src)
{
    int i;
    for (i = 0; i < src->n; i++)
	add(dst, src->r[i].left, src->r[i].top, src->r[i].right, src->r[i].bottom);
}

FE_Region FE_CreateRegion(void) { return calloc(1, sizeof(Region)); }

FE_Region FE_CreateRectRegion(XP_Rect *r)
{
    Region *g = FE_CreateRegion();
    if (g) add(g, r->left, r->top, r->right, r->bottom);
    return g;
}

void FE_DestroyRegion(FE_Region region)
{
    Region *g = region;
    if (g) { free(g->r); free(g); }
}

FE_Region FE_CopyRegion(FE_Region src, FE_Region dst)
{
    Region out = { 0, 0, NULL };

    if (!dst && !(dst = FE_CreateRegion())) return NULL;
    append(&out, src);
    replace(dst, &out);
    return dst;
}

void FE_IntersectRegion(FE_Region src1, FE_Region src2, FE_Region dst)
{
    Region *a = src1, *b = src2, out = { 0, 0, NULL };
    int i, j;

    for (i = 0; i < a->n; i++)
	for (j = 0; j < b->n; j++) {
	    XP_Rect *p = &a->r[i], *q = &b->r[j];
	    add(&out, p->left > q->left ? p->left : q->left,
		p->top > q->top ? p->top : q->top,
		p->right < q->right ? p->right : q->right,
		p->bottom < q->bottom ? p->bottom : q->bottom);
	}
    replace(dst, &out);
}

static void subtract_rect(Region *g, const XP_Rect *q)
{
    Region out = { 0, 0, NULL };
    int i;

    for (i = 0; i < g->n; i++) {
	XP_Rect p = g->r[i];
	int32 top = p.top > q->top ? p.top : q->top;
	int32 bottom = p.bottom < q->bottom ? p.bottom : q->bottom;

	if (top >= bottom || p.left >= q->right || q->left >= p.right) {
	    add(&out, p.left, p.top, p.right, p.bottom);
	    continue;
	}
	add(&out, p.left, p.top, p.right, top);			/* above */
	add(&out, p.left, top, q->left, bottom);		/* left */
	add(&out, q->right, top, p.right, bottom);		/* right */
	add(&out, p.left, bottom, p.right, p.bottom);		/* below */
    }
    replace(g, &out);
}

static void difference(Region *a, Region *b, Region *out)
{
    int i;
    append(out, a);
    for (i = 0; i < b->n; i++) subtract_rect(out, &b->r[i]);
}

void FE_SubtractRegion(FE_Region src1, FE_Region src2, FE_Region dst)
{
    Region out = { 0, 0, NULL };
    difference(src1, src2, &out);
    replace(dst, &out);
}

void FE_UnionRegion(FE_Region src1, FE_Region src2, FE_Region dst)
{
    Region out = { 0, 0, NULL };
    difference(src1, src2, &out);
    append(&out, src2);
    replace(dst, &out);
}

XP_Bool FE_IsEmptyRegion(FE_Region region) { return ((Region *)region)->n == 0; }

void FE_GetRegionBoundingBox(FE_Region region, XP_Rect *box)
{
    Region *g = region;
    int i;

    memset(box, 0, sizeof *box);
    for (i = 0; i < g->n; i++) {
	XP_Rect *r = &g->r[i];
	if (!i) { *box = *r; continue; }
	if (r->left < box->left) box->left = r->left;
	if (r->top < box->top) box->top = r->top;
	if (r->right > box->right) box->right = r->right;
	if (r->bottom > box->bottom) box->bottom = r->bottom;
    }
}

void FE_OffsetRegion(FE_Region region, int32 dx, int32 dy)
{
    Region *g = region;
    int i;

    for (i = 0; i < g->n; i++) {
	g->r[i].left += dx; g->r[i].right += dx;
	g->r[i].top += dy; g->r[i].bottom += dy;
    }
}

/* Painters are called through here, so drawing is held to the one rectangle. */
void FE_ForEachRectInRegion(FE_Region region, FE_RectInRegionFunc func, void *closure)
{
    Region *g = region;
    int i;

    for (i = 0; i < g->n; i++) {
	XP_Rect limit = g->r[i], arg = limit;	/* painters alter their argument */
	const XP_Rect *old = canvas_window(&limit);
	func(closure, &arg);
	canvas_window(old);
    }
}
