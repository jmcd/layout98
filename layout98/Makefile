# The contents of this file are subject to the Netscape Public License
# Version 1.0 (the "License"); you may not use this file except in
# compliance with the License. You may obtain a copy of the License at
# http://www.mozilla.org/NPL/
#
# Software distributed under the License is distributed on an "AS IS"
# basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the
# License for the specific language governing rights and limitations
# under the License.
#
# The Original Code is Mozilla Communicator client code, released March
# 31, 1998.
#
# The Initial Developer of the Original Code is Netscape Communications
# Corporation. Portions created by Netscape are Copyright (C) 1998
# Netscape Communications Corporation. All Rights Reserved.
#
# Contributor(s): jmcd.

# layout98: Netscape's 1998 HTML layout engine, with a stub front end.
#   make            build/debug/boxes and build/debug/render
#   make check      build both ways and compare tests/ with the saved results; test
#                   the proxy
#   make asan       the same programs in build/asan (needs clang)
#   make web        the WebAssembly page in build/wasm/web (needs Emscripten)
#   make serve      the same, then serve it at http://localhost:$(PORT)/ and fetch
#                   pages from the Web for it
#   make check-web  draw tests/ in WebAssembly and compare the pixels, then click
#                   links, submit forms, load files and use frames there; use -j8
CONFIG ?= debug
PORT   ?= 8098
# Emscripten's compiler, from PATH or else where emsdk was installed.
EMCC   ?= $(or $(shell command -v emcc),$(HOME)/.local/lib/emsdk/upstream/emscripten/emcc)
CC     := $(if $(filter wasm%,$(CONFIG)),$(EMCC),$(if $(filter asan,$(CONFIG)),clang,gcc))
OBJ    := build/$(CONFIG)
FLAGS_debug := -g -O0
# Layout's own arenas would hide overruns, so ASan builds go without.
FLAGS_asan  := -DNO_MEMORY_ARENAS -g -O1 -fsanitize=address -fno-omit-frame-pointer
FLAGS_wasm  := -O2
FLAGS_wasm-asan := -DNO_MEMORY_ARENAS -g -O1 -fsanitize=address
JS98   := ../js98

INCDIRS := shim host third_party $(JS98)/compat $(JS98)/nspr $(JS98)/src include \
	lib/layout lib/libparse lib/liblayer/include lib/liblayer/src lib/libstyle lib/libnet \
	lib/libmocha js/jsj sun-java/stubs/include nav-java/stubs/include \
	nsprpub/pr/include nsprpub/pr/include/private nsprpub/lib/ds \
	jpeg modules/libimg/png \
	$(wildcard modules/*/public modules/*/include modules/*/src modules/*/*/include)
DEFS := -DXP_UNIX -DLINUX -Dlinux -DNSPR20 -DNSPR -DNETSCAPE -DMOZILLA_CLIENT \
	-DNO_SECURITY -DLAYERS -DMOCHA -DDEBUG -DHAVE_STRERROR -DNEED_UINT_T
CPPFLAGS := $(DEFS) $(INCDIRS:%=-I%)
CFLAGS := -std=gnu89 -fcommon -fno-strict-aliasing -fwrapv $(FLAGS_$(CONFIG)) $(EXTRA)
# A pointer returned through an undeclared function is cut to 32 bits.
CFLAGS += -Werror=int-conversion

# musl, Emscripten's C library, keeps uint here.
CPPFLAGS += $(if $(filter wasm%,$(CONFIG)),-include sys/types.h)

PROGRAMS := boxes render web
SRCS := $(wildcard lib/*/*.c lib/*/src/*.c modules/*/src/*.c modules/libimg/png/*.c jpeg/*.c host/*.c)
OBJS := $(SRCS:%.c=$(OBJ)/%.o)
# What the programs share.
COMMON := $(filter-out $(PROGRAMS:%=$(OBJ)/host/%.o),$(OBJS))
JSOBJS = $(filter-out %/js.o,$(wildcard $(JS98)/$(OBJ)/*/*.o))

# net.h uses PRFileDesc but relies on others to have declared it.
$(OBJ)/lib/libnet/mkparse.o $(OBJ)/lib/libnet/mkutils.o $(OBJ)/modules/libimg/src/%.o: CPPFLAGS += -include prio.h

$(OBJ)/host/font.o: CPPFLAGS += -DFONT_DIR='"$(if $(filter wasm%,$(CONFIG)),,$(CURDIR))/fonts"'

all: $(if $(filter wasm%,$(CONFIG)),$(OBJ)/web/layout98.mjs,$(OBJ)/boxes $(OBJ)/render)
$(OBJ)/boxes $(OBJ)/render: $(OBJ)/%: $(OBJ)/host/%.o $(COMMON) js98
	$(CC) $(CFLAGS) -o $@ $< $(COMMON) $(JSOBJS) -lm

# --fatal-warnings: the linker only warns when a call and its callee disagree,
# and WebAssembly stops the program there.  The stack is as big as on Linux.
# Every function that host/web.c does not keep to itself.
ENTRIES := $(shell sed -n 's/^[a-zA-Z][a-zA-Z0-9 ]*[ *]\(web_[a-z_]*\).*/,_\1/p' host/web.c | tr -d '\n')
WEBFLAGS := -Wl,--fatal-warnings -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=web,worker,node \
	-sALLOW_MEMORY_GROWTH -sSTACK_SIZE=8MB -sFORCE_FILESYSTEM \
	-sEXPORTED_FUNCTIONS=_malloc,_free$(ENTRIES) \
	-sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,HEAPU16,HEAP32,ccall
WEBFILES := $(wildcard web/* web/*/* web/*/*/*) $(wildcard fonts/*) LICENSE
$(OBJ)/web/layout98.mjs: $(OBJ)/host/web.o $(COMMON) $(WEBFILES) js98
	@mkdir -p $(@D)/fonts
	cp -r web/* LICENSE $(@D)
	cp fonts/* $(@D)/fonts
	$(CC) $(CFLAGS) $(WEBFLAGS) -o $@ $< $(COMMON) $(JSOBJS) -lm

js98:
	@$(MAKE) -s -C $(JS98) CONFIG=$(CONFIG) all
$(OBJ)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -c -o $@ $<
debug asan wasm wasm-asan:
	$(MAKE) CONFIG=$@ all
check: check-debug check-asan check-proxy
check-debug check-asan: check-%: %
	tests/run.sh build/$*
check-proxy:
	python3 tests/proxy.py
web: wasm
serve: web
	@python3 serve.py -p $(PORT) build/wasm/web
check-web: check-wasm check-wasm-asan
check-wasm check-wasm-asan: check-%: %
	node tests/web.mjs build/$*/web
	node tests/interact.mjs build/$*/web
	node tests/loading.mjs build/$*/web
	node tests/frames.mjs build/$*/web
clean:
	rm -rf build
.PHONY: all js98 debug asan wasm wasm-asan web serve check check-debug check-asan check-proxy \
	check-web check-wasm check-wasm-asan clean
-include $(OBJS:.o=.d)
