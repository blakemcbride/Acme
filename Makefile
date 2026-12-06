override PLAN9 := $(realpath .)
export PLAN9

# On MSYS2, pin the toolchain gcc that matches the active subsystem so
# every library is built with the same ABI as the final acme binary.
# Defaults to /ucrt64 but honors $MSYSTEM_PREFIX (MINGW64 / CLANG64 work
# transparently).  Override on the command line if needed:
#   make MSYS_PREFIX=/mingw64
ifneq (,$(findstring NT,$(shell uname -s)))
MSYS_PREFIX ?= $(if $(MSYSTEM_PREFIX),$(MSYSTEM_PREFIX),/ucrt64)
CC := $(MSYS_PREFIX)/bin/gcc
PKG_CONFIG ?= $(MSYS_PREFIX)/bin/pkg-config
export CC
export MSYS_PREFIX
else
PKG_CONFIG ?= pkg-config
endif
export PKG_CONFIG

USE_HARFBUZZ ?= $(shell $(PKG_CONFIG) --exists harfbuzz && echo 1 || echo 0)
ifeq ($(USE_HARFBUZZ),1)
ifneq (,$(findstring NT,$(shell uname -s)))
HB_CFLAGS := -DHAVE_HARFBUZZ $(subst -I,-idirafter ,$(shell $(PKG_CONFIG) --cflags harfbuzz freetype2))
else
HB_CFLAGS := -DHAVE_HARFBUZZ $(shell $(PKG_CONFIG) --cflags harfbuzz freetype2)
endif
else
HB_CFLAGS :=
endif
export USE_HARFBUZZ HB_CFLAGS

LIBS = lib9 libbio libregexp libthread libmux lib9pclient libauth \
	libauthsrv libip libndb libsec libmp libcomplete libplumb \
	libdraw libmemdraw libmemlayer libframe

all: libs
	$(MAKE) -C src/cmd/acme-sdl3

libs:
	@for d in $(LIBS); do \
		$(MAKE) -C src/$$d || exit 1; \
	done

clean:
	@for d in $(LIBS); do \
		$(MAKE) -C src/$$d clean; \
	done
	$(MAKE) -C src/cmd/acme-sdl3 clean
	find src -name '*.o' -delete
	rm -f bin/acme bin/acme.exe

realclean: clean
	rm -f lib/*.a

.PHONY: all libs clean realclean
