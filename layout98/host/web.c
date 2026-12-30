/*
 * The WebAssembly module's entry points, called by web/engine.js.  A module
 * instance draws one page; for the next, make another instance.
 */
#include "xp.h"
#include "layout.h"
#include "host.h"

static MWContext *page;

/* Returns the pixels, or NULL with a message on stderr. */
uint8 *web_draw(const char *address, const char *html, int len, int width, int height)
{
    if (width < 1 || height < 1 || width > MAX_SIDE || height > MAX_SIDE) {
	fprintf(stderr, "the window cannot be %dx%d\n", width, height);
	return NULL;
    }
    host_width = width;
    host_height = height;
    page = host_load_html(address, html, len);
    return page && host_draw(page) ? canvas.px : NULL;
}

int web_width(void) { return canvas.w; }
int web_height(void) { return canvas.h; }
const char *web_title(void) { return page && page->title ? page->title : ""; }
