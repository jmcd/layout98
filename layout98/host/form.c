/*
 * Form controls, sized and drawn like the Motif widgets that ns/cmd/xfe/forms.c
 * created.  Measurements are Motif's defaults, colours those in
 * ns/cmd/xfe/resources.
 */
#include <string.h>
#include "xp.h"
#include "layout.h"
#include "host.h"
#include "font.h"

#define ABOVE 4		/* fe_FORM_TOP_MARGIN, and the same below */
#define RING 2		/* highlightThickness: room for the keyboard focus */
#define SHADOW 2
#define TEXT_MARGIN 5	/* inside a text field */
#define EDGE (RING + SHADOW + TEXT_MARGIN)
#define LABEL_MARGIN 2	/* inside a button or list */
#define DEFAULT_RING 4	/* extra around a submit button */
#define SCROLLBAR 15
#define SCROLL_GAP 4
#define BROWSE "Browse..."
#define BROWSE_GAP 5

static const LO_Color black = { 0, 0, 0 }, white = { 255, 255, 255 };
static const LO_Color grey = { 192, 192, 192 };

static int is_text(int type)
{
    return type == FORM_TYPE_TEXT || type == FORM_TYPE_PASSWORD || type == FORM_TYPE_FILE ||
	   type == FORM_TYPE_READONLY || type == FORM_TYPE_TEXTAREA;
}

/* Typed text is always plain and fixed width. */
static Font *form_font(LO_FormElementStruct *form)
{
    LO_TextAttr attr = *form->text_attr;

    if (is_text(form->element_data->type)) {
	attr.fontmask = LO_FONT_FIXED;
	attr.font_face = NULL;
	attr.font_weight = 0;
    }
    return font_for(&attr);
}

static const char *text_or(PA_Block text, const char *otherwise)
{
    return text ? (const char *)text : otherwise;
}

static const char *label(LO_FormElementData *d)
{
    return text_or(d->ele_minimal.value, d->type == FORM_TYPE_SUBMIT ? "Submit" :
					 d->type == FORM_TYPE_RESET ? "Reset" : "");
}

static lo_FormElementOptionData *options(LO_FormElementData *d)
{
    return (lo_FormElementOptionData *)d->ele_select.options;
}

static int option_width(Font *f, LO_FormElementData *d)
{
    int i, w, widest = 0;

    for (i = 0; options(d) && i < d->ele_select.option_cnt; i++) {
	const char *s = text_or(options(d)[i].text_value, "");
	if ((w = font_width(f, s, strlen(s))) > widest) widest = w;
    }
    return widest;
}

static int list_rows(LO_FormElementData *d)
{
    int rows = d->ele_select.size > 0 ? d->ele_select.size : d->ele_select.option_cnt;
    return rows > 0 ? rows : 1;
}

