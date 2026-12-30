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
 * The mouse, links and submitted forms, following fe_anchor_of_action,
 * fe_url_of_xref, fe_HandleHREF and the link actions in ns/cmd/xfe/lay.c, and
 * the submit callbacks in ns/cmd/xfe/forms.c.
 *
 * A mouse event goes to the compositor, which picks the layer under it and
 * calls layout, which offers it to scripts and passes it to
 * FE_HandleLayerEvent.  What comes out is the address under the mouse and the page
 * to load next, in the Pane of the frame that is to have it.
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

int host_go;

/*
 * Netscape's rules for which frame a page goes into, looked up when it is asked
 * for.  There are no other windows, so for a target that is not there it is the
 * whole window, and window_target says what its name was.  NULL if there is
 * nothing to load.
 */
static Pane *go_to(MWContext *cx, URL_Struct *url)
{
    MWContext *to = cx;
    Pane *p;
    int replace = 0;

    if (PANE(cx)->dead) { NET_FreeURLStruct(url); return NULL; }
    if (!url->referer) url->referer = strdup(cx->hist.cur_doc_ptr->address);
    if (url->window_target && *url->window_target) {
	to = XP_FindNamedContextInList(cx, url->window_target);
	if (to) { free(url->window_target); url->window_target = NULL; }
	else to = XP_GetNonGridContext(cx);
    }
    if (NET_URL_Type(url->address) == MOCHA_TYPE_URL) {
	script_url(cx, url, url->window_target ? cx : to);
	NET_FreeURLStruct(url);
	return NULL;
    }
    if (to->hist.cur_doc_ptr->replace) {	/* location.replace */
	to->hist.cur_doc_ptr->replace = FALSE;
	replace = 1;
    } else if (url->history_num) {		/* another place in the browser's history */
	host_go = url->history_num;
	NET_FreeURLStruct(url);
	return NULL;
    }
    p = PANE(to);
    if (p->request) NET_FreeURLStruct(p->request);
    p->request = url;
    p->request_is_form = 0;
    p->request_replaces = replace;
    return p;
}

int FE_GetURL(MWContext *cx, URL_Struct *url) { go_to(cx, url); return 0; }

/* ---- <META HTTP-EQUIV=Refresh CONTENT="seconds; URL=address"> ---- */

static void refresh(void *data)
{
    Pane *p = data, *to;
    char *address = p->refresh_address;

    p->refresh_timer = NULL;
    p->refresh_address = NULL;
    to = go_to(p->cx, NET_CreateURLStruct(address, NET_NORMAL_RELOAD));
    if (to) to->request_replaces = 1;	/* or Back would lead here again */
    free(address);
}

void event_forget(MWContext *cx)
{
    Pane *p = PANE(cx);

    if (p->refresh_timer) FE_ClearTimeout(p->refresh_timer);
    free(p->refresh_address);
    p->refresh_timer = NULL;
    p->refresh_address = NULL;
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
    event_forget(cx);
    PANE(cx)->refresh_address = address;
    PANE(cx)->refresh_timer = FE_SetTimeout(refresh, PANE(cx), seconds * 1000);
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
    Pane *p = PANE(cx);

    if (p->armed && p->lit != on) LO_HighlightAnchor(cx, p->armed, on);
    p->lit = on;
}

