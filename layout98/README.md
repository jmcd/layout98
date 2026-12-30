# layout98

Netscape's HTML parser and layout engine from the 1998-03-31 source release,
built on 64-bit Linux with a stub front end. `boxes` lays out a page and prints
where everything lands.

    make
    build/debug/boxes [-w width] [-a] [-v] tests/simple.html
    make check        # debug and AddressSanitizer builds

`-a` also prints line breaks and structural markers; `-v` reports each call
into a stubbed library.

## What is here

- `lib/`, `include/`, `modules/`, `js/`, `nsprpub/`, `sun-java/`, `nav-java/`:
  Netscape's files, holding only what the build uses. `../js98` supplies the
  portable runtime. Changes are marked `layout98:`; there are two:
  - `laytext.c` moved text using pointers cut to 32 bits.
  - `layout.h` lets the element arenas be switched off, because they hide
    overruns from AddressSanitizer.
- `host/front.c`: the front end. Text measurement, window size, form control
  sizes, frames and timers.
- `host/services.c`: small versions of the network, preferences and
  character-set calls. Latin-1 only.
- `host/stubs.txt`: everything else layout calls. `mkstubs.sh` turns each name
  into a function that returns 0.

## What is missing

- **Style sheets have no effect.** This engine converts CSS to JavaScript
  (`H1 {font-size: 40pt}` becomes `document.tags.H1.fontSize = "40pt"`) and runs
  it, so they need the script engine connected.
- **Scripts do not run**; `<NOSCRIPT>` content shows instead.
- **`<LAYER>` is laid out inline.** Positioning needs the compositor, which is
  compiled in but not started, and it needs the `FE_*Region` calls.
- **Images are not loaded.** One without WIDTH and HEIGHT is taken as 32x32.
- **Frames** are sized but their pages are not loaded.
- Fonts are approximate: Times widths from Adobe's metrics, the same for bold
  and italic, and an invented pixel size for each `<FONT SIZE>`.
- **WebAssembly:** the stubs, and the default `ContextFuncs` entries, ignore
  their arguments. x86-64 allows that; WebAssembly traps on it, so they will
  need real signatures.

The `tests/*.out` files are the engine's own output, checked by eye. They catch
changes; they do not prove that Netscape 4 gave the same numbers.
