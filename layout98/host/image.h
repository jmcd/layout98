/* Pictures: see image.c. */
#ifndef image_h
#define image_h
#include "lo_ele.h"

typedef struct { char key; LO_Color c; } IconColor;
typedef struct { int number, w, h; const char *const *rows; } Icon;	/* a key for each pixel, ' ' for none */
/* Both end with zeros. */
extern const IconColor icon_colors[];
extern const Icon icons[];

extern void image_start(MWContext *cx);
extern void image_background(MWContext *cx);	/* the page's colour changed */
#endif
