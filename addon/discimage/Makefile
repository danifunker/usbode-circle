#
# Makefile
#
USBODEHOME = ../..
STDLIBHOME = $(USBODEHOME)/circle-stdlib
NEWLIBDIR = $(STDLIBHOME)/install/$(NEWLIB_ARCH)
CIRCLEHOME = $(STDLIBHOME)/libs/circle

OBJS    = cuebinfile.o mdsfile.o chdfile.o dmgparser.o dmgfile.o util.o

$(info *** discimage Makefile Diagnostics ***)
$(info OBJS = $(OBJS))
$(info PWD = $(shell pwd))

libdiscimage.a: $(OBJS)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) cr $@ $(OBJS)

include $(STDLIBHOME)/Config.mk
include $(CIRCLEHOME)/Rules.mk

CFLAGS += -I $(USBODEHOME)/addon/libchdr-src/include \
          -I $(USBODEHOME)/addon/libchdr-src/deps/zlib-1.3.1 \
          -I $(USBODEHOME)/addon/lzfse/src \
          -I $(USBODEHOME)/addon

-include $(DEPS)