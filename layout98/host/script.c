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
 * Where page scripts meet the front end.
 *
 * Netscape ran scripts on a thread of their own, which passed events to and
 * from the thread that did everything else: et_mocha.c posts to the scripts'
 * queue, and et_moz.c to "mozilla's".  There is one thread here, so the two take
 * turns.  Layout only posts.  Scripts run from script_run(), which is called
 * when layout has nothing on the stack, and so layout is never re-entered.  A
 * script that needs an answer from layout, or that writes to the document, has
 * layout's turn happen inside its own.
 *
 * PR_CurrentThread() says whose turn it is, which is what the locks in
 * lm_init.c and lib/layout look at.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "xp.h"
#include "net.h"
#include "shist.h"
#include "libevent.h"
#include "libmocha.h"
#include "libi18n.h"
#include "libimg.h"
#include "layout.h"
#include "pa_parse.h"
#include "pa_tags.h"
#include "plevent.h"
#include "prmon.h"
#include "prthread.h"
#include "private/pprthred.h"
#include "prinrval.h"
#include "prtime.h"
#include "gui.h"
#include "prefapi.h"
#include "secnav.h"
#include "mkaccess.h"
#include "mkcache.h"
#include "base64.h"
#include "htmldlgs.h"
#include "lm.h"
#include "host.h"

/* et_mocha.c */
extern JSBool lm_run_event(void);
extern QueueStackElement *et_TopQueue;

/* ---- whose turn it is ---- */

static int waiting;		/* a script is on the stack, so no other can run */
static char threads[2];
#define MOZILLA ((PRThread *)&threads[0])
#define SCRIPTS ((PRThread *)&threads[1])

PRThread *mozilla_thread = MOZILLA;
static PRThread *running = MOZILLA;

PRThread *PR_GetCurrentThread(void) { return running; }
PRThreadPriority PR_GetThreadPriority(const PRThread *t) { return PR_PRIORITY_NORMAL; }
/* The function it would run, lm_wait_for_events, is called in script_start. */
PRThread *PR_CreateThreadGCAble(PRThreadType type, void (*start)(void *), void *arg,
    PRThreadPriority priority, PRThreadScope scope, PRThreadState state, PRUint32 stack)
{ return SCRIPTS; }
PRStatus PR_Sleep(PRIntervalTime ticks) { return PR_SUCCESS; }

/* ---- event queues ---- */

struct PLEventQueue { PRCList events; };
PREventQueue *mozilla_event_queue;

#define EVENT(link) ((PLEvent *)(link))	/* its first member */

PLEventQueue *PL_CreateEventQueue(char *name, PRThread *handler)
{
    PLEventQueue *q = malloc(sizeof *q);

    if (q) PR_INIT_CLIST(&q->events);
    return q;
}

PLEvent *PL_GetEvent(PLEventQueue *q)
{
    PLEvent *e;

    if (PR_CLIST_IS_EMPTY(&q->events)) return NULL;
    e = EVENT(PR_LIST_HEAD(&q->events));
    PR_REMOVE_AND_INIT_LINK(&e->link);
    return e;
}

void PL_DestroyEventQueue(PLEventQueue *q)
{
    PLEvent *e;

    while ((e = PL_GetEvent(q)) != NULL) e->destructor(e);
    free(q);
}

PRBool PL_EventAvailable(PLEventQueue *q) { return !PR_CLIST_IS_EMPTY(&q->events); }
PRMonitor *PL_GetEventQueueMonitor(PLEventQueue *q) { return PR_NewMonitor(); }

void PL_InitEvent(PLEvent *e, void *owner, PLHandleEventProc handler, PLDestroyEventProc destructor)
{
    PR_INIT_CLIST(&e->link);
    e->handler = handler;
    e->destructor = destructor;
    e->owner = owner;
    e->synchronousResult = NULL;
}

PRStatus PL_PostEvent(PLEventQueue *q, PLEvent *e)
{
    PR_APPEND_LINK(&e->link, &q->events);
    return PR_SUCCESS;
}

void PL_HandleEvent(PLEvent *e)
{
    e->handler(e);
    e->destructor(e);
}

void PL_MapEvents(PLEventQueue *q, PLEventFunProc fun, void *data)
{
    PRCList *p, *next;

    for (p = q->events.next; p != &q->events; p = next) {
	next = p->next;
	fun(EVENT(p), data, q);
    }
}

