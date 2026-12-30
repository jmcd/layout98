/* -*- Mode: C; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 2 -*-
 *
 * The contents of this file are subject to the Netscape Public License
 * Version 1.0 (the "NPL"); you may not use this file except in
 * compliance with the NPL.  You may obtain a copy of the NPL at
 * http://www.mozilla.org/NPL/
 *
 * Software distributed under the NPL is distributed on an "AS IS" basis,
 * WITHOUT WARRANTY OF ANY KIND, either express or implied. See the NPL
 * for the specific language governing rights and limitations under the
 * NPL.
 *
 * The Initial Developer of this code under the NPL is Netscape
 * Communications Corporation.  Portions created by Netscape are
 * Copyright (C) 1998 Netscape Communications Corporation.  All Rights
 * Reserved.
 */

/* png_png.c - modified from example.c code */

#include "if.h"

#include "png.h"
#include "ipng.h"
#include "png.h"


#define OK 1
#define ERROR -1

extern void il_emit_row(il_container *ic, uint8 *buf, uint8 *rgbbuf,
                        int start_column, int len, int row, int row_count,
                        il_draw_mode draw_mode, int ipass);

extern void png_set_expand(png_structp); 
extern void png_destroy_read_struct(png_structpp, png_infopp, png_infopp);
extern void png_set_dims(il_container *, png_structp);


extern void info_callback(png_structp png_ptr, png_infop info);
extern void row_callback( png_structp png_ptr, png_bytep new_row,
   png_uint_32 row_num, int pass /*, il_container *ic*/);
extern void end_callback(png_structp png_ptr, png_infop info);

extern void il_create_alpha_mask( il_container *ic ,/* png_bytep mask, int srcwidth, */int xoffset,
              int destwidth, int destheight);


void info_callback(png_structp png_ptr, png_infop info)
{
/* do any setup here, including setting any of the transformations
 * mentioned in the Reading PNG files section.  For now, you _must_
 * call either png_start_read_image() or png_read_update_info()
 * after all the transformations are set (even if you don't set
 * any).  You may start getting rows before png_process_data()
 * returns, so this is your last chance to prepare for that.
 */
    il_container *ic = (il_container *)png_ptr->io_ptr;
    ipng_structp ipng_ptr = (ipng_structp)ic->ds;
    double screen_gamma, file_gamma;

    /* always decode to 24 bit, or 32 with alpha.
       layout98: 16-bit samples and grey with alpha were left as they were */
    png_set_expand(png_ptr);
    if (png_ptr->bit_depth == 16)
        png_set_strip_16(png_ptr);
    if (!(png_ptr->color_type & PNG_COLOR_MASK_COLOR))
        png_set_gray_to_rgb(png_ptr);

    /* implement scr gamma for mac & unix. (do preferences later.) */
#ifdef XP_MAC
    screen_gamma = 1.7;  /*Mac : 1.7 */
#else
    screen_gamma = 2.2;  /*good for PC.*/
#endif

    if (png_get_gAMA(png_ptr, info, &file_gamma)) /* layout98: was put in a float */
      png_set_gamma(png_ptr, screen_gamma, file_gamma);
    else
      png_set_gamma(png_ptr, screen_gamma, 0.45);

    if (png_ptr->interlaced)
        png_set_interlace_handling(png_ptr);

    png_read_update_info(png_ptr, info);

    /* Set the ic values */
    ipng_ptr->channels = info->channels;
    png_set_dims(ic, png_ptr);
    if (png_ptr->interlaced)
        ipng_ptr->rows = XP_CALLOC(png_ptr->height, png_ptr->width * info->channels);
    ipng_ptr->row = XP_ALLOC(png_ptr->width * info->channels);
    if (!ipng_ptr->row || (png_ptr->interlaced && !ipng_ptr->rows))
        png_error(png_ptr, "out of memory");
}

void
il_create_alpha_mask( il_container *ic ,/* png_bytep mask, int srcwidth, */int xoffset,
              int destwidth, int destheight)                                  
{
           if (!ic->mask) {
            NI_PixmapHeader *mask_header;
    
            if (!(ic->mask = XP_NEW_ZAP(IL_Pixmap))) {
                return;
            }

            mask_header = &ic->mask->header;
            mask_header->color_space = IL_CreateGreyScaleColorSpace(1, 1);
            if (!mask_header->color_space)
                return;   /*MK_OUT_OF_MEMORY*/
            mask_header->width = destwidth;
            mask_header->height = destheight; 
            mask_header->widthBytes = (mask_header->width + 7) / 8;

#define HOWMANY(x, r)     (((x) + ((r) - 1)) / (r))
#define ROUNDUP(x, r)     (HOWMANY(x, r) * (r))
            /* Mask data must be quadlet aligned for optimizations */
            mask_header->widthBytes = ROUNDUP(mask_header->widthBytes, 4);
        }
    return;
}

void row_callback( png_structp png_ptr,  png_bytep new_row,
   png_uint_32 row_num, int pass )
{
/* this function is called for every row in the image.  If the
 * image is interlacing, and you turned on the interlace handler,
 * this function will be called for every row in every pass.
 * Some of these rows will not be changed from the previous pass.
 * When the row is not changed, the new_row variable will be NULL.
 * The rows and passes are called in order, so you don't really
 * need the row_num and pass, but I'm supplying them because it
 * may make your life easier.
 *
 * For the non-NULL rows of interlaced images, you must call
 * png_progressive_combine_row() passing in the row and the
 * old row.  You can call this function for NULL rows (it will
 * just return) and for non-interlaced images (it just does the
 * memcpy for you) if it will make the code easier.  Thus, you
 * can just do this for all cases:
 */
    il_container *ic = (il_container *)png_ptr->io_ptr;
    ipng_structp ipng_ptr = (ipng_structp)ic->ds;
    png_size_t bytes = png_ptr->width * ipng_ptr->channels;
    png_bytep old_row;

    /* layout98: combine passes, as the comment above says to */
    if (!new_row || row_num >= png_ptr->height)
        return;
    if (ipng_ptr->rows) {
        old_row = ipng_ptr->rows + row_num * bytes;
        png_progressive_combine_row(png_ptr, old_row, new_row);
        new_row = old_row;
    }
    XP_MEMCPY(ipng_ptr->row, new_row, bytes);
    il_emit_row(ic, 0, ipng_ptr->row, 0, png_ptr->width, row_num,
                1, ilErase, png_ptr->pass);

/* where old_row is what was displayed for previous rows.  Note
 * that the first pass (pass == 0 really) will completely cover
 * the old row, so the rows do not have to be initialized.  After
 * the first pass (and only for interlaced images), you will have
 * to pass the current row, and the function will combine the
 * old row and the new row.
 */
}

void end_callback(png_structp png_ptr, png_infop info)
{
/* this function is called when the whole image has been read,
 * including any chunks after the image (up to and including
 * the IEND).  You will usually have the same info chunk as you
 * had in the header, although some data may have been added
 * to the comments and time fields.
 *
 * Most people won't do much here, perhaps setting a flag that
 * marks the image as finished.
 */
        il_container *ic = (il_container *)png_ptr->io_ptr;

        il_flush_image_data(ic);
        ((ipng_structp)ic->ds)->state = PNG_DONE;
}



