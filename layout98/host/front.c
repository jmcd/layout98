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
 * The front end: what a windowing toolkit supplied in 1998, reduced to what
 * layout needs.  Drawing is in draw.c and form controls in form.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "xp.h"
#include "net.h"
#include "libi18n.h"
#include "lo_ele.h"
#include "layers.h"
#include "layout.h"
#include "libevent.h"
#include "libimg.h"
#include "host.h"
#include "image.h"
#include "font.h"

int host_trace;
static char *status;
MWContext *host_status_from;

void host_note(const char *name)
{
    if (host_trace)
	fprintf(stderr, "stub: %s\n", name);
}

/* ---- text ---- */

static int GetTextInfo(MWContext *cx, LO_TextStruct *text, LO_TextInfo *info)
{
    Font *f = font_for(text->text_attr);

    memset(info, 0, sizeof *info);
    info->max_width = font_width(f, (char *)text->text, text->text_len);
    info->ascent = font_ascent(f);
    info->descent = font_descent(f);
    info->rbearing = info->max_width;
    return 0;
}

/* The box around characters start to end, both included. */
static void GetTextFrame(MWContext *cx, LO_TextStruct *text, int32 start, int32 end, XP_Rect *r)
{
    Font *f = font_for(text->text_attr);
    char *s = (char *)text->text;

    r->left = text->x + text->x_offset + font_width(f, s, start);
    r->right = r->left + font_width(f, s + start, end - start + 1);
    r->top = text->y + text->y_offset;
    r->bottom = r->top + font_ascent(f) + font_descent(f);
}

/* ---- document window ---- */

int32 host_width = 640, host_height = 480;
int host_bar;

int pane_is_frameset(Pane *p) { return p->cx->grid_children && !XP_ListIsEmpty(p->cx->grid_children); }

/*
 * In a frame, room is kept for scroll bars unless it is to have none, whether or
 * not they are needed in the end (XFE_LayoutNewDocument).  The window always has
 * the one down its side, and the one along the bottom takes no room from the page.
 */
static void LayoutNewDocument(MWContext *cx, URL_Struct *url, int32 *w, int32 *h,
			      int32 *mw, int32 *mh)
{
    Pane *p = PANE(cx);
    int frame = cx->is_grid_cell, bar = p->scrolling != LO_SCROLL_NO ? host_bar : 0;

    *w = p->w > bar ? p->w - bar : 1;
    *h = !frame ? p->h : p->h > bar ? p->h - bar : 1;
    if (!*mw) *mw = frame ? 7 : 8;
    if (!*mh) *mh = frame ? 4 : 8;
    if (*mw > *w / 2 - 1) *mw = *w > 3 ? *w / 2 - 1 : 1;
    if (*mh > *h / 2 - 1) *mh = *h > 3 ? *h / 2 - 1 : 1;
    if (p->documents++) {
	FE_ScrollDocTo(cx, 0, 0, 0);
	if (cx->title) *cx->title = 0;
	free(cx->defaultStatus);
	cx->defaultStatus = NULL;
	cx->funcs->SetBackgroundColor(cx, LO_DEFAULT_BG_RED, LO_DEFAULT_BG_GREEN, LO_DEFAULT_BG_BLUE);
    }
}

static void SetDocDimension(MWContext *cx, int where, int32 w, int32 h)
{
    PANE(cx)->doc_width = w;
    PANE(cx)->doc_height = h;
}

int pane_bars(Pane *p)
{
    int down, along;

    if (!p->cx->is_grid_cell) return host_bar && !pane_is_frameset(p);	/* always there */
    if (p->scrolling == LO_SCROLL_NO || pane_is_frameset(p)) return 0;
    if (p->scrolling == LO_SCROLL_YES) return 3;
    down = p->doc_height > p->h;
    along = p->doc_width > p->w - down * host_bar;
    if (along) down = p->doc_height > p->h - host_bar;
    return down | along << 1;
}

/* A page is drawn whole, or as big as its window if that is bigger. */
static int side(int32 doc, int32 window)
{
    int n = doc > window ? doc : window;
    return n > MAX_SIDE ? MAX_SIDE : n < 1 ? 1 : n;
}
int pane_width(Pane *p) { return side(pane_is_frameset(p) ? 0 : p->doc_width, p->w - (pane_bars(p) & 1 ? host_bar : 0)); }
int pane_height(Pane *p) { return side(pane_is_frameset(p) ? 0 : p->doc_height, p->h - (pane_bars(p) & 2 ? host_bar : 0)); }

static void GetDocPosition(MWContext *cx, int where, int32 *x, int32 *y)
{
    *x = *y = 0;
}

static void SetDocTitle(MWContext *cx, char *title)
{
    History_entry *entry = cx->hist.cur_doc_ptr;	/* which document.title reads */

    if (entry) {
	free(entry->title);
	entry->title = strdup(title ? title : "");
    }
    if (cx->title) free(cx->title);
    cx->title = title ? strdup(title) : NULL;
}