void PL_RevokeEvents(PLEventQueue *q, void *owner)
{
    PRCList *p, *next;

    for (p = q->events.next; p != &q->events; p = next) {
	next = p->next;
	if (EVENT(p)->owner != owner) continue;
	PR_REMOVE_LINK(p);
	EVENT(p)->destructor(EVENT(p));
    }
}

/* Handle one event for the front end and layout.  0 if there was none. */
static int run_mozilla(void)
{
    PRThread *was = running;
    PLEvent *e = PL_GetEvent(mozilla_event_queue);

    if (!e) return 0;
    running = MOZILLA;
    PL_HandleEvent(e);
    running = was;
    return 1;
}

void PL_ProcessPendingEvents(PLEventQueue *q) { while (q == mozilla_event_queue && run_mozilla()) ; }

/* A script wants an answer.  What it asked for earlier comes first. */
void *PL_PostSynchronousEvent(PLEventQueue *q, PLEvent *e)
{
    PRThread *was = running;
    void *result;

    PL_ProcessPendingEvents(q);
    running = MOZILLA;
    result = e->handler(e);
    running = was;
    e->destructor(e);
    return result;
}

/* ---- monitors ---- */

/* Taking turns, there is nothing to guard. */
static char monitor;
PRMonitor *PR_NewMonitor(void) { return (PRMonitor *)&monitor; }
PRMonitor *PR_NewNamedMonitor(const char *name) { return (PRMonitor *)&monitor; }

/*
 * Whoever waits, waits for the other.  Only scripts do so in practice, for the
 * end of a document.write (see et_SubEventLoop).  Layout can then itself be
 * waiting for a file, or an image's size: see fetch_wait.
 */
PRStatus PR_Wait(PRMonitor *mon, PRIntervalTime ticks)
{
    if (running == SCRIPTS) {
	if (run_mozilla()) return PR_SUCCESS;
	running = MOZILLA;
	waiting++;
	ticks = host_run_timers(1) || (et_TopQueue && fetch_wait(et_TopQueue->context));
	waiting--;
	running = SCRIPTS;
	if (ticks) return PR_SUCCESS;
	if (et_TopQueue && et_TopQueue->down) {
	    fprintf(stderr, "a script waited for something that will not happen\n");
	    et_TopQueue->retval = (void *)-1;
	    et_TopQueue->done = TRUE;
	    return PR_SUCCESS;
	}
    }
    fprintf(stderr, "scripts and layout are waiting for each other\n");
    exit(1);
}

/* ---- taking turns ---- */

void script_run(void)
{
    int did;

    if (running != MOZILLA || waiting || !mozilla_event_queue) return;
    do {
	while (run_mozilla()) ;
	running = SCRIPTS;
	did = lm_run_event();
	running = MOZILLA;
    } while (did || PL_EventAvailable(mozilla_event_queue));
}

void script_start(MWContext *cx, const char *address)
{
    History_entry *entry = calloc(1, sizeof *entry);

    /* Scripts take their origin, and their document's address, from here. */
    entry->address = strdup(address);
    entry->title = strdup("");
    entry->ref_count = 1;
    SHIST_FreeHistoryEntry(cx, cx->hist.cur_doc_ptr);
    cx->hist.cur_doc_ptr = entry;
    cx->hist.cur_doc = 1;

    if (mozilla_event_queue) return;
    mozilla_event_queue = PL_CreateEventQueue("mozilla", MOZILLA);
    LM_InitMocha();
    lm_wait_for_events(NULL);
}

/*
 * ---- documents that scripts write ----
 *
 * Netscape kept them in its cache, so that going back to one, or changing the size
 * of its window, showed it again.  That was the document as its scripts had left
 * it, without them.  This keeps what was written, scripts and all, but not what
 * those write in turn as they run.
 */
