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
 * The files a page is made of: images, <SCRIPT SRC>, style sheets, <LAYER SRC>
 * and the first page of each frame.  Netscape's network library was asked with NET_GetURL, sent
 * what came to a stream for its type, and then called back.  So does this, but
 * somebody else does the fetching: in a browser web/engine.js, which takes
 * requests from the list and calls fetch_arrived when it can, and in the
 * programs fetch_files, which reads them from disk.
 *
 * Nothing arrives before NET_GetURL has returned, as its callers rely on that.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "if.h"			/* within the image library; it has to come first */
#include "xp.h"
#include "net.h"
#include "merrors.h"
#include "libimg.h"
#include "il_strm.h"
#include "libevent.h"
#include "libmocha.h"
#include "layout.h"
#include "pa_parse.h"
#include "host.h"

extern int MK_UNABLE_TO_LOCATE_FILE;
#define LOST (MK_UNABLE_TO_LOCATE_FILE)

Fetch *fetches;

/* ---- animations that repeat ---- */

/* The image library asks for one again each time it ends. */
typedef struct Loop { struct Loop *next; char *address; uint8 *bytes; int32 len; } Loop;
static Loop *loops;

static Loop *find_loop(const char *address)
{
    Loop *p;

    for (p = loops; p && strcmp(p->address, address); p = p->next) ;
    return p;
}

static void keep_loop(const char *address, const uint8 *bytes, int32 len)
{
    Loop *p;
    int32 i;

    if (len < 19 || memcmp(bytes, "GIF", 3) || find_loop(address)) return;
    for (i = 13; i + 11 <= len; i++)
	if (!memcmp(bytes + i, "NETSCAPE2.0", 11) || !memcmp(bytes + i, "ANIMEXTS1.0", 11)) break;
    if (i + 11 > len || !(p = calloc(1, sizeof *p))) return;
    p->address = strdup(address);
    if (!(p->bytes = malloc(len))) { free(p->address); free(p); return; }
    memcpy(p->bytes, bytes, len);
    p->len = len;
    p->next = loops;
    loops = p;
}

XP_Bool NET_IsURLInMemCache(URL_Struct *url) { return find_loop(url->address) != NULL; }
XP_Bool NET_IsURLInDiskCache(URL_Struct *url) { return FALSE; }

/* ---- streams ---- */

NET_StreamClass *NET_StreamBuilder(FO_Present_Types format, URL_Struct *url, MWContext *cx)
{
    static char plain[] = "<PLAINTEXT>";
    NET_StreamClass *stream;
    PA_InitData init;
    int text = url->content_type && !strcmp(url->content_type, TEXT_PLAIN);

    if (!text && (!url->content_type || strcmp(url->content_type, TEXT_HTML))) return NULL;
    init.output_func = LO_ProcessTag;
    stream = PA_BeginParseMDL(CLEAR_CACHE_BIT(format), &init, url, cx);
    if (stream && !strncmp(url->address, "wysiwyg:", 8) && CLEAR_CACHE_BIT(format) == FO_PRESENT)
	script_writes(cx, stream, 1);
    if (stream && text) stream->put_block(stream, plain, sizeof plain - 1);
    return stream;
}

/*
 * What is on its way into a stream.  An animation takes no more while it has
 * enough pictures to show, so this can outlast the fetch by a long time.
 */
typedef struct {
    NET_StreamClass *stream;
    URL_Struct *url;
    MWContext *cx;
    Net_GetUrlExitFunc *done;
    char *bytes;
    int32 at, len;
} Pour;

#define CHUNK 8192

static void pour(void *data)
{
    Pour *p = data;
    int32 n;
    int status = MK_DATA_LOADED;

    while (p->at < p->len && status >= 0) {
	if (!p->stream->is_write_ready(p->stream)) {
	    FE_SetTimeout(pour, p, 50);
	    return;
	}
	n = p->len - p->at < CHUNK ? p->len - p->at : CHUNK;
	status = p->stream->put_block(p->stream, p->bytes + p->at, n);
	p->at += n;
    }
    if (status >= 0) p->stream->complete(p->stream);
    else p->stream->abort(p->stream, status);
    free(p->stream);
    p->done(p->url, status < 0 ? status : MK_DATA_LOADED, p->cx);
    free(p->bytes);
    free(p);
}

