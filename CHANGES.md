# Changes to Netscape's code

This project is derived from the Original Code provided by the Initial Developer, Netscape
Communications Corporation: the Mozilla Communicator client code, released March 31, 1998.
This file documents the changes made to it, as section 3.3 of the
[Netscape Public License](LICENSE) asks.

All changes up to now were made on **2026-12-30** by jmcd. The commit history has each one
in full.

## js98

What was changed and why is in [`js98/README.md`](js98/README.md#changes-from-1998).

- `src/`: `js.c`, `jsapi.c`, `jsarray.c`, `jsatom.c`, `jsdate.c`, `jsemit.c`, `jsgc.c`,
  `jsinterp.c`, `jsnum.c`, `jsnum.h`, `jsobj.c`, `jsobj.h`, `jsopcode.c`, `jsparse.c`,
  `jsregexp.c`, `jsstr.c`, `jsstr.h`, `prmjtime.c`
- `nspr/`: `prprf.c`
- Added: `Makefile`, `compat/`, `tests/`

## layout98

What was changed and why is in [`layout98/README.md`](layout98/README.md#what-is-here).
Nearly every change is marked `layout98:` in the source.

- `lib/layout/`: `layimage.c`, `laylayer.c`, `layout.h`, `layrelay.c`, `layspace.c`,
  `laytable.c`, `laytags.c`, `laytext.c`, `layutil.c`
- `lib/libmocha/`: `et_mocha.c`, `et_moz.c`, `lm.h`, `lm_doc.c`, `lm_event.c`, `lm_img.c`,
  `lm_init.c`, `lm_input.c`, `lm_layer.c`, `lm_nav.c`, `lm_taint.c`, `lm_url.c`, `lm_win.c`
- `lib/libnet/`: `mkutils.c`
- `lib/libparse/`: `pa_mdl.c`
- `lib/libstyle/`: `csslex.c`, `csstojs.c`, `libstyle.c`, `stystack.c`, `stystack.h`
- `lib/xp/`: `xp_cntxt.c`, `xp_str.c`
- `modules/libimg/src/`: `gif.c`, `if.c`, `ilclient.c`, `ipng.c`, `ipng.h`, `jpeg.c`,
  `png_png.c`, `scale.c`, `xbm.c`
- `modules/libimg/png/`: `pngread.c`, which is under libpng's licence
- `web/icons/`: `AnimHuge.png` and `AnimSm.png` are Netscape's `AnimHuge*.gif` and
  `AnimSm*.gif`, put side by side
- Added: `Makefile`, `serve.py`, `host/`, `shim/`, `tests/`, and all of `web/` but the
  other icons
