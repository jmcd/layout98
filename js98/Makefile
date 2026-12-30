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

# js98: the JavaScript engine from Netscape's 1998-03-31 source release.
#   make            debug build (assertions on), build/debug/js
#   make release    optimised build,             build/release/js
#   make asan       address + UB sanitizers,     build/asan/js
#   make gcstress   collect garbage on every allocation, build/gcstress/js
#   make wasm       32-bit WebAssembly for node, build/wasm/js (needs Emscripten)
#   make check-web  run the tests on that and with its address sanitizer; use -j8
#   make check      run the tests on all four; use -j8
# clang because Fedora ships its sanitizer runtime by default; gcc works too.
CONFIG ?= debug
EMCC   ?= $(or $(shell command -v emcc),$(HOME)/.local/lib/emsdk/upstream/emscripten/emcc)
CC     := $(if $(filter wasm%,$(CONFIG)),$(EMCC),$(if $(filter asan gcstress,$(CONFIG)),clang,gcc))
OBJ    := build/$(CONFIG)
FLAGS_debug   := -g -O0 -DDEBUG
FLAGS_release := -O2
FLAGS_asan    := -g -O1 -DDEBUG -fsanitize=address,undefined -fno-sanitize=function -fno-omit-frame-pointer
# collects on every allocation, to expose unrooted values
FLAGS_gcstress := -g -O1 -DDEBUG -DTOO_MUCH_GC -fsanitize=address -fno-omit-frame-pointer
FLAGS_wasm      := -O2
FLAGS_wasm-asan := -g -O1 -DDEBUG -fsanitize=address
LINK_wasm       := -sNODERAWFS -sEXECUTABLE -sEXIT_RUNTIME -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=8MB -Wl,--fatal-warnings
LINK_wasm-asan  := $(LINK_wasm)
CFLAGS := -std=gnu89 -fno-strict-aliasing -fwrapv -Wall $(WARN) $(FLAGS_$(CONFIG)) $(EXTRA)
CPPFLAGS := -DXP_UNIX -DNSPR20 -DJSFILE -Icompat -Inspr -Isrc

SRCS := $(filter-out src/jsaddr.c,$(wildcard src/*.c)) $(wildcard nspr/*.c compat/*.c)
OBJS := $(SRCS:%.c=$(OBJ)/%.o)

all: $(OBJ)/js
$(OBJ)/js: $(OBJS)
	$(CC) $(CFLAGS) $(LINK_$(CONFIG)) -o $@ $^ -lm
$(OBJ)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -c -o $@ $<
debug release asan gcstress wasm wasm-asan:
	$(MAKE) CONFIG=$@ all
check: check-debug check-release check-asan check-gcstress
check-web: check-wasm check-wasm-asan
check-%: %
	@tests/run.sh build/$*/js $* && echo "== $* passed"
clean:
	rm -rf build
.PHONY: all debug release asan gcstress wasm wasm-asan clean check check-web
-include $(OBJS:.o=.d)
