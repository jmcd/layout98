/*
 * The WebAssembly module's entry points, called by web/engine.js.  A module
 * instance holds one page for as long as it is open; the next page gets another
 * instance.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "net.h"
#include "layout.h"
#include "libevent.h"
#include "host.h"

static MWContext *page;

/*
 * After anything is done to the page: let scripts run, and bring the canvas and
 * the list of controls up to date with what they did.
 */
static int32 drawn_doc;
static int control_version;

static int list_controls(void);

static void finish(void)
{
    static int in;

    if (in || !page) return;		/* called from a dialog */
    in = 1;
    host_settle(page);
    if (page->doc_id != drawn_doc || canvas.w != host_canvas_width() ||
	canvas.h != host_canvas_height()) {
	drawn_doc = page->doc_id;
	host_draw(page);
    } else draw_update(page);
    if (list_controls()) control_version++;
    in = 0;
}

/* 0, with a message on stderr, if the page cannot be drawn. */
int web_open(const char *address, const char *html, int len, int width, int height)
{
    if (width < 1 || height < 1 || width > MAX_SIDE || height > MAX_SIDE) {
	fprintf(stderr, "the window cannot be %dx%d\n", width, height);
	return 0;
    }
    host_width = width;
    host_height = height;
    page = host_load_html(address, html, len);
    if (!page || !host_draw(page)) return 0;
    drawn_doc = page->doc_id;
    list_controls();
    return 1;
}

/*
 * What time it is.  Until this call only timers due at once run, so files that
 * are there already can be handed over first and always give the same page.
 */
void web_go_live(void) { host_go_live(); }

/* The character that each byte stands for: 256 of them.  Call it before web_open. */
void web_charset(const unsigned short *unicode) { memcpy(host_unicode, unicode, sizeof host_unicode); }

/* ---- files that the page is made of ---- */

static Fetch *wanted_file;

/*
 * The number of a file to fetch, or 0 if there are no more to ask for.  Until the
 * next call the functions after this describe it.  Answer with web_arrived.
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

/* How many files the page still waits for. */
int web_loading(void)
{
    int n = 0;
    Fetch *f;

    for (f = fetches; f; f = f->next) n++;
    return n;
}

/*
 * status is HTTP's, or 0 if there was no answer.  Call web_timers after one or
 * more of these, to see what the page makes of them.
 */
void web_arrived(int id, int status, const char *type, const uint8 *bytes, int len)
{ fetch_arrived(id, status, type, bytes, len); }

/* Run the timers that are due.  Returns how long until the next, in ms, or -1. */
int web_timers(void)
{
    finish();
    return host_next_timer();
}

/* ---- what scripts did, besides drawing ---- */

const char *web_status(void) { return host_status(page); }
/* A different number means that the controls are not the ones they were. */
int web_controls_version(void) { return control_version; }

int web_go(void) { int n = host_go; host_go = 0; return n; }

/* Where to scroll to, or NULL to stay. */
const int32 *web_scroll_to(void)
{
    static int32 at[2];

    if (!host_scrolled) return NULL;
    host_scrolled = 0;
    at[0] = host_scroll[0]; at[1] = host_scroll[1];
    return at;
}
void web_scrolled(int x, int y) { if (!host_scrolled) { host_scroll[0] = x; host_scroll[1] = y; } }

/* RGBA rows. */
uint8 *web_pixels(void) { return canvas.px; }
int web_width(void) { return canvas.w; }
int web_height(void) { return canvas.h; }
const char *web_title(void) { return page->title ? page->title : ""; }

/* Left, top, right and bottom of what changed since the last call, or NULL. */
const int32 *web_changed(void)
{
    static int32 r[4];
    XP_Rect box;

    if (!draw_changed(&box)) return NULL;
    r[0] = box.left; r[1] = box.top; r[2] = box.right; r[3] = box.bottom;
    return r;
}

/* ---- links ---- */

/* type is a CL_EventType: 0 button down, 1 up, 3 moved. */
void web_mouse(int type, int x, int y) { host_mouse(page, type, x, y); finish(); }

/* The link under the mouse: NULL for none, "" for an image that submits a form. */
const char *web_link(void) { return host_link; }

