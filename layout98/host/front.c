/*
 * The front end: what a windowing toolkit supplied in 1998, reduced to what
 * layout needs.  Text measurement is real; drawing does nothing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "net.h"
#include "libi18n.h"
#include "lo_ele.h"
#include "host.h"

int host_trace;

void host_note(const char *name)
{
    if (host_trace)
	fprintf(stderr, "stub: %s\n", name);
}

/* ---- text ---- */

/* Adobe Times-Roman advance widths for ' '..'~', in 1/1000 em. */
static const short times[95] = {
    250,333,408,500,500,833,778,333,333,333,500,564,250,333,250,278,
    500,500,500,500,500,500,500,500,500,500,278,278,564,564,564,444,
    921,722,667,667,722,611,556,722,722,333,389,722,611,889,722,722,
    556,722,667,556,611,722,722,944,722,722,611,333,278,333,469,500,
    333,444,500,444,500,444,333,500,500,278,278,500,278,778,500,500,
    500,500,333,389,278,500,500,722,500,500,444,480,200,480,541
};

/* Pixel heights for <FONT SIZE=1..7>, medium being 16. */
int host_font_pixels(LO_TextAttr *attr)
{
    static const int px[8] = { 0, 10, 13, 16, 18, 24, 32, 48 };
    int size = attr->size < 1 ? 1 : attr->size > 7 ? 7 : attr->size;

    if (attr->point_size > 0)
	return (int)(attr->point_size * 96 / 72 + 0.5);
    if ((attr->fontmask & LO_FONT_FIXED) && size > 1)
	return px[size] * 13 / 16;
    return px[size];
}

static int text_width(LO_TextAttr *attr, const char *s, int len)
{
    int px = host_font_pixels(attr), w = 0, i;

    for (i = 0; i < len; i++) {
	unsigned char c = s[i];
	int unit = (attr->fontmask & LO_FONT_FIXED) ? 600
		 : (c >= ' ' && c <= '~') ? times[c - ' ']
		 : c == 0xA0 ? 250 : 500;
	w += (unit * px + 500) / 1000;	/* whole pixels, like X11 fonts */
    }
    return w;
}

static int GetTextInfo(MWContext *cx, LO_TextStruct *text, LO_TextInfo *info)
{
    int px = host_font_pixels(text->text_attr);

    memset(info, 0, sizeof *info);
    info->max_width = text_width(text->text_attr, (char *)text->text, text->text_len);
    info->ascent = (px * 9 + 5) / 10;
    info->descent = (px * 22 + 50) / 100;
    info->rbearing = info->max_width;
    return 0;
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

static void GetFormElementInfo(MWContext *cx, LO_FormElementStruct *form)
{
    LO_FormElementData *d = form->element_data;

    form->width = 80;
    form->height = 24;
    form->baseline = 17;
    if (d) switch (d->type) {
      case FORM_TYPE_CHECKBOX:
      case FORM_TYPE_RADIO:
	form->width = form->height = 13;
	form->baseline = 11;
	break;
      case FORM_TYPE_TEXT:
      case FORM_TYPE_PASSWORD:
	form->width = (d->ele_text.size > 0 ? d->ele_text.size : 20) * 8 + 8;
	break;
      case FORM_TYPE_TEXTAREA:
	form->width = d->ele_textarea.cols * 8 + 24;
	form->height = d->ele_textarea.rows * 16 + 8;
	form->baseline = form->height;
	break;
      default:;
    }
}

static void Message(MWContext *cx, const char *msg)
{
    if (host_trace && msg)
	fprintf(stderr, "front end: %s\n", msg);
}

static long nothing(void) { return 0; }

ContextFuncs *host_functions(void)
{
    static ContextFuncs f;
    size_t i;

    /* Every slot is a function pointer; default them all to doing nothing. */
    for (i = 0; i < sizeof f / sizeof(void *); i++)
	((long (**)(void))&f)[i] = nothing;
    f.GetTextInfo = GetTextInfo;
    f.LayoutNewDocument = LayoutNewDocument;
    f.SetDocDimension = SetDocDimension;
    f.GetDocPosition = GetDocPosition;
    f.SetDocTitle = SetDocTitle;
    f.TranslateISOText = TranslateISOText;
    f.GetFormElementInfo = GetFormElementInfo;
    f.Progress = Message;
    f.Alert = Message;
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

typedef struct Frame { struct Frame *next; MWContext *cx; int x, y, w, h; char *url; } Frame;
static Frame *frames, **frames_end = &frames;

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
    cx->doc_id = 0;
    cx->context_id = ++id;
    f->cx = cx; f->x = x; f->y = y; f->w = w; f->h = h;
    f->url = strdup(url ? url : "");
    *frames_end = f; frames_end = &f->next;
    return cx;
}

void host_print_frames(void)
{
    Frame *f;
    for (f = frames; f; f = f->next)
	printf("frame     x=%-4d y=%-4d w=%-4d h=%-4d %s\n", f->x, f->y, f->w, f->h, f->url);
}
