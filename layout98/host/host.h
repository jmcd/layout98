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

#ifndef host_h
#define host_h
#include "canvas.h"

extern int host_trace;
extern int32 host_width, host_height;		/* the window */
extern int host_bar;			/* how wide a scroll bar is */
extern void host_note(const char *name);
extern ContextFuncs *host_functions(void);
extern const char *host_status(MWContext *cx);	/* what the status line says */
extern uint32 host_now(void);
extern void host_go_live(void);
extern int host_run_timers(int limit);
extern int host_next_timer(void);

/* services.c: what the bytes of a page stand for */
typedef struct Charset { struct Charset *next; int id; unsigned short unicode[256]; } Charset;
extern Charset *host_charset(const unsigned short *unicode);	/* NULL for the usual one */
extern Charset *charset_by_id(int id);		/* as in text attributes and INTL_... */

/*
 * What the front end knows of one MWContext: the window, or a frame in it.  These
 * outlive their frames, marked dead, because files and scripts may still refer to
 * them; so do the contexts.
 */
typedef struct { LO_AnchorData *anchor; int32 x, y, docx, docy, layer; } Spot;
typedef struct Pane {
    struct Pane *next;			/* parents come before their frames */
    MWContext *cx;
    int id, index, dead;		/* index: its place among its parent's frames */
    char *first;			/* the address in its <FRAME> tag */
    Charset *charset;

    /* front.c.  The frame's inside is x, y, w, h in its parent; around it is a border. */
    int x, y, w, h, border, scrolling, resized;
    int32 doc_width, doc_height;
    int documents;			/* how many it has had */

    /* draw.c */
    Canvas canvas;
    LO_Color background;
    XP_Rect changed;			/* differs from what draw_changed last gave */
    int32 drawn_doc;

    /* event.c */
    const char *link;			/* under the mouse; "" submits a form, NULL is none */
    Spot over, was_over;		/* where that is, as of the last move */
    int32 seen_doc;			/* the document that these are about */
    LO_Element *armed;			/* the link the button went down on */
    int lit;				/* and whether it shows its active colour */
    LO_EdgeStruct *edge, *held;		/* the edge under the mouse, and the one dragged */
    URL_Struct *request;		/* the page to load next, or NULL */
    int request_is_form, request_replaces;	/* this page, in the history */
    int scroll[2], scrolled;		/* where a script wants the page scrolled to */
    void *refresh_timer;
    char *refresh_address;

    /* script.c: a document that scripts wrote, as they wrote it, or NULL */
    char *written;
    int32 written_len, written_max;
    MKStreamWriteFunc write;	/* what it did by itself */
    int write_level;			/* how deep in document.write those writes are */

    /* web.c */
    struct LO_FormElementStruct_struct **controls;
    void *infos;
    int control_count, control_version;
} Pane;
#define PANE(cx) ((Pane *)(cx)->fe.data)
extern Pane *panes;
extern Pane *pane_new(MWContext *parent);	/* with its context; parent may be NULL */
extern int pane_bars(Pane *p);		/* which scroll bars show: 1 down the side, 2 along the bottom */
extern int pane_width(Pane *p), pane_height(Pane *p);	/* of its canvas */
extern int pane_is_frameset(Pane *p);

/* page.c */
#define MAX_SIDE 0x7FFF		/* the compositor's largest coordinate */
/* Both give NULL, with a message, on failure. */
extern MWContext *host_load(const char *path);
extern MWContext *host_load_html(const char *address, Charset *charset, const char *html, size_t len);
/* Put a document in a frame, instead of the one there. */
extern int host_show(MWContext *cx, const char *address, Charset *charset, const char *html, size_t len);
extern int host_draw(Pane *p);		/* the whole page onto its canvas; 0 on failure */
extern const char *host_type_name(int type);

extern void host_settle(MWContext *cx);	/* run scripts and what is due, until all is quiet */

/* script.c */
extern void script_start(MWContext *cx, const char *address);
extern void script_run(void);
/* A javascript: address.  Its value, if any, becomes the document of the context `to'. */
extern void script_url(MWContext *cx, URL_Struct *url, MWContext *to);
extern void script_writes(MWContext *cx, NET_StreamClass *stream, int level);	/* keep a copy */
extern void script_wrote_nothing(MWContext *cx);

