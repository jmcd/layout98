/*
 * boxes: lay out an HTML file with Netscape's 1998 engine and print where
 * every element lands.
 */
#include <stdio.h>
#include <stdlib.h>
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

int main(int argc, char **argv)
{
    MWContext *cx;
    lo_TopState *top;
    lo_DocState *doc;
    Frame *f;
    int c, i;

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

    top = lo_FetchTopState(cx->doc_id);
    doc = top->doc_state;
    printf("title \"%s\"  window %d  document %dx%d\n", cx->title ? cx->title : "",
	   (int)host_width, (int)host_doc_width, (int)host_doc_height);
    for (f = host_frames; f; f = f->next)
	printf("frame     x=%-4d y=%-4d w=%-4d h=%-4d %s\n", f->x, f->y, f->w, f->h, f->url);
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
    return 0;
}
