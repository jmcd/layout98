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
 * boxes: lay out an HTML file with Netscape's 1998 engine and print where
 * every element lands.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "xp.h"
#include "layout.h"
#include "layers.h"
#include "laylayer.h"
#include "host.h"
#include "font.h"

static int show_all;

static void dump(LO_Element *e, int depth)
{
    for (; e; e = e->lo_any.next) {
	LO_Any *a = &e->lo_any;
	int visible = a->type >= LO_TEXT && a->type <= LO_EMBED && a->type != LO_LINEFEED;

	if (visible || show_all) {
	    printf("%*s%-9s x=%-4d y=%-4d w=%-4d h=%-4d", depth * 2, "",
		   host_type_name(a->type), (int)(a->x + a->x_offset),
		   (int)(a->y + a->y_offset), (int)a->width, (int)a->height);
	    if (a->type == LO_TEXT && e->lo_text.text) {
		LO_TextAttr *t = e->lo_text.text_attr;
		printf(" %dpx%s%s%s \"%.*s\"", font_pixels(t),
		       t->fontmask & LO_FONT_BOLD ? " bold" : "",
		       t->fontmask & LO_FONT_ITALIC ? " italic" : "",
		       e->lo_text.anchor_href ? " link" : "",
		       e->lo_text.text_len, (char *)e->lo_text.text);
	    }
	    putchar('\n');
	}
	if (a->type == LO_CELL) {
	    dump(e->lo_cell.cell_list, depth + 1);
	    dump(e->lo_cell.cell_float_list, depth + 1);
	}
    }
}

static const char *file_of(const char *address)
{
    const char *slash = strrchr(address, '/');
    return slash ? slash + 1 : address;
}

static void dump_page(MWContext *cx)
{
    lo_TopState *top = lo_FetchTopState(cx->doc_id);
    lo_DocState *doc = top ? top->doc_state : NULL;
    Pane *f;
    int i;

    if (!doc) return;
    for (f = panes; f; f = f->next)
	if (f->cx->grid_parent == cx)
	    printf("frame %-3d x=%-4d y=%-4d w=%-4d h=%-4d border=%d %s\n", f->id, f->x, f->y,
		   f->w, f->h, f->border, f->first);
    if (doc->line_array)
	dump(((LO_Element **)doc->line_array)[0], 0);
    if (doc->float_list) {
	puts("floating:");
	dump(doc->float_list, 1);
    }
    /* Layer 0 is the page itself; an inline layer has been printed in place. */
    for (i = 1; i <= top->max_layer_num; i++) {
	lo_LayerDocState *l = top->layers[i];
	if (!l || !l->cell || l->cell->cell_inflow_layer) continue;
	printf("layer %d at %d,%d:\n", i, (int)CL_GetLayerXOffset(l->layer),
	       (int)CL_GetLayerYOffset(l->layer));
	dump((LO_Element *)l->cell, 1);
    }
}

int main(int argc, char **argv)
{
    MWContext *cx;
    Pane *f;
    int c;

    while ((c = getopt(argc, argv, "w:av")) != -1) {
	if (c == 'w') host_width = atoi(optarg);
	else if (c == 'a') show_all = 1;
	else if (c == 'v') host_trace = 1;
	else goto usage;
    }
    if (optind != argc - 1 || host_width < 1) {
usage:	fprintf(stderr, "usage: boxes [-w width] [-a] [-v] file.html\n"
			"  -a  include line breaks and structural markers\n"
			"  -v  report stubbed calls\n");
	return 2;
    }
    if (!(cx = host_load(argv[optind]))) return 1;

    printf("title \"%s\"  window %d  document %dx%d\n", cx->title ? cx->title : "",
	   (int)host_width, (int)PANE(cx)->doc_width, (int)PANE(cx)->doc_height);
    dump_page(cx);
    for (f = panes; f; f = f->next) {
	if (f->cx == cx) continue;
	printf("\nframe %d \"%s\"  %s  window %dx%d  document %dx%d\n", f->id,
	       f->cx->title ? f->cx->title : "", file_of(f->cx->hist.cur_doc_ptr->address),
	       f->w, f->h, (int)f->doc_width, (int)f->doc_height);
	dump_page(f->cx);
    }
    return 0;
}
