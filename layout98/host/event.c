/*
 * The mouse, links and submitted forms, following fe_anchor_of_action,
 * fe_url_of_xref, fe_HandleHREF and the link actions in ns/cmd/xfe/lay.c, and
 * the submit callbacks in ns/cmd/xfe/forms.c.
 *
 * A mouse event goes to the compositor, which picks the layer under it and
 * calls layout, which offers it to scripts and passes it to
 * FE_HandleLayerEvent.  What comes out is host_link, the address under the
 * mouse, and host_request, the page to load next.
 *
 * ET_SendEvent only posts an event.  The function given to it hears what the
 * script said when script_run is next called, and by then the document may be
 * another: the status is then EVENT_PANIC and the element is gone.
 */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "net.h"
#include "layers.h"
#include "layout.h"
#include "libevent.h"
#include "host.h"

const char *host_link;
URL_Struct *host_request;
int host_request_is_form, host_request_replaces;
int host_go;
int host_scroll[2], host_scrolled;

/* The link under the mouse, as of the last move. */
typedef struct { LO_AnchorData *anchor; int32 x, y, docx, docy, layer; } Spot;
static Spot over, was_over;

static int32 seen_doc;		/* the document that these are about */
static LO_Element *armed;	/* the link the button went down on */
static int lit;			/* and whether it shows its active colour */

int FE_GetURL(MWContext *cx, URL_Struct *url)
{
    int replace = 0;

    if (NET_URL_Type(url->address) == MOCHA_TYPE_URL) {
	script_url(cx, url);
	NET_FreeURLStruct(url);
	return 0;
    }
    if (cx->hist.cur_doc_ptr->replace) {	/* location.replace */
	cx->hist.cur_doc_ptr->replace = FALSE;
	replace = 1;
    } else if (url->history_num) {		/* another place in the browser's history */
	host_go = url->history_num;
	NET_FreeURLStruct(url);
	return 0;
    }
    if (host_request) NET_FreeURLStruct(host_request);
    host_request = url;
    host_request_is_form = 0;
    host_request_replaces = replace;
    return 0;
}

/* ---- <META HTTP-EQUIV=Refresh CONTENT="seconds; URL=address"> ---- */

static MWContext *refresh_page;

static void refresh(void *data)
{
    URL_Struct *url = NET_CreateURLStruct(data, NET_NORMAL_RELOAD);

    free(data);
    FE_GetURL(refresh_page, url);
    if (host_request == url) host_request_replaces = 1;	/* or Back would lead here again */
}

/* Only from <META>: HTTP's own headers do not come this far. */
Bool NET_ParseMimeHeader(FO_Present_Types format, MWContext *cx, URL_Struct *url, char *name,
    char *value, XP_Bool is_http)
{
    lo_TopState *top = lo_FetchTopState(cx->doc_id);
    char *to, *address;
    int seconds;

    if (strcasecomp(name, "refresh:")) return FALSE;
    seconds = atoi(value);
    if (seconds < 0) seconds = 0;
    if (seconds > 86400) seconds = 86400;
    to = value + strcspn(value, ";,");
    if (*to) to++;
    while (isspace((unsigned char)*to)) to++;
    if (!strncasecomp(to, "url", 3)) {
	to += 3;
	while (isspace((unsigned char)*to) || *to == '=') to++;
    }
    if (*to == '"' || *to == '\'') { to++; to[strcspn(to, "\"'")] = 0; }
    address = *to ? NET_MakeAbsoluteURL(top ? top->base_url : NULL, to) : NULL;
    if (!address) address = strdup(cx->hist.cur_doc_ptr->address);
    if (NET_URL_Type(address) == MOCHA_TYPE_URL) { free(address); return FALSE; }
    refresh_page = cx;
    FE_SetTimeout(refresh, address, seconds * 1000);
    return TRUE;
}

/*
 * The link at a point of an element: its anchor, or NULL.  Netscape loaded an
 * image that was still an icon when its icon was clicked; here the icon follows
 * its link too.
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

void event_send_form(MWContext *cx, LO_FormElementStruct *form) { send_form(cx, LO_SubmitForm(cx, form)); }

typedef struct { int32 x, y; } Point;

static void submit_image(MWContext *cx, LO_Element *e, int32 type, void *data, ETEventStatus status)
{
    Point *at = data;

    if (status == EVENT_OK) send_form(cx, LO_SubmitImageForm(cx, &e->lo_image, at->x, at->y));
    XP_FREE(at);
}

static void submit(MWContext *cx, LO_Element *e, int32 type, void *data, ETEventStatus status)
{
    if (status == EVENT_OK) event_send_form(cx, &e->lo_form);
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

/* A stand-in for the link's text, which is all that scripts look at. */
static LO_Element *element_for(LO_AnchorData *anchor)
{
    LO_Element *e = XP_NEW_ZAP(LO_Element);

    e->lo_text.type = LO_TEXT;
    e->lo_text.anchor_href = anchor;
    e->lo_text.text = anchor->anchor;
    e->lo_text.text_len = anchor->anchor ? strlen((char *)anchor->anchor) : 0;
    return e;
}

