# js98: the JavaScript engine from Netscape's 1998-03-31 source release.
#   make            debug build (assertions on), build/debug/js
#   make release    optimised build,             build/release/js
#   make asan       address + UB sanitizers,     build/asan/js
#   make gcstress   collect garbage on every allocation, build/gcstress/js
#   make check      run the tests on all four; use -j8
# clang because Fedora ships its sanitizer runtime by default; gcc works too.
CC     := $(if $(filter asan gcstress,$(CONFIG)),clang,gcc)
CONFIG ?= debug
OBJ    := build/$(CONFIG)
FLAGS_debug   := -g -O0 -DDEBUG
FLAGS_release := -O2
FLAGS_asan    := -g -O1 -DDEBUG -fsanitize=address,undefined -fno-sanitize=function -fno-omit-frame-pointer
# collects on every allocation, to expose unrooted values
FLAGS_gcstress := -g -O1 -DDEBUG -DTOO_MUCH_GC -fsanitize=address -fno-omit-frame-pointer
CFLAGS := -std=gnu89 -fno-strict-aliasing -fwrapv -Wall $(WARN) $(FLAGS_$(CONFIG)) $(EXTRA)
CPPFLAGS := -DXP_UNIX -DNSPR20 -DJSFILE -Icompat -Inspr -Isrc

SRCS := $(filter-out src/jsaddr.c,$(wildcard src/*.c)) $(wildcard nspr/*.c compat/*.c)
OBJS := $(SRCS:%.c=$(OBJ)/%.o)

all: $(OBJ)/js
$(OBJ)/js: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ -lm
$(OBJ)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -c -o $@ $<
debug release asan gcstress:
	$(MAKE) CONFIG=$@ all
check: check-debug check-release check-asan check-gcstress
check-%: %
	@tests/run.sh build/$*/js $* && echo "== $* passed"
clean:
	rm -rf build
.PHONY: all debug release asan gcstress clean check
-include $(OBJS:.o=.d)
