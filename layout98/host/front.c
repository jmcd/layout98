/*
 * The front end: what a windowing toolkit supplied in 1998, reduced to what
 * layout needs.  Drawing is in draw.c and form controls in form.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "net.h"
#include "libi18n.h"
#include "lo_ele.h"
#include "host.h"
#include "font.h"

int host_trace;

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

static void Message(MWContext *cx, const char *msg)
{
    if (host_trace && msg)
	fprintf(stderr, "front end: %s\n", msg);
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
    f.Progress = Message;
    f.Alert = Message;
    draw_functions(&f);
    form_functions(&f);
    return &f;
}

/* ---- timers ---- */

typedef struct Timer { struct Timer *next; TimeoutCallbackFunction fn; void *arg; uint32 due; } Timer;
static Timer *timers;
static uint32 now;

void *FE_SetTimeout(TimeoutCallbackFunction fn, void *arg, uint32 msecs)
{
    Timer *t = malloc(sizeof *t), **p = &timers;

    t->fn = fn; t->arg = arg; t->due = now + msecs;
    while (*p && (*p)->due <= t->due) p = &(*p)->next;
    t->next = *p;
    return *p = t;
}

void FE_ClearTimeout(void *id)
{
    Timer **p, *t;

    for (p = &timers; (t = *p) != NULL; p = &t->next)
	if (t == id) { *p = t->next; free(t); return; }
}

/* Run timers in virtual time; bounded because blinking text never stops. */
void host_run_timers(int limit)
{
    Timer *t;

    while (limit-- > 0 && (t = timers) != NULL) {
	timers = t->next;
	now = t->due;
	t->fn(t->arg);
	free(t);
    }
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