/* bytes is ours to free, and has a 0 after it. */
static void start_pour(NET_StreamClass *stream, Fetch *f, char *bytes, int32 len)
{
    Pour *p = calloc(1, sizeof *p);

    p->stream = stream; p->url = f->url; p->cx = f->cx; p->done = f->done;
    p->bytes = bytes; p->len = len;
    pour(p);
}

/* ---- requests ---- */

/* An image that two frames show is fetched once, for whichever of them is left. */
MWContext *fetch_context(Fetch *f)
{
    il_container *ic = f->kind == FETCH_IMAGE ? f->url->fe_data : NULL;
    return ic && ic->net_cx ? ic->net_cx->cx : f->cx;
}

Bool NET_AreThereActiveConnectionsForWindow(MWContext *cx)
{
    Fetch *f;

    for (f = fetches; f; f = f->next)
	if (!f->url->load_background && fetch_context(f) == cx) return TRUE;
    return FALSE;
}

/*
 * onLoad waits for the last file, and in a frameset for its frames'.  Scripts tell
 * the frame's parent themselves, but only if the frame has had any.
 */
void fetch_idle(MWContext *cx)
{
    for (; cx && !PANE(cx)->dead && !XP_IsContextBusy(cx); cx = cx->grid_parent)
	ET_SendLoadEvent(cx, EVENT_XFER_DONE, NULL, NULL, LO_DOCUMENT_LAYER_ID, FALSE);
}

static Fetch *take(int id)
{
    Fetch **p, *f;

    for (p = &fetches; (f = *p) != NULL && f->id != id; p = &f->next) ;
    if (f) *p = f->next;
    return f;
}

int fetch_done(int id)
{
    Fetch *f = take(id);

    if (!f) return 0;
    NET_FreeURLStruct(f->url);		/* only for FETCH_FRAME, which has no done() */
    free(f);
    return 1;
}

/* Nobody wants it any more. */
static void give_up(Fetch *f)
{
    MWContext *cx = fetch_context(f);

    if (!(f = take(f->id))) return;
    if (f->done) f->done(f->url, MK_INTERRUPTED, cx);
    else NET_FreeURLStruct(f->url);
    free(f);
    fetch_idle(cx);
}

/* Images are left to come: when the last page that shows one is gone, so is it. */
int NET_InterruptWindow(MWContext *cx)
{
    Fetch *f;

    for (;;) {
	for (f = fetches; f && (f->kind == FETCH_IMAGE || f->cx != cx); f = f->next) ;
	if (!f) return 0;
	give_up(f);
    }
}

static int orphan(Fetch *f)
{
    if (f->kind == FETCH_IMAGE) return ((il_container *)f->url->fe_data)->state == IC_ABORT_PENDING;
    return PANE(f->cx)->dead || (f->kind != FETCH_FRAME && f->doc && f->doc != XP_DOCID(f->cx));
}

void fetch_prune(void)
{
    Fetch *f;

    for (;;) {
	for (f = fetches; f && !orphan(f); f = f->next) ;
	if (!f) return;
	give_up(f);
    }
}

static int image_type(const char *type)
{
    return !strcmp(type, IMAGE_GIF) ? IL_GIF : !strcmp(type, IMAGE_JPG) ? IL_JPEG :
	!strcmp(type, IMAGE_XBM) ? IL_XBM : IL_UNKNOWN;
}

