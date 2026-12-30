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

#include "png.h"

#include "if.h"
#include "ipng.h"
#include "merrors.h"
extern int MK_OUT_OF_MEMORY;
#define OK 1




void read_png(il_container *ic, IL_Stream *stream, unsigned int sig_read);

void png_get_info(const unsigned char *buf, png_structp png_ptr, png_infop info_ptr);
void  png_read_strm( png_structp png_ptr, png_bytep data, png_size_t length);

extern void il_emit_row(il_container *ic, uint8 *buf, uint8 *rgbbuf,
                        int start_column, int len, int row, int row_count,
                        il_draw_mode draw_mode, int ipass);

void row_callback( png_structp png_ptr, png_bytep new_row,
   png_uint_32 row_num, int pass /*, il_container *ic*/);

extern void end_callback(png_structp png_ptr, png_infop info);
extern void info_callback(png_structp png_ptr, png_infop info);

extern void il_create_alpha_mask( il_container *, int, int, int ); 


extern png_structp png_create_read_struct(png_charp user_png_ver, png_voidp, png_error_ptr, png_error_ptr);
extern png_infop png_create_info_struct(png_structp png_ptr);

extern void png_destroy_read_struct(png_structpp, png_infopp, png_infopp);
extern void png_set_progressive_read_fn(png_structp, png_voidp, png_progressive_info_ptr, png_progressive_row_ptr, png_progressive_end_ptr);
extern void png_process_data(png_structp, png_infop, png_bytep, png_size_t);


/*-----------------------------*/
int
il_png_init(il_container *ic)
{

	png_structp read_ptr, write_ptr;
    png_infop read_info_ptr, write_info_ptr, end_info_ptr;

	ipng_struct *ipngs;
    NI_ColorSpace *src_color_space = ic->src_header->color_space;

	ipngs = XP_NEW_ZAP(ipng_struct);
	if (ipngs) 
	{
		ic->ds = ipngs;
		ipngs->state = PNG_INIT;
		ipngs->ic = ic;
	}

    /* Initialize the container's source image header. */
	/* Always decode to 24 bit pixdepth */

    src_color_space->type = NI_TrueColor;
    src_color_space->pixmap_depth = 24;
    src_color_space->bit_alloc.index_depth = 0;
	
 
       
	return (ipngs != 0);

}

/* Gather n characters from the input stream and then enter state s. */

/* layout98: libpng's errors were not caught; it needs a place to jump to. */
int il_png_write(il_container *ic, const unsigned char *buf, int32 len)
{
    ipng_structp ipng_ptr = (ipng_structp)ic->ds;

    if (!ipng_ptr)
        return MK_IMAGE_LOSSAGE;
    if (ipng_ptr->state == PNG_INIT) {
        ipng_ptr->pngs_p = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
        if (!ipng_ptr->pngs_p)
            return MK_OUT_OF_MEMORY;
        ipng_ptr->info_p = png_create_info_struct(ipng_ptr->pngs_p);
        if (!ipng_ptr->info_p)
            return MK_OUT_OF_MEMORY;
        png_set_progressive_read_fn(ipng_ptr->pngs_p, NULL,
                                    info_callback, row_callback, end_callback);
        ipng_ptr->state = PNG_CONTINUE;
    }
    if (ipng_ptr->state != PNG_CONTINUE)
        return OK;              /* something after the image */
    if (setjmp(ipng_ptr->pngs_p->jmpbuf)) {
        ipng_ptr->state = PNG_ERROR;
        return MK_IMAGE_LOSSAGE;
    }

    /* note addition of ic to png structure.... */
    ipng_ptr->pngs_p->io_ptr = ic;
    png_process_data(ipng_ptr->pngs_p, ipng_ptr->info_p, (png_bytep)buf, len);
    return OK;
}

void
png_set_dims( il_container *ic, png_structp png_ptr)
{    
    int status;
    ipng_structp ipng_ptr = (ipng_structp)ic->ds;

    NI_PixmapHeader *img_hdr = &ic->image->header;                  
    NI_PixmapHeader *src_hdr = ic->src_header;

    src_hdr->width = img_hdr->width = png_ptr->width;
    src_hdr->height = img_hdr->height = png_ptr->height;

    if (ipng_ptr->channels == 4) { /* layout98: guessed, and got some kinds wrong */
        il_create_alpha_mask( png_ptr->io_ptr, 0, png_ptr->width, png_ptr->height);
        ic->image->header.is_interleaved_alpha = TRUE;
        il_init_image_transparent_pixel(ic);

    }

    status = il_size(ic);
    if (status < 0)             /* layout98: was ignored */
        png_error(png_ptr, "bad size");

    /*Note: all png's are decoded to RGB or RGBa and
    converted by imglib to appropriate pixdepth*/

    il_setup_color_space_converter(ic);
    
    return;
}

/* layout98: these used to leave the image unfinished, and its memory lost. */
void il_png_complete(il_container *ic)
{
    il_png_abort(ic);
    il_image_complete(ic);
    if (ic->state == IC_COMPLETE)
        il_frame_complete_notify(ic);
}

void il_png_abort(il_container *ic)
{
    ipng_structp ipng_ptr = (ipng_structp)ic->ds;

    if (!ipng_ptr)
        return;
    if (ipng_ptr->pngs_p)
        png_destroy_read_struct(&ipng_ptr->pngs_p, &ipng_ptr->info_p, (png_infopp)NULL);
    XP_FREEIF(ipng_ptr->rows);
    XP_FREEIF(ipng_ptr->row);
    XP_FREE(ipng_ptr);
    ic->ds = NULL;
}
