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
#include "host.h"
#include "font.h"

int host_trace;
static char *status;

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
int32 host_doc_width, host_doc_height;

static void LayoutNewDocument(MWContext *cx, URL_Struct *url, int32 *w, int32 *h,
			      int32 *mw, int32 *mh)
{
    *w = host_width;
    *h = host_height;
    if (!*mw) *mw = 8;
    if (!*mh) *mh = 8;
}

static void SetDocDimension(MWContext *cx, int where, int32 w, int32 h)
{
    host_doc_width = w;
    host_doc_height = h;
}

static void GetDocPosition(MWContext *cx, int where, int32 *x, int32 *y)
{
    *x = *y = 0;
}

static void SetDocTitle(MWContext *cx, char *title)
{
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

    free(shown);
    return shown = strdup(status && *status ? status : cx->defaultStatus ? cx->defaultStatus : "");
}

/* The text is window.status, or the address of the link under the mouse. */
static void Progress(MWContext *cx, const char *msg)
{
    free(status);
    status = msg ? strdup(msg) : NULL;
    if (host_trace && msg) fprintf(stderr, "status: %s\n", msg);
}

/*
 * Show a dialog and wait.  The answer is NULL for Cancel, or else text to free.
 * The programs have nobody to ask, so they print the question and say OK.
 */
#ifdef __EMSCRIPTEN__
#undef __attribute__		/* the old headers empty it, but EM_JS needs it */
EM_JS(char *, ask, (const char *kind, const char *text, const char *usual), {
    return Module["ask"] ? Module["ask"](kind, text, usual) : 0;
});
#else
static char *ask(const char *kind, const char *text, const char *usual)
{
    fprintf(stderr, "%s: %s\n", kind, text);
    return strdup(usual);
}
#endif

void FE_Alert(MWContext *cx, const char *msg) { free(ask("alert", msg ? msg : "", "")); }
static void Alert(MWContext *cx, const char *msg) { FE_Alert(cx, msg); }

static Bool Confirm(MWContext *cx, const char *msg)
{
    char *answer = ask("confirm", msg ? msg : "", "");

    free(answer);
    return answer != NULL;
}

static char *Prompt(MWContext *cx, const char *msg, const char *usual)
{
    return ask("prompt", msg ? msg : "", usual ? usual : "");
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

void FE_GetFullWindowSize(MWContext *cx, int32 *w, int32 *h) { *w = host_width; *h = host_height; }
void FE_GetEdgeMinSize(MWContext *cx, int32 *size) { *size = 5; }
void fe_GetProgramDirectory(char *path, int len) { if (len > 0) *path = 0; }

/* ---- frames: layout decides the geometry, the front end opens the window ---- */

Frame *host_frames;
static Frame **frames_end = &host_frames;

MWContext *FE_MakeGridWindow(MWContext *parent, void *hist_list, void *history,
    int32 x, int32 y, int32 w, int32 h, char *url, char *name, int8 scrolling,
    NET_ReloadMethod reload, Bool no_edge)
{
    static int id = 1;
    Frame *f = calloc(1, sizeof *f);
    MWContext *cx = calloc(1, sizeof *cx);

    *cx = *parent;
    cx->name = name ? strdup(name) : NULL;
    cx->title = NULL;
    cx->is_grid_cell = TRUE;
    cx->grid_parent = parent;
    cx->grid_children = NULL;
    cx->compositor = NULL;
    cx->doc_id = 0;
    cx->context_id = ++id;
    f->cx = cx; f->x = x; f->y = y; f->w = w; f->h = h;
    f->url = strdup(url ? url : "");
    *frames_end = f; frames_end = &f->next;
    return cx;
}