static char *TranslateISOText(MWContext *cx, int charset, char *text)
{
    return text;
}

/* ---- the status line and dialogs ---- */

const char *host_status(MWContext *cx)
{
    static char *shown;

    if (host_status_from && !PANE(host_status_from)->dead) cx = host_status_from;
    free(shown);
    return shown = strdup(status && *status ? status : cx->defaultStatus ? cx->defaultStatus : "");
}

/* The text is window.status, or the address of the link under the mouse. */
static void Progress(MWContext *cx, const char *msg)
{
    free(status);
    status = msg ? strdup(msg) : NULL;
    host_status_from = cx;
    if (host_trace && msg) fprintf(stderr, "status: %s\n", msg);
}

/*
 * Show a dialog and wait.  The answer is NULL for Cancel, or else text to free.
 * The programs have nobody to ask, so they print the question and say OK.
 */
#ifdef __EMSCRIPTEN__
#undef __attribute__		/* the old headers empty it, but EM_JS needs it */
EM_JS(char *, ask, (int frame, const char *kind, const char *text, const char *usual), {
    return Module["ask"] ? Module["ask"](frame, kind, text, usual) : 0;
});
#else
static char *ask(int frame, const char *kind, const char *text, const char *usual)
{
    fprintf(stderr, "%s: %s\n", kind, text);
    return strdup(usual);
}
#endif

void FE_Alert(MWContext *cx, const char *msg) { free(ask(PANE(cx)->id, "alert", msg ? msg : "", "")); }
static void Alert(MWContext *cx, const char *msg) { FE_Alert(cx, msg); }

static Bool Confirm(MWContext *cx, const char *msg)
{
    char *answer = ask(PANE(cx)->id, "confirm", msg ? msg : "", "");

    free(answer);
    return answer != NULL;
}

static char *Prompt(MWContext *cx, const char *msg, const char *usual)
{
    return ask(PANE(cx)->id, "prompt", msg ? msg : "", usual ? usual : "");
}

/*
 * A function for every slot that does nothing and returns 0, with the slot's
 * own signature: WebAssembly stops the program if a call and callee disagree.
 */
#define FE_DEFINE(func, returns, args) \
    static returns no_##func args { return (returns)0; }
#include "mk_cx_fn.h"

ContextFuncs *host_functions(void)
{
    static ContextFuncs f;

#define FE_DEFINE(func, returns, args) f.func = no_##func;
#include "mk_cx_fn.h"
    f.GetTextInfo = GetTextInfo;
    f.GetTextFrame = GetTextFrame;
    f.LayoutNewDocument = LayoutNewDocument;
    f.SetDocDimension = SetDocDimension;
    f.GetDocPosition = GetDocPosition;
    f.SetDocTitle = SetDocTitle;
    f.TranslateISOText = TranslateISOText;
    f.Progress = Progress;
    f.Alert = Alert;
    f.Confirm = Confirm;
    f.Prompt = Prompt;
    draw_functions(&f);
    form_functions(&f);
    return &f;
}

/*
 * ---- timers ----
 *
 * While a page loads, and always in the programs, time stands still: only what
 * was asked for with no delay runs, and the result is the same every time.
 * Once a page is open in a browser, host_go_live makes time real.
 */

typedef struct Timer { struct Timer *next; TimeoutCallbackFunction fn; void *arg; uint32 due; int id; } Timer;
static Timer *timers;
static int live;
static double started;

static double clock_ms(void)
{
    struct timeval tv;

    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000;
}

void host_go_live(void) { live = 1; started = clock_ms(); }

/* Milliseconds; it never goes back. */
uint32 host_now(void)
{
    static uint32 now;
    double t;

    if (live && (t = clock_ms() - started) > now) now = t;
    return now;
}

/* The answer is a number, not an address, so that an old one matches nothing. */
void *FE_SetTimeout(TimeoutCallbackFunction fn, void *arg, uint32 msecs)
{
    static int id;
    Timer *t = malloc(sizeof *t), **p = &timers;

    if (msecs > 0x7FFFFFFF) msecs = 0x7FFFFFFF;
    t->fn = fn; t->arg = arg; t->due = host_now() + msecs; t->id = ++id;
    while (*p && (*p)->due <= t->due) p = &(*p)->next;
    t->next = *p;
    *p = t;
    return (void *)(size_t)t->id;
}

void FE_ClearTimeout(void *id)
{
    Timer **p, *t;

    for (p = &timers; (t = *p) != NULL; p = &t->next)
	if (t->id == (int)(size_t)id) { *p = t->next; free(t); return; }
}

/* Run up to `limit' timers that are due.  Returns how many it ran. */
int host_run_timers(int limit)
{
    Timer *t;
    int n = 0;

    while (n < limit && (t = timers) != NULL && t->due <= host_now()) {
	timers = t->next;
	t->fn(t->arg);
	free(t);
	n++;
    }
    return n;
}

/* Milliseconds until a timer is due, or -1 if there are none. */
int host_next_timer(void)
{
    uint32 now = host_now();

    return !timers ? -1 : timers->due > now ? timers->due - now : 0;
}

