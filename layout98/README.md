# layout98

Netscape's HTML parser and layout engine from the 1998-03-31 source release,
with a small front end. `make serve` opens pages in a browser, with the engine
compiled to WebAssembly: they scroll, links work and forms can be filled in. On 64-bit Linux, `render` draws a page to a PNG and
`boxes` prints where everything on it lands.

    make serve        # then open http://localhost:8098/ (PORT=n to change)
    make -j8 check-web

    make
    build/debug/render [-w width] [-h height] [-v] tests/simple.html out.png
    build/debug/boxes [-w width] [-a] [-v] tests/simple.html
    make check        # debug and AddressSanitizer builds

The window is 640x480 unless `-w` and `-h` say otherwise, and the picture grows
to fit the whole page. `-a` also prints line breaks and structural markers; `-v`
reports each call into a stubbed library.

## In a browser

Needs [Emscripten](https://emscripten.org/) (7.0.5 was used): `emcc` on the PATH,
or emsdk in `~/.local/lib/emsdk`. `make web` builds `build/wasm/web`, a folder
that any web server can serve; opening `index.html` as a file does not work.

- `web/index.html`: the page. It opens the samples in `web/pages/` and keeps the
  history. Edit the HTML on the left, or open a file; the page is laid out again
  when that or the width of the pane changes.
- `web/view.js`, `web/view.css`: shows a page, and passes on the mouse and keyboard.
- `web/engine.js`: `loadEngine()` gives `open(bytes, {width, height, address})`,
  which returns a `Page` with its pixels, links and form controls. It also runs in
  node.
- `host/web.c`: the functions it calls in the WebAssembly module.

Layout and the front end keep a page's state in global variables, so every page
gets a new module instance, which lives as long as the page is on show. Compiled
code and font files are shared, and a page takes a few milliseconds. The fonts are
fetched whole (4.2 MB) and put in Emscripten's in-memory file system, where
`font.c` opens them as usual.

**Scrolling.** The whole document is drawn once on one canvas, and the browser
scrolls it. When something changes, only the rectangle that the engine painted
again is copied (`draw_changed`).

**Links.** The mouse goes to `CL_DispatchEvent`, as it did in Netscape. The
compositor picks the layer, layout offers the event to scripts (`ET_SendEvent`,
which has none to ask yet) and `FE_HandleLayerEvent` in `host/event.c` finds and
follows the link. `FE_GetURL` only notes the request, which `Page.request()` hands
to the page around it.

**Forms.** The engine keeps the value of every control and draws it. Over each lies
an invisible HTML control that supplies the keyboard, focus, selection, clipboard,
input methods and accessibility; drawing those ourselves would mean writing a text
editor. Only a text field being edited shows its HTML control, in the same font and
place. The list that drops from a menu is the browser's. Netscape's own code
(`LO_SubmitForm`, `NET_AddLOSubmitDataToURLStruct`) builds the request, and the page
shows it instead of sending it.

**Resizing** opens the page again and puts back what was filled in, as Back does.
`LO_RelayoutOnResize` is not used: on several pages in `tests/` it draws something
else than a fresh layout does, even at the same width.

The engine takes one byte per character. The page converts its text to
Windows-1252, and characters outside that become `?`.

**Signatures.** WebAssembly stops the program when a call and its callee
disagree about arguments or result. Calls by name are checked when linking
(`--fatal-warnings`). Calls through a pointer are not: look for casts between
function types with `-Wcast-function-type-strict`. The ones that remain differ
only in what a pointer points to, or are cast back before the call.

`make check-web` draws every page in `tests/` through `engine.js` in node and
compares the pixels with `tests/*.png`, the same files the native build must
match. `tests/interact.mjs` then clicks links, fills in forms and submits them. Both
run twice, the second time with AddressSanitizer. `view.js` has no automated test;
it was tried in Chromium and Firefox.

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
  - `mkutils.c` holds only the functions that encode a submitted form.
- `host/front.c`: the front end's table, text measurement, frames and timers.
- `host/draw.c`: page elements, the missing-image icon and the compositor.
- `host/form.c`: form controls, measured and drawn like Motif's, and their state.
- `host/event.c`: the mouse, links and submitted forms.
- `host/canvas.c`: an RGBA pixel buffer with clipping; `host/region.c`: the
  `FE_*Region` calls the compositor clips with.
- `host/font.c`: text. Measuring and drawing share the same glyphs.
- `host/page.c`: loads a page. `host/boxes.c` and `host/render.c` are the two
  native programs.
- `host/services.c`: small versions of the network, history, image, preferences
  and character-set calls. Latin-1 only.
- `host/stubs.c`: everything else layout calls. Each function returns 0 and has
  the signature in Netscape's header.
- `fonts/`: Liberation 2.1.5 Serif, Sans and Mono, the same widths as Times,
  Arial and Courier. SIL Open Font License (`fonts/LICENSE`); a modified copy,
  including a subset, must not be called Liberation. The build records this
  folder's path; set `LAYOUT98_FONTS` to use another.
- `third_party/`: `stb_truetype.h` 1.28 and `stb_image_write.h` 1.19, public
  domain.

## What is missing

- **Style sheets have no effect.** This engine converts CSS to JavaScript
  (`H1 {font-size: 40pt}` becomes `document.tags.H1.fontSize = "40pt"`) and runs
  it, so they need the script engine connected.
- **Scripts do not run**; `<NOSCRIPT>` content shows instead.
- **Images are not loaded.** Each is treated as if automatic loading were off, so
  layout draws its own icon and ALT text. Backgrounds show their colour.
- **Frames** are sized but their pages are not loaded; each shows its address.
- **Layers** are positioned and stacked, but only lightly tested. Form controls
  always sit above them, as they did on Unix.
- Form control sizes use Motif's defaults and have not been compared with a
  running Netscape.
- Pages are cut off at 32767 pixels, the compositor's limit.
- **In the browser**, pages come only from the same server, links cannot be reached
  with the keyboard, a link's target window is ignored, visited links look like
  others, and text on the page cannot be selected. The engine runs on the page's
  main thread, so a page that takes long to lay out blocks the tab.

`tests/*.out` and `tests/*.png` are this program's own output, checked by eye.
They catch changes; they do not prove that Netscape 4 gave the same result.
After an intended change, run `tests/run.sh build/debug update` and look at them.
