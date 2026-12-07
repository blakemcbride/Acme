LIBNAME = libframe.a
SRCS = frbox.c frdelete.c frdraw.c frinit.c frinsert.c frptofchar.c \
	frselect.c frstr.c frutil.c
ifeq ($(USE_HARFBUZZ),1)
EXTRA_CFLAGS += $(HB_CFLAGS)
endif
include ../mklib.mk
