/*
 * Drawing: the Display* calls layout makes, done on the canvas.  How each
 * element looks follows Netscape's Motif front end, ns/cmd/xfe/lay.c, and the
 * comments here name the function followed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "libimg.h"
#include "il_icons.h"
#include "layers.h"
#include "layout.h"
#include "host.h"
#include "font.h"

static const LO_Color black = { 0, 0, 0 }, white = { 255, 255, 255 };
static const LO_Color default_background = {
    LO_DEFAULT_BG_RED, LO_DEFAULT_BG_GREEN, LO_DEFAULT_BG_BLUE };
LO_Color draw_background = {
    LO_DEFAULT_BG_RED, LO_DEFAULT_BG_GREEN, LO_DEFAULT_BG_BLUE };

/* Where the layer being painted starts, in the document. */
static struct { int32 x, y; } origin;

/* ---- shadows ---- */

static uint8 toward(int from, int to, double percent)
{
    return (uint8)(from + (to - from) * percent / 100 + 0.5);
}

static LO_Color tint(LO_Color c, int to, double percent)
{
    c.red = toward(c.red, to, percent);
    c.green = toward(c.green, to, percent);
    c.blue = toward(c.blue, to, percent);
    return c;
}

/* Motif's XmGetColors: shadows for a background, by how bright it is. */
void draw_shadow_colors(LO_Color bg, LO_Color *top, LO_Color *bottom, LO_Color *select)
{
    double intensity = (bg.red + bg.green + bg.blue) / 3.0;
    double luminosity = 0.30 * bg.red + 0.59 * bg.green + 0.11 * bg.blue;
    double bright = (0.75 * intensity + 0.25 * luminosity) / 255;

    if (bright < 0.20) {
	*top = tint(bg, 255, 50); *bottom = tint(bg, 255, 30); *select = tint(bg, 255, 15);
    } else if (bright > 0.93) {
	*top = tint(bg, 0, 20); *bottom = tint(bg, 0, 40); *select = tint(bg, 0, 15);
    } else {
	*top = tint(bg, 255, 50 + bright * 10);
	*bottom = tint(bg, 0, 60 - bright * 20);
	*select = tint(bg, 0, 15);
    }
}

typedef void (*Fill)(int x, int y, int w, int h, LO_Color c);
typedef struct { int left, top, right, bottom; } Widths;

/* A border of two colours, mitred where they meet. */
static void two_tone(Fill fill, int x, int y, int w, int h, Widths b, LO_Color tl, LO_Color br)
{
    int i, l, r;

    for (i = 0; i < b.top; i++) {
	l = i * b.left / b.top; r = i * b.right / b.top;
	fill(x + l, y + i, w - l - r, 1, tl);
    }
    for (i = 0; i < b.bottom; i++) {
	l = i * b.left / b.bottom; r = i * b.right / b.bottom;
	fill(x + l, y + h - 1 - i, w - l - r, 1, br);
    }
    for (i = 0; i < b.left; i++) {
	l = b.top ? (i + 1) * b.top / b.left : 0;
	r = b.bottom ? (i + 1) * b.bottom / b.left : 0;
	fill(x + i, y + l, 1, h - l - r, tl);
    }
    for (i = 0; i < b.right; i++) {
	l = b.top ? (i + 1) * b.top / b.right : 0;
	r = b.bottom ? (i + 1) * b.bottom / b.right : 0;
	fill(x + w - 1 - i, y + l, 1, h - l - r, br);
    }
}

void draw_bevel(int x, int y, int w, int h, int thick, LO_Color top, LO_Color bottom)
{
    Widths b;
    b.left = b.top = b.right = b.bottom = thick;
    two_tone(canvas_fill, x, y, w, h, b, top, bottom);
}

/*
 * fe_Display3DBorder and fe_DrawShadows: on the default grey, shadows are
 * lighter and darker greys; on a page with its own background they are white
 * and black pixels with the background showing between them.
 */
static void relief(int x, int y, int w, int h, Widths b, LO_Color base, int sunken)
{
    LO_Color top, bottom, unused;

    if (memcmp(&draw_background, &default_background, sizeof draw_background)) {
	two_tone(canvas_stipple, x, y, w, h, b, sunken ? black : white, sunken ? white : black);
	return;
    }
    draw_shadow_colors(base, &top, &bottom, &unused);
    two_tone(canvas_fill, x, y, w, h, b, sunken ? bottom : top, sunken ? top : bottom);
}

static void sunken(int x, int y, int w, int h, int thick)
{
    Widths b;
    b.left = b.top = b.right = b.bottom = thick;
    relief(x, y, w, h, b, default_background, 1);
}

