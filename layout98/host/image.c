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
 * What Netscape's image library asks of the front end, following
 * ns/cmd/xfe/images.c and icons.c.  The library decodes to our kind of pixels
 * and to the size on the page; we keep the memory and draw from it.
 */
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#define JMC_INIT_IMGCB_ID	/* this is where its value lives */
#include "libimg.h"
#include "PIMGCB.h"
#include "il_icons.h"
#include "il_util.h"
#include "host.h"
#include "image.h"

/* Pixels are 32 bits, R, G, B and a spare byte in memory, as on the canvas. */
static IL_ColorSpace *pixels(void)
{
    static IL_ColorSpace *space;
    IL_RGBBits bits = { 8, 0, 8, 8, 8, 16 };

    if (!space) space = IL_CreateTrueColorSpace(&bits, 32);
    return space;
}

/* A transparent background picture is filled in with the page's own colour. */
void image_background(MWContext *cx)
{
    if (!cx->transparent_pixel) cx->transparent_pixel = calloc(1, sizeof *cx->transparent_pixel);
    cx->transparent_pixel->red = PANE(cx)->background.red;
    cx->transparent_pixel->green = PANE(cx)->background.green;
    cx->transparent_pixel->blue = PANE(cx)->background.blue;
}

void image_start(MWContext *cx)
{
    IL_DisplayData how;

    memset(&how, 0, sizeof how);
    how.color_space = cx->color_space = pixels();
    how.dither_mode = IL_ClosestColor;
    how.display_type = IL_Console;
    how.progressive_display = TRUE;
    how.display_context = cx;
    cx->img_cx = IL_NewGroupContext(cx, (IMGCBIF *)IMGCBFactory_Create(NULL));
    IL_SetDisplayMode(cx->img_cx, IL_DISPLAY_CONTEXT | IL_DISPLAY_TYPE | IL_COLOR_SPACE |
		      IL_PROGRESSIVE_DISPLAY | IL_DITHER_MODE, &how);
    image_background(cx);
}

/* ---- called by the image library ---- */

JMC_PUBLIC_API(void) _IMGCB_init(IMGCB *self, JMCException **exc) { }
JMC_PUBLIC_API(void *) _IMGCB_getBackwardCompatibleInterface(IMGCB *self,
    const JMCInterfaceID *iid, JMCException **exc) { return NULL; }

static void allocate(IL_Pixmap *p, jint width, jint height, int depth)
{
    p->header.width = width;
    p->header.height = height;
    p->header.widthBytes = (width * depth + 31) / 32 * 4;
    free(p->bits);	/* an animation can grow */
    p->bits = calloc(height, p->header.widthBytes);
}

JMC_PUBLIC_API(void) _IMGCB_NewPixmap(IMGCB *self, jint op, void *dpy_cx, jint width, jint height,
    IL_Pixmap *image, IL_Pixmap *mask)
{
    IL_ReleaseColorSpace(image->header.color_space);
    image->header.color_space = pixels();
    IL_AddRefToColorSpace(image->header.color_space);
    allocate(image, width, height, 32);
    if (mask) allocate(mask, width, height, 1);
}

/* The canvas is drawn from the bits themselves, so there is nothing to do. */
JMC_PUBLIC_API(void) _IMGCB_UpdatePixmap(IMGCB *self, jint op, void *dpy_cx, IL_Pixmap *p,
    jint x, jint y, jint width, jint height) { }
JMC_PUBLIC_API(void) _IMGCB_ControlPixmapBits(IMGCB *self, jint op, void *dpy_cx, IL_Pixmap *p,
    IL_PixmapControl what) { }

JMC_PUBLIC_API(void) _IMGCB_DestroyPixmap(IMGCB *self, jint op, void *dpy_cx, IL_Pixmap *p)
{
    free(p->bits);
    p->bits = NULL;
}

/* x and y are where the picture's corner goes, and the rest what part of it to
   draw; beyond its edges it repeats. */
JMC_PUBLIC_API(void) _IMGCB_DisplayPixmap(IMGCB *self, jint op, void *dpy_cx, IL_Pixmap *image,
    IL_Pixmap *mask, jint x, jint y, jint x_offset, jint y_offset, jint width, jint height)
{
    Picture p;

    if (!image->bits || !image->header.width || !image->header.height) return;
    p.w = image->header.width;
    p.h = image->header.height;
    p.px = image->bits;
    p.row = image->header.widthBytes;
    p.mask = mask ? mask->bits : NULL;
    p.mask_row = mask ? mask->header.widthBytes : 0;
    canvas_picture(x + draw_origin.x, y + draw_origin.y, x_offset, y_offset, width, height, &p);
}

static const Icon *icon(int number)
{
    const Icon *p;

    for (p = icons; p->number; p++) if (p->number == number) return p;
    return number == IL_IMAGE_NOT_FOUND ? icons : icon(IL_IMAGE_NOT_FOUND);
}

JMC_PUBLIC_API(void) _IMGCB_GetIconDimensions(IMGCB *self, jint op, void *dpy_cx,
    int *width, int *height, jint number)
{
    *width = icon(number)->w;
    *height = icon(number)->h;
}

JMC_PUBLIC_API(void) _IMGCB_DisplayIcon(IMGCB *self, jint op, void *dpy_cx, jint x, jint y, jint number)
{
    const Icon *p = icon(number);
    const IconColor *c;
    int row, col;

    for (row = 0; row < p->h; row++)
	for (col = 0; col < p->w; col++)
	    for (c = icon_colors; c->key; c++)
		if (p->rows[row][col] == c->key)
		    canvas_fill(x + draw_origin.x + col, y + draw_origin.y + row, 1, 1, c->c);
}
