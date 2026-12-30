/*
 * Form controls, sized and drawn like the Motif widgets that ns/cmd/xfe/forms.c
 * created.  Measurements are Motif's defaults, colours those in
 * ns/cmd/xfe/resources.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xp.h"
#include "libi18n.h"
#include "csid.h"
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

/*
 * What a Motif widget remembered.  Layout keeps the pointer with the control's
 * data, in FE_Data, and carries it along when it makes the control's element
 * again.  Radio buttons, checkboxes and options keep their state in the data.
 */
typedef struct {
    char *typed;		/* NULL until the text is edited */
    int submits;		/* Return submits the form */
    int first, left;		/* the line and column scrolled to */
    int pressed;		/* the mouse is holding a button down */
} State;

static State *state(LO_FormElementData *d)
{
    if (!d->ele_minimal.FE_Data && !(d->ele_minimal.FE_Data = calloc(1, sizeof(State)))) {
	fprintf(stderr, "out of memory\n");
	exit(1);
    }
    return d->ele_minimal.FE_Data;
}

/* The text shown by any control that shows text. */
const char *form_text(LO_FormElementStruct *form)
{
    LO_FormElementData *d = form->element_data;

    if (state(d)->typed) return state(d)->typed;
    if (d->type == FORM_TYPE_TEXTAREA) return text_or(d->ele_textarea.default_text, "");
    if (is_text(d->type) && d->type != FORM_TYPE_READONLY)
	return text_or(d->ele_text.default_text, "");
    return label(d);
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
	if (!d->ele_select.FE_Data) {
	    for (i = 0; options(d) && i < d->ele_select.option_cnt; i++)
		options(d)[i].selected = options(d)[i].def_selected;
	    state(d);
	}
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

/* A scroll bar showing `seen' of `all' lines, starting with `first'. */
static void scrollbar(int x, int y, int length, int across, int first, int seen, int all)
{
    LO_Color top, bottom, trough;
    int a = SCROLLBAR - 2 * SHADOW, track = length - 2 * (SHADOW + a + 1), slider, at = 0;

    draw_shadow_colors(grey, &top, &bottom, &trough);
    if (track < 0) track = 0;
    slider = all > seen && all > 0 ? track * seen / all : track;
    if (slider < 6) slider = track < 6 ? track : 6;
    if (all > seen) at = (track - slider) * (first < all - seen ? first : all - seen) / (all - seen);
    if (across) {
	canvas_fill(x, y, length, SCROLLBAR, trough);
	draw_bevel(x, y, length, SCROLLBAR, SHADOW, bottom, top);
	arrow(x + SHADOW, y + SHADOW, a, 'l');
	arrow(x + length - SHADOW - a, y + SHADOW, a, 'r');
	raised(x + SHADOW + a + 1 + at, y + SHADOW, slider, a, SHADOW, grey);
    } else {
	canvas_fill(x, y, SCROLLBAR, length, trough);
	draw_bevel(x, y, SCROLLBAR, length, SHADOW, bottom, top);
	arrow(x + SHADOW, y + SHADOW, a, 'u');
	arrow(x + SHADOW, y + length - SHADOW - a, a, 'd');
	raised(x + SHADOW, y + SHADOW + a + 1 + at, a, slider, SHADOW, grey);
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

static void text_area(Font *f, int x, int y, int w, int h, LO_FormElementStruct *form)
{
    LO_FormElementData *d = form->element_data;
    const char *s = form_text(form);
    int first = state(d)->first, left = state(d)->left;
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
	base = y + SHADOW + TEXT_MARGIN + (lines++ - first) * line + font_ascent(f);
	if (lines > first && n > left)
	    font_draw(f, x + SHADOW + TEXT_MARGIN, base, s + left, n - left, black);
	s = next;
    }
    canvas_window(NULL);
    scrollbar(x + w + SCROLL_GAP, y, h, 0, first, rows, lines);
    if (!wrap) scrollbar(x, y + h + SCROLL_GAP, w, 1, left, cols, longest);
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
    int count = options(d) ? d->ele_select.option_cnt : 0, first = state(d)->first;
    XP_Rect in;

    if (rows < count) {
	w -= SCROLL_GAP + SCROLLBAR;
	scrollbar(x + w + SCROLL_GAP, y, h, 0, first, rows, count);
    }
    well(x, y, w, h, white);
    in.left = x + SHADOW; in.top = y + SHADOW;
    in.right = x + w - SHADOW; in.bottom = y + h - SHADOW;
    canvas_window(&in);
    for (i = first; i < first + rows && i < count; i++) {
	const char *s = text_or(options(d)[i].text_value, "");
	int top = y + SHADOW + LABEL_MARGIN + (i - first) * line, on = options(d)[i].selected;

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

static void button(Font *f, int x, int y, int w, int h, const char *s, LO_Color fg, LO_Color bg,
		   int pressed)
{
    int len = strlen(s);
    LO_Color top, bottom, select;

    if (pressed) {
	draw_shadow_colors(bg, &top, &bottom, &select);
	canvas_fill(x, y, w, h, select);
	draw_bevel(x, y, w, h, SHADOW, bottom, top);
    } else raised(x, y, w, h, SHADOW, bg);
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
	button(f, x + w - browse, y, browse, h, BROWSE, black, grey, state(d)->pressed);
	w -= browse + BROWSE_GAP + 2 * RING;
	/* fall through */
      case FORM_TYPE_TEXT:
      case FORM_TYPE_PASSWORD:
	text_field(f, x, y, w, h, form_text(form), d->type == FORM_TYPE_PASSWORD);
	break;
      case FORM_TYPE_READONLY:
	text_field(f, x, y, w, h, form_text(form), 0);
	break;
      case FORM_TYPE_TEXTAREA:
	text_area(f, x, y, w, h, form);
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
	button(f, x, y, w, h, label(d), fg, bg, state(d)->pressed);
	break;
    }
}

/* ---- what layout asks of a control ---- */

/* The text as the form sends it: with WRAP=HARD, broken where it is on screen. */
static char *sent_text(LO_FormElementStruct *form)
{
    LO_FormElementData *d = form->element_data;
    char *s;

    if (d->type == FORM_TYPE_TEXTAREA && d->ele_textarea.auto_wrap == TEXTAREA_WRAP_HARD &&
	(s = (char *)XP_WordWrap(CS_LATIN1, (unsigned char *)form_text(form),
				 d->ele_textarea.cols, 0)) != NULL)
	return s;
    return XP_STRDUP(form_text(form));
}

static void GetFormElementValue(MWContext *cx, LO_FormElementStruct *form, XP_Bool remove)
{
    LO_FormElementData *d = form->element_data;
    PA_Block *text = NULL, usual = NULL;

    if (remove) draw_forget(form);
    if (!d) return;
    if (d->type == FORM_TYPE_TEXTAREA) {
	text = &d->ele_textarea.current_text;
	usual = d->ele_textarea.default_text;
    } else if (is_text(d->type) && d->type != FORM_TYPE_READONLY) {
	text = &d->ele_text.current_text;
	usual = d->ele_text.default_text;
    }
    if (!text) return;
    if (*text && *text != usual) XP_FREE(*text);
    *text = (PA_Block)sent_text(form);
}

static void ResetFormElement(MWContext *cx, LO_FormElementStruct *form)
{
    LO_FormElementData *d = form->element_data;
    State *s;
    int i;

    if (!d) return;
    s = state(d);
    free(s->typed);
    s->typed = NULL;
    s->first = s->left = 0;
    if (d->type == FORM_TYPE_CHECKBOX || d->type == FORM_TYPE_RADIO)
	d->ele_toggle.toggled = d->ele_toggle.default_toggle;
    if (d->type == FORM_TYPE_SELECT_ONE || d->type == FORM_TYPE_SELECT_MULT)
	for (i = 0; options(d) && i < d->ele_select.option_cnt; i++)
	    options(d)[i].selected = options(d)[i].def_selected;
    draw_again(form);
}

/* Layout has already changed the data; this was for the widget. */
static void SetFormElementToggle(MWContext *cx, LO_FormElementStruct *form, XP_Bool on)
{
    draw_again(form);
}

static void FormTextIsSubmit(MWContext *cx, LO_FormElementStruct *form)
{
    if (form->element_data) state(form->element_data)->submits = 1;
}

void FE_FreeFormElement(MWContext *cx, LO_FormElementData *d)
{
    State *s;

    if (!d) return;
    draw_forget(d);
    if (d->type == FORM_TYPE_HIDDEN || d->type == FORM_TYPE_KEYGEN) return;	/* no widget */
    if ((s = d->ele_minimal.FE_Data) != NULL) free(s->typed);
    free(s);
    d->ele_minimal.FE_Data = NULL;
}

void form_functions(ContextFuncs *f)
{
    f->GetFormElementInfo = form_measure;
    f->GetFormElementValue = GetFormElementValue;
    f->ResetFormElement = ResetFormElement;
    f->SetFormElementToggle = SetFormElementToggle;
    f->FormTextIsSubmit = FormTextIsSubmit;
}

/* ---- what the person does to a control ---- */

void form_type(LO_FormElementStruct *form, const char *text)
{
    State *s = state(form->element_data);

    free(s->typed);
    s->typed = strdup(text);
    draw_again(form);
}

void form_scroll(LO_FormElementStruct *form, int first, int left)
{
    State *s = state(form->element_data);

    s->first = first > 0 ? first : 0;
    s->left = left > 0 ? left : 0;
    draw_again(form);
}

void form_press(LO_FormElementStruct *form, int on)
{
    state(form->element_data)->pressed = on;
    draw_again(form);
}

void form_choose(LO_FormElementStruct *form, int option, int on)
{
    LO_FormElementData *d = form->element_data;

    if (d->type != FORM_TYPE_SELECT_ONE && d->type != FORM_TYPE_SELECT_MULT) return;
    if (options(d) && option >= 0 && option < d->ele_select.option_cnt)
	options(d)[option].selected = on;
    draw_again(form);
}

/* Turn a checkbox or radio button on or off. */
void form_toggle(MWContext *cx, LO_FormElementStruct *form, int on)
{
    LO_FormElementData *d = form->element_data;

    /* This turns the rest of the group off, but does nothing without a NAME. */
    if (d->type == FORM_TYPE_RADIO && on) LO_FormRadioSet(cx, form);
    d->ele_toggle.toggled = on;
    draw_again(form);
}

void form_click(MWContext *cx, LO_FormElementStruct *form)
{
    LO_FormElementData *d = form->element_data;

    switch (d->type) {
      case FORM_TYPE_CHECKBOX: form_toggle(cx, form, !d->ele_toggle.toggled); break;
      case FORM_TYPE_RADIO: form_toggle(cx, form, 1); break;
      case FORM_TYPE_SUBMIT: event_submit(cx, form); break;
      case FORM_TYPE_RESET: LO_ResetForm(cx, form); break;
      default: break;
    }
}

/* Everything the page around the engine needs to put a real control on top. */
void form_describe(LO_FormElementStruct *form, FormInfo *info)
{
    LO_FormElementData *d = form->element_data;
    Font *f = form_font(form);

    memset(info, 0, sizeof *info);
    info->type = d->type;
    info->form = form->form_id;
    info->layer = form->layer_id;
    info->above = ABOVE;
    info->font_px = font_pixels_of(f);
    info->line = font_ascent(f) + font_descent(f);
    info->advance = font_width(f, "0", 1);
    info->submits = state(d)->submits;
    info->first = state(d)->first;
    info->left = state(d)->left;
    switch (d->type) {
      case FORM_TYPE_CHECKBOX:
      case FORM_TYPE_RADIO:
	info->on = d->ele_toggle.toggled;
	break;
      case FORM_TYPE_FILE:
	info->browse = font_width(f, BROWSE, strlen(BROWSE)) + 2 * EDGE;
	/* fall through */
      case FORM_TYPE_TEXT:
      case FORM_TYPE_PASSWORD:
	info->max = d->ele_text.max_size;
	break;
      case FORM_TYPE_TEXTAREA:
	info->bar = SCROLL_GAP + SCROLLBAR;
	info->wrap = d->ele_textarea.auto_wrap != TEXTAREA_WRAP_OFF;
	break;
      case FORM_TYPE_SELECT_MULT:
	info->rows = list_rows(d);
	info->multiple = d->ele_select.multiple;
	if (info->rows < d->ele_select.option_cnt) info->bar = SCROLL_GAP + SCROLLBAR;
	/* fall through */
      case FORM_TYPE_SELECT_ONE:
	info->options = options(d) ? d->ele_select.option_cnt : 0;
	break;
    }
}

const char *form_option(LO_FormElementStruct *form, int i, int *on)
{
    LO_FormElementData *d = form->element_data;

    *on = options(d)[i].selected;
    return text_or(options(d)[i].text_value, "");
}