void FE_GetFullWindowSize(MWContext *cx, int32 *w, int32 *h) { *w = PANE(cx)->w; *h = PANE(cx)->h; }
void FE_GetEdgeMinSize(MWContext *cx, int32 *size) { *size = 5; }
void fe_GetProgramDirectory(char *path, int len) { if (len > 0) *path = 0; }

/* ---- the window, and frames: layout decides the geometry and we open them ---- */

Pane *panes;

Pane *pane_new(MWContext *parent)
{
    static int last;
    Pane *p = calloc(1, sizeof *p), **end;
    MWContext *cx = XP_NewContext();

    if (!p || !cx) { fprintf(stderr, "out of memory\n"); exit(1); }
    cx->type = MWContextBrowser;
    cx->funcs = host_functions();
    cx->convertPixX = cx->convertPixY = 1;
    cx->XpixelsPerPoint = cx->YpixelsPerPoint = 96.0 / 72;
    cx->fontScalingPercentage = 1.0;
    cx->grid_parent = parent;
    cx->is_grid_cell = parent != NULL;
    cx->fe.data = (struct fe_ContextData *)p;
    p->cx = cx;
    p->id = ++last;
    p->index = parent ? XP_ListCount(parent->grid_children) : 0;
    p->charset = parent ? PANE(parent)->charset : host_charset(NULL);
    cx->INTL_CSIInfo = (INTL_CharSetInfo)p->charset;
    p->drawn_doc = -1;
    p->background.red = LO_DEFAULT_BG_RED;
    p->background.green = LO_DEFAULT_BG_GREEN;
    p->background.blue = LO_DEFAULT_BG_BLUE;
    XP_AddContextToList(cx);
    for (end = &panes; *end; end = &(*end)->next) ;
    return *end = p;
}

/* Within the cell that layout gives it, a frame has a border, unless its edges are off. */
static void set_place(Pane *p, int32 x, int32 y, int32 w, int32 h)
{
    int b = p->border;

    p->x = x + b; p->y = y + b;
    p->w = w > 2 * b ? w - 2 * b : 1;
    p->h = h > 2 * b ? h - 2 * b : 1;
}

MWContext *FE_MakeGridWindow(MWContext *parent, void *hist_list, void *history,
    int32 x, int32 y, int32 w, int32 h, char *url, char *name, int8 scrolling,
    NET_ReloadMethod reload, Bool no_edge)
{
    Pane *p = pane_new(parent);
    MWContext *cx = p->cx;

    cx->name = name ? strdup(name) : NULL;
    cx->forceJSEnabled = parent->forceJSEnabled;
    p->border = no_edge ? 0 : 2;
    p->scrolling = scrolling;
    p->first = strdup(url ? url : "");
    set_place(p, x, y, w, h);
    image_start(cx);
    draw_start(cx);
    script_start(cx, p->first);
    if (NET_URL_Type(p->first) == MOCHA_TYPE_URL) {
	URL_Struct *script = NET_CreateURLStruct(p->first, NET_DONT_RELOAD);
	script_url(parent, script, cx);
	NET_FreeURLStruct(script);
    } else fetch_frame(cx, p->first);
    return cx;
}

/* An edge was dragged.  Its document is laid out again by whoever has the HTML. */
void FE_RestructureGridWindow(MWContext *cx, int32 x, int32 y, int32 w, int32 h)
{
    Pane *p = cx ? PANE(cx) : NULL;
    int was_w, was_h;

    if (!p) return;
    was_w = p->w; was_h = p->h;
    set_place(p, x, y, w, h);
    if (p->w != was_w || p->h != was_h) p->resized = 1;
    PANE(cx->grid_parent)->drawn_doc = -1;	/* for the borders */
}

/* Scripts are done with it.  See Pane for why it is not freed. */
static void destroyed(void *data)
{
    MWContext *cx = data;

    if (cx->compositor) CL_DestroyCompositor(cx->compositor);
    cx->compositor = NULL;
}

/* fe_DestroyContext.  The browser around us has the history, so there is none to return. */
void *FE_FreeGridWindow(MWContext *cx, XP_Bool save_history)
{
    Pane *p, **at;

    if (!cx || !cx->is_grid_cell || PANE(cx)->dead) return NULL;
    p = PANE(cx);
    p->dead = 1;
    XP_InterruptContext(cx);
    event_forget(cx);
    script_wrote_nothing(cx);
    LO_DiscardDocument(cx);
    IL_DestroyGroupContext(cx->img_cx);
    cx->img_cx = NULL;
    draw_end(p);
    free(p->controls); free(p->infos);
    p->controls = NULL; p->infos = NULL; p->control_count = 0;
    if (p->request) NET_FreeURLStruct(p->request);
    p->request = NULL;
    for (at = &panes; *at; at = &(*at)->next)
	if (*at == p) { *at = p->next; break; }
    XP_RemoveContextFromList(cx);
    ET_RemoveWindowContext(cx, destroyed, cx);
    return NULL;
}
