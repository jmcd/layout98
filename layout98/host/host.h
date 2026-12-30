#ifndef host_h
#define host_h
#include "canvas.h"

extern int host_trace;
extern int32 host_width, host_height, host_doc_width, host_doc_height;
extern void host_note(const char *name);
extern ContextFuncs *host_functions(void);
extern void host_run_timers(int limit);

/* front.c: frames, whose geometry layout decides */
typedef struct Frame { struct Frame *next; MWContext *cx; int x, y, w, h; char *url; } Frame;
extern Frame *host_frames;

/* page.c */
#define MAX_SIDE 0x7FFF		/* the compositor's largest coordinate */
/* Both give NULL, with a message, on failure. */
extern MWContext *host_load(const char *path);
extern MWContext *host_load_html(const char *address, const char *html, size_t len);
extern int host_draw(MWContext *cx);	/* the whole page onto the canvas; 0 on failure */
extern const char *host_type_name(int type);

/* draw.c */
extern void draw_functions(ContextFuncs *f);
extern void draw_start(MWContext *cx);		/* before layout: attach a compositor */
extern int  draw_page(MWContext *cx, int w, int h);	/* onto the canvas; 0 on failure */
extern LO_Color draw_background;
extern void draw_shadow_colors(LO_Color bg, LO_Color *top, LO_Color *bottom, LO_Color *select);
extern void draw_bevel(int x, int y, int w, int h, int thick, LO_Color top, LO_Color bottom);

/* While the page is open: */
extern void draw_again(LO_FormElementStruct *form);
extern void draw_forget(void *what);		/* a form or edge element, or a form's data */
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
extern void host_mouse(MWContext *cx, int type, int x, int y);	/* a CL_EventType */
extern void event_submit(MWContext *cx, LO_FormElementStruct *form);
#endif
