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

#include <stdlib.h>
#include <string.h>
#include "canvas.h"

Canvas *canvas;
static Region *clip;
static const XP_Rect *window;

int canvas_resize(Canvas *c, int w, int h)
{
    free(c->px);
    c->w = w;
    c->h = h;
    c->px = malloc((size_t)w * h * 4);
    if (c->px) memset(c->px, 0xFF, (size_t)w * h * 4);
    return c->px != NULL;
}

void canvas_clip(FE_Region region) { clip = region; }

const XP_Rect *canvas_window(const XP_Rect *r)
{
    const XP_Rect *old = window;
    window = r;
    return old;
}

/* Cut a shape's box to clip rectangle i.  Returns 0 when there are no more. */
static int next_part(int i, int x, int y, int w, int h, XP_Rect *out)
{
    XP_Rect all, *r = &all;

    if (!canvas || !canvas->px || i >= (clip ? clip->n : 1)) return 0;
    all.left = all.top = 0; all.right = canvas->w; all.bottom = canvas->h;
    out->left = x; out->top = y; out->right = x + w; out->bottom = y + h;
    XP_IntersectRect(out, &all, out);
    if (window) XP_IntersectRect(out, (XP_Rect *)window, out);
    if (clip) { r = &clip->r[i]; XP_IntersectRect(out, r, out); }
    return 1;
}

static void blend(int x, int y, LO_Color c, int a)
{
    uint8 *p = canvas->px + ((size_t)y * canvas->w + x) * 4;

    p[0] = (c.red * a + p[0] * (255 - a) + 127) / 255;
    p[1] = (c.green * a + p[1] * (255 - a) + 127) / 255;
    p[2] = (c.blue * a + p[2] * (255 - a) + 127) / 255;
}

static void fill(int x, int y, int w, int h, LO_Color c, int stipple)
{
    XP_Rect r;
    int i, px, py;

    for (i = 0; next_part(i, x, y, w, h, &r); i++)
	for (py = r.top; py < r.bottom; py++)
	    for (px = r.left; px < r.right; px++)
		if (!stipple || !((px ^ py) & 1))
		    blend(px, py, c, 255);
}

void canvas_fill(int x, int y, int w, int h, LO_Color c) { fill(x, y, w, h, c, 0); }
void canvas_stipple(int x, int y, int w, int h, LO_Color c) { fill(x, y, w, h, c, 1); }

void canvas_mask(int x, int y, int w, int h, const uint8 *coverage, LO_Color c)
{
    XP_Rect r;
    int i, px, py;

    for (i = 0; next_part(i, x, y, w, h, &r); i++)
	for (py = r.top; py < r.bottom; py++)
	    for (px = r.left; px < r.right; px++)
		blend(px, py, c, coverage[(py - y) * w + px - x]);
}

/* Is a point, in eighths of a pixel, inside an ellipse filling w by h pixels? */
static int inside(int x, int y, int w, int h)
{
    double dx = (x - w * 4) / (w * 4.0), dy = (y - h * 4) / (h * 4.0);
    return w > 0 && h > 0 && dx * dx + dy * dy <= 1;
}

void canvas_ellipse(int x, int y, int w, int h, LO_Color c, int outline)
{
    XP_Rect r;
    int i, px, py, sx, sy, n;

    for (i = 0; next_part(i, x, y, w, h, &r); i++)
	for (py = r.top; py < r.bottom; py++)
	    for (px = r.left; px < r.right; px++) {
		for (n = 0, sy = 1; sy < 8; sy += 2)
		    for (sx = 1; sx < 8; sx += 2) {
			int ex = (px - x) * 8 + sx, ey = (py - y) * 8 + sy;
			n += inside(ex, ey, w, h) &&
			     !(outline && inside(ex - 8, ey - 8, w - 2, h - 2));
		    }
		blend(px, py, c, n * 255 / 16);
	    }
}

void canvas_picture(int x, int y, int left, int top, int w, int h, const Picture *p)
{
    XP_Rect r;
    int i, px, py, sx, sy;
    const uint8 *from, *mask;
    uint8 *to;

    for (i = 0; next_part(i, x + left, y + top, w, h, &r); i++)
	for (py = r.top; py < r.bottom; py++) {
	    if ((sy = (py - y) % p->h) < 0) sy += p->h;
	    mask = p->mask ? p->mask + (size_t)sy * p->mask_row : NULL;
	    to = canvas->px + ((size_t)py * canvas->w + r.left) * 4;
	    if ((sx = (r.left - x) % p->w) < 0) sx += p->w;
	    for (px = r.left; px < r.right; px++, to += 4) {
		from = p->px + (size_t)sy * p->row + sx * 4;
		if (!mask || mask[sx >> 3] >> (7 - (sx & 7)) & 1) {
		    to[0] = from[0]; to[1] = from[1]; to[2] = from[2];
		}
		if (++sx == p->w) sx = 0;
	    }
	}
}
