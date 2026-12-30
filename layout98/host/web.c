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
#include "host.h"

static MWContext *page;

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
    return page && host_draw(page);
}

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
void web_mouse(int type, int x, int y) { host_mouse(page, type, x, y); }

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
int web_request_is_form(void) { return host_request_is_form; }
int web_request_method(void) { return request->method; }	/* URL_GET_METHOD is 0, URL_POST_METHOD 1 */
const char *web_request_body(void) { return body; }
int web_request_body_size(void) { return body_size; }

/* ---- form controls, by their order in the document ---- */

static LO_FormElementStruct **controls;
static XP_Rect *places;
static int control_count;

int web_controls(void)
{
    int n = draw_controls(NULL, 0, NULL);

    free(controls);
    free(places);
    controls = malloc((n + 1) * sizeof *controls);
    places = malloc((n + 1) * sizeof *places);
    control_count = controls && places ? draw_controls(controls, n, places) : 0;
    return control_count;
}

static LO_FormElementStruct *control(int i)
{
    if (i >= 0 && i < control_count) return controls[i];
    fprintf(stderr, "there is no control %d\n", i);
    exit(1);
}

const FormInfo *web_control(int i)
{
    static FormInfo info;

    form_describe(control(i), &info);
    info.x = places[i].left;
    info.y = places[i].top;
    info.width = places[i].right - places[i].left;
    info.height = places[i].bottom - places[i].top;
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

void web_type(int i, const char *text) { form_type(control(i), text); }
void web_choose(int i, int option, int on) { form_choose(control(i), option, on); }
void web_toggle(int i, int on) { form_toggle(page, control(i), on); }
void web_scroll(int i, int first, int left) { form_scroll(control(i), first, left); }
void web_press(int i, int on) { form_press(control(i), on); }
void web_click(int i) { form_click(page, control(i)); }
void web_submit(int i) { event_submit(page, control(i)); }