static void deliver(Fetch *f, int status, const char *type, const uint8 *bytes, int32 len)
{
    NET_StreamClass *stream = NULL;
    URL_Struct *url = f->url;
    char *copy = malloc((size_t)len + 1);

    if (!copy || !((status >= 200 && status < 300) || status == 304)) {
	free(copy);
	/* An error for a layer would leave layout waiting for it. */
	f->done(url, f->kind == FETCH_HTML ? MK_INTERRUPTED : LOST, f->cx);
	return;
    }
    if (len) memcpy(copy, bytes, len);
    copy[len] = 0;
    url->content_length = len;
    switch (f->kind) {
      case FETCH_IMAGE:
	keep_loop(url->address, bytes, len);
	stream = IL_NewStream(f->format, (void *)(size_t)image_type(type), url, f->cx);
	break;
      case FETCH_HTML:
	free(url->content_type);
	url->content_type = strdup(!strcmp(type, TEXT_PLAIN) ? TEXT_PLAIN : TEXT_HTML);
	stream = NET_StreamBuilder(f->format, url, f->cx);
	break;
      case FETCH_SCRIPT: {
	jschar *text = malloc((size_t)(len + 1) * sizeof *text);
	int32 i;
	const unsigned short *unicode = PANE(f->cx)->charset->unicode;

	for (i = 0; text && i < len; i++) text[i] = unicode[(uint8)copy[i]];
	free(copy);
	ET_MochaStreamComplete(f->cx, text, text ? len : 0, url->content_type, TRUE);
	f->done(url, MK_DATA_LOADED, f->cx);
	return;
      }
      default:			/* what mkmocha.c did, which takes the copy */
	ET_MochaStreamComplete(f->cx, copy, len, url->content_type, FALSE);
	f->done(url, MK_DATA_LOADED, f->cx);
	return;
    }
    if (stream) start_pour(stream, f, copy, len);
    else {
	free(copy);
	f->done(url, MK_INTERRUPTED, f->cx);
    }
}

int fetch_arrived(int id, int status, const char *type, const uint8 *bytes, int32 len)
{
    Fetch *f;
    int background;

    for (f = fetches; f && f->id != id; f = f->next) ;
    if (!f || f->kind == FETCH_FRAME) return 0;
    f->cx = fetch_context(f);
    take(id);
    background = f->url->load_background;
    deliver(f, status, type, bytes, len);
    if (!background) fetch_idle(f->cx);
    free(f);
    return 1;
}

static void from_loop(void *id)
{
    Fetch *f;
    Loop *p;

    for (f = fetches; f && f->id != (int)(size_t)id; f = f->next) ;
    if (f && (p = find_loop(f->url->address)) != NULL)
	fetch_arrived(f->id, 200, IMAGE_GIF, p->bytes, p->len);
}

#ifndef __EMSCRIPTEN__
static int from_disk(int id)
{
    Fetch *f;
    FILE *file = NULL;
    char *bytes = NULL, *path;
    char *address, lost[] = "<BODY>This page cannot be loaded.\n";
    MWContext *cx;
    long len = 0;

    for (f = fetches; f && f->id != id; f = f->next) ;
    if (!f) return 0;
    address = strdup(f->url->address);
    path = f->url->address;
    if (!strncmp(path, "file:", 5)) {
	path += strncmp(path, "file://", 7) ? 5 : 7;
	path[strcspn(path, "?#")] = 0;
	NET_UnEscape(path);
	if ((file = fopen(path, "rb")) != NULL && !fseek(file, 0, SEEK_END) &&
	    (len = ftell(file)) >= 0 && len < 0x7FFFFFFF && (bytes = malloc(len + 1)) != NULL) {
	    rewind(file);
	    len = fread(bytes, 1, len, file);
	}
	if (file) fclose(file);
    }
    if (!bytes) fprintf(stderr, "cannot load %s\n", address);
    if (f->kind == FETCH_FRAME) {
	cx = f->cx;
	fetch_done(id);
	host_show(cx, address, NULL, bytes ? bytes : lost, bytes ? len : strlen(lost));
    } else fetch_arrived(id, bytes ? 200 : 0, "", (uint8 *)bytes, bytes ? len : 0);
    free(address);
    free(bytes);
    return 1;
}

/* Hand over what has been asked for so far.  0 if there was nothing. */
int fetch_files(void)
{
    Fetch *f;
    int last = 0, did = 0;

    for (f = fetches; f; f = f->next) if (!f->asked) last = f->id;
    for (;;) {
	for (f = fetches; f && (f->asked || f->id > last); f = f->next) ;
	if (!f) return did;
	f->asked = did = 1;
	from_disk(f->id);
    }
}
#endif

static void refused(void *id) { fetch_arrived((int)(size_t)id, 0, "", NULL, 0); }

