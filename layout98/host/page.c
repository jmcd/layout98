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
 * Load a page: parse it, lay it out, and leave the result in its context's
 * document state.  One window per run, whose frames have contexts of their own.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "net.h"
#include "merrors.h"
#include "pa_parse.h"
#include "layout.h"
#include "libi18n.h"
#include "host.h"
#include "image.h"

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
 * Layout stops at a script until it has run, and at an image with no WIDTH and
 * HEIGHT until it hears the size, which comes by timer.  Going on
 * can run into the next, hence the loop; a script can also ask for a timer from a
 * timer.  In a browser this returns when all that is left has to be fetched.
 */
void host_settle(MWContext *cx)
{
    int tries;

    script_run();
    for (tries = 0; tries < 10000 && host_run_timers(10); tries++) script_run();
}

static void check_stuck(void)
{
    lo_TopState *top;
    Pane *p;

    for (p = panes; p && !fetches; p = p->next)
	if ((top = lo_FetchTopState(p->cx->doc_id)) != NULL && top->layout_blocking_element)
	    fprintf(stderr, "layout is stuck waiting on a %s\n",
		    host_type_name(top->layout_blocking_element->type));
}

#define CHUNK 4096		/* the network delivered pages in pieces */

int host_show(MWContext *cx, const char *address, Charset *charset, const char *html, size_t len)
{
    PA_InitData init;
    URL_Struct *url;
    NET_StreamClass *stream;
    char buf[CHUNK];		/* the parser may write to what it is given */
    size_t n;
    int ok = 1;

    /* What the document there was still waiting for. */
    XP_InterruptContext(cx);
    event_forget(cx);
    script_wrote_nothing(cx);
    script_start(cx, address);
    if (charset) {
	PANE(cx)->charset = charset;
	cx->INTL_CSIInfo = (INTL_CharSetInfo)charset;
    }

    if (!len) { html = "<HTML>\n"; len = strlen(html); }	/* or there would be no document */
    url = NET_CreateURLStruct(address, NET_DONT_RELOAD);
    url->content_type = strdup("text/html");
    init.output_func = LO_ProcessTag;
    stream = PA_BeginParseMDL(FO_PRESENT, &init, url, cx);
    if (!stream) { fprintf(stderr, "%s: parser would not start\n", address); return 0; }

    for (; ok && len > 0 && !PANE(cx)->dead; html += n, len -= n) {
	n = len < CHUNK ? len : CHUNK;
	memcpy(buf, html, n);
	ok = stream->put_block(stream, buf, n) >= 0;
	if (ok) host_settle(cx);
    }
    if (PANE(cx)->dead) return 0;	/* by a script in it */
    if (ok) stream->complete(stream);
    else {
	fprintf(stderr, "%s: parser reported an error\n", address);
	stream->abort(stream, MK_INTERRUPTED);
    }
    host_settle(cx);
    fetch_idle(cx);
    host_settle(cx);
    return ok;
}

MWContext *host_load_html(const char *address, Charset *charset, const char *html, size_t len)
{
    Pane *p = pane_new(NULL);
    MWContext *cx = p->cx;
    lo_TopState *top;

    p->w = host_width;
    p->h = host_height;
    p->scrolling = LO_SCROLL_AUTO;
    image_start(cx);
    draw_start(cx);
    if (!host_show(cx, address, charset, html, len)) return NULL;
#ifndef __EMSCRIPTEN__
    while (fetch_files()) host_settle(cx);	/* web/engine.js does this in a browser */
#endif
    check_stuck();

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
    cx = host_load_html(address, NULL, html, len);
    free(html);
    return cx;
}

int host_draw(Pane *p)
{
    if (!pane_is_frameset(p) && (p->doc_width > MAX_SIDE || p->doc_height > MAX_SIDE))
	fprintf(stderr, "page is %dx%d; drawing only the first %d pixels\n",
		(int)p->doc_width, (int)p->doc_height, MAX_SIDE);
    if (draw_page(p, pane_width(p), pane_height(p))) return 1;
    fprintf(stderr, "out of memory\n");
    return 0;
}
