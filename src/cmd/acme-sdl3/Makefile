# GNU Makefile for standalone acme (SDL3)
#
# Prerequisites: gcc, SDL3, FreeType, fontconfig development libraries
# (plus HarfBuzz for glyph shaping; disable with USE_HARFBUZZ=0).
#
# Usage:
#   make                Build acme
#   make install        Install to ../../bin/
#   make clean          Remove build artifacts

# PLAN9 root (two levels up from src/cmd/acme-sdl3)
PLAN9 ?= $(realpath ../../..)
UNAME_S := $(shell uname -s)

ifneq (,$(findstring NT,$(UNAME_S)))
# MSYS2 toolchain prefix.  Defaults to /ucrt64; honors $MSYSTEM_PREFIX
# if set, so building from MINGW64 / CLANG64 still works.
MSYS_PREFIX ?= $(if $(MSYSTEM_PREFIX),$(MSYSTEM_PREFIX),/ucrt64)
CC = $(MSYS_PREFIX)/bin/gcc
PKG_CONFIG ?= $(MSYS_PREFIX)/bin/pkg-config
else
CC ?= cc
PKG_CONFIG ?= pkg-config
endif

USE_HARFBUZZ ?= $(shell $(PKG_CONFIG) --exists harfbuzz && echo 1 || echo 0)

# GCC-only warning flags (clang does not support these)
GCC_WARN_FLAGS = \
	-Wno-array-parameter \
	-Wno-stringop-truncation \
	-Wno-stringop-overflow \
	-Wno-format-truncation \
	-Wno-unused-but-set-variable

ifeq ($(UNAME_S),Darwin)
FREETYPE_CFLAGS := $(shell $(PKG_CONFIG) --cflags freetype2 2>/dev/null || echo "-I/opt/homebrew/include/freetype2 -I/opt/homebrew/include")
FREETYPE_LDFLAGS := $(shell $(PKG_CONFIG) --libs freetype2 2>/dev/null || echo "-L/opt/homebrew/lib -lfreetype")
SDL3_CFLAGS := $(shell $(PKG_CONFIG) --cflags sdl3 2>/dev/null)
SDL3_LDFLAGS := $(shell $(PKG_CONFIG) --libs sdl3 2>/dev/null || echo "-lSDL3")
FONTCONFIG_CFLAGS := $(shell $(PKG_CONFIG) --cflags fontconfig 2>/dev/null)
FONTCONFIG_LDFLAGS := $(shell $(PKG_CONFIG) --libs fontconfig 2>/dev/null || echo "-lfontconfig")
ifeq ($(USE_HARFBUZZ),1)
HARFBUZZ_CFLAGS := -DHAVE_HARFBUZZ $(shell $(PKG_CONFIG) --cflags harfbuzz 2>/dev/null || echo "-I/opt/homebrew/include/harfbuzz")
HARFBUZZ_LDFLAGS := $(shell $(PKG_CONFIG) --libs harfbuzz 2>/dev/null || echo "-L/opt/homebrew/lib -lharfbuzz")
endif
PLATFORM_WARN_FLAGS =
PLATFORM_LDFLAGS = -lm -lpthread -framework CoreFoundation
else ifneq (,$(findstring NT,$(UNAME_S)))
# Use -idirafter so MSYS2 toolchain headers don't shadow MSYS system
# headers.  -idirafter is searched AFTER standard system includes, so
# /usr/include/pthread.h is found before $(MSYS_PREFIX)/include/pthread.h.
FREETYPE_CFLAGS := $(subst -I,-idirafter ,$(shell $(PKG_CONFIG) --cflags freetype2 2>/dev/null))
FREETYPE_LDFLAGS := $(shell $(PKG_CONFIG) --libs freetype2 2>/dev/null || echo "-lfreetype")
SDL3_CFLAGS := $(subst -I,-idirafter ,$(shell $(PKG_CONFIG) --cflags sdl3 2>/dev/null))
SDL3_LDFLAGS := $(shell $(PKG_CONFIG) --libs sdl3 2>/dev/null || echo "-lSDL3")
FONTCONFIG_CFLAGS := $(subst -I,-idirafter ,$(shell $(PKG_CONFIG) --cflags fontconfig 2>/dev/null))
FONTCONFIG_LDFLAGS := $(shell $(PKG_CONFIG) --libs fontconfig 2>/dev/null || echo "-lfontconfig")
ifeq ($(USE_HARFBUZZ),1)
HARFBUZZ_CFLAGS := -DHAVE_HARFBUZZ $(subst -I,-idirafter ,$(shell $(PKG_CONFIG) --cflags harfbuzz 2>/dev/null))
HARFBUZZ_LDFLAGS :=
endif
PLATFORM_WARN_FLAGS = $(GCC_WARN_FLAGS)
PLATFORM_LDFLAGS = -lm -lws2_32
else
FREETYPE_CFLAGS = -I/usr/include/freetype2
FREETYPE_LDFLAGS = -lfreetype
SDL3_CFLAGS =
SDL3_LDFLAGS = -lSDL3
FONTCONFIG_CFLAGS =
FONTCONFIG_LDFLAGS = -lfontconfig
ifeq ($(USE_HARFBUZZ),1)
HARFBUZZ_CFLAGS := -DHAVE_HARFBUZZ $(shell $(PKG_CONFIG) --cflags harfbuzz 2>/dev/null || echo "-I/usr/include/harfbuzz")
HARFBUZZ_LDFLAGS := $(shell $(PKG_CONFIG) --libs harfbuzz 2>/dev/null || echo "-lharfbuzz")
endif
PLATFORM_WARN_FLAGS = $(GCC_WARN_FLAGS)
PLATFORM_LDFLAGS = -lm -lutil -lresolv -lpthread -ldl
endif

