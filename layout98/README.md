# layout98

Netscape's HTML parser and layout engine from the 1998-03-31 source release,
with a small front end. `make serve` opens pages from the Web in a browser, with the
engine compiled to WebAssembly: type an address, or choose a year to see a page as the
Web Archive kept it. Pictures, scripts, style sheets and frames load, links work and forms are
sent. Around the page are the toolbars of Netscape Communicator 4 on Unix. On 64-bit Linux, `render` draws a page to a PNG and
`boxes` prints where everything on it lands. Scripts run on `../js98`, Netscape's
JavaScript engine from the same release.

    make serve        # then open http://localhost:8098/ (PORT=n to change)
    make -j8 check-web

    make
    build/debug/render [-w width] [-h height] [-v] tests/simple.html out.png
    build/debug/boxes [-w width] [-a] [-v] tests/simple.html
    make check        # debug and AddressSanitizer builds, and the proxy

The window is 640x480 unless `-w` and `-h` say otherwise, and the picture grows
to fit the whole page. `-a` also prints line breaks and structural markers; `-v`
reports each call into a stubbed library.

## In a browser

Needs Python 3.9 or later and [Emscripten](https://emscripten.org/) (7.0.5 was used): `emcc` on the PATH,
or emsdk in `~/.local/lib/emsdk`. `make web` builds `build/wasm/web`, a folder
that any web server can serve, though pages from the Web need `serve.py`; opening
`index.html` as a file does not work.

`.github/workflows/pages.yml` builds, tests and publishes that folder at
<https://jmcd.co/layout98/> after each push to `main`. Under any name but `localhost` and
`127.0.0.1` there is no `serve.py`, so the page shows `web/pages/noweb.html` in place of the Web
and leaves out "as of".

- `serve.py`: serves that folder, and fetches from the Web for it; see "The proxy".
- `web/index.html`: the page. It fetches pages and keeps the history. Press Edit to
  edit the source; the page is laid out again when that or the width of the pane
  changes. The samples are in `web/pages/`. Those in `web98/` are invented sites in the
  styles of 1998, with pictures of our own. `africa/` is a real one; see "The White House's pages".
  `nets30.gif` is Netscape's own "Netscape Now!" button, from
  <https://sillydog.org/netscape/>; our licence does not cover it.
- `web/toolbars.js`, `web/window.css`, `web/icons/`: the window around the page; see
  "The toolbars".
- `web/loader.js`: gets files through `serve.py`, at most four at a time, and keeps
  64 MB of them, so that Back and resizing fetch nothing. Reload forgets them, and
  `stop()` drops what is on its way.
- `web/charset.js`: character sets.
- `web/view.js`, `web/view.css`: shows a page, and passes on the mouse and keyboard.
- `web/engine.js`: `loadEngine()` gives `open(bytes, {width, height, address, ask, files, charset})`,
  which returns a `Page` with its pixels, links and form controls, and those of each
  `Frame` in it. It also runs in node. `ask` answers a script's `alert`, `confirm` and `prompt`; the browser's own
  dialogs do otherwise. `files` is where linked files come from.
- `web/document.js`: makes what came from the Web into a document that can be opened.
- `host/web.c`: the functions it calls in the WebAssembly module.

Layout and the front end keep a page's state in global variables, so every page
in the window gets a new module instance, which lives as long as the page is on show.
Its frames share that instance. Compiled
code and font files are shared, and a page takes a few milliseconds. The fonts are
fetched whole (4.2 MB) and put in Emscripten's in-memory file system, where
`font.c` opens them as usual.

**Scrolling.** The whole document is drawn once on one canvas, and the browser
scrolls it. When something changes, only the rectangle that the engine painted
again is copied (`draw_changed`).

**Links.** The mouse goes to `CL_DispatchEvent`, as it did in Netscape. The
compositor picks the layer, layout offers the event to scripts (`ET_SendEvent`)
and, unless one refuses, `FE_HandleLayerEvent` in `host/event.c` finds and
follows the link. `FE_GetURL` only notes the request, which `Page.request()` hands
to the page around it.

**Forms.** The engine keeps the value of every control and draws it. Over each lies
an invisible HTML control that supplies the keyboard, focus, selection, clipboard,
input methods and accessibility; drawing those ourselves would mean writing a text
editor. Only a text field being edited shows its HTML control, in the same font and
place. The list that drops from a menu is the browser's. Netscape's own code
(`LO_SubmitForm`, `NET_AddLOSubmitDataToURLStruct`) builds the request, which goes out
through the proxy.

**Frames.** Each has an `MWContext` of its own, in the same module instance, because
scripts reach other frames through `parent` and `frames`. What the front end knows of
one is a `Pane` (`host/host.h`); in the browser that is a `Frame` in `engine.js` and an
element that scrolls in `view.js`. Layout decides where frames go and calls
`FE_MakeGridWindow`. A frame's first page is a file like any other (`FETCH_FRAME`), so
`onLoad` of the frameset waits for it. Later ones come from `Frame.request()`: `go_to` in
`host/event.c` finds the frame that a link, form or script named, by Netscape's rules.
When there is none of that name, the page goes into the whole window. An edge
that is let go of moves (`LO_MoveGridEdge`), and the frames beside it open their pages
again to fit.

**Back.** `Page.snapshot()` says which document each frame has, how far it is scrolled and
what is filled in; the history in `index.html` is a list of these. Going back within a
frameset, `restore()` changes only the frames that differ. What scripts load into
a frame before anyone has used the page does not become a step of its own.

**Resizing** opens the page again and puts back what was filled in, as Back does.
Its scripts then run again from the start, `alert` boxes included, and forget what
they knew. So do they after each pause in editing the HTML.
`LO_RelayoutOnResize` is not used: on several pages in `tests/` it draws something
else than a fresh layout does, even at the same width.

**Loading.** The HTML goes in whole, and layout stops by itself at a script, style
sheet or unsized image. `NET_GetURL` in `host/fetch.c` puts each file on a list.
`Page` takes requests from it, and calls `onFiles` when some have come; the next
`Page.timers()` hands them over, and layout goes on. `onLoad` waits for the last.
What is in the cache is handed over inside `open()`, before time starts, so that a
page whose files are all there always comes out the same.

One case cannot wait: a script that calls `document.write` and needs an answer from a
layout that itself needs a file. The script is on the stack, so the browser cannot be
returned to. `Page.fetchNow` then gets that file with a synchronous request, and the
tab stands still meanwhile.

**Stop**, or Esc, drops the pages on their way and, by `Page.stop()`, the files of the page
on show. The page goes on without them: missing pictures get their icon, scripts are passed
over, frames that have not come stay empty, and `onLoad` runs. What scripts ask for later is
fetched. So is what was missing if the page is opened again, as by Reload or resizing.

**Character sets.** Each frame has its own. The engine takes one byte per character. Pages in a set like that
(Latin, Cyrillic, Greek and so on) go in unchanged, with a table of what the bytes mean
(`host_unicode`), and their forms send the same bytes back. Text in any other, such as
UTF-8 or Shift_JIS, is converted to Windows-1252, and what that lacks becomes `?`;
their forms are sent in Windows-1252 too.

**Signatures.** WebAssembly stops the program when a call and its callee
disagree about arguments or result. Calls by name are checked when linking
(`--fatal-warnings`). Calls through a pointer are not: look for casts between
function types with `-Wcast-function-type-strict`. The ones that remain differ
only in what a pointer points to, or are cast back before the call.

`make check-web` draws every page in `tests/` through `engine.js` in node and
compares the pixels with `tests/*.png`, the same files the native build must
match; then again with files that come late. `tests/interact.mjs` clicks links, fills in
and submits forms, and checks what scripts make of it. `tests/loading.mjs` brings files
one at a time, and tests `loader.js` and `charset.js`. `tests/frames.mjs` tests targets, forms
and scripts between frames, going back, resizing, dragging edges and character sets. All
run twice, the second time with AddressSanitizer. None needs the Internet. `index.html`,
`toolbars.js` and `view.js` have no automated test. They were tried in Chrome, with the samples and
pages of 1996 to today, framed ones among them; `view.js` was tried in Firefox before scripts and
frames came.

### The toolbars

They follow Netscape's Motif front end, `ns/cmd/xfe`: the order of the buttons is that of
`src/BrowserFrame.cpp`; labels, tips, fonts (Liberation for Helvetica and Courier) and sizes
are from `resources`, and the shadows are worked out from the grey as Motif does.

- A button is flat until the mouse is over it. The strip at the left of a toolbar folds it away.
- The label before the address says "Go To:" once it is edited; Return goes there. The icon
  beside it can be dragged, as a link to the page.
- The status bar tells how loading goes, and what a link, button or script has to say. The bar in it
  runs to and fro until the page has come, then shows how many of its files have.
- Search is disabled, because the page it opened is gone.
- Open, for a file, is from the Composer's toolbar, as there is no menu bar; "as of" is our own.
- Left out: Images, which Netscape hides when it loads them by itself; Security, which
  this release was built without; and Bookmarks.
- In a narrow window the buttons are pictures only, a setting that Netscape had.

**The logo** is the one in this release, the word "Animation" scattering into dots (`icons/anim/main`).
Netscape kept its own, the N over the horizon, out of the source, and the licence (`LICENSE`, amendment
III) gives no right to use that or the name as a trademark. Do not put it here. The placeholder and
the icons came with the source and are under its licence, the NPL (`ns/cmd/xfe/icons/README`).
The icons are copied unchanged. The logo's 35 pictures were put side by side with ImageMagick:

    magick ns/cmd/xfe/icons/anim/main/AnimHuge*.gif +append -strip PNG8:AnimHuge.png

and `AnimSm*.gif` likewise. As in Netscape, pressing it opens Mozilla's home page.

## The proxy

A web page may not read other sites, so `serve.py` fetches for it: `POST /fetch`,
described at its top. It must not let other web sites reach this computer or its
network, so it

- listens on 127.0.0.1, and answers only to the names `localhost` and `127.0.0.1`;
- takes requests only from its own pages, by the `Origin` and `Sec-Fetch-Site` headers;
- refuses a host if any of its addresses is private, local or this computer's own, and
  connects to the very address it checked. Every redirect is checked again;
- sends nothing about you but the address, the page you came from and what a form holds.
  There are no cookies.

With a year chosen, every address is looked up in the [Web Archive](https://web.archive.org/)
as of then, and redirects lead back to the original addresses, so the engine never sees the
archive's. Its copies of a page's files can be years apart, or missing. It refuses
computers that connect too often; the proxy uses its connections again and leaves the
archive alone for a minute or more once refused.

`tests/proxy.py`, part of `make check`, runs it against servers of its own.

## The White House's pages

`web/pages/africa/` is part of the site that the White House made for President Clinton's trip to
Africa in March and April 1998. It comes from the National Archives' copy,
<https://clintonwhitehouse2.archives.gov/Africa/>. As work of the United States government it is
in the public domain there, and our licence does not cover it. It is not connected with or
endorsed by the White House or the National Archives.

Changed: the Archives' banner and tracking script are gone, a note at the end says what the page
is, pictures are in the same folder, and links to parts that are not here lead to the Archives.
`country.html` was the same as `ghana.html`. `follow.html` is left out for the signature in it.

## Images

`modules/libimg`, `jpeg` and `modules/zlib` are Netscape's: GIF with animation, JPEG, PNG
and XBM. `host/image.c` gives the library its pixmaps, and the icons for images that are
missing or broken. The native programs read `file:` addresses from disk and show the
first picture of an animation.

These decoders are from 1998 and read whatever the Web sends. In the browser they are
confined to the WebAssembly module; do not give the native programs files you do not trust.

## Scripts and style sheets

`lib/libmocha` is Netscape's glue between pages and JavaScript: the objects (`lm_*.c`)
and the messages between scripts and the rest (`et_mocha.c`, `et_moz.c`). Style
sheets go the same way, for the engine turns `H1 {font-size: 40pt}` into
`document.tags.H1.fontSize = "40pt"` and runs it.

**Taking turns.** Netscape ran scripts on a thread of their own, and the two sides
posted events to each other and waited for answers. Here is one thread, so
`host/script.c` replaces the queues, locks and threads beneath that code:

- What layout has for scripts (run this, offer that click) only joins a queue.
  `script_run()` empties it once layout has returned, so a script never finds
  layout half way through something.
- What a script wants from layout and needs an answer to is called at once.
- `document.write` waits in a loop of its own for the text to be laid out, which
  can mean running a script that was just written. `PR_Wait` runs events meanwhile.

So `ET_SendEvent` returns before the script has heard of the event, and the function
passed to it does the rest, later. Whatever starts something in `host/` must call
`script_run()` or `host_settle()` afterwards; `finish()` in `host/web.c` does so after
each call from the page, then brings the canvas and the list of controls up to date.

**Events** reach a control after it changed, as in Netscape's Motif front end:
`onChange` hears of typing when the field loses the focus or the form is submitted.
A checkbox or radio button springs back if its `onClick` returns false. A key that a
script refuses is not typed.

**Timers** stand still in `boxes` and `render`, and in a browser until `open()` has
handed over the files that are there already: only those due at once run, so that
pictures do not depend on speed. After that a page keeps real time, even while it waits
for files. `Page.timers()` runs what is due and says when to call it next.

**Mistakes** in scripts go to `Page.messages`, which the page shows in a red box.
Natively they go to stderr, as do dialogs, which count as answered with OK.

Behaviour that looks wrong but is Netscape's:

- Styles on `LI` reach only the bullet, and `LI EM {...}` matches nothing.
- After a JavaScript style sheet, `STYLE=` attributes are read as JavaScript too.
- In a layer, `document` is the layer's; `window.document` is the page's.
- Text that one `document.write` puts after a nested `<SCRIPT>` appears only when the
  outer script ends, after whatever that writes next.

## How drawing works

Layout never touches pixels. It calls the front end through a table of
functions, `ContextFuncs` (`include/mk_cx_fn.h`): `DisplayText`, `DisplayTable`,
`DisplayHR` and so on. Netscape's compositor (`lib/liblayer`) decides what to
paint, in what order and with what clipping. It is required: only its layers
draw page and cell backgrounds.

`draw.c` and `form.c` implement those calls, following Netscape's Motif front
end (`ns/cmd/xfe`) for how things look: grey pages, etched rules, and borders
stippled in black and white on pages that set a background.

## What is here

- `lib/`, `include/`, `modules/`, `js/`, `nsprpub/`, `sun-java/`, `nav-java/`:
  Netscape's files, holding only what the build uses. `../js98` supplies the
  portable runtime. Changes are marked `layout98:`:
  - `laytext.c` moved text using pointers cut to 32 bits.
  - `layout.h` lets the element arenas be switched off, because they hide
    overruns from AddressSanitizer.
  - `laylayer.c` put the background of a cell above those of tables nested in
    it, hiding them.
  - `layimage.c` shrank a background to the size of the missing-image icon.
  - `layspace.c` never read the height of a spacer given as a percentage.
  - `pa_mdl.c` read before the start of a tag with no text, such as the copy
    made of a bare `<SELECT>`.
  - `stystack.c`, `stystack.h` and `libstyle.c` called functions through pointers
    of another type.
  - `layutil.c`: an element's `line_height` was whatever the memory held until its line was
    shown, and stayed so on the last line of a cell laid out twice, so its links could be
    underlined at the wrong height.
  - `mkutils.c` holds only the functions that encode a submitted form.
  - `laytable.c` and `laytags.c` dropped the style of a tag that was still open when
    a table, or a paragraph with a border, was laid out a second time.
  - `layrelay.c` did not center or right-align the last line of a cell or caption laid out
    a second time, as those in a table with a `WIDTH` are.
  - `layrelay.c` crashed on a `<MULTICOL>` in a cell laid out a second time, if text came
    right before it, or if it was empty or never closed.
  - `laytable.c` did not wrap the text of a nested table again when its columns got narrower, if
    the cell around it had a `WIDTH`, so the text stuck out.
  - `laytags.c` kept the indent of a nested list for what came after it, if the list ended
    with a table, a rule or anything else that ends its own line.
  - `laytags.c` let `<PRE>`, `<LISTING>` and `<ADDRESS>` run on from the text before them, and
    into the text after them, in a cell laid out a second time.
  - `libmocha`: certificates, Java and signed scripts are left out. A link's text
    ran on into the next element's, `new Option(..., true)` used a variable that was
    never set, growing `select.length` wrote to freed memory, a new selected option
    left the old one selected too, and `routeEvent` could call its own caller.
    `image.complete` stayed false if a script first looked after the image had loaded.
  - `layimage.c` also decoded an image with a width in percent at that many pixels, and
    `laytext.c` took byte 160 for the non-breaking space in every character set.
  - `libstyle`: a style sheet that could not be read spoiled the next one, and one with
    a very long comment or address ended the program.
  - `xp_str.c` read before its tables for characters above 127.
  - `libimg` overran buffers on damaged GIFs and XBMs and when scaling, garbled scaled
    images with an alpha channel, and did not survive a damaged PNG. The descriptions for
    `about:` pages are left out.
- `host/front.c`: the front end's table, text measurement, frames and timers.
- `host/draw.c`: page elements and the compositor.
- `host/fetch.c`: the files a page is made of. `host/image.c`, `host/icons.c`: pictures.
- `host/form.c`: form controls, measured and drawn like Motif's, and their state.
- `host/event.c`: the mouse, links, submitted forms and `<META HTTP-EQUIV=Refresh>`.
- `host/script.c`: what `libmocha` stands on: turns, `javascript:` addresses,
  `document.open`, cookies and error messages.
- `host/canvas.c`: an RGBA pixel buffer with clipping; `host/region.c`: the
  `FE_*Region` calls the compositor clips with.
- `host/font.c`: text. Measuring and drawing share the same glyphs.
- `host/page.c`: loads a page. `host/boxes.c` and `host/render.c` are the two
  native programs.
- `host/services.c`: small versions of the network, history, preferences and
  character-set calls. One byte per character.
- `host/stubs.c`: everything else layout and scripts call. Each function returns 0 and has
  the signature in Netscape's header.
- `fonts/`: Liberation 2.1.5 Serif, Sans and Mono, the same widths as Times,
  Arial and Courier. SIL Open Font License (`fonts/LICENSE`); a modified copy,
  including a subset, must not be called Liberation. The build records this
  folder's path; set `LAYOUT98_FONTS` to use another.
- `jpeg/` is based on the work of the Independent JPEG Group (`jpeg/README`); `modules/libimg/png` is libpng 0.95 and `modules/zlib` zlib, each
  under the licence in its headers.
- `third_party/`: `stb_truetype.h` 1.28 and `stb_image_write.h` 1.19, public
  domain.

## What is missing

- **Scripts**: no Java, plug-ins or signed scripts. `<SCRIPT ARCHIVE>` is
  not fetched, and `@import` does nothing, as in Netscape's own source. Cookies last only
  as long as the page and are never sent.
  `window.open` returns null and loads the address in the same window. `onUnload`
  does not run when leaving, nor `onMove` or `onResize`. `history.length` is 0. A script
  that never ends blocks the tab.
- **Loading**: a page shows only once all of its HTML has come. Passwords (HTTP's own),
  `ftp:` and `mailto:` do not work. Pages of today load, but mostly fall apart: Netscape 4
  knows little of their HTML, CSS and scripts.
- **Frames**: an edge that was dragged is back in its place when the window is resized or
  its frameset is opened again, as by Back from elsewhere. Resizing opens every frame's page
  again, so its scripts start afresh. There is one window: a target that names another, or
  `_blank`, replaces the whole page.
- **Layers** are positioned and stacked, but only lightly tested. Form controls
  always sit above them, as they did on Unix.
- Form control sizes use Motif's defaults and have not been compared with a
  running Netscape.
- Pages are cut off at 32767 pixels, the compositor's limit.
- **In the browser**, links cannot be reached
  with the keyboard, visited links look like
  others, and text on the page cannot be selected. The engine runs on the page's
  main thread, so a page that takes long to lay out blocks the tab.

`tests/*.out` and `tests/*.png` are this program's own output, checked by eye.
They catch changes; they do not prove that Netscape 4 gave the same result.
After an intended change, run `tests/run.sh build/debug update` and look at them.
