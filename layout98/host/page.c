/*
 * Load an HTML file: parse it, lay it out, and leave the result in the
 * returned context's document state.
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

MWContext *host_load(const char *path)
{
    PA_InitData init;
    MWContext *cx = calloc(1, sizeof *cx);
    URL_Struct *url;
    NET_StreamClass *stream;
    lo_TopState *top;
    char buf[4096], name[1024];
    FILE *f;
    size_t n;

    if (!(f = fopen(path, "rb"))) { perror(path); return NULL; }

    cx->type = MWContextBrowser;
    cx->funcs = host_functions();
    cx->convertPixX = cx->convertPixY = 1;
    cx->XpixelsPerPoint = cx->YpixelsPerPoint = 96.0 / 72;
    cx->fontScalingPercentage = 1.0;
    cx->context_id = 1;
    cx->img_cx = (IL_GroupContext *)cx;	/* only has to exist: see IL_GetImage */
    draw_start(cx);

    snprintf(name, sizeof name, "file:%s", path);
    url = NET_CreateURLStruct(name, NET_DONT_RELOAD);
    url->content_type = strdup("text/html");
    init.output_func = LO_ProcessTag;
    stream = PA_BeginParseMDL(FO_PRESENT, &init, url, cx);
    if (!stream) { fprintf(stderr, "%s: parser would not start\n", path); return NULL; }

    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
	if (stream->put_block(stream, buf, n) < 0) {
	    fprintf(stderr, "%s: parser reported an error\n", path);
	    return NULL;
	}
	unblock_images(cx);
    }
    fclose(f);
    stream->complete(stream);
    unblock_images(cx);
    host_run_timers(1000);

    top = lo_FetchTopState(cx->doc_id);
    if (!top || !top->doc_state) { fprintf(stderr, "%s: no document\n", path); return NULL; }
    return cx;
}