static int write_and_keep(NET_StreamClass *stream, const char *text, int32 len)
{
    MWContext *cx = stream->window_id;
    Pane *p = PANE(cx);
    lo_TopState *top = lo_FetchTopState(cx->doc_id);
    char *bigger;

    if ((!top || top->input_write_level <= p->write_level) &&
	(len < 11 || strncmp(text, "<" PT_NSCP_OPEN ">", 11))) {
	if (p->written_len + len > p->written_max) {
	    p->written_max = (p->written_len + len) * 2;
	    if ((bigger = realloc(p->written, p->written_max)) == NULL) {
		fprintf(stderr, "out of memory\n");
		exit(1);
	    }
	    p->written = bigger;
	}
	memcpy(p->written + p->written_len, text, len);
	p->written_len += len;
    }
    return p->write(stream, text, len);
}

void script_wrote_nothing(MWContext *cx)
{
    Pane *p = PANE(cx);

    free(p->written);
    p->written = NULL;
    p->written_len = p->written_max = 0;
}

void script_writes(MWContext *cx, NET_StreamClass *stream, int level)
{
    Pane *p = PANE(cx);

    script_wrote_nothing(cx);
    p->write = stream->put_block;
    p->write_level = level;
    stream->window_id = cx;
    stream->put_block = write_and_keep;
}

/* ---- javascript: addresses ---- */

/* The value of the script, if it has one, is a new document. */
static void url_done(void *data, char *str, size_t len, char *wysiwyg_url, char *base_href, Bool valid)
{
    static char open_tag[] = "<" PT_NSCP_OPEN ">", plain[] = "<PLAINTEXT>", newline[] = "\n";
    MWContext *cx = data;
    NET_StreamClass *stream;
    URL_Struct *url;

    if (!valid || !str) return;
    url = NET_CreateURLStruct(wysiwyg_url, NET_DONT_RELOAD);
    url->content_type = strdup(TEXT_HTML);
    if ((stream = NET_StreamBuilder(FO_PRESENT, url, cx)) != NULL) {
	PANE(cx)->write_level = 0;		/* as this is not document.write */
	stream->put_block(stream, open_tag, sizeof open_tag - 1);
	if (*str != '<') stream->put_block(stream, plain, sizeof plain - 1);
	else if (base_href) stream->put_block(stream, base_href, strlen(base_href));
	stream->put_block(stream, str, len);
	stream->put_block(stream, newline, 1);	/* so that the parser flushes it */
	stream->complete(stream);
    }
    NET_FreeURLStruct(url);
    XP_FREE(str);
    XP_FREEIF(wysiwyg_url);
    XP_FREEIF(base_href);
}

void script_url(MWContext *cx, URL_Struct *url, MWContext *to)
{
    History_entry *entry = SHIST_GetCurrent(&cx->hist);
    ETEvalStuff *stuff = XP_NEW_ZAP(ETEvalStuff);
    char *what = strchr(url->address, ':') + 1;

    NET_UnEscape(what);
    stuff->len = strlen(what);
    stuff->want_result = JS_TRUE;
    stuff->data = to;
    stuff->version = JSVERSION_UNKNOWN;
    stuff->principals = LM_NewJSPrincipals(NULL, NULL, entry->address);
    ET_EvaluateScript(to, what, stuff, url_done);
}

/* An error report is HTML for a window of its own; make it text. */
void XP_MakeHTMLAlert(void *cx, char *html)
{
    char *text = strdup(html), *to = text, *s;

    for (s = html; *s; ) {
	if (*s == '<') {
	    if (!strncmp(s, "<BR>", 4) && to > text && to[-1] != '\n') *to++ = '\n';
	    if (!strncmp(s, "<PRE>", 5)) *to++ = '\n';
	    while (*s && *s++ != '>') ;
	} else if (!strncmp(s, "&lt;", 4)) { *to++ = '<'; s += 4; }
	else if (s[0] == '\\' && s[1] == '\n') s += 2;
	else *to++ = *s++;
    }
    while (to > text && to[-1] == '\n') to--;
    *to = 0;
    fprintf(stderr, "%s\n", text);
    free(text);
}

/* ---- history: one entry, the page itself ---- */

History_entry *SHIST_GetCurrent(History *hist) { return hist->cur_doc_ptr; }
History_entry *SHIST_HoldEntry(History_entry *e) { if (e) e->ref_count++; return e; }
void SHIST_FreeHistoryEntry(MWContext *cx, History_entry *e)
{
    if (!e || --e->ref_count > 0) return;
    free(e->address); free(e->title); free(e->wysiwyg_url);
    free(e);
}
int SHIST_GetIndex(History *hist, History_entry *e) { return e && e == hist->cur_doc_ptr; }

