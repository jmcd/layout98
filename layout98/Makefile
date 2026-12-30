# layout98: Netscape's 1998 HTML layout engine, with a stub front end.
#   make            build/debug/boxes and build/debug/render
#   make check      build both ways and compare tests/ with the saved results
#   make asan       the same programs in build/asan (needs clang)
CONFIG ?= debug
CC     := $(if $(filter asan,$(CONFIG)),clang,gcc)
OBJ    := build/$(CONFIG)
FLAGS_debug := -g -O0
# Layout's own arenas would hide overruns, so ASan builds go without.
FLAGS_asan  := -DNO_MEMORY_ARENAS -g -O1 -fsanitize=address -fno-omit-frame-pointer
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

PROGRAMS := boxes render
SRCS := $(wildcard lib/*/*.c lib/*/src/*.c host/*.c)
OBJS := $(SRCS:%.c=$(OBJ)/%.o)
# What the programs share.
COMMON := $(filter-out $(PROGRAMS:%=$(OBJ)/host/%.o),$(OBJS))
JSOBJS = $(filter-out %/js.o,$(wildcard $(JS98)/$(OBJ)/*/*.o))

# net.h uses PRFileDesc but relies on others to have declared it.
$(OBJ)/lib/libnet/mkparse.o: CPPFLAGS += -include prio.h

$(OBJ)/host/font.o: CPPFLAGS += -DFONT_DIR='"$(CURDIR)/fonts"'

all: $(PROGRAMS:%=$(OBJ)/%)
$(PROGRAMS:%=$(OBJ)/%): $(OBJ)/%: $(OBJ)/host/%.o $(COMMON) js98
	$(CC) $(CFLAGS) -o $@ $< $(COMMON) $(JSOBJS) -lm
js98:
	@$(MAKE) -s -C $(JS98) CONFIG=$(CONFIG) all
$(OBJ)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -c -o $@ $<
debug asan:
	$(MAKE) CONFIG=$@ all
check: debug asan
	tests/run.sh build/debug
	tests/run.sh build/asan
clean:
	rm -rf build
.PHONY: all js98 debug asan check clean
-include $(OBJS:.o=.d)
