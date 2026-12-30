# layout98

The layout and JavaScript engines of Netscape Communicator, from the source released on
1998-03-31, running in a modern browser tab as WebAssembly. Type an address to open a
page from the Web, or choose a year to see it as the Web Archive kept it.

Images, scripts, style sheets, forms and frames work, inside the toolbars of
Communicator 4 on Unix. Pages of the 1990s are what it is for: today's load, but mostly
fall apart.

## Try it

You need Linux, Python 3.9 or later and [Emscripten](https://emscripten.org/)
(7.0.5 was used), with `emcc` on the PATH or emsdk in `~/.local/lib/emsdk`.

    cd layout98
    make serve        # then open http://localhost:8098/

There are sample pages to start with. `serve.py`, which this runs, also fetches pages from the
Web for the engine. It is meant for your own computer, and listens only there.

## What is here

- [`layout98/`](layout98/README.md): the HTML parser and layout engine, the page and
  toolbars around it, and native programs that draw a page to a PNG. Its README explains
  how it works, what was changed and what is missing.
- [`js98/`](js98/README.md): the JavaScript 1.3 engine, ported to 64-bit Linux and
  WebAssembly. It also runs by itself, as a command-line shell.

Both READMEs mention `ns/`, the original source release. It is not in this repository.

## Licence

Netscape's code, and the changes to it, are under the Netscape Public License 1.0
([`LICENSE`](layout98/LICENSE), the same in both folders). The fonts and the image, compression and
drawing libraries have licences of their own, listed in
[`layout98/README.md`](layout98/README.md#what-is-here).

This project is not connected with or endorsed by Netscape or Mozilla. The licence gives
no right to Netscape's name or logo as trademarks; the animated logo is the placeholder
that came with the source.
