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
 * The WebAssembly module's entry points, called by web/engine.js.  A module
 * instance holds what is in the window for as long as it is open; the next page
 * there gets another instance.  A frame can go from page to page within one.
 *
 * Calls are about the page in one frame, which web_frame chooses, except as noted.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "net.h"
#include "layout.h"
#include "libevent.h"
#include "host.h"

static Pane *page;		/* the one chosen */
static Charset *charset;	/* for the next page */

/* ---- the window and its frames ---- */

static int list_controls(Pane *p);

/*
 * After anything is done to a page: let scripts run, and bring the canvases and
 * the lists of controls up to date with what they did, which can be in any frame.
 */
static void finish(void)
{
    static int in;
    Pane *p;

    if (in || !panes) return;		/* called from a dialog */
    in = 1;
    host_settle(panes->cx);
    fetch_prune();
    host_settle(panes->cx);
    for (p = panes; p; p = p->next) {
	if (p->cx->doc_id != p->drawn_doc || p->canvas.w != pane_width(p) ||
	    p->canvas.h != pane_height(p)) {
	    p->drawn_doc = p->cx->doc_id;
	    host_draw(p);
	} else draw_update(p->cx);
	if (list_controls(p)) p->control_version++;
    }
    in = 0;
}

/*
 * width and height are what a page has, beside a scroll bar as wide as `bar'.
 * Returns 0, with a message on stderr, if the page cannot be drawn.  The window
 * itself is then the frame chosen.
 */
int web_open(const char *address, const char *html, int len, int width, int height, int bar)
{
    if (width < 1 || height < 1 || width + bar > MAX_SIDE || height > MAX_SIDE) {
	fprintf(stderr, "the window cannot be %dx%d\n", width, height);
	return 0;
    }
    host_bar = bar;
    host_width = width + bar;
    host_height = height;
    if (!host_load_html(address, charset, html, len)) return 0;
    page = panes;
    finish();
    return page->canvas.px != NULL;
}

/* 0 if that frame is no longer there; do not make other calls about it then. */
int web_frame(int id)
{
    Pane *p;

    for (p = panes; p && p->id != id; p = p->next) ;
    if (p) page = p;
    return p != NULL;
}

/* How many frames there are, the window itself included, and then 13 numbers for each. */
const int32 *web_frames(void)
{
    static int32 *list;
    int32 *to;
    int n = 0;
    Pane *p;

    for (p = panes; p; p = p->next) n++;
    if ((to = realloc(list, (1 + 13 * n) * sizeof *to)) == NULL) { fprintf(stderr, "out of memory\n"); exit(1); }
    list = to;
    *to++ = n;
    for (p = panes; p; p = p->next) {
	*to++ = p->id;
	*to++ = p->cx->grid_parent ? PANE(p->cx->grid_parent)->id : 0;
	*to++ = p->index;
	*to++ = p->x; *to++ = p->y; *to++ = p->w; *to++ = p->h;
	*to++ = pane_bars(p);
	*to++ = p->border;
	*to++ = p->documents;		/* another number is another document */
	*to++ = p->resized;		/* its page has to be loaded again to fit */
	*to++ = pane_is_frameset(p);
	*to++ = p->charset->id;
    }
    return list;
}

const char *web_first(void) { return page->first ? page->first : ""; }	/* in its <FRAME> tag */
const char *web_frame_name(void) { return page->cx->name ? page->cx->name : ""; }

/*
 * Put a page into the frame, instead of the one there.  file is the web_fetch that
 * this answers, or 0; the result is 0 if nobody wants that any more.
 */
int web_load(int file, const char *address, const char *html, int len)
{
    if (file && !fetch_done(file)) return 0;
    page->resized = 0;
    host_show(page->cx, address, charset, html, len);
    finish();
    return 1;
}

/* What scripts wrote, if that is the document there, or NULL; it has no 0 at its end. */
const char *web_written(void) { return page->written; }
int web_written_size(void) { return page->written_len; }

/*
 * What time it is.  Until this call only timers due at once run, so files that
 * are there already can be handed over first and always give the same page.
 */
void web_go_live(void) { host_go_live(); }

/* The character that each byte stands for, 256 of them, in the next page to be opened
   or loaded.  Returns the number that web_frames gives for it. */
int web_charset(const unsigned short *unicode) { return (charset = host_charset(unicode))->id; }

/* ---- files that pages are made of, in any frame ---- */

static Fetch *wanted_file;

/*
 * The number of a file to fetch, or 0 if there are no more to ask for.  Until the
 * next call the functions after this describe it.  Answer with web_arrived, or for
 * FETCH_FRAME with web_load.
 */
