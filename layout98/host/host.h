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

/* form.c */
extern void form_measure(MWContext *cx, LO_FormElementStruct *form);
extern void form_draw(LO_FormElementStruct *form, int x, int y);
#endif