static Fetch *ask_for(int kind, URL_Struct *url, FO_Present_Types format, MWContext *cx,
		      Net_GetUrlExitFunc *done)
{
    static int last;
    Fetch *f = calloc(1, sizeof *f), **end;

    if (!f) { fprintf(stderr, "out of memory\n"); exit(1); }
    f->id = ++last;
    f->kind = kind; f->url = url; f->format = format; f->cx = cx; f->done = done;
    f->doc = XP_DOCID(cx);
    for (end = &fetches; *end; end = &(*end)->next) ;
    return *end = f;
}

static void later(Fetch *f, TimeoutCallbackFunction how)
{
    f->asked = 1;
    FE_SetTimeout(how, (void *)(size_t)f->id, 0);
}

int NET_GetURL(URL_Struct *url, FO_Present_Types format, MWContext *cx, Net_GetUrlExitFunc *done)
{
    int what = CLEAR_CACHE_BIT(format), type = NET_URL_Type(url->address);
    int kind = what == FO_INTERNAL_IMAGE ? FETCH_IMAGE : what == FO_PRESENT_INLINE ? FETCH_HTML :
	url->content_type && (!strcmp(url->content_type, TEXT_CSS) ||
			      !strcmp(url->content_type, TEXT_JSSS)) ? FETCH_STYLE : FETCH_SCRIPT;
    Fetch *f = ask_for(kind, url, format, cx, done);

    if (kind == FETCH_IMAGE && find_loop(url->address)) later(f, from_loop);
    else if ((type != HTTP_TYPE_URL && type != SECURE_HTTP_TYPE_URL && type != FILE_TYPE_URL) ||
	     (kind != FETCH_IMAGE && what != FO_PRESENT && what != FO_PRESENT_INLINE))
	later(f, refused);		/* JAR archives, for one */
    return 0;
}

/* ---- the first page of a frame ---- */

static void blank(void *id)
{
    Fetch *f;
    MWContext *cx;
    char *address;

    for (f = fetches; f && f->id != (int)(size_t)id; f = f->next) ;
    if (!f) return;
    cx = f->cx;
    address = strdup(f->url->address);
    fetch_done(f->id);
    host_show(cx, address, NULL, "", 0);
    free(address);
}

/* Whoever fetches it gives it to host_show, as with any later page, after fetch_done. */
void fetch_frame(MWContext *cx, const char *address)
{
    URL_Struct *url = NET_CreateURLStruct(address, NET_DONT_RELOAD);
    Fetch *f = ask_for(FETCH_FRAME, url, FO_PRESENT, cx, NULL);

    url->referer = strdup(cx->grid_parent->hist.cur_doc_ptr->address);
    if (!*address || NET_URL_Type(address) == ABOUT_TYPE_URL) later(f, blank);
}

/* ---- waiting ---- */

#ifdef __EMSCRIPTEN__
#undef __attribute__		/* see front.c */
/* Fetch it now, without returning to the browser, and call web_arrived. */
EM_JS(int, fetch_now, (int id), {
    return Module["fetchNow"] ? Module["fetchNow"](id) : 0;
});
#else
static int fetch_now(int id) { return from_disk(id); }
#endif

/*
 * A script waits in document.write for layout, and layout for a file.  With one
 * thread nothing can arrive until the script is done, so the file that layout
 * needs has to be fetched while everything else stands still.  Returns 0 if
 * there is none to wait for.
 */
int fetch_wait(MWContext *cx)
{
    lo_TopState *top = lo_FetchTopState(cx->doc_id);
    LO_Element *e = top ? top->layout_blocking_element : NULL;
    const char *want = NULL;
    Fetch *f, *pick = NULL;

    if (e && e->type == LO_IMAGE) want = (const char *)e->lo_image.image_url;
    for (f = fetches; f; f = f->next) {
	if (f->url->load_background || f->kind == FETCH_FRAME || fetch_context(f) != cx) continue;
	if (want) {
	    if (f->kind == FETCH_IMAGE && (!pick || !strcmp(f->url->address, want))) pick = f;
	} else if (!pick || f->kind != FETCH_IMAGE) pick = f;
    }
    return pick && fetch_now(pick->id);
}
