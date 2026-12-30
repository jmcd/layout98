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

/* A page and what is in its frames, onto the page's canvas. */
static int draw_all(Pane *p)
{
    Pane *f;

    if (!host_draw(p)) return 0;
    for (f = panes; f; f = f->next) if (f->cx->grid_parent == p->cx && !draw_all(f)) return 0;
    draw_frames(p);
    return 1;
}

int main(int argc, char **argv)
{
    MWContext *cx;
    Canvas *all;
    int c;

    while ((c = getopt(argc, argv, "w:h:v")) != -1) {
	if (c == 'w') host_width = atoi(optarg);
	else if (c == 'h') host_height = atoi(optarg);
	else if (c == 'v') host_trace = 1;
	else goto usage;
    }
    if (optind != argc - 2 || host_width < 1 || host_height < 1 ||
	host_width > MAX_SIDE || host_height > MAX_SIDE) {
usage:	fprintf(stderr, "usage: render [-w width] [-h height] [-v] page.html out.png\n"
			"  The picture grows past the window (640x480) to fit the whole page,\n"
			"  but not for what is in frames.\n"
			"  -v  report stubbed calls\n");
	return 2;
    }
    if (!(cx = host_load(argv[optind]))) return 1;
    if (!draw_all(PANE(cx))) return 1;
    all = &PANE(cx)->canvas;
    if (!stbi_write_png(argv[optind + 1], all->w, all->h, 4, all->px, all->w * 4)) {
	fprintf(stderr, "render: cannot write %s\n", argv[optind + 1]);
	return 1;
    }
    return 0;
}
