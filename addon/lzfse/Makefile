#
# Makefile for LZFSE - Apple LZFSE/LZVN reference decoder (BSD-licensed)
#
# Only the decode-side sources are built; the encoder and CLI are omitted.
#

USBODEHOME = ../..
STDLIBHOME = $(USBODEHOME)/circle-stdlib
NEWLIBDIR = $(STDLIBHOME)/install/$(NEWLIB_ARCH)
CIRCLEHOME = $(STDLIBHOME)/libs/circle

LZFSE_SRC = $(USBODEHOME)/addon/lzfse/src

OBJS = lzfse_decode.o lzfse_decode_base.o lzfse_fse.o lzvn_decode_base.o

vpath %.c $(LZFSE_SRC)

liblzfse.a: $(OBJS)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) cr $@ $(OBJS)

include $(STDLIBHOME)/Config.mk
include $(CIRCLEHOME)/Rules.mk

CFLAGS += -I $(LZFSE_SRC)

-include $(DEPS)