void form_measure(MWContext *cx, LO_FormElementStruct *form)
{
    LO_FormElementData *d = form->element_data;
    Font *f;
    int i, line, w = 0, h, below;		/* below: from the text's bottom to the control's */

    if (!d) return;
    if (d->type == FORM_TYPE_SELECT_ONE || d->type == FORM_TYPE_SELECT_MULT) {
	/* The first time, choose what the page asks for. */
	if (!d->ele_select.FE_Data)
	    for (i = 0; options(d) && i < d->ele_select.option_cnt; i++)
		options(d)[i].selected = options(d)[i].def_selected;
	d->ele_select.FE_Data = d;
    }
    f = form_font(form);
    line = font_ascent(f) + font_descent(f);
    h = line + 2 * EDGE;
    below = EDGE;
    switch (d->type) {
      case FORM_TYPE_CHECKBOX:
      case FORM_TYPE_RADIO:
	w = h = font_ascent(f) + 4;
	below = -font_descent(f);
	break;
      case FORM_TYPE_TEXT:
      case FORM_TYPE_PASSWORD:
      case FORM_TYPE_FILE:
	w = (d->ele_text.size > 0 ? d->ele_text.size : 20) * font_width(f, "0", 1) + 2 * EDGE;
	if (d->type == FORM_TYPE_FILE)
	    w += BROWSE_GAP + font_width(f, BROWSE, strlen(BROWSE)) + 2 * EDGE;
	break;
      case FORM_TYPE_READONLY:
	w = 20 * font_width(f, "0", 1) + 2 * EDGE;
	break;
      case FORM_TYPE_TEXTAREA:
	w = (d->ele_textarea.cols > 0 ? d->ele_textarea.cols : 20) * font_width(f, "0", 1)
	    + 2 * EDGE + SCROLL_GAP + SCROLLBAR;
	h = (d->ele_textarea.rows > 0 ? d->ele_textarea.rows : 1) * line + 2 * EDGE;
	if (d->ele_textarea.auto_wrap == TEXTAREA_WRAP_OFF) h += SCROLL_GAP + SCROLLBAR;
	break;
      case FORM_TYPE_SELECT_ONE:
	/* The arrow is as wide as the label is high. */
	below = RING + 1 + LABEL_MARGIN;
	h = line + 2 * below;
	w = option_width(f, d) + 2 * below + 4 + line;
	break;
      case FORM_TYPE_SELECT_MULT:
	below = RING + SHADOW + LABEL_MARGIN;
	h = list_rows(d) * line + 2 * below;
	w = option_width(f, d) + 2 * below;
	if (list_rows(d) < d->ele_select.option_cnt) w += SCROLL_GAP + SCROLLBAR;
	break;
      default:	/* buttons */
	below = RING + SHADOW + LABEL_MARGIN + (d->type == FORM_TYPE_SUBMIT ? DEFAULT_RING : 0);
	h = line + 2 * below;
	w = font_width(f, label(d), strlen(label(d))) + 2 * below;
	break;
    }
    h += 2 * ABOVE;
    /* Buttons and lists can be made bigger by the page. */
    if (!is_text(d->type) && d->type != FORM_TYPE_CHECKBOX && d->type != FORM_TYPE_RADIO) {
	if (form->width > w) w = form->width;
	if (form->height > h) h = form->height;
    }
    form->width = w;
    form->height = h;
    form->baseline = h - ABOVE - below - font_descent(f);
}

/* ---- drawing ---- */

static void raised(int x, int y, int w, int h, int thick, LO_Color bg)
{
    LO_Color top, bottom, unused;

    draw_shadow_colors(bg, &top, &bottom, &unused);
    canvas_fill(x, y, w, h, bg);
    draw_bevel(x, y, w, h, thick, top, bottom);
}

static void well(int x, int y, int w, int h, LO_Color bg)
{
    LO_Color top, bottom, unused;

    draw_shadow_colors(grey, &top, &bottom, &unused);
    canvas_fill(x, y, w, h, bg);
    draw_bevel(x, y, w, h, SHADOW, bottom, top);
}

/* Motif's filled arrow; up, down, left or right. */
static void arrow(int x, int y, int size, char way)
{
    LO_Color top, bottom, unused;
    int i, half;

    draw_shadow_colors(grey, &top, &bottom, &unused);
    for (i = 0; i < size; i++) {
	half = (i + 1) / 2;
	if (way == 'u' || way == 'd') {
	    int row = way == 'u' ? y + i : y + size - 1 - i;
	    canvas_fill(x + size / 2 - half, row, 2 * half + 1, 1, grey);
	    canvas_fill(x + size / 2 - half, row, 2, 1, top);
	    canvas_fill(x + size / 2 + half - 1, row, 2, 1, bottom);
	} else {
	    int col = way == 'l' ? x + i : x + size - 1 - i;
	    canvas_fill(col, y + size / 2 - half, 1, 2 * half + 1, grey);
	    canvas_fill(col, y + size / 2 - half, 1, 2, top);
	    canvas_fill(col, y + size / 2 + half - 1, 1, 2, bottom);
	}
    }
    if (way == 'd') canvas_fill(x, y, size, 2, top);
    if (way == 'u') canvas_fill(x, y + size - 2, size, 2, bottom);
    if (way == 'r') canvas_fill(x, y, 2, size, top);
    if (way == 'l') canvas_fill(x + size - 2, y, 2, size, bottom);
}

/* A scroll bar showing the first `seen' of `all' lines. */
static void scrollbar(int x, int y, int length, int across, int seen, int all)
{
    LO_Color top, bottom, trough;
    int a = SCROLLBAR - 2 * SHADOW, track = length - 2 * (SHADOW + a + 1), slider;

    draw_shadow_colors(grey, &top, &bottom, &trough);
    if (track < 0) track = 0;
    slider = all > seen && all > 0 ? track * seen / all : track;
    if (slider < 6) slider = track < 6 ? track : 6;
    if (across) {
	canvas_fill(x, y, length, SCROLLBAR, trough);
	draw_bevel(x, y, length, SCROLLBAR, SHADOW, bottom, top);
	arrow(x + SHADOW, y + SHADOW, a, 'l');
	arrow(x + length - SHADOW - a, y + SHADOW, a, 'r');
	raised(x + SHADOW + a + 1, y + SHADOW, slider, a, SHADOW, grey);
    } else {
	canvas_fill(x, y, SCROLLBAR, length, trough);
	draw_bevel(x, y, SCROLLBAR, length, SHADOW, bottom, top);
	arrow(x + SHADOW, y + SHADOW, a, 'u');
	arrow(x + SHADOW, y + length - SHADOW - a, a, 'd');
	raised(x + SHADOW, y + SHADOW + a + 1, a, slider, SHADOW, grey);
    }
}