/* Where an address is on this page, or NULL if it is of another page. */
const int32 *web_locate(const char *address)
{
    static int32 at[2];
    URL_Struct *url = NET_CreateURLStruct(address, NET_DONT_RELOAD);
    int here = LO_LocateNamedAnchor(page, url, &at[0], &at[1]);

    NET_FreeURLStruct(url);
    return here ? at : NULL;
}

/* ---- what to load next ---- */

static URL_Struct *request;
static char *body;
static int body_size;

/*
 * Whether a link or form asked for a page since the last call.  If so, the
 * functions after this one describe it until the next call.
 */
int web_request(void)
{
    FILE *f;

    if (request) NET_FreeURLStruct(request);
    free(body);
    body = NULL;
    body_size = 0;
    if ((request = host_request) == NULL) return 0;
    host_request = NULL;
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
const char *web_request_target(void) { return request->window_target ? request->window_target : ""; }
const char *web_request_headers(void) { return request->post_headers ? request->post_headers : ""; }
int web_request_replaces(void) { return host_request_replaces; }
int web_request_is_form(void) { return host_request_is_form; }
int web_request_method(void) { return request->method; }	/* URL_GET_METHOD is 0, URL_POST_METHOD 1 */
const char *web_request_body(void) { return body; }
int web_request_body_size(void) { return body_size; }

/* ---- form controls, by their order in the document ---- */

static LO_FormElementStruct **controls;
static FormInfo *infos;			/* how each was when listed */
static int control_count;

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
static int list_controls(void)
{
    int n = draw_controls(NULL, 0, NULL), i, differ = n != control_count;
    LO_FormElementStruct **list = calloc(n + 1, sizeof *list);
    XP_Rect *places = calloc(n + 1, sizeof *places);
    FormInfo *now = calloc(n + 1, sizeof *now);

    if (!list || !places || !now) { fprintf(stderr, "out of memory\n"); exit(1); }
    draw_controls(list, n, places);
    for (i = 0; i < n; i++) {
	describe(list[i], &places[i], &now[i]);
	if (!differ) differ = list[i] != controls[i] || !same(&now[i], &infos[i]);
    }
    free(places); free(controls); free(infos);
    controls = list;
    infos = now;
    control_count = n;
    return differ;
}

int web_controls(void) { return control_count; }

static LO_FormElementStruct *control(int i)
{
    if (i >= 0 && i < control_count) return controls[i];
    fprintf(stderr, "there is no control %d\n", i);
    exit(1);
}

const FormInfo *web_control(int i)
{
    static FormInfo info;
    LO_FormElementStruct *form = control(i);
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

    form_wanted = NULL;
    wants = form_wants;
    for (i = 0; form && i < control_count; i++) if (controls[i] == form) return i;
    return -1;
}
int web_wants(void) { return wants; }		/* FORM_FOCUS, FORM_BLUR or FORM_SELECT */

void web_type(int i, const char *text) { form_type(control(i), text); }
void web_choose(int i, int option, int on) { form_choose(control(i), option, on); }
void web_toggle(int i, int on) { form_toggle(page, control(i), on); }
void web_scroll(int i, int first, int left) { form_scroll(control(i), first, left); }
void web_press(int i, int on) { form_press(control(i), on); }
/* What has been filled in so far is not for onChange to hear of. */
void web_filled(void) { int i; for (i = 0; i < control_count; i++) forget_change(controls[i]); }
/* These tell scripts; those above do not. */
void web_chosen(int i) { form_chosen(page, control(i)); finish(); }
void web_click(int i) { form_click(page, control(i)); finish(); }
void web_submit(int i)
{
    form_commit(page, control(i));
    event_submit(page, control(i));
    finish();
}
void web_focus(int i) { form_event(page, control(i), EVENT_FOCUS); finish(); }
void web_blur(int i)
{
    form_commit(page, control(i));
    form_event(page, control(i), EVENT_BLUR);
    finish();
}
void web_select(int i) { form_event(page, control(i), EVENT_SELECT); finish(); }

/* i is -1 for a key pressed outside the controls.  0 if a script refuses it. */
int web_key(int i, int type, int which, int modifiers)
{
    static const int32 types[] = { EVENT_KEYDOWN, EVENT_KEYPRESS, EVENT_KEYUP };
    int allowed = form_key(page, i < 0 ? NULL : control(i), types[type], which, modifiers);

    finish();
    return allowed;
}
