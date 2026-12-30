# layout98

Netscape's HTML parser and layout engine from the 1998-03-31 source release,
built on 64-bit Linux with a small front end. `render` draws a page to a PNG;
`boxes` prints where everything on it lands.

    make
    build/debug/render [-w width] [-h height] [-v] tests/simple.html out.png
    build/debug/boxes [-w width] [-a] [-v] tests/simple.html
    make check        # debug and AddressSanitizer builds

The window is 640x480 unless `-w` and `-h` say otherwise, and the picture grows
to fit the whole page. `-a` also prints line breaks and structural markers; `-v`
reports each call into a stubbed library.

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
  portable runtime. Changes are marked `layout98:`; there are four:
  - `laytext.c` moved text using pointers cut to 32 bits.
  - `layout.h` lets the element arenas be switched off, because they hide
    overruns from AddressSanitizer.
  - `laylayer.c` put the background of a cell above those of tables nested in
    it, hiding them.
  - `layimage.c` shrank a background to the size of the missing-image icon.
- `host/front.c`: the front end's table, text measurement, frames and timers.
- `host/draw.c`: page elements, the missing-image icon and the compositor.
- `host/form.c`: form controls, measured and drawn like Motif's.
- `host/canvas.c`: an RGBA pixel buffer with clipping; `host/region.c`: the
  `FE_*Region` calls the compositor clips with.
- `host/font.c`: text. Measuring and drawing share the same glyphs.
- `host/page.c`: loads a file. `host/boxes.c` and `host/render.c` are the two
  programs.
- `host/services.c`: small versions of the network, history, image, preferences
  and character-set calls. Latin-1 only.
- `host/stubs.txt`: everything else layout calls. `mkstubs.sh` turns each name
  into a function that returns 0.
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
- **WebAssembly:** the functions in `stubs.c` ignore their arguments. x86-64
  allows that; WebAssembly traps on it, so they will need real signatures.

`tests/*.out` and `tests/*.png` are this program's own output, checked by eye.
They catch changes; they do not prove that Netscape 4 gave the same result.
After an intended change, run `tests/run.sh build/debug update` and look at them.