int web_fetch(void)
{
    for (wanted_file = fetches; wanted_file; wanted_file = wanted_file->next)
	if (!wanted_file->asked) {
	    wanted_file->asked = 1;
	    return wanted_file->id;
	}
    return 0;
}
const char *web_fetch_address(void) { return wanted_file->url->address; }
const char *web_fetch_referer(void) { return wanted_file->url->referer ? wanted_file->url->referer : ""; }
int web_fetch_kind(void) { return wanted_file->kind; }		/* FETCH_... */
int web_fetch_frame(void) { return PANE(fetch_context(wanted_file))->id; }	/* who wants it */

/* Whether a file is still wanted. */
int web_awaits(int id)
{
    Fetch *f;

    for (f = fetches; f && f->id != id; f = f->next) ;
    return f != NULL;
}

/*
 * status is HTTP's, or 0 if there was no answer.  Call web_timers after one or
 * more of these, to see what the page makes of them.
 */
void web_arrived(int id, int status, const char *type, const uint8 *bytes, int len)
{ fetch_arrived(id, status, type, bytes, len); }

/* Run the timers that are due, in all frames.  Returns how long until the next, in ms, or -1. */
int web_timers(void)
{
    finish();
    return host_next_timer();
}

/* ---- what scripts did, besides drawing ---- */

const char *web_status(void) { return host_status(panes->cx); }	/* there is one for all */
/* A different number means that the controls are not the ones they were. */
int web_controls_version(void) { return page->control_version; }

int web_go(void) { int n = host_go; host_go = 0; return n; }	/* in any frame */

/* Where to scroll to, or NULL to stay. */
const int32 *web_scroll_to(void)
{
    static int32 at[2];

    if (!page->scrolled) return NULL;
    page->scrolled = 0;
    at[0] = page->scroll[0]; at[1] = page->scroll[1];
    return at;
}
void web_scrolled(int x, int y) { if (!page->scrolled) { page->scroll[0] = x; page->scroll[1] = y; } }

/* RGBA rows. */
uint8 *web_pixels(void) { return page->canvas.px; }
int web_width(void) { return page->canvas.w; }
int web_height(void) { return page->canvas.h; }
const char *web_title(void) { return page->cx->title ? page->cx->title : ""; }

/* Left, top, right and bottom of what changed since the last call, or NULL. */
const int32 *web_changed(void)
{
    static int32 r[4];
    XP_Rect box;

    if (!draw_changed(page, &box)) return NULL;
    r[0] = box.left; r[1] = box.top; r[2] = box.right; r[3] = box.bottom;
    return r;
}

/* ---- links ---- */

/* type is a CL_EventType: 0 button down, 1 up, 3 moved. */
void web_mouse(int type, int x, int y) { host_mouse(page->cx, type, x, y); finish(); }

/* The link under the mouse: NULL for none, "" for an image that submits a form. */
const char *web_link(void) { return page->link; }

/* An edge between frames that can be dragged is under the mouse, or being dragged: 1 if
   it goes up and down, 2 if across.  Else 0. */
int web_edge(void)
{
    LO_EdgeStruct *e = page->held ? page->held : page->edge;
    return !e ? 0 : e->is_vertical ? 1 : 2;
}

/* Where an address is on this page, or NULL if it is of another page. */
const int32 *web_locate(const char *address)
{
    static int32 at[2];
    URL_Struct *url = NET_CreateURLStruct(address, NET_DONT_RELOAD);
    int here = LO_LocateNamedAnchor(page->cx, url, &at[0], &at[1]);

    NET_FreeURLStruct(url);
    return here ? at : NULL;
}

/* ---- what to load next ---- */

static URL_Struct *request;
static char *body;
static int body_size, request_replaces, request_is_form;

/*
 * Whether a link, form or script asked for a page to go into this frame since the
 * last call.  If so, the functions after this one describe it until the next call.
 */
int web_request(void)
{
    FILE *f;

    if (request) NET_FreeURLStruct(request);
    free(body);
    body = NULL;
    body_size = 0;
    if ((request = page->request) == NULL) return 0;
    page->request = NULL;
    request_replaces = page->request_replaces;
    request_is_form = page->request_is_form;
    if (request->post_data && request->post_data_is_file) {
	if ((f = fopen(request->post_data, "rb")) != NULL) {
	    fseek(f, 0, SEEK_END);
	    body_size = ftell(f);
	    rewind(f);
	    if ((body = malloc(body_size + 1)) == NULL) body_size = 0;
	    else body_size = fread(body, 1, body_size, f);
	    fclose(f);
	}
	remove(request->post_data);
    } else if (request->post_data) {
	body = strdup(request->post_data);
	body_size = strlen(body);
    }
    return 1;
}

const char *web_request_address(void) { return request->address; }
const char *web_request_referer(void) { return request->referer ? request->referer : ""; }
/* The name of another window that it was meant for, or "". */
const char *web_request_target(void) { return request->window_target ? request->window_target : ""; }
const char *web_request_headers(void) { return request->post_headers ? request->post_headers : ""; }
int web_request_replaces(void) { return request_replaces; }
int web_request_is_form(void) { return request_is_form; }
int web_request_method(void) { return request->method; }	/* URL_GET_METHOD is 0, URL_POST_METHOD 1 */
const char *web_request_body(void) { return body; }
int web_request_body_size(void) { return body_size; }

