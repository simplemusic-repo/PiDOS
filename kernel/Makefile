# PiDOS kernel. Called by scripts/build-kernel.sh (CIRCLEHOME, VERSION, SRC, CORE).
VPATH	= $(SRC)
OBJS	= main.o kernel.o display.o audio.o threads.o switch.o files.o storage.o shot.o bluetooth.o btport.o logbuffer.o $(CORE)

LIBS	= $(CIRCLEHOME)/addon/fatfs/libfatfs.a \
	  $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
	  $(CIRCLEHOME)/lib/sound/libsound.a \
	  $(CIRCLEHOME)/lib/usb/libusb.a \
	  $(CIRCLEHOME)/lib/input/libinput.a \
	  $(CIRCLEHOME)/lib/fs/libfs.a \
	  $(CIRCLEHOME)/lib/sched/libsched.a \
	  $(CIRCLEHOME)/lib/libcircle.a

include $(CIRCLEHOME)/Rules.mk

INCLUDE	+= -I$(SRC) -I$(CIRCLEHOME)/addon
CPPFLAGS += -DPIDOS_VERSION=\"$(VERSION)\" -DSPLASH_FILE=\"$(SRC)/splash.bin\"

display.o: OPTIMIZE = -O3
display.o: $(SRC)/splash.bin

-include $(DEPS)