static void solid(int x, int y, int w, int h, Widths b, LO_Color c)
{
    int middle = h - b.top - b.bottom;

    canvas_fill(x, y, w, b.top, c);
    canvas_fill(x, y + h - b.bottom, w, b.bottom, c);
    canvas_fill(x, y + b.top, b.left, middle, c);
    canvas_fill(x + w - b.right, y + b.top, b.right, middle, c);
}

/* ---- elements ---- */

/* The top left corner of any element, on the canvas. */
#define LEFT(e) ((int)((e)->x + (e)->x_offset + origin.x))
#define TOP(e)  ((int)((e)->y + (e)->y_offset + origin.y))

/* fe_display_text, for characters start up to but not including end */
static void text_range(LO_TextStruct *text, int32 start, int32 end)
{
    LO_TextAttr *attr = text->text_attr;
    Font *f = font_for(attr);
    const char *s = (const char *)text->text;
    int x = LEFT(text), base = TOP(text) + font_ascent(f), w, thick, below;

    if (start < 0) start = 0;
    if (end > text->text_len) end = text->text_len;
    if (!s || start >= end) return;
    x += font_width(f, s, start);
    w = font_width(f, s + start, end - start);
    if (!attr->no_background)
	canvas_fill(x, base - font_ascent(f), w, font_ascent(f) + font_descent(f), attr->bg);
    font_draw(f, x, base, s + start, end - start, attr->fg);

    if (attr->attrmask & LO_ATTR_UNDERLINE) {
	below = text->line_height - text->y_offset - font_ascent(f) - 1;
	if (below > 1) below = 1;
	canvas_fill(x, base + below, w, 1, attr->fg);
    }
    if (attr->attrmask & LO_ATTR_STRIKEOUT) {
	thick = font_ascent(f) / 8;
	canvas_fill(x, base - (font_x_height(f) + 1) / 2, w, thick > 1 ? thick : 1, attr->fg);
    }
}

static void DisplayText(MWContext *cx, int where, LO_TextStruct *text, XP_Bool need_bg)
{
    text_range(text, 0, text->text_len);
}

static void DisplaySubtext(MWContext *cx, int where, LO_TextStruct *text,
			   int32 start, int32 end, XP_Bool need_bg)
{
    text_range(text, start, end + 1);
}

static void DisplayHR(MWContext *cx, int where, LO_HorizRuleStruct *hr)
{
    if (hr->ele_attrmask & LO_ELE_SHADED)
	sunken(LEFT(hr), TOP(hr), hr->width, hr->thickness > 2 ? hr->thickness : 2, 1);
    else
	canvas_fill(LEFT(hr), TOP(hr), hr->width, hr->height, black);
}

static void DisplayBullet(MWContext *cx, int where, LO_BulletStruct *b)
{
    int x = LEFT(b), y = TOP(b), w = b->width, h = b->height;
    LO_Color c = b->text_attr->fg;
    Widths one = { 1, 1, 1, 1 };

    switch (b->bullet_type) {
      case BULLET_BASIC:
      case BULLET_ROUND:
	/* An odd size, so that it has a middle. */
	w |= 1; h |= 1;
	canvas_ellipse(x, y, w, h, c, b->bullet_type == BULLET_ROUND);
	break;
      case BULLET_SQUARE:
	solid(x, y, w + 1, h + 1, one, c);
	break;
      case BULLET_MQUOTE:
	canvas_fill(x, y, 2, h, c);
	break;
    }
}

/* XFE_DisplayTable and fe_DisplayTableBorder */
static void DisplayTable(MWContext *cx, int where, LO_TableStruct *t)
{
    int x = LEFT(t), y = TOP(t), w = t->width, h = t->height;
    Widths b, s;

    b.left = t->border_left_width; b.top = t->border_top_width;
    b.right = t->border_right_width; b.bottom = t->border_bottom_width;
    if (b.left <= 0 && b.top <= 0 && b.right <= 0 && b.bottom <= 0) return;

    switch (t->border_style) {
      case BORDER_DOTTED:
      case BORDER_DASHED:
      case BORDER_SOLID:
	solid(x, y, w, h, b, t->border_color);
	break;
      case BORDER_DOUBLE:
	s.left = (b.left + 1) / 3; s.top = (b.top + 1) / 3;
	s.right = (b.right + 1) / 3; s.bottom = (b.bottom + 1) / 3;
	solid(x, y, w, h, s, t->border_color);
	x += b.left - s.left; y += b.top - s.top;
	w -= b.left - s.left + b.right - s.right;
	h -= b.top - s.top + b.bottom - s.bottom;
	solid(x, y, w, h, s, t->border_color);
	break;
      case BORDER_GROOVE:
      case BORDER_RIDGE:
	b.left /= 2; b.top /= 2; b.right /= 2; b.bottom /= 2;
	relief(x, y, w, h, b, t->border_color, t->border_style == BORDER_GROOVE);
	relief(x + b.left, y + b.top, w - b.left - b.right, h - b.top - b.bottom,
	       b, t->border_color, t->border_style == BORDER_RIDGE);
	break;
      case BORDER_INSET:
      case BORDER_OUTSET:
	relief(x, y, w, h, b, t->border_color, t->border_style == BORDER_INSET);
	break;
    }
}