static void text_field(Font *f, int x, int y, int w, int h, const char *s, int hidden)
{
    int base = y + SHADOW + TEXT_MARGIN + font_ascent(f), len = strcspn(s, "\r\n");
    XP_Rect in;

    well(x, y, w, h, white);
    in.left = x + SHADOW; in.top = y + SHADOW;
    in.right = x + w - SHADOW; in.bottom = y + h - SHADOW;
    canvas_window(&in);
    x += SHADOW + TEXT_MARGIN;
    if (!hidden) font_draw(f, x, base, s, len, black);
    else for (; len > 0; len--, x += font_width(f, "*", 1)) font_draw(f, x, base, "*", 1, black);
    canvas_window(NULL);
}

static void text_area(Font *f, int x, int y, int w, int h, LO_FormElementData *d)
{
    const char *s = text_or(d->ele_textarea.current_text, text_or(d->ele_textarea.default_text, ""));
    int wrap = d->ele_textarea.auto_wrap != TEXTAREA_WRAP_OFF, line = font_ascent(f) + font_descent(f);
    int cols, rows, lines = 0, longest = 0, n, base;
    XP_Rect in;

    w -= SCROLL_GAP + SCROLLBAR;
    if (!wrap) h -= SCROLL_GAP + SCROLLBAR;
    well(x, y, w, h, white);
    in.left = x + SHADOW; in.top = y + SHADOW;
    in.right = x + w - SHADOW; in.bottom = y + h - SHADOW;
    cols = (w - 2 * (SHADOW + TEXT_MARGIN)) / font_width(f, "0", 1);
    rows = (h - 2 * (SHADOW + TEXT_MARGIN)) / line;
    canvas_window(&in);
    while (*s) {
	const char *next;

	n = strcspn(s, "\r\n");
	if (n > longest) longest = n;
	next = s + n;
	if (wrap && cols > 0 && n > cols) {
	    for (n = cols; n > 0 && s[n] != ' '; n--) ;
	    if (!n) n = cols;
	    next = s + n;
	    if (*next == ' ') next++;
	} else {
	    if (*next == '\r') next++;
	    if (*next == '\n') next++;
	}
	base = y + SHADOW + TEXT_MARGIN + lines++ * line + font_ascent(f);
	font_draw(f, x + SHADOW + TEXT_MARGIN, base, s, n, black);
	s = next;
    }
    canvas_window(NULL);
    scrollbar(x + w + SCROLL_GAP, y, h, 0, rows, lines);
    if (!wrap) scrollbar(x, y + h + SCROLL_GAP, w, 1, cols, longest);
}

static void toggle(int x, int y, int size, LO_FormElementData *d)
{
    LO_Color top, bottom, select, fill;
    int on = d->ele_toggle.toggled, i, half, s = size - 4;

    draw_shadow_colors(grey, &top, &bottom, &select);
    fill = on ? select : grey;
    canvas_fill(x, y, size, size, grey);
    x += 2;
    y += 2;
    if (d->type == FORM_TYPE_CHECKBOX) {
	canvas_fill(x, y, s, s, fill);
	draw_bevel(x, y, s, s, SHADOW, on ? bottom : top, on ? top : bottom);
	return;
    }
    s |= 1;			/* a diamond, one of many */
    for (i = 0; i < s; i++) {
	LO_Color edge = (i <= s / 2) == !on ? top : bottom;
	int left = s / 2 - (i <= s / 2 ? i : s - 1 - i);
	half = s - 2 * left;
	canvas_fill(x + left, y + i, half, 1, edge);
	canvas_fill(x + left + SHADOW, y + i, half - 2 * SHADOW, 1, fill);
    }
}