/* ---- form controls, by their order in the document ---- */

static void describe(LO_FormElementStruct *form, const XP_Rect *at, FormInfo *info)
{
    form_describe(form, info);
    info->x = at->left;
    info->y = at->top;
    info->width = at->right - at->left;
    info->height = at->bottom - at->top;
}

/* Whether they are the same but for what a person can change. */
static int same(const FormInfo *a, const FormInfo *b)
{
    FormInfo c = *a;

    c.first = b->first; c.left = b->left; c.on = b->on;
    return !memcmp(&c, b, sizeof c);
}

/* Returns whether there are different ones from last time. */
static int list_controls(Pane *p)
{
    FormInfo *infos = p->infos;			/* how each was when listed */
    int n = draw_controls(p, NULL, 0, NULL), i, differ = n != p->control_count;
    LO_FormElementStruct **list = calloc(n + 1, sizeof *list);
    XP_Rect *places = calloc(n + 1, sizeof *places);
    FormInfo *now = calloc(n + 1, sizeof *now);

    if (!list || !places || !now) { fprintf(stderr, "out of memory\n"); exit(1); }
    draw_controls(p, list, n, places);
    for (i = 0; i < n; i++) {
	describe(list[i], &places[i], &now[i]);
	if (!differ) differ = list[i] != p->controls[i] || !same(&now[i], &infos[i]);
    }
    free(places); free(p->controls); free(infos);
    p->controls = list;
    p->infos = now;
    p->control_count = n;
    return differ;
}

int web_controls(void) { return page->control_count; }

static LO_FormElementStruct *control(int i)
{
    if (i >= 0 && i < page->control_count) return page->controls[i];
    fprintf(stderr, "there is no control %d\n", i);
    exit(1);
}

const FormInfo *web_control(int i)
{
    static FormInfo info;
    LO_FormElementStruct *form = control(i);
    FormInfo *infos = page->infos;
    XP_Rect at;

    at.left = infos[i].x; at.top = infos[i].y;
    at.right = at.left + infos[i].width; at.bottom = at.top + infos[i].height;
    describe(form, &at, &info);
    return &info;
}

const char *web_name(int i)
{
    PA_Block name = control(i)->element_data->ele_minimal.name;
    return name ? (const char *)name : "";
}
const char *web_text(int i) { return form_text(control(i)); }

static int option_on;
const char *web_option(int i, int option) { return form_option(control(i), option, &option_on); }
int web_option_on(void) { return option_on; }		/* the one web_option last gave */

/* Which control a script wants the keyboard in, once, or -1.  web_wants says what for. */
static int wants;
int web_wanted(void)
{
    LO_FormElementStruct *form = form_wanted;
    int i;

    if (!form || form_wanted_in != page->cx) return -1;
    form_wanted = NULL;
    wants = form_wants;
    for (i = 0; i < page->control_count; i++) if (page->controls[i] == form) return i;
    return -1;
}
int web_wants(void) { return wants; }		/* FORM_FOCUS, FORM_BLUR or FORM_SELECT */

void web_type(int i, const char *text) { form_type(control(i), text); }
void web_choose(int i, int option, int on) { form_choose(control(i), option, on); }
void web_toggle(int i, int on) { form_toggle(page->cx, control(i), on); }
void web_scroll(int i, int first, int left) { form_scroll(control(i), first, left); }
void web_press(int i, int on) { form_press(control(i), on); }
/* What has been filled in so far is not for onChange to hear of. */
void web_filled(void) { int i; for (i = 0; i < page->control_count; i++) forget_change(page->controls[i]); }
/* These tell scripts; those above do not. */
void web_chosen(int i) { form_chosen(page->cx, control(i)); finish(); }
void web_click(int i) { form_click(page->cx, control(i)); finish(); }
void web_submit(int i)
{
    form_commit(page->cx, control(i));
    event_submit(page->cx, control(i));
    finish();
}
void web_focus(int i) { form_event(page->cx, control(i), EVENT_FOCUS); finish(); }
void web_blur(int i)
{
    form_commit(page->cx, control(i));
    form_event(page->cx, control(i), EVENT_BLUR);
    finish();
}
void web_select(int i) { form_event(page->cx, control(i), EVENT_SELECT); finish(); }

/* i is -1 for a key pressed outside the controls.  0 if a script refuses it. */
int web_key(int i, int type, int which, int modifiers)
{
    static const int32 types[] = { EVENT_KEYDOWN, EVENT_KEYPRESS, EVENT_KEYUP };
    int allowed = form_key(page->cx, i < 0 ? NULL : control(i), types[type], which, modifiers);

    finish();
    return allowed;
}