/*
 * The browser around the page has the rest of the history.  This stands for the
 * others, and history_num then says how far to go.
 */
static History_entry elsewhere;
History_entry *SHIST_GetObjectNum(History *hist, int n)
{
    if (n == 1) return hist->cur_doc_ptr;
    elsewhere.address = elsewhere.title = "";
    elsewhere.history_num = n - 1;
    return &elsewhere;
}
URL_Struct *SHIST_CreateURLStructFromHistoryEntry(MWContext *cx, History_entry *e)
{
    URL_Struct *url = NET_CreateURLStruct(e->address, NET_DONT_RELOAD);
    if (e == &elsewhere) url->history_num = e->history_num;
    return url;
}
void FE_BackCommand(MWContext *cx) { host_go = -1; }
void FE_ForwardCommand(MWContext *cx) { host_go = 1; }

/* ---- text: one byte each, see Charset ---- */

uint32 INTL_UnicodeToStrLen(INTL_Encoding_ID enc, INTL_Unicode *u, uint32 n) { return n + 1; }
uint32 INTL_TextToUnicodeLen(INTL_Encoding_ID enc, unsigned char *s, uint32 n) { return n + 1; }
uint32 INTL_StrToUnicodeLen(INTL_Encoding_ID enc, unsigned char *s) { return strlen((char *)s) + 1; }
uint32 INTL_TextToUnicode(INTL_Encoding_ID enc, unsigned char *s, uint32 n, INTL_Unicode *u, uint32 max)
{
    const unsigned short *unicode = charset_by_id(enc)->unicode;
    uint32 i;

    for (i = 0; i < n && i < max; i++) u[i] = unicode[s[i]];
    if (i < max) u[i] = 0;
    return i;
}
uint32 INTL_StrToUnicode(INTL_Encoding_ID enc, unsigned char *s, INTL_Unicode *u, uint32 max)
{ return INTL_TextToUnicode(enc, s, strlen((char *)s), u, max); }

/* ---- what navigator, screen and Date-like properties say ---- */

/* As cmd/xfe/mozilla.c had them. */
const char *XP_AppName = "Netscape", *XP_AppCodeName = "Mozilla", *XP_AppLanguage = "en",
    *XP_AppVersion = "5.0b1 [en] (X11; U; Linux)", *XP_AppPlatform = "Linux";

PRIntervalTime PR_IntervalNow(void) { return host_now(); }	/* in milliseconds */

void FE_GetScreenSize(MWContext *cx, int32 *w, int32 *h) { *w = 1024; *h = 768; }
void FE_GetAvailScreenRect(MWContext *cx, int32 *w, int32 *h, int32 *left, int32 *top)
{ *w = 1024; *h = 768; *left = *top = 0; }
void FE_GetPixelAndColorDepth(MWContext *cx, int32 *pixel, int32 *color) { *pixel = *color = 24; }
void FE_QueryChrome(MWContext *cx, Chrome *chrome)
{
    memset(chrome, 0, sizeof *chrome);
    chrome->type = cx->type;
    chrome->w_hint = chrome->outw_hint = host_width;
    chrome->h_hint = chrome->outh_hint = host_height;
    chrome->show_button_bar = chrome->show_url_bar = chrome->show_bottom_status_bar =
	chrome->show_menu = chrome->show_scrollbar = chrome->allow_resize = chrome->allow_close = TRUE;
}

/* There is one window, so a new one is a page for someone else to open. */
MWContext *FE_MakeNewWindow(MWContext *cx, URL_Struct *url, char *name, Chrome *chrome)
{
    URL_Struct *copy;		/* the caller frees url if there is no window */

    if (!url || !url->address || !*url->address) return NULL;
    copy = NET_CreateURLStruct(url->address, NET_DONT_RELOAD);
    copy->window_target = strdup(name ? name : "_blank");
    FE_GetURL(cx, copy);
    return NULL;
}

