/*
 * The files a page is made of: images, <SCRIPT SRC>, style sheets and
 * <LAYER SRC>.  Netscape's network library was asked with NET_GetURL, sent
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

XP_Bool XP_IsContextBusy(MWContext *cx)
{
    Fetch *f;

    for (f = fetches; f; f = f->next) if (!f->url->load_background) return TRUE;
    return FALSE;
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

	for (i = 0; text && i < len; i++) text[i] = host_unicode[(uint8)copy[i]];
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
    Fetch **p, *f;
    int background;

    for (p = &fetches; (f = *p) != NULL && f->id != id; p = &f->next) ;
    if (!f) return 0;
    *p = f->next;
    background = f->url->load_background;
    deliver(f, status, type, bytes, len);
    /* onLoad waits for the last of them. */
    if (!background && !XP_IsContextBusy(f->cx))
	ET_SendLoadEvent(f->cx, EVENT_XFER_DONE, NULL, NULL, LO_DOCUMENT_LAYER_ID, FALSE);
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
    long len = 0;

    for (f = fetches; f && f->id != id; f = f->next) ;
    if (!f) return 0;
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
    if (!bytes) fprintf(stderr, "cannot load %s\n", f->url->address);
    fetch_arrived(f->id, bytes ? 200 : 0, "", (uint8 *)bytes, bytes ? len : 0);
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

int NET_GetURL(URL_Struct *url, FO_Present_Types format, MWContext *cx, Net_GetUrlExitFunc *done)
{
    static int last;
    Fetch *f = calloc(1, sizeof *f), **end;
    int what = CLEAR_CACHE_BIT(format), type = NET_URL_Type(url->address);
    TimeoutCallbackFunction how = NULL;

    f->id = ++last;
    f->url = url; f->format = format; f->cx = cx; f->done = done;
    f->kind = what == FO_INTERNAL_IMAGE ? FETCH_IMAGE : what == FO_PRESENT_INLINE ? FETCH_HTML :
	url->content_type && (!strcmp(url->content_type, TEXT_CSS) ||
			      !strcmp(url->content_type, TEXT_JSSS)) ? FETCH_STYLE : FETCH_SCRIPT;
    for (end = &fetches; *end; end = &(*end)->next) ;
    *end = f;

    if (f->kind == FETCH_IMAGE && find_loop(url->address)) how = from_loop;
    else if ((type != HTTP_TYPE_URL && type != SECURE_HTTP_TYPE_URL && type != FILE_TYPE_URL) ||
	     (f->kind != FETCH_IMAGE && what != FO_PRESENT && what != FO_PRESENT_INLINE))
	how = refused;		/* JAR archives, for one */
    if (how) {
	f->asked = 1;
	FE_SetTimeout(how, (void *)(size_t)f->id, 0);
    }
    return 0;
}

int NET_InterruptWindow(MWContext *cx) { return 0; }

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
	if (f->url->load_background) continue;
	if (want) {
	    if (f->kind == FETCH_IMAGE && (!pick || !strcmp(f->url->address, want))) pick = f;
	} else if (!pick || f->kind != FETCH_IMAGE) pick = f;
    }
    return pick && fetch_now(pick->id);
}
