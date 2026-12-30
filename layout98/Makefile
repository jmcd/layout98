# layout98: Netscape's 1998 HTML layout engine, with a stub front end.
#   make            build/debug/boxes and build/debug/render
#   make check      build both ways and compare tests/ with the saved results
#   make asan       the same programs in build/asan (needs clang)
#   make web        the WebAssembly page in build/wasm/web (needs Emscripten)
#   make serve      the same, then serve it at http://localhost:$(PORT)/
#   make check-web  draw tests/ in WebAssembly and compare the pixels; use -j8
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
	js/jsj sun-java/stubs/include nav-java/stubs/include \
	nsprpub/pr/include nsprpub/pr/include/private nsprpub/lib/ds \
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
SRCS := $(wildcard lib/*/*.c lib/*/src/*.c host/*.c)
OBJS := $(SRCS:%.c=$(OBJ)/%.o)
# What the programs share.
COMMON := $(filter-out $(PROGRAMS:%=$(OBJ)/host/%.o),$(OBJS))
JSOBJS = $(filter-out %/js.o,$(wildcard $(JS98)/$(OBJ)/*/*.o))

# net.h uses PRFileDesc but relies on others to have declared it.
$(OBJ)/lib/libnet/mkparse.o: CPPFLAGS += -include prio.h

$(OBJ)/host/font.o: CPPFLAGS += -DFONT_DIR='"$(if $(filter wasm%,$(CONFIG)),,$(CURDIR))/fonts"'

all: $(if $(filter wasm%,$(CONFIG)),$(OBJ)/web/layout98.mjs,$(OBJ)/boxes $(OBJ)/render)
$(OBJ)/boxes $(OBJ)/render: $(OBJ)/%: $(OBJ)/host/%.o $(COMMON) js98
	$(CC) $(CFLAGS) -o $@ $< $(COMMON) $(JSOBJS) -lm

# --fatal-warnings: the linker only warns when a call and its callee disagree,
# and WebAssembly stops the program there.  The stack is as big as on Linux.
WEBFLAGS := -Wl,--fatal-warnings -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=web,worker,node \
	-sALLOW_MEMORY_GROWTH -sSTACK_SIZE=8MB -sFORCE_FILESYSTEM \
	-sEXPORTED_FUNCTIONS=_web_draw,_web_width,_web_height,_web_title,_malloc \
	-sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,ccall
WEBFILES := $(wildcard web/*) $(wildcard fonts/*) LICENSE
$(OBJ)/web/layout98.mjs: $(OBJ)/host/web.o $(COMMON) $(WEBFILES) js98
	@mkdir -p $(@D)/fonts
	cp web/* LICENSE $(@D)
	cp fonts/* $(@D)/fonts
	$(CC) $(CFLAGS) $(WEBFLAGS) -o $@ $< $(COMMON) $(JSOBJS) -lm

js98:
	@$(MAKE) -s -C $(JS98) CONFIG=$(CONFIG) all
$(OBJ)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -c -o $@ $<
debug asan wasm wasm-asan:
	$(MAKE) CONFIG=$@ all
check: debug asan
	tests/run.sh build/debug
	tests/run.sh build/asan
web: wasm
serve: web
	@echo "Open http://localhost:$(PORT)/ (Ctrl-C stops)"
	@python3 -m http.server -b 127.0.0.1 -d build/wasm/web $(PORT)
check-web: wasm wasm-asan
	node tests/web.mjs build/wasm/web
	node tests/web.mjs build/wasm-asan/web
clean:
	rm -rf build
.PHONY: all js98 debug asan wasm wasm-asan web serve check check-web clean
-include $(OBJS:.o=.d)
