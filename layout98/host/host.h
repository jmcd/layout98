#ifndef host_h
#define host_h
#include "canvas.h"

extern int host_trace;
extern int32 host_width, host_height, host_doc_width, host_doc_height;
extern void host_note(const char *name);
extern ContextFuncs *host_functions(void);
extern const char *host_status(MWContext *cx);	/* what the status line says */
extern uint32 host_now(void);
extern void host_go_live(void);
extern int host_run_timers(int limit);
extern int host_next_timer(void);

/* front.c: frames, whose geometry layout decides */
typedef struct Frame { struct Frame *next; MWContext *cx; int x, y, w, h; char *url; } Frame;
extern Frame *host_frames;

/* services.c */
extern unsigned short host_unicode[256];	/* what each byte of the page stands for */

/* page.c */
#define MAX_SIDE 0x7FFF		/* the compositor's largest coordinate */
/* Both give NULL, with a message, on failure. */
extern MWContext *host_load(const char *path);
extern MWContext *host_load_html(const char *address, const char *html, size_t len);
extern int host_draw(MWContext *cx);	/* the whole page onto the canvas; 0 on failure */
extern int host_canvas_width(void), host_canvas_height(void);
extern const char *host_type_name(int type);

extern void host_settle(MWContext *cx);	/* run scripts and what is due, until all is quiet */

/* script.c */
extern void script_start(MWContext *cx, const char *address);
extern void script_run(void);
extern void script_url(MWContext *cx, URL_Struct *url);	/* a javascript: address */

/* fetch.c: files that the page asks for while it is open */
enum { FETCH_IMAGE, FETCH_SCRIPT, FETCH_STYLE, FETCH_HTML };
typedef struct Fetch {
    struct Fetch *next;
    int id, kind, asked;
    URL_Struct *url;
    FO_Present_Types format;
    MWContext *cx;
    Net_GetUrlExitFunc *done;
} Fetch;
extern Fetch *fetches;		/* those that have not arrived, oldest first */
extern int fetch_wait(MWContext *cx);
extern int fetch_files(void);	/* in the programs: from disk */
/* What came: status is HTTP's, or 0 if there was no answer.  0 if nobody waits for it. */
extern int fetch_arrived(int id, int status, const char *type, const uint8 *bytes, int32 len);

/* draw.c */
extern void draw_functions(ContextFuncs *f);
extern void draw_start(MWContext *cx);		/* before layout: attach a compositor */
extern int  draw_page(MWContext *cx, int w, int h);	/* onto the canvas; 0 on failure */
extern LO_Color draw_background;
typedef struct { int32 x, y; } Place;
extern Place draw_origin;		/* of the layer being painted */
extern void draw_shadow_colors(LO_Color bg, LO_Color *top, LO_Color *bottom, LO_Color *select);
extern void draw_bevel(int x, int y, int w, int h, int thick, LO_Color top, LO_Color bottom);

/* While the page is open: */
extern void draw_again(LO_FormElementStruct *form);
extern void draw_forget(void *what);		/* a form or edge element, or a form's data */
extern void draw_update(MWContext *cx);
extern int  draw_changed(XP_Rect *r);
extern int  draw_controls(LO_FormElementStruct **list, int max, XP_Rect *at);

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
extern int form_wants;
/* web/engine.js reads this as an array of 32-bit numbers, in this order. */
typedef struct {
    int32 x, y, width, height, type, form, layer, above, font_px, line, advance,
	submits, first, left, on, browse, max, bar, wrap, rows, multiple, options;
} FormInfo;
extern void form_describe(LO_FormElementStruct *form, FormInfo *info);
extern const char *form_option(LO_FormElementStruct *form, int i, int *on);

/* event.c */
extern const char *host_link;		/* the link under the mouse, or NULL */
extern URL_Struct *host_request;	/* the page to load next, or NULL */
extern int host_request_is_form;
extern int host_request_replaces;	/* this page, in the history */
extern int host_go;			/* how far to go in the browser's history, or 0 */
extern int host_scroll[2], host_scrolled;	/* where a script wants the page scrolled to */
extern void host_mouse(MWContext *cx, int type, int x, int y);	/* a CL_EventType */
extern void event_click(MWContext *cx, LO_Element *e);	/* a link */
extern void event_send_form(MWContext *cx, LO_FormElementStruct *form);	/* without asking */
extern void event_submit(MWContext *cx, LO_FormElementStruct *form);
#endif
