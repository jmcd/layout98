/* Text.  Measuring and drawing use the same glyphs, so they always agree. */
#ifndef font_h
#define font_h
#include "canvas.h"

typedef struct Font Font;
extern Font *font_for(LO_TextAttr *attr);
extern int font_pixels(LO_TextAttr *attr);
extern int font_pixels_of(Font *f);
extern int font_ascent(Font *f), font_descent(Font *f);
extern int font_width(Font *f, const char *s, int len);
extern int font_x_height(Font *f);
/* x is the left edge and y the baseline. */
extern void font_draw(Font *f, int x, int y, const char *s, int len, LO_Color c);
#endif
