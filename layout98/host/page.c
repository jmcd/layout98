/*
 * Load a page: parse it, lay it out, and leave the result in the returned
 * context's document state.  One page per run: layout and the front end keep
 * their state in globals.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "net.h"
#include "pa_parse.h"
#include "layout.h"
#include "libi18n.h"
#include "host.h"

const char *host_type_name(int type)
{
    static const char *n[] = {
	"none", "text", "linefeed", "hrule", "image", "bullet", "form", "subdoc",
	"table", "cell", "embed", "edge", "java", "script", "object", "paragraph",
	"center", "multicol", "float", "textblock", "list", "dt", "dd", "quote",
	"layer", "heading", "span", "div", "spacer" };
    return type >= 0 && type < (int)(sizeof n / sizeof *n) ? n[type] : "?";
}

/*
 * Layout stops at an image with no WIDTH and HEIGHT until it hears the size.
 * That is only noted at first; a timer applies it and resumes, which can run
 * into the next image, hence the loop.
 */
static void unblock_images(MWContext *cx)
{
    lo_TopState *top;
    int tries;

    for (tries = 0; tries < 10000; tries++) {
	if ((top = lo_FetchTopState(cx->doc_id)) == NULL || !top->layout_blocking_element)
	    return;
	host_run_timers(10);
    }
    fprintf(stderr, "layout is stuck waiting on a %s\n",
	    host_type_name(top->layout_blocking_element->type));
}

#define CHUNK 4096		/* the network delivered pages in pieces */

MWContext *host_load_html(const char *address, const char *html, size_t len)
{
    PA_InitData init;
    MWContext *cx = calloc(1, sizeof *cx);
    URL_Struct *url;
    NET_StreamClass *stream;
    lo_TopState *top;
    char buf[CHUNK];		/* the parser may write to what it is given */
    size_t n;

    cx->type = MWContextBrowser;
    cx->funcs = host_functions();
    cx->convertPixX = cx->convertPixY = 1;
    cx->XpixelsPerPoint = cx->YpixelsPerPoint = 96.0 / 72;
    cx->fontScalingPercentage = 1.0;
    cx->context_id = 1;
    cx->img_cx = (IL_GroupContext *)cx;	/* only has to exist: see IL_GetImage */
    draw_start(cx);

    url = NET_CreateURLStruct(address, NET_DONT_RELOAD);
    url->content_type = strdup("text/html");
    init.output_func = LO_ProcessTag;
    stream = PA_BeginParseMDL(FO_PRESENT, &init, url, cx);
    if (!stream) { fprintf(stderr, "%s: parser would not start\n", address); return NULL; }

    for (; len > 0; html += n, len -= n) {
	n = len < CHUNK ? len : CHUNK;
	memcpy(buf, html, n);
	if (stream->put_block(stream, buf, n) < 0) {
	    fprintf(stderr, "%s: parser reported an error\n", address);
	    return NULL;
	}
	unblock_images(cx);
    }
    stream->complete(stream);
    unblock_images(cx);
    host_run_timers(1000);

    top = lo_FetchTopState(cx->doc_id);
    if (!top || !top->doc_state) { fprintf(stderr, "%s: no document\n", address); return NULL; }
    return cx;
}

MWContext *host_load(const char *path)
{
    MWContext *cx;
    char *html = NULL, *bigger, address[1024];
    size_t len = 0, max = 0, n;
    FILE *f;

    if (!(f = fopen(path, "rb"))) { perror(path); return NULL; }
    do {
	if (len == max) {
	    if (!(bigger = realloc(html, max += 65536))) {
		fprintf(stderr, "%s: out of memory\n", path);
		free(html); fclose(f);
		return NULL;
	    }
	    html = bigger;
	}
	len += n = fread(html + len, 1, max - len, f);
    } while (n > 0);
    if (ferror(f)) { perror(path); free(html); fclose(f); return NULL; }
    fclose(f);
    snprintf(address, sizeof address, "file:%s", path);
    cx = host_load_html(address, html, len);
    free(html);
    return cx;
}

int host_draw(MWContext *cx)
{
    int w = host_doc_width > host_width ? host_doc_width : host_width;
    int h = host_doc_height > host_height ? host_doc_height : host_height;

    if (w > MAX_SIDE || h > MAX_SIDE) {
	fprintf(stderr, "page is %dx%d; drawing only the first %d pixels\n", w, h, MAX_SIDE);
	if (w > MAX_SIDE) w = MAX_SIDE;
	if (h > MAX_SIDE) h = MAX_SIDE;
    }
    if (draw_page(cx, w, h)) return 1;
    fprintf(stderr, "out of memory\n");
    return 0;
}