/* A script may have changed the address by now. */
static void follow(MWContext *cx, LO_Element *e, int32 type, void *data, ETEventStatus status)
{
    Point *ismap = data;
    LO_AnchorData *anchor = e->lo_text.anchor_href;
    URL_Struct *url;

    if (status == EVENT_OK && anchor->anchor) {
	url = NET_CreateURLStruct((char *)anchor->anchor, NET_DONT_RELOAD);
	if (anchor->target) url->window_target = XP_STRDUP((char *)anchor->target);
	if (ismap) NET_AddCoordinatesToURLStruct(url, ismap->x, ismap->y);
	FE_GetURL(cx, url);
    }
    XP_FREEIF(ismap);
    XP_FREE(e);
}

static void click(MWContext *cx, LO_Element *e, LO_AnchorData *anchor, const Spot *p)
{
    LO_ImageStruct *image = &e->lo_image;
    Point *at = NULL;
    JSEvent *event;

    if (e->type == LO_IMAGE) {
	at = XP_NEW_ZAP(Point);
	at->x = p->x - image->x - image->x_offset - image->border_width;
	at->y = p->y - image->y - image->y_offset - image->border_width;
	if (at->x < 0) at->x = 0;
	if (at->y < 0) at->y = 0;
	if (is_form_image(e)) {
	    offer_submit(cx, e, submit_image, at);
	    return;
	}
	if (image->image_attr->usemap_name || !(image->image_attr->attrmask & LO_ATTR_ISMAP))
	    XP_FREEIF(at);
    }
    event = XP_NEW_ZAP(JSEvent);
    event->type = EVENT_CLICK;
    event->which = 1;
    event->x = p->x; event->y = p->y;
    event->docx = p->docx; event->docy = p->docy;
    event->layer_id = p->layer;
    ET_SendEvent(cx, element_for(anchor), event, follow, at);
}

/* A script clicks a link. */
void event_click(MWContext *cx, LO_Element *e)
{
    Spot p;

    memset(&p, 0, sizeof p);
    p.anchor = e->type == LO_TEXT ? e->lo_text.anchor_href :
	       e->type == LO_IMAGE ? e->lo_image.anchor_href : NULL;
    if (p.anchor) click(cx, e, p.anchor, &p);
}

/* Unless its script set the status line and said so, show the link's address. */
static void crossed(MWContext *cx, LO_Element *e, int32 type, void *data, ETEventStatus status)
{
    if (status == EVENT_CANCEL && type == EVENT_MOUSEOVER)
	FE_Progress(cx, (char *)e->lo_text.anchor_href->anchor);
    XP_FREE(e);
}

static void cross(MWContext *cx, int32 type, const Spot *p)
{
    JSEvent *event = XP_NEW_ZAP(JSEvent);

    event->type = type;
    event->x = p->x; event->y = p->y;
    event->docx = p->docx; event->docy = p->docy;
    event->layer_id = p->layer;
    ET_SendEvent(cx, element_for(p->anchor), event, crossed, NULL);
}

void FE_ScrollDocTo(MWContext *cx, int where, int32 x, int32 y)
{
    host_scroll[0] = x; host_scroll[1] = y;
    host_scrolled = 1;
}
void FE_ScrollDocBy(MWContext *cx, int where, int32 x, int32 y)
{ FE_ScrollDocTo(cx, where, host_scroll[0] + x, host_scroll[1] + y); }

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
    over.anchor = anchor;
    over.x = event->x; over.y = event->y;
    over.docx = event->x + CL_GetLayerXOrigin(layer);
    over.docy = event->y + CL_GetLayerYOrigin(layer);
    over.layer = LO_GetIdFromLayer(cx, layer);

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
	if (link && e == was) click(cx, e, anchor, &over);
	break;
      default:
	break;
    }
    return PR_TRUE;
}

/* Forget what belonged to a document that a script has replaced. */
static void check_doc(MWContext *cx)
{
    if (seen_doc == XP_DOCID(cx)) return;
    seen_doc = XP_DOCID(cx);
    armed = NULL;
    lit = 0;
    host_link = NULL;
    memset(&over, 0, sizeof over);
    memset(&was_over, 0, sizeof was_over);
}

void host_mouse(MWContext *cx, int type, int x, int y)
{
    CL_Event event;
    int found;

    check_doc(cx);
    memset(&event, 0, sizeof event);
    event.type = type;
    event.x = x;
    event.y = y;
    event.which = type == CL_EVENT_MOUSE_MOVE ? 0 : 1;
    if (type == CL_EVENT_MOUSE_MOVE) {
	host_link = NULL;
	over.anchor = NULL;
    }
    found = CL_DispatchEvent(cx->compositor, &event);
    script_run();
    check_doc(cx);
    if ((!found || type == CL_EVENT_MOUSE_BUTTON_UP) && armed) { highlight(cx, 0); armed = NULL; }

    if (type != CL_EVENT_MOUSE_MOVE || over.anchor == was_over.anchor) return;
    if (was_over.anchor) {
	cross(cx, EVENT_MOUSEOUT, &was_over);
	FE_Progress(cx, "");
    }
    was_over = over;
    if (over.anchor) cross(cx, EVENT_MOUSEOVER, &over);
    script_run();
    check_doc(cx);
}