static void DisplayCell(MWContext *cx, int where, LO_CellStruct *c)
{
    sunken(LEFT(c), TOP(c), c->width, c->height, c->border_width);
}

static void DisplaySubDoc(MWContext *cx, int where, LO_SubDocStruct *d)
{
    sunken(LEFT(d), TOP(d), d->width, d->height, d->border_width);
}

static void DisplayBorder(MWContext *cx, int where, int x, int y, int w, int h,
			  int thick, LO_Color *color, LO_LineStyle style)
{
    Widths b;

    x += origin.x;
    y += origin.y;
    b.left = b.top = b.right = b.bottom = thick;
    if (style == LO_SOLID) solid(x, y, w, h, b, *color);
    else if (style == LO_BEVEL) sunken(x, y, w, h, thick);
}

static void SetBackgroundColor(MWContext *cx, uint8 red, uint8 green, uint8 blue)
{
    draw_background.red = red;
    draw_background.green = green;
    draw_background.blue = blue;
}

/* Unlike the others, this is given document coordinates. */
static void EraseBackground(MWContext *cx, int where, int32 x, int32 y,
			    uint32 w, uint32 h, LO_Color *bg)
{
    canvas_fill(x, y, w, h, bg ? *bg : draw_background);
}

/* ---- the icon shown for an image that has not been loaded ---- */

#define ICON_W 29
#define ICON_H 32

/* ns/cmd/xfe/icons/images/IReplace.gif */
static const char *const icon[ICON_H] = {
    ".....................        ",
    ".wwwwwwwwwwwwwwwwwww..       ",
    ".wwwwwwwwwwwwwwwwwww.g.      ",
    ".wwggggggggggggggggg.wg.     ",
    ".wwggggggggggggggggg.wwg.    ",
    ".wwggggggggGGGGGgggg.wwwg.   ",
    ".wwgggggggGGGGGGGggg.wwwwg.  ",
    ".wwggggggGGGGGGGGGgg.wwwwwg. ",
    ".wwggggggGGGGGGGGGggkkkkkkkk ",
    ".wwggggggGGGGGGGGGgggnnnnnnk.",
    ".wwggggggGGGGGGGGGgggg.....k.",
    ".wwggggggGGGGGGGGGgggggggwwk.",
    ".wwgggggggGGGGGGGggggggggwwk.",
    ".wwgpggggggGGGGGgggggggggwwk.",
    ".wwgppgggggggggggggggggggwwk.",
    ".wwgpppggggggggggggggggggwwk.",
    ".wwgppppgggggggggggggggggwwk.",
    ".wwgpppppggggggooooooooggwwk.",
    ".wwgppppppgggggooooooooggwwk.",
    ".wwgpppppppggggooooooooggwwk.",
    ".wwgppppppgggggooooooooggwwk.",
    ".wwgpppppggggggooooooooggwwk.",
    ".wwgppppgggggggooooooooggwwk.",
    ".wwgpppggggggggooooooooggwwk.",
    ".wwgppgggggggggooooooooggwwk.",
    ".wwgpggggggggggggggggggggwwk.",
    ".wwggggggggggggggggggggggwwk.",
    ".wwggggggggggggggggggggggwwk.",
    ".wwwwwwwwwwwwwwwwwwwwwwwwwwk.",
    ".wwwwwwwwwwwwwwwwwwwwwwwwwwk.",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkk.",
    " ............................"
};

void IL_GetIconDimensions(IL_GroupContext *img_cx, int number, int *w, int *h)
{
    *w = ICON_W;
    *h = ICON_H;
}

