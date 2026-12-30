/*
 * render: draw an HTML file with Netscape's 1998 engine, as a PNG.
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "xp.h"
#include "layout.h"
#include "host.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_SIMD
#include "stb_image_write.h"

#define MAX_SIDE 0x7FFF		/* the compositor's largest coordinate */

int main(int argc, char **argv)
{
    MWContext *cx;
    int c, w, h;

    while ((c = getopt(argc, argv, "w:h:v")) != -1) {
	if (c == 'w') host_width = atoi(optarg);
	else if (c == 'h') host_height = atoi(optarg);
	else if (c == 'v') host_trace = 1;
	else goto usage;
    }
    if (optind != argc - 2 || host_width < 1 || host_height < 1 ||
	host_width > MAX_SIDE || host_height > MAX_SIDE) {
usage:	fprintf(stderr, "usage: render [-w width] [-h height] [-v] page.html out.png\n"
			"  The picture grows past the window (640x480) to fit the whole page.\n"
			"  -v  report stubbed calls\n");
	return 2;
    }
    if (!(cx = host_load(argv[optind]))) return 1;

    w = host_doc_width > host_width ? host_doc_width : host_width;
    h = host_doc_height > host_height ? host_doc_height : host_height;
    if (w > MAX_SIDE || h > MAX_SIDE) {
	fprintf(stderr, "render: page is %dx%d; drawing only the first %d pixels\n", w, h, MAX_SIDE);
	if (w > MAX_SIDE) w = MAX_SIDE;
	if (h > MAX_SIDE) h = MAX_SIDE;
    }
    if (!draw_page(cx, w, h)) { fprintf(stderr, "render: out of memory\n"); return 1; }
    if (!stbi_write_png(argv[optind + 1], w, h, 4, canvas.px, w * 4)) {
	fprintf(stderr, "render: cannot write %s\n", argv[optind + 1]);
	return 1;
    }
    return 0;
}
