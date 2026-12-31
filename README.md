# layout98

The layout and JavaScript engines of Netscape Communicator, from the source released on
1998-03-31, running in a modern browser tab as WebAssembly. Type an address to open a
page from the Web, or choose a year to see it as the Web Archive kept it.

Images, scripts, style sheets, forms and frames work, inside the toolbars of
Communicator 4 on Unix. Pages of the 1990s are what it is for: today's load, but mostly
fall apart.

Four pages from the Web Archive, in the version that runs on your own computer:

| | |
|---|---|
| ![Netscape Netcenter in layout98](screenshots/netscape.png) Netscape, 1998 | ![Apple's home page with the first iMac in layout98](screenshots/apple.png) Apple, 1998. The red lines are a complaint from the engine; the page is drawn all the same. |
| ![Slashdot in layout98](screenshots/slashdot.png) Slashdot, 1998. The archive lacks some of its pictures. | ![The World Wide Web Consortium's home page in layout98](screenshots/w3c.png) The World Wide Web Consortium, 1999 |

## Try it

**<https://jmcd.co/layout98/>** has the engine and its sample pages, and opens HTML
files from your computer. It cannot load pages from the Web, because browsers do not let one
site read another and GitHub Pages cannot run the program that gets around that. For those,
run it yourself.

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

Netscape Public License 1.0: see [`LICENSE`](LICENSE). It covers Netscape's code, the changes
to it, and everything written for this project, including files that have no room for a
notice, such as tests, sample pages and pictures. The web pages seen in `screenshots/` belong
to their owners. [`CHANGES.md`](CHANGES.md) lists what was
changed in Netscape's code, and when.

Some parts come from others and keep their own licences: the fonts, libjpeg, libpng, zlib,
`stb` and the few files whose own notice says so. See
[`layout98/README.md`](layout98/README.md#what-is-here).

The White House pages in `layout98/web/pages/africa` are work of the United States government,
in the public domain there. The "Netscape Now!" button on the first sample page,
`layout98/web/pages/nets30.gif`, is Netscape's, and the licence here does not cover it.

This project is not connected with or endorsed by Netscape or Mozilla. The licence gives
no right to Netscape's name or logo as trademarks; the animated logo is the placeholder
that came with the source.
