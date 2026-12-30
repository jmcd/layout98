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

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "xp.h"
#include "layout.h"
#include "host.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma GCC diagnostic pop

#ifndef FONT_DIR
#define FONT_DIR "fonts"
#endif

enum { SERIF, SANS, MONO, FAMILIES };

typedef struct { int advance, x, y, w, h; uint8 *coverage; } Glyph;
struct Font {
    struct Font *next;
    int face, px;
    Charset *charset;
    int ascent, descent;
    float scale;
    Glyph *glyph[256];
};

static stbtt_fontinfo *load(int face)
{
    static const char *family[] = { "Serif", "Sans", "Mono" };
    static const char *style[] = { "Regular", "Bold", "Italic", "BoldItalic" };
    static stbtt_fontinfo faces[FAMILIES * 4];
    static int loaded[FAMILIES * 4];
    const char *dir = getenv("LAYOUT98_FONTS");
    char path[1024];
    unsigned char *data = NULL;
    long size;
    FILE *f;

    if (loaded[face]) return &faces[face];
    snprintf(path, sizeof path, "%s/Liberation%s-%s.ttf", dir ? dir : FONT_DIR,
	     family[face / 4], style[face % 4]);
    if ((f = fopen(path, "rb")) != NULL) {
	fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
	if (size > 0 && (data = malloc(size)) != NULL &&
	    fread(data, 1, size, f) != (size_t)size) { free(data); data = NULL; }
	fclose(f);
    }
    if (!data || !stbtt_InitFont(&faces[face], data, 0)) {
	fprintf(stderr, "cannot read font %s (set LAYOUT98_FONTS)\n", path);
	exit(1);
    }
    loaded[face] = 1;
    return &faces[face];
}

static Font *font_at(int face, int px, Charset *charset)
{
    static Font *fonts;
    Font *f;
    int up, down, gap;

    for (f = fonts; f; f = f->next)
	if (f->face == face && f->px == px && f->charset == charset) return f;
    if (!(f = calloc(1, sizeof *f))) { fprintf(stderr, "out of memory\n"); exit(1); }
    f->face = face;
    f->px = px;
    f->charset = charset;
    f->scale = stbtt_ScaleForMappingEmToPixels(load(face), px);
    stbtt_GetFontVMetrics(load(face), &up, &down, &gap);
    f->ascent = (int)ceil(up * f->scale - 0.01);
    f->descent = (int)ceil(-down * f->scale - 0.01);
    f->next = fonts;
    return fonts = f;
}

static Glyph *glyph(Font *f, unsigned char c)
{
    stbtt_fontinfo *info = load(f->face);
    Glyph *g = f->glyph[c];
    int u, id, advance, lsb;

    if (g) return g;
    if (!(g = calloc(1, sizeof *g))) { fprintf(stderr, "out of memory\n"); exit(1); }
    f->glyph[c] = g;
    u = f->charset->unicode[c];
    if (u < ' ' || (u >= 0x7F && u < 0xA0)) return g;		/* control characters take no room */
    id = stbtt_FindGlyphIndex(info, u);
    stbtt_GetGlyphHMetrics(info, id, &advance, &lsb);
    g->advance = (int)floor(advance * f->scale + 0.5);	/* whole pixels, like X fonts */
    g->coverage = stbtt_GetGlyphBitmap(info, f->scale, f->scale, id,
				       &g->w, &g->h, &g->x, &g->y);
    return g;
}

/* The first family in a FACE list that we have something like. */
static int family_named(const char *list, int otherwise)
{
    static const struct { const char *name; int family; } known[] = {
	{ "courier", MONO }, { "mono", MONO }, { "fixed", MONO }, { "lucida console", MONO },
	{ "sans", SANS }, { "arial", SANS }, { "helvetica", SANS }, { "verdana", SANS },
	{ "geneva", SANS }, { "tahoma", SANS },
	{ "times", SERIF }, { "serif", SERIF }, { "georgia", SERIF }, { "palatino", SERIF } };
    char name[64];
    size_t i, n;

    while (list && *list) {
	while (*list == ',' || isspace((unsigned char)*list)) list++;
	for (n = 0; *list && *list != ','; list++)
	    if (n < sizeof name - 1) name[n++] = tolower((unsigned char)*list);
	name[n] = 0;
	for (i = 0; i < sizeof known / sizeof *known; i++)
	    if (strstr(name, known[i].name)) return known[i].family;
    }
    return otherwise;
}

/*
 * Netscape for Unix: size 3 is 12 point, or 10 for fixed width, and each size
 * is a fifth of that more or less (fe_ConvertHTMLSizeToPointSize in
 * cmd/xfe/fonts.c).  A point is 96/72 pixels.
 */
int font_pixels(LO_TextAttr *attr)
{
    int fixed = (attr->fontmask & LO_FONT_FIXED) && !attr->font_face;
    double points = attr->point_size;
    int px;

    if (points <= 0) points = (fixed ? 10 : 12) * (1 + (attr->size - 3) * 0.2);
    px = (int)(points * 96 / 72 + 0.5);
    return px < 1 ? 1 : px > 1000 ? 1000 : px;
}

Font *font_for(LO_TextAttr *attr)
{
    int bold = attr->font_weight ? attr->font_weight >= 600
				 : (attr->fontmask & LO_FONT_BOLD) != 0;
    int family = attr->fontmask & LO_FONT_FIXED ? MONO : SERIF;

    if (attr->font_face) family = family_named(attr->font_face, family);
    return font_at(family * 4 + bold + (attr->fontmask & LO_FONT_ITALIC ? 2 : 0),
		   font_pixels(attr), charset_by_id(attr->charset));
}

int font_pixels_of(Font *f) { return f->px; }
int font_ascent(Font *f) { return f->ascent; }
int font_descent(Font *f) { return f->descent; }
int font_x_height(Font *f) { return -glyph(f, 'x')->y; }

int font_width(Font *f, const char *s, int len)
{
    int w = 0;
    while (len-- > 0) w += glyph(f, *s++)->advance;
    return w;
}

void font_draw(Font *f, int x, int y, const char *s, int len, LO_Color c)
{
    while (len-- > 0) {
	Glyph *g = glyph(f, *s++);
	if (g->coverage) canvas_mask(x + g->x, y + g->y, g->w, g->h, g->coverage, c);
	x += g->advance;
    }
}