void IL_DisplayIcon(IL_GroupContext *img_cx, int number, int x, int y)
{
    static const struct { char key; LO_Color c; } palette[] = {
	{ '.', { 128, 128, 128 } }, { 'w', { 255, 255, 255 } }, { 'g', { 192, 192, 192 } },
	{ 'G', { 0, 128, 0 } }, { 'k', { 0, 0, 0 } }, { 'n', { 51, 51, 102 } },
	{ 'p', { 255, 102, 204 } }, { 'o', { 255, 102, 51 } } };
    int row, col;
    size_t i;

    for (row = 0; row < ICON_H; row++)
	for (col = 0; col < ICON_W; col++)
	    for (i = 0; i < sizeof palette / sizeof *palette; i++)
		if (icon[row][col] == palette[i].key)
		    canvas_fill(x + origin.x + col, y + origin.y + row, 1, 1, palette[i].c);
}

/*
 * ---- form controls and frame edges ----
 *
 * These were child windows: layout says where they are and the window system
 * keeps them there, above the page.  So remember them, and draw them last.
 */
typedef struct Widget { struct Widget *next; LO_Element *e; int x, y, shown; } Widget;
static Widget *widgets;

/* The part of the canvas that differs from what draw_changed last gave. */
static XP_Rect changed;

static void changed_rect(const XP_Rect *r)
{
    if (r->left >= r->right || r->top >= r->bottom) return;
    if (changed.left >= changed.right) { changed = *r; return; }
    if (r->left < changed.left) changed.left = r->left;
    if (r->top < changed.top) changed.top = r->top;
    if (r->right > changed.right) changed.right = r->right;
    if (r->bottom > changed.bottom) changed.bottom = r->bottom;
}

static void place(LO_Element *e, int x, int y, int shown)
{
    Widget **p, *w;

    for (p = &widgets; (w = *p) != NULL && w->e != e; p = &w->next) ;
    if (!w && !(w = *p = calloc(1, sizeof *w))) return;
    w->e = e; w->x = x; w->y = y; w->shown = shown;
}

void draw_forget(void *what)
{
    Widget **p = &widgets, *w;

    while ((w = *p) != NULL)
	if (w->e == what || (w->e->type == LO_FORM_ELE && w->e->lo_form.element_data == what)) {
	    *p = w->next;
	    free(w);
	} else p = &w->next;
    if (form_wanted == what || (form_wanted && form_wanted->element_data == what)) form_wanted = NULL;
}

static void DisplayFormElement(MWContext *cx, int where, LO_FormElementStruct *form)
{
    place((LO_Element *)form, form->x + form->x_offset, form->y + form->y_offset,
	  !(form->ele_attrmask & LO_ELE_INVISIBLE));
}

static void DisplayEdge(MWContext *cx, int where, LO_EdgeStruct *edge)
{
    place((LO_Element *)edge, edge->x + edge->x_offset, edge->y + edge->y_offset, 1);
}

static void FreeEdgeElement(MWContext *cx, LO_EdgeStruct *edge) { draw_forget(edge); }

static void draw_edge(LO_EdgeStruct *e, int x, int y)
{
    LO_Color bg = e->bg_color ? *e->bg_color : default_background, top, bottom, unused;

    draw_shadow_colors(bg, &top, &bottom, &unused);
    canvas_fill(x, y, e->width, e->height, bg);
    draw_bevel(x, y, e->width, e->height, 1, top, bottom);
}

/* A frame's page is not loaded, so say what would be there. */
static void draw_frame(Frame *f)
{
    LO_TextAttr attr;
    Font *font;
    XP_Rect in;
    int len = strlen(f->url), x;

    memset(&attr, 0, sizeof attr);
    attr.size = 3;
    font = font_for(&attr);
    canvas_fill(f->x, f->y, f->w, f->h, default_background);
    x = (f->w - font_width(font, f->url, len)) / 2;
    in.left = f->x; in.top = f->y;
    in.right = f->x + f->w; in.bottom = f->y + f->h;
    canvas_window(&in);
    font_draw(font, f->x + (x > 0 ? x : 0), f->y + f->h / 2, f->url, len, black);
    canvas_window(NULL);
}

/* ---- the compositor ---- */

static void set_origin(CL_Drawable *d, int32 x, int32 y) { origin.x = x; origin.y = y; }
/* Whatever the compositor paints, it first clips to; so this is what changed. */
static void set_clip(CL_Drawable *d, FE_Region region)
{
    XP_Rect box;

    canvas_clip(region);
    if (!region) return;
    FE_GetRegionBoundingBox(region, &box);
    changed_rect(&box);
}

static void restore_clip(CL_Drawable *d) { canvas_clip(NULL); }

