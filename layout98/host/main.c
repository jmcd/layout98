/*
 * boxes: lay out an HTML file with Netscape's 1998 engine and print where
 * every element lands.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "xp.h"
#include "net.h"
#include "pa_parse.h"
#include "layout.h"
#include "libi18n.h"
#include "host.h"

static const char *type_name(int type)
{
    static const char *n[] = {
	"none", "text", "linefeed", "hrule", "image", "bullet", "form", "subdoc",
	"table", "cell", "embed", "edge", "java", "script", "object", "paragraph",
	"center", "multicol", "float", "textblock", "list", "dt", "dd", "quote",
	"layer", "heading", "span", "div", "spacer" };
    return type >= 0 && type < (int)(sizeof n / sizeof *n) ? n[type] : "?";
}

static int show_all;

static void dump(LO_Element *e, int depth)
{
    for (; e; e = e->lo_any.next) {
	LO_Any *a = &e->lo_any;
	int visible = a->type >= LO_TEXT && a->type <= LO_EMBED && a->type != LO_LINEFEED;

	if (visible || show_all) {
	    printf("%*s%-9s x=%-4d y=%-4d w=%-4d h=%-4d", depth * 2, "",
		   type_name(a->type), (int)(a->x + a->x_offset),
		   (int)(a->y + a->y_offset), (int)a->width, (int)a->height);
	    if (a->type == LO_TEXT && e->lo_text.text) {
		LO_TextAttr *t = e->lo_text.text_attr;
		printf(" %dpx%s%s%s \"%.*s\"", host_font_pixels(t),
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

/*
 * Layout stops at an image with no WIDTH and HEIGHT until the image library
 * reports its size.  There is no image library yet, so pretend each one is
 * 32x32; resuming can run into the next, hence the loop.
 */
static void unblock_images(MWContext *cx)
{
    lo_TopState *top;
    LO_Element *e;
    int tries;

    for (tries = 0; tries < 10000; tries++) {
	if ((top = lo_FetchTopState(cx->doc_id)) == NULL ||
	    (e = top->layout_blocking_element) == NULL)
	    return;
	if (e->type != LO_IMAGE)
	    break;
	LO_SetImageInfo(cx, e->lo_image.ele_id, 32, 32);
	host_run_timers(10);	/* the size is only noted; a timer applies it */
    }
    fprintf(stderr, "boxes: layout is stuck waiting on a %s\n", type_name(e->type));
}

int main(int argc, char **argv)
{
    PA_InitData init;
    MWContext *cx = calloc(1, sizeof *cx);
    URL_Struct *url;
    NET_StreamClass *stream;
    lo_TopState *top;
    char buf[4096], name[1024];
    FILE *f;
    size_t n;
    int c;

    while ((c = getopt(argc, argv, "w:av")) != -1) {
	if (c == 'w') host_width = atoi(optarg);
	else if (c == 'a') show_all = 1;
	else if (c == 'v') host_trace = 1;
	else goto usage;
    }
    if (optind != argc - 1) {
usage:	fprintf(stderr, "usage: boxes [-w width] [-a] [-v] file.html\n"
			"  -a  include line breaks and structural markers\n"
			"  -v  report stubbed calls\n");
	return 2;
    }
    if (!(f = fopen(argv[optind], "rb"))) { perror(argv[optind]); return 1; }

    cx->type = MWContextBrowser;
    cx->funcs = host_functions();
    cx->convertPixX = cx->convertPixY = 1;
    cx->XpixelsPerPoint = cx->YpixelsPerPoint = 96.0 / 72;
    cx->fontScalingPercentage = 1.0;
    cx->context_id = 1;

    snprintf(name, sizeof name, "file:%s", argv[optind]);
    url = NET_CreateURLStruct(name, NET_DONT_RELOAD);
    url->content_type = strdup("text/html");
    init.output_func = LO_ProcessTag;
    stream = PA_BeginParseMDL(FO_PRESENT, &init, url, cx);
    if (!stream) { fprintf(stderr, "boxes: parser would not start\n"); return 1; }

    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
	if (stream->put_block(stream, buf, n) < 0) {
	    fprintf(stderr, "boxes: parser reported an error\n");
	    return 1;
	}
	unblock_images(cx);
    }
    stream->complete(stream);
    unblock_images(cx);
    host_run_timers(1000);

    top = lo_FetchTopState(cx->doc_id);
    if (!top || !top->doc_state) { fprintf(stderr, "boxes: no document\n"); return 1; }
    printf("title \"%s\"  window %d  document %dx%d\n", cx->title ? cx->title : "",
	   (int)host_width, (int)host_doc_width, (int)host_doc_height);
    host_print_frames();
    if (top->doc_state->line_array)
	dump(((LO_Element **)top->doc_state->line_array)[0], 0);
    if (top->doc_state->float_list) {
	puts("floating:");
	dump(top->doc_state->float_list, 1);
    }
    return 0;
}