void PR_ExplodeTime(PRTime t, PRTimeParamFn params, PRExplodedTime *out)
{
    time_t seconds = t / 1000000;
    struct tm *tm = localtime(&seconds);

    memset(out, 0, sizeof *out);
    out->tm_usec = t % 1000000;
    out->tm_sec = tm->tm_sec; out->tm_min = tm->tm_min; out->tm_hour = tm->tm_hour;
    out->tm_mday = tm->tm_mday; out->tm_month = tm->tm_mon; out->tm_year = tm->tm_year + 1900;
    out->tm_wday = tm->tm_wday; out->tm_yday = tm->tm_yday;
}
PRTimeParameters PR_LocalTimeParameters(const PRExplodedTime *gmt)
{ static PRTimeParameters none; return none; }
PRUint32 PR_FormatTime(char *buf, int size, char *format, const PRExplodedTime *t)
{
    struct tm tm;

    memset(&tm, 0, sizeof tm);
    tm.tm_sec = t->tm_sec; tm.tm_min = t->tm_min; tm.tm_hour = t->tm_hour;
    tm.tm_mday = t->tm_mday; tm.tm_mon = t->tm_month; tm.tm_year = t->tm_year - 1900;
    tm.tm_wday = t->tm_wday; tm.tm_yday = t->tm_yday;
    tm.tm_isdst = -1;
    return strftime(buf, size, format, &tm);
}

/* ---- what scripts can ask about but is not here ---- */

JSClass *lm_java_clasp;
/* These must succeed for a window to have any properties at all. */
JSObject *lm_DefineCrypto(MochaDecoder *d) { return d->window_object; }
JSObject *lm_DefinePkcs11(MochaDecoder *d) { return d->window_object; }
JSObject *lm_DefineHardware(MochaDecoder *d, JSObject *parent) { return d->window_object; }
XP_Bool NET_IsLocalFileURL(char *address) { return NET_URL_Type(address) == FILE_TYPE_URL; }

int PREF_GetConfigContext(JSContext **cx) { *cx = NULL; return -1; }
int PREF_GetGlobalConfigObject(JSObject **obj) { *obj = NULL; return -1; }
int PREF_CopyCharPref(const char *name, char **out) { *out = NULL; return -1; }

/* ---- atob and btoa ---- */

static const char base64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

unsigned char *ATOB_AsciiToData(const char *text, unsigned int *len)
{
    unsigned char *out = malloc(strlen(text) + 1);
    unsigned int bits = 0;
    int have = 0;
    const char *at;

    for (*len = 0; *text && *text != '='; text++) {
	if (strchr(" \t\r\n", *text)) continue;
	if (!(at = strchr(base64, *text))) { free(out); return NULL; }
	bits = bits << 6 | (at - base64);
	if ((have += 6) >= 8) out[(*len)++] = bits >> (have -= 8);
    }
    out[*len] = 0;
    return out;
}

char *BTOA_DataToAscii(const unsigned char *data, unsigned int len)
{
    char *out = malloc((len + 2) / 3 * 4 + 1), *to = out;
    unsigned int i, bits;

    for (i = 0; i < len; i += 3) {
	bits = data[i] << 16 | (i + 1 < len ? data[i + 1] << 8 : 0) | (i + 2 < len ? data[i + 2] : 0);
	*to++ = base64[bits >> 18];
	*to++ = base64[bits >> 12 & 63];
	*to++ = i + 1 < len ? base64[bits >> 6 & 63] : '=';
	*to++ = i + 2 < len ? base64[bits & 63] : '=';
    }
    *to = 0;
    return out;
}

/* ---- cookies: kept while the page is open, and all sent to every address ---- */

static char *cookies;

char *NET_GetCookie(MWContext *cx, char *address) { return cookies ? strdup(cookies) : NULL; }

void NET_SetCookieString(MWContext *cx, char *address, char *set)
{
    int len = strcspn(set, ";"), name = strcspn(set, "=;");
    char *all = malloc((cookies ? strlen(cookies) : 0) + len + 3), *to = all, *p, *next;

    for (p = cookies; p && *p; p = next) {		/* the others */
	int n = strcspn(p, ";");
	next = p + n + strspn(p + n, "; ");
	if (!strncmp(p, set, name) && p[name] == '=') continue;
	if (to > all) to += sprintf(to, "; ");
	to += sprintf(to, "%.*s", n, p);
    }
    if (to > all) to += sprintf(to, "; ");
    sprintf(to, "%.*s", len, set);
    free(cookies);
    cookies = all;
}