/* fetch.c: files that the page asks for while it is open */
enum { FETCH_IMAGE, FETCH_SCRIPT, FETCH_STYLE, FETCH_HTML, FETCH_FRAME };
typedef struct Fetch {
    struct Fetch *next;
    int id, kind, asked;
    int32 doc;			/* the document that wanted it */
    URL_Struct *url;
    FO_Present_Types format;
    MWContext *cx;
    Net_GetUrlExitFunc *done;
} Fetch;
extern Fetch *fetches;		/* those that have not arrived, oldest first */
extern void fetch_frame(MWContext *cx, const char *address);	/* the first page of a frame */
extern void fetch_prune(void);	/* forget what documents that are gone wanted */
extern MWContext *fetch_context(Fetch *f);
extern int fetch_done(int id);	/* take it off the list; 0 if it is not there */
extern void fetch_idle(MWContext *cx);	/* tell scripts, if there is nothing left to wait for */
extern int fetch_wait(MWContext *cx);
extern int fetch_files(void);	/* in the programs: from disk */
/* What came: status is HTTP's, or 0 if there was no answer.  0 if nobody waits for it. */
extern int fetch_arrived(int id, int status, const char *type, const uint8 *bytes, int32 len);

/* draw.c */
extern void draw_functions(ContextFuncs *f);
extern void draw_start(MWContext *cx);		/* before layout: attach a compositor */
extern int  draw_page(Pane *p, int w, int h);	/* onto its canvas; 0 on failure */
extern void draw_frames(Pane *p);		/* copy those of its frames onto its own */
extern void draw_end(Pane *p);
typedef struct { int32 x, y; } Place;
extern Place draw_origin;		/* of the layer being painted */
extern void draw_on(Pane *p);		/* what the canvas_ functions draw on */
extern void draw_shadow_colors(LO_Color bg, LO_Color *top, LO_Color *bottom, LO_Color *select);
extern void draw_bevel(int x, int y, int w, int h, int thick, LO_Color top, LO_Color bottom);

/* While the page is open: */
extern void draw_again(LO_FormElementStruct *form);
extern void draw_forget(void *what);		/* a form or edge element, or a form's data */
extern void draw_update(MWContext *cx);
extern int  draw_changed(Pane *p, XP_Rect *r);
extern int  draw_controls(Pane *p, LO_FormElementStruct **list, int max, XP_Rect *at);

/* form.c */
extern void form_functions(ContextFuncs *f);
extern void form_draw(LO_FormElementStruct *form, int x, int y);
extern const char *form_text(LO_FormElementStruct *form);
extern void form_type(LO_FormElementStruct *form, const char *text);
extern void form_scroll(LO_FormElementStruct *form, int first, int left);
extern void form_press(LO_FormElementStruct *form, int on);
extern void form_choose(LO_FormElementStruct *form, int option, int on);
extern void form_toggle(MWContext *cx, LO_FormElementStruct *form, int on);
extern void form_click(MWContext *cx, LO_FormElementStruct *form);
extern void form_event(MWContext *cx, LO_FormElementStruct *form, int32 type);	/* EVENT_... */
extern void form_chosen(MWContext *cx, LO_FormElementStruct *form);
extern void forget_change(LO_FormElementStruct *form);
extern void form_commit(MWContext *cx, LO_FormElementStruct *form);
extern int  form_key(MWContext *cx, LO_FormElementStruct *form, int32 type, int which, int modifiers);
/* The control a script wants the keyboard to go to, leave, or select the text of. */
enum { FORM_FOCUS = 1, FORM_BLUR, FORM_SELECT };
extern LO_FormElementStruct *form_wanted;
extern MWContext *form_wanted_in;
extern int form_wants;
/* web/engine.js reads this as an array of 32-bit numbers, in this order. */
typedef struct {
    int32 x, y, width, height, type, form, layer, above, font_px, line, advance,
	submits, first, left, on, browse, max, bar, wrap, rows, multiple, options;
} FormInfo;
extern void form_describe(LO_FormElementStruct *form, FormInfo *info);
extern const char *form_option(LO_FormElementStruct *form, int i, int *on);

/* event.c */
extern int host_go;			/* how far to go in the browser's history, or 0 */
extern MWContext *host_status_from;	/* who wrote the status line */
extern void host_mouse(MWContext *cx, int type, int x, int y);	/* a CL_EventType */
extern void event_forget(MWContext *cx);	/* its <META HTTP-EQUIV=Refresh> */
extern void event_click(MWContext *cx, LO_Element *e);	/* a link */
extern void event_send_form(MWContext *cx, LO_FormElementStruct *form);	/* without asking */
extern void event_submit(MWContext *cx, LO_FormElementStruct *form);
#endif