CFLAGS = -O2 -c \
	-I$(PLAN9)/include \
	$(FREETYPE_CFLAGS) \
	$(HARFBUZZ_CFLAGS) \
	$(SDL3_CFLAGS) \
	$(FONTCONFIG_CFLAGS) \
	-Wall \
	$(PLATFORM_WARN_FLAGS) \
	-Wno-parentheses \
	-Wno-missing-braces \
	-Wno-switch \
	-Wno-comment \
	-Wno-sign-compare \
	-Wno-unknown-pragmas \
	-Wno-misleading-indentation \
	-Wno-deprecated-declarations \
	-fno-omit-frame-pointer \
	-fsigned-char \
	-fno-common \
	-std=gnu11 \
	-ggdb

ifneq (,$(findstring NT,$(UNAME_S)))
# Windows: static linking, standalone .exe with no DLL dependencies
# beyond Windows system DLLs.  All transitive deps listed explicitly.
# Repeat -lfreetype after -lharfbuzz to resolve hb-ft -> FT_* symbols.
LDFLAGS = -static -L$(PLAN9)/lib -L$(MSYS_PREFIX)/lib \
	-lsec -lauth -lauthsrv -lmemdraw -lndb -lplumb \
	-lmemlayer -lframe -ldraw -l9pclient -lip -lmp -lmux \
	-lthread -lregexp9 -lcomplete -lbio -l9 -lthread -l9 -lsec -l9 \
	-lSDL3 -lfontconfig -lfreetype \
	-lharfbuzz -lfreetype -lgraphite2 -lglib-2.0 \
	-lexpat -lbrotlidec -lbrotlicommon -lbz2 -lpng16 -lz -lintl -liconv \
	-lpcre2-8 \
	-lm -lpthread -lstdc++ \
	-lkernel32 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 \
	-lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8 \
	-lusp10 -lrpcrt4 -ldwrite -lws2_32 \
	-mwindows -static-libgcc -static-libstdc++

TARGET = $(PLAN9)/bin/acme.exe
else
SDL3_LDFLAGS_FIXED := $(SDL3_LDFLAGS)

# Place HARFBUZZ_LDFLAGS and FREETYPE_LDFLAGS after -ldraw so static
# archive references from libdraw/hbshape.o resolve cleanly on GNU ld.
LDFLAGS = -L$(PLAN9)/lib \
	$(SDL3_LDFLAGS_FIXED) $(FONTCONFIG_LDFLAGS) $(FREETYPE_LDFLAGS) -lz \
	-lsec -lauth -lauthsrv -lmemdraw -lndb -lplumb \
	-lmemlayer -lframe -ldraw -l9pclient -lip -lmp -lmux \
	-lthread -lregexp9 -lcomplete -lbio -l9 -lthread -l9 -lsec -l9 \
	$(HARFBUZZ_LDFLAGS) $(FREETYPE_LDFLAGS) \
	$(PLATFORM_LDFLAGS)

TARGET = $(PLAN9)/bin/acme
endif

# Source directories
ACME = ../acme
DEVDRAW = ../devdraw
FONTSRV = ../fontsrv
LIBDRAW = ../../libdraw

# Local sources (in this directory)
LOCAL_SRC = drawbridge.c srv-direct.c look.c fsys.c \
	fontpipe.c openfont.c getsubfont.c \
	plumb-glue.c plumb-rules.c plumb-match.c win.c pipecmd.c

# Acme sources (from ../acme/)
ACME_SRC = acme.c addr.c buff.c cols.c dat.c disk.c ecmd.c edit.c \
	elog.c exec.c file.c logf.c regx.c rows.c scrl.c text.c \
	time.c util.c wind.c xfid.c

