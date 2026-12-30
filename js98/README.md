# js98

The JavaScript engine from Netscape's 1998-03-31 source release, ported to
64-bit Linux and current compilers. It is JavaScript 1.3: no
`try`/`catch`, JSON or lazy regular expressions yet.

    make                  # debug build: build/debug/js
    make release          # optimised:   build/release/js
    make -j8 check        # tests on debug, release, sanitizer and GC-stress builds
                          # (the last two need clang)
    make -j8 check-web    # tests on 32-bit WebAssembly in node (needs Emscripten)

    build/release/js -v 130            # interactive; type help()
    build/release/js -v 130 file.js

Use `-v 130`: without it the shell reports version 0 and prints objects as
`[object Object]` instead of source such as `{a:1}`.

## Layout

- `src/`     from `ns/js/src`, with small edits marked `js98:` where not obvious
- `nspr/`    the arena, hash table, printf and dtoa code from `ns/nsprpub`
- `compat/`  new: type configuration and stubs replacing the rest of NSPR
- `tests/`   new: scripts with expected output

To see every change: `diff -ru ../ns/js/src src`

## Changes from 1998

Portability
- Type sizes come from the compiler instead of a per-platform file.
- `va_list` is copied properly; pointer/integer casts go through `pruword`.
- Out-of-range double-to-integer conversion is defined (it wraps).
- Numbers over 31 bits work where `long` is 32 bits: printing one with its top
  bit set gave wrong digits, and `parseInt` gave `NaN`.
- `strftime` is given a timezone name; it crashed without one.
- **The shell no longer runs programs from `$PATH` for undefined names.**
  In 1998 `rm("x")` really ran `rm`. Pass `-x` to turn that back on.

Bugs fixed that were in the original
- UK winter dates were a day ahead.
- Reading before the Unicode table at end of input.
- Pushing an integer result read four bytes past the variable.
- Syntax errors inside `switch` were reported but then treated as success.
- Errors in `case` or `for` clauses corrupted later statements' constants.
- Printing a function containing control characters read past a table.
- `sort()` with an inconsistent comparison function wrote outside its array.
- Regular expressions: `\2` with only one group read out of bounds, and
  `\10` and up were misparsed because of a `-` that should have been `+`.
- The garbage collector followed stale references to freed objects.
- `for (k in {...})` could have its object freed while enumerating it.
- `with (o) p = 1` made a global `p` if `o` makes its properties when first asked,
  as a browser's objects do.
- Non-finite years or months indexed outside the days-in-month table.

## Quirks kept on purpose

`tests/quirks.js` pins most of these.
- `new Date(0).getTime()` is a syntax error; write `(new Date(0)).getTime()`.
- `-1 >>> 0` is `-1`, and `4294967296 | 0` is `NaN`.
- `0.5` prints as `.5`.
- `for (k in {x:1, y:2})` visits one key: the object is rebuilt on each pass.
- Recursion stops 1,000 calls deep.
- A file is compiled as one unit, so a syntax error discards the code before it.

## Known issues

- Debug builds can abort in the decompiler (`jsopcode.c`, `SRC_COMMA`) while
  building an error message for a call such as `1[3,1,2]()`.
- In WebAssembly, dates name a zone by its offset: `(UTC+1100)`, not `(AEDT)`.
- Fuzzing so far has been brief; don't run untrusted scripts with it.

## Licence

Netscape Public License 1.0; see `LICENSE`.