void draw_start(MWContext *cx)
{
    static CL_DrawableVTable table;
    CL_Drawable *d;

    table.set_origin_func = set_origin;
    table.set_clip_func = set_clip;
    table.restore_clip_func = restore_clip;
    d = CL_NewDrawable(host_width, host_height, CL_WINDOW, &table, &canvas);
    /* A frame rate of 0: composite when told to, not on a timer. */
    cx->compositor = CL_NewCompositor(d, NULL, 0, 0, host_width, host_height, 0);
}

static void draw_widget(Widget *p)
{
    XP_Rect r;

    if (!p->shown) return;
    if (p->e->type == LO_EDGE) draw_edge(&p->e->lo_edge, p->x, p->y);
    else form_draw(&p->e->lo_form, p->x, p->y);
    r.left = p->x; r.top = p->y;
    r.right = p->x + p->e->lo_any.width; r.bottom = p->y + p->e->lo_any.height;
    changed_rect(&r);
}

int draw_page(MWContext *cx, int w, int h)
{
    XP_Rect all;
    Frame *f;
    Widget *p;
    int i;

    if (!canvas_resize(w, h)) return 0;
    CL_ResizeCompositorWindow(cx->compositor, w, h);
    all.left = all.top = 0; all.right = w; all.bottom = h;
    /*
     * Layout puts a layer behind each coloured cell, image and form control,
     * and shows it only when the page in front is first painted.  Layers can
     * hold more of the same, so paint until that settles, then once more for
     * a picture that owes nothing to the unfinished ones.
     */
    CL_UpdateDocumentRect(cx->compositor, &all, PR_FALSE);
    for (i = 0; i < 100; i++)
	CL_CompositeNow(cx->compositor);
    CL_RefreshWindowRect(cx->compositor, &all);

    for (f = host_frames; f; f = f->next) draw_frame(f);
    for (p = widgets; p; p = p->next) draw_widget(p);
    changed = all;
    return 1;
}

/*
 * Bring the canvas up to date with what a script or timer did to layers, such
 * as moving one or hiding blinking text.  As above, painting can make more.
 */
void draw_update(MWContext *cx)
{
    int i;

    for (i = 0; i < 4; i++) CL_CompositeNow(cx->compositor);
}

/* A control's state changed. */
void draw_again(LO_FormElementStruct *form)
{
    Widget *p;

    if (!canvas.px) return;
    for (p = widgets; p; p = p->next)
	if (p->e == (LO_Element *)form) draw_widget(p);
}

/* What changed since the last call, within the canvas.  0 if nothing did. */
int draw_changed(XP_Rect *r)
{
    XP_Rect all;
    Widget *p;

    /* The compositor may have painted under a control. */
    for (p = widgets; p; p = p->next)
	if (p->x < changed.right && p->x + p->e->lo_any.width > changed.left &&
	    p->y < changed.bottom && p->y + p->e->lo_any.height > changed.top) draw_widget(p);
    all.left = all.top = 0; all.right = canvas.w; all.bottom = canvas.h;
    XP_IntersectRect(&changed, &all, r);
    memset(&changed, 0, sizeof changed);
    return r->left < r->right && r->top < r->bottom;
}

/* The controls on show, in the order of the document.  Returns how many. */
int draw_controls(LO_FormElementStruct **list, int max, XP_Rect *at)
{
    Widget *p;
    int n = 0, i;

    for (p = widgets; p; p = p->next) {
	if (!p->shown || p->e->type != LO_FORM_ELE || !p->e->lo_form.element_data) continue;
	if (n < max) {
	    for (i = n; i > 0 && list[i - 1]->ele_id > p->e->lo_form.ele_id; i--) {
		list[i] = list[i - 1];
		at[i] = at[i - 1];
	    }
	    list[i] = &p->e->lo_form;
	    at[i].left = p->x; at[i].top = p->y;
	    at[i].right = p->x + p->e->lo_form.width; at[i].bottom = p->y + p->e->lo_form.height;
	}
	n++;
    }
    return n;
}

void draw_functions(ContextFuncs *f)
{
    f->DisplayText = DisplayText;
    f->DisplaySubtext = DisplaySubtext;
    f->DisplayHR = DisplayHR;
    f->DisplayBullet = DisplayBullet;
    f->DisplayTable = DisplayTable;
    f->DisplayCell = DisplayCell;
    f->DisplaySubDoc = DisplaySubDoc;
    f->DisplayBorder = DisplayBorder;
    f->DisplayEdge = DisplayEdge;
    f->FreeEdgeElement = FreeEdgeElement;
    f->DisplayFormElement = DisplayFormElement;
    f->SetBackgroundColor = SetBackgroundColor;
    f->EraseBackground = EraseBackground;
}
