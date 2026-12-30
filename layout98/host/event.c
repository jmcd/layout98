/*
 * The mouse, links and submitted forms, following fe_anchor_of_action,
 * fe_url_of_xref, fe_HandleHREF and the link actions in ns/cmd/xfe/lay.c, and
 * the submit callbacks in ns/cmd/xfe/forms.c.
 *
 * A mouse event goes to the compositor, which picks the layer under it and
 * calls layout, which offers it to scripts and passes it to
 * FE_HandleLayerEvent.  What comes out is host_link, the address under the
 * mouse, and host_request, the page to load next.
 */
#include <string.h>
#include "xp.h"
#include "net.h"
#include "layers.h"
#include "layout.h"
#include "libevent.h"
#include "host.h"

const char *host_link;
URL_Struct *host_request;
int host_request_is_form;

static LO_Element *armed;	/* the link the button went down on */
static int lit;			/* and whether it shows its active colour */

int FE_GetURL(MWContext *cx, URL_Struct *url)
{
    if (host_request) NET_FreeURLStruct(host_request);
    host_request = url;
    host_request_is_form = 0;
    return 0;
}

/*
 * The link at a point of an element: its anchor, or NULL.  Netscape loaded an
 * image that was still an icon when its icon was clicked; as images cannot be
 * loaded here, the icon follows its link too.
 */
static LO_AnchorData *anchor_of(MWContext *cx, LO_Element *e, int32 x, int32 y)
{
    LO_ImageStruct *image = &e->lo_image;

    if (e->type == LO_TEXT) return e->lo_text.anchor_href;
    if (e->type != LO_IMAGE) return NULL;
    if (image->image_attr->usemap_name)
	return LO_MapXYToAreaAnchor(cx, image, x - image->x - image->x_offset - image->border_width,
				    y - image->y - image->y_offset - image->border_width);
    return image->anchor_href;
}

static int is_form_image(LO_Element *e)
{
    return e->type == LO_IMAGE && (e->lo_image.image_attr->attrmask & LO_ATTR_ISFORM);
}

static void highlight(MWContext *cx, int on)
{
    if (armed && lit != on) LO_HighlightAnchor(cx, armed, on);
    lit = on;
}

static void send_form(MWContext *cx, LO_FormSubmitData *data)
{
    URL_Struct *url;

    if (!data) return;
    url = NET_CreateURLStruct((char *)data->action, NET_DONT_RELOAD);
    if (NET_AddLOSubmitDataToURLStruct(data, url)) {
	FE_GetURL(cx, url);
	host_request_is_form = 1;
    } else NET_FreeURLStruct(url);
    LO_FreeSubmitData(data);
}

typedef struct { int32 x, y; } Point;

static void submit_image(MWContext *cx, LO_Element *e, int32 type, void *data, ETEventStatus status)
{
    Point *at = data;

    if (status == EVENT_OK) send_form(cx, LO_SubmitImageForm(cx, &e->lo_image, at->x, at->y));
    XP_FREE(at);
}

static void submit(MWContext *cx, LO_Element *e, int32 type, void *data, ETEventStatus status)
{
    if (status == EVENT_OK) send_form(cx, LO_SubmitForm(cx, &e->lo_form));
}

static void offer_submit(MWContext *cx, LO_Element *e, ETClosureFunc fn, void *data)
{
    JSEvent *event = XP_NEW_ZAP(JSEvent);

    event->type = EVENT_SUBMIT;
    ET_SendEvent(cx, e, event, fn, data);
}

/* A submit button was pressed, or Return in a form's only text field. */
void event_submit(MWContext *cx, LO_FormElementStruct *form)
{
    offer_submit(cx, (LO_Element *)form, submit, NULL);
}

static void follow(MWContext *cx, LO_Element *e, LO_AnchorData *anchor, int32 x, int32 y)
{
    LO_ImageStruct *image = &e->lo_image;
    URL_Struct *url;

    if (e->type == LO_IMAGE) {
	x -= image->x + image->x_offset + image->border_width;
	y -= image->y + image->y_offset + image->border_width;
	if (x < 0) x = 0;
	if (y < 0) y = 0;
    }
    if (is_form_image(e)) {
	Point *at = XP_NEW_ZAP(Point);
	at->x = x; at->y = y;
	offer_submit(cx, e, submit_image, at);
	return;
    }
    url = NET_CreateURLStruct((char *)anchor->anchor, NET_DONT_RELOAD);
    if (anchor->target) url->window_target = XP_STRDUP((char *)anchor->target);
    if (e->type == LO_IMAGE && !image->image_attr->usemap_name &&
	(image->image_attr->attrmask & LO_ATTR_ISMAP))
	NET_AddCoordinatesToURLStruct(url, x, y);
    FE_GetURL(cx, url);
}

/* The point is in the layer's own coordinates. */
PRBool FE_HandleLayerEvent(MWContext *cx, CL_Layer *layer, CL_Event *event)
{
    LO_Element *e, *was;
    LO_AnchorData *anchor = NULL;
    int link = 0;

    if (!CL_IS_MOUSE_EVENT(event)) return PR_FALSE;
    if ((e = LO_XYToElement(cx, event->x, event->y, layer)) != NULL) {
	anchor = anchor_of(cx, e, event->x, event->y);
	if (anchor && !anchor->anchor) anchor = NULL;	/* <A NAME> */
	link = anchor || is_form_image(e);
    }
    host_link = !link ? NULL : anchor ? (char *)anchor->anchor : "";

    switch (event->type) {
      case CL_EVENT_MOUSE_BUTTON_DOWN:
	highlight(cx, 0);
	armed = link ? e : NULL;
	highlight(cx, link);
	break;
      case CL_EVENT_MOUSE_MOVE:
	if (armed) highlight(cx, e == armed);
	break;
      case CL_EVENT_MOUSE_BUTTON_UP:
	was = armed;
	highlight(cx, 0);
	armed = NULL;
	if (link && e == was) follow(cx, e, anchor, event->x, event->y);
	break;
      default:
	break;
    }
    return PR_TRUE;
}

void host_mouse(MWContext *cx, int type, int x, int y)
{
    CL_Event event;

    memset(&event, 0, sizeof event);
    event.type = type;
    event.x = x;
    event.y = y;
    event.which = type == CL_EVENT_MOUSE_MOVE ? 0 : 1;
    host_link = NULL;
    if (!CL_DispatchEvent(cx->compositor, &event) || type == CL_EVENT_MOUSE_BUTTON_UP)
	if (armed) { highlight(cx, 0); armed = NULL; }
}