static void list(Font *f, int x, int y, int w, int h, LO_FormElementData *d)
{
    int line = font_ascent(f) + font_descent(f), rows = list_rows(d), i;
    int count = options(d) ? d->ele_select.option_cnt : 0;
    XP_Rect in;

    if (rows < count) {
	w -= SCROLL_GAP + SCROLLBAR;
	scrollbar(x + w + SCROLL_GAP, y, h, 0, rows, count);
    }
    well(x, y, w, h, white);
    in.left = x + SHADOW; in.top = y + SHADOW;
    in.right = x + w - SHADOW; in.bottom = y + h - SHADOW;
    canvas_window(&in);
    for (i = 0; i < rows && i < count; i++) {
	const char *s = text_or(options(d)[i].text_value, "");
	int top = y + SHADOW + LABEL_MARGIN + i * line, on = options(d)[i].selected;

	if (on) canvas_fill(x + SHADOW, top, w - 2 * SHADOW, line, black);
	font_draw(f, x + SHADOW + LABEL_MARGIN, top + font_ascent(f), s, strlen(s), on ? white : black);
    }
    canvas_window(NULL);
}

static void menu(Font *f, int x, int y, int w, int h, LO_FormElementData *d)
{
    int size = font_ascent(f) + font_descent(f), i, chosen = 0;
    const char *s;

    raised(x, y, w, h, 1, grey);
    if (options(d) && d->ele_select.option_cnt > 0) {
	for (i = 0; i < d->ele_select.option_cnt; i++)
	    if (options(d)[i].selected) chosen = i;
	s = text_or(options(d)[chosen].text_value, "");
	font_draw(f, x + 1 + LABEL_MARGIN, y + (h - size) / 2 + font_ascent(f), s, strlen(s), black);
    }
    size = size * 2 / 3;
    arrow(x + w - size - 4, y + (h - size) / 2, size, 'd');
}

static void button(Font *f, int x, int y, int w, int h, const char *s, LO_Color fg, LO_Color bg)
{
    int len = strlen(s);

    raised(x, y, w, h, SHADOW, bg);
    font_draw(f, x + (w - font_width(f, s, len)) / 2,
	      y + (h - font_ascent(f) - font_descent(f)) / 2 + font_ascent(f), s, len, fg);
}

void form_draw(LO_FormElementStruct *form, int x, int y)
{
    LO_FormElementData *d = form->element_data;
    int w = form->width, h = form->height - 2 * ABOVE, browse;
    LO_Color fg = form->text_attr->fg, bg = form->text_attr->bg, top, bottom, unused;
    Font *f;

    if (!d) return;
    f = form_font(form);
    y += ABOVE;
    if (d->type == FORM_TYPE_CHECKBOX || d->type == FORM_TYPE_RADIO) {
	toggle(x, y, w, d);
	return;
    }
    x += RING; y += RING; w -= 2 * RING; h -= 2 * RING;
    switch (d->type) {
      case FORM_TYPE_FILE:
	browse = font_width(f, BROWSE, strlen(BROWSE)) + 2 * EDGE - 2 * RING;
	button(f, x + w - browse, y, browse, h, BROWSE, black, grey);
	w -= browse + BROWSE_GAP + 2 * RING;
	/* fall through */
      case FORM_TYPE_TEXT:
      case FORM_TYPE_PASSWORD:
	text_field(f, x, y, w, h, text_or(d->ele_text.current_text, text_or(d->ele_text.default_text, "")),
		   d->type == FORM_TYPE_PASSWORD);
	break;
      case FORM_TYPE_READONLY:
	text_field(f, x, y, w, h, text_or(d->ele_minimal.value, ""), 0);
	break;
      case FORM_TYPE_TEXTAREA:
	text_area(f, x, y, w, h, d);
	break;
      case FORM_TYPE_SELECT_ONE:
	menu(f, x, y, w, h, d);
	break;
      case FORM_TYPE_SELECT_MULT:
	list(f, x, y, w, h, d);
	break;
      default:
	if (!memcmp(&fg, &bg, sizeof fg)) fg = black;
	if (d->type == FORM_TYPE_SUBMIT) {	/* the default button, in its own groove */
	    draw_shadow_colors(bg, &top, &bottom, &unused);
	    draw_bevel(x, y, w, h, 1, bottom, top);
	    x += DEFAULT_RING; y += DEFAULT_RING;
	    w -= 2 * DEFAULT_RING; h -= 2 * DEFAULT_RING;
	}
	button(f, x, y, w, h, label(d), fg, bg);
	break;
    }
}