# Devdraw sources (from ../devdraw/)
DEVDRAW_SRC = devdraw.c sdl3-draw.c sdl3-screen.c latin1.c mouseswap.c winsize.c

# All object files
LOCAL_OBJ = $(LOCAL_SRC:.c=.o)
ACME_OBJ = $(ACME_SRC:.c=.o)
DEVDRAW_OBJ = $(DEVDRAW_SRC:.c=.o)
FONTSRV_OBJ = fontsrv-x11.o pjw.o

OBJS = $(LOCAL_OBJ) $(ACME_OBJ) $(DEVDRAW_OBJ) $(FONTSRV_OBJ)

# Plan 9 archives from $(PLAN9)/lib, built by the top-level Makefile
# before this directory and linked below via -l<name>.  They are
# prerequisites of the link so that rebuilding a library relinks the
# binary; the object files above do not cover archive contents, and
# without this a library-only change silently leaves bin/acme stale.
# Keep in sync with the -l list in LDFLAGS (and the root LIBS list).
LIBARCHS = $(addprefix $(PLAN9)/lib/,lib9.a libbio.a libregexp9.a \
	libthread.a libmux.a lib9pclient.a libauth.a libauthsrv.a \
	libip.a libndb.a libsec.a libmp.a libcomplete.a libplumb.a \
	libdraw.a libmemdraw.a libmemlayer.a libframe.a)

all: $(TARGET)

$(TARGET): $(OBJS) $(LIBARCHS)
	@mkdir -p $(dir $@)
	$(CC) -o $@ $(OBJS) $(LDFLAGS)

# latin1.h is generated from lib/keyboard by the host tool mklatinkbd.
# The repo ships a prebuilt Linux ELF mklatinkbd binary in $(DEVDRAW),
# which is unusable on macOS/Windows, so we always build a fresh host
# binary here from mklatinkbd.c.
MKLATINKBD = mklatinkbd-host
KEYBOARD = $(PLAN9)/lib/keyboard

$(MKLATINKBD): $(DEVDRAW)/mklatinkbd.c
	$(CC) -O2 -I$(PLAN9)/include -o $@ $< \
		-L$(PLAN9)/lib -lbio -l9 $(PLATFORM_LDFLAGS)

$(DEVDRAW)/latin1.h: $(MKLATINKBD) $(KEYBOARD)
	./$(MKLATINKBD) -r $(KEYBOARD) | sed 's/, }/ }/' > $@

latin1.o: $(DEVDRAW)/latin1.h

# Local sources with special include paths
look.o: look.c
	$(CC) $(CFLAGS) -I$(ACME) look.c

fsys.o: fsys.c
	$(CC) $(CFLAGS) -I$(ACME) fsys.c

fontpipe.o: fontpipe.c
	$(CC) $(CFLAGS) -I$(FONTSRV) fontpipe.c

getsubfont.o: getsubfont.c
	$(CC) $(CFLAGS) -I$(LIBDRAW) getsubfont.c

# Other local sources
drawbridge.o: drawbridge.c
	$(CC) $(CFLAGS) drawbridge.c

srv-direct.o: srv-direct.c
	$(CC) $(CFLAGS) srv-direct.c

openfont.o: openfont.c
	$(CC) $(CFLAGS) openfont.c

plumb-glue.o: plumb-glue.c
	$(CC) $(CFLAGS) plumb-glue.c

plumb-rules.o: plumb-rules.c
	$(CC) $(CFLAGS) plumb-rules.c

plumb-match.o: plumb-match.c
	$(CC) $(CFLAGS) plumb-match.c

win.o: win.c
	$(CC) $(CFLAGS) -I$(ACME) win.c

pipecmd.o: pipecmd.c
	$(CC) $(CFLAGS) -I$(ACME) pipecmd.c

# Acme sources
$(ACME_OBJ): %.o: $(ACME)/%.c
	$(CC) $(CFLAGS) $<

# Devdraw sources
$(DEVDRAW_OBJ): %.o: $(DEVDRAW)/%.c
	$(CC) $(CFLAGS) $<

# Fontsrv sources
fontsrv-x11.o: $(FONTSRV)/x11.c
	$(CC) $(CFLAGS) -I$(FONTSRV) -o $@ $(FONTSRV)/x11.c

pjw.o: $(FONTSRV)/pjw.c
	$(CC) $(CFLAGS) -I$(FONTSRV) $(FONTSRV)/pjw.c

clean:
	rm -f *.o $(MKLATINKBD) $(DEVDRAW)/latin1.h

.PHONY: all clean