static void send_form(MWContext *cx, LO_FormSubmitData *data)
{
    URL_Struct *url;
    Pane *to;

    if (!data) return;
    url = NET_CreateURLStruct((char *)data->action, NET_DONT_RELOAD);
    if (NET_AddLOSubmitDataToURLStruct(data, url)) {
	if ((to = go_to(cx, url)) != NULL) to->request_is_form = 1;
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
    Pane *p = PANE(cx);

    p->scroll[0] = x; p->scroll[1] = y;
    p->scrolled = 1;
}
void FE_ScrollDocBy(MWContext *cx, int where, int32 x, int32 y)
{ FE_ScrollDocTo(cx, where, PANE(cx)->scroll[0] + x, PANE(cx)->scroll[1] + y); }

/* The point is in the layer's own coordinates. */
PRBool FE_HandleLayerEvent(MWContext *cx, CL_Layer *layer, CL_Event *event)
{
    Pane *p = PANE(cx);
    Spot *over = &p->over;
    LO_Element *e, *was;
    LO_AnchorData *anchor = NULL;
    int link = 0;

    if (!CL_IS_MOUSE_EVENT(event)) return PR_FALSE;
    if ((e = LO_XYToElement(cx, event->x, event->y, layer)) != NULL) {
	anchor = anchor_of(cx, e, event->x, event->y);
	if (anchor && !anchor->anchor) anchor = NULL;	/* <A NAME> */
	link = anchor || is_form_image(e);
	if (e->type == LO_EDGE && e->lo_edge.movable) p->edge = &e->lo_edge;
    }
    p->link = !link ? NULL : anchor ? (char *)anchor->anchor : "";
    over->anchor = anchor;
    over->x = event->x; over->y = event->y;
    over->docx = event->x + CL_GetLayerXOrigin(layer);
    over->docy = event->y + CL_GetLayerYOrigin(layer);
    over->layer = LO_GetIdFromLayer(cx, layer);

    switch (event->type) {
      case CL_EVENT_MOUSE_BUTTON_DOWN:
	highlight(cx, 0);
	p->armed = link ? e : NULL;
	highlight(cx, link);
	p->held = p->edge;
	break;
      case CL_EVENT_MOUSE_MOVE:
	if (p->armed) highlight(cx, e == p->armed);
	break;
      case CL_EVENT_MOUSE_BUTTON_UP:
	was = p->armed;
	highlight(cx, 0);
	p->armed = NULL;
	if (link && e == was) click(cx, e, anchor, over);
	break;
      default:
	break;
    }
    return PR_TRUE;
}

/* Forget what belonged to a document that a script has replaced. */
static void check_doc(MWContext *cx)
{
    Pane *p = PANE(cx);

    if (p->seen_doc == XP_DOCID(cx)) return;
    p->seen_doc = XP_DOCID(cx);
    p->armed = NULL;
    p->lit = 0;
    p->link = NULL;
    memset(&p->over, 0, sizeof p->over);
    memset(&p->was_over, 0, sizeof p->was_over);
}

/* An edge between frames is let go of: fe_sash_cb in lay.c, with its limits. */
static void move_edge(MWContext *cx, int x, int y)
{
    LO_EdgeStruct *e = PANE(cx)->held;
    int at = e->is_vertical ? x : y;

    PANE(cx)->held = NULL;
    if (at > e->right_bottom_bound - 20) at = e->right_bottom_bound - 20;
    if (at < e->left_top_bound + 20) at = e->left_top_bound + 20;
    LO_MoveGridEdge(cx, e, e->is_vertical ? at : e->x, e->is_vertical ? e->y : at);
}

void host_mouse(MWContext *cx, int type, int x, int y)
{
    Pane *p = PANE(cx);
    CL_Event event;
    int found;

    check_doc(cx);
    if (p->held) {
	if (type == CL_EVENT_MOUSE_BUTTON_UP) move_edge(cx, x, y);
	return;
    }
    memset(&event, 0, sizeof event);
    event.type = type;
    event.x = x;
    event.y = y;
    event.which = type == CL_EVENT_MOUSE_MOVE ? 0 : 1;
    p->edge = NULL;
    if (type == CL_EVENT_MOUSE_MOVE) {
	p->link = NULL;
	p->over.anchor = NULL;
    }
    found = CL_DispatchEvent(cx->compositor, &event);
    script_run();
    if (p->dead) return;
    check_doc(cx);
    if ((!found || type == CL_EVENT_MOUSE_BUTTON_UP) && p->armed) { highlight(cx, 0); p->armed = NULL; }

    if (type != CL_EVENT_MOUSE_MOVE || p->over.anchor == p->was_over.anchor) return;
    if (p->was_over.anchor) {
	cross(cx, EVENT_MOUSEOUT, &p->was_over);
	FE_Progress(cx, "");
    }
    p->was_over = p->over;
    if (p->over.anchor) cross(cx, EVENT_MOUSEOVER, &p->over);
    script_run();
    if (!p->dead) check_doc(cx);
}
