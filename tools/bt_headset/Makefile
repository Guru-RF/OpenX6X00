# Host test of a speaker-microphone on a USB Bluetooth dongle (#526, #506): `make` builds it and runs it, for the X6100
# and with -DBOARD_X6200=1. No radio, and never the PC's own Bluetooth, bus or PulseAudio.
#
# bt_headset_test: from what BlueZ, PulseAudio and the kernel say to the transmitter. The real bt_dev.c, audio.c and
# audio_owner.c; screen_main.c's PTT functions and btaudio.cpp's btaudio_mic_source taken out as they are
# (screen_part.c). Stood in for: BlueZ, on a dbus-daemon of the test's own (bluez_fake.c), the kernel's Bluetooth
# monitor, PulseAudio's client calls (pulse_fake.c), the radio and what is drawn. LVGL's headers beside src/ (LVGL),
# liquid-dsp's for the GUI's headers (DEPS); dbus-daemon has to be there.
#
# hfp_test: the other side, in PulseAudio: its hands-free backend with the patches of buildroot/pulseaudio, a headset at
# the end of a socket pair (hfp_test.c). Its source is not in this repository: PULSE, PulseAudio 16.1's as buildroot
# unpacked it in the tree next to this repository, is only read. Without it the patches are not tested, and the output
# says so.
TOP      := ../..
SRC      := $(TOP)/src
DEPS     ?= $(TOP)/build-host/deps
LVGL     ?= $(TOP)
PULSE    ?= $(firstword $(wildcard $(TOP)/../AetherX6[12]00Buildroot/build/build/pulseaudio-16.1))
GLIB     := $(shell pkg-config --cflags gio-2.0 gio-unix-2.0)
DEFS     := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DUSE_SDL=1 -DUSE_DRM=0 -DUSE_FBDEV=0
INC      := -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(LVGL) $(GLIB)
GC       := -ffunction-sections -fdata-sections
GUI      := -std=gnu11 -O1 -g -pthread $(DEFS) $(INC) $(GC)
CFLAGS   := $(GUI) -Wall -Wextra -Wno-comment -Wno-unused-parameter
WRAP     := socket bind ioctl fopen system g_get_monotonic_time snd_mixer_open
LDFLAGS  := -Wl,--gc-sections $(WRAP:%=-Wl,--wrap=%)
LIBS     := $(shell pkg-config --libs gio-2.0 gio-unix-2.0) -lasound -lm -lpthread
HDRS     := $(wildcard $(SRC)/*.h) headset_fakes.h
OBJS     := bt_dev.o audio.o audio_owner.o voice_eq.o bt_headset_test.o bluez_fake.o pulse_fake.o screen_part.o

all: test

DIRS     := build/x6100/data build/x6100/run build/x6200/data build/x6200/run
$(DIRS):
	mkdir -p $@

# The functions as the main screen has them; one that is gone or renamed leaves a hole the compiler names
build/ptt.inc: $(SRC)/screen_main.c | $(DIRS)
	awk '/^static void mic_ptt_end\(void\);$$/; /^static bool ptt_key\(/,/^}$$/; \
	  /^#define (MIC_TICK_MS|MIC_ALC_FROM_MS|BTN_POLL_MS) /; /^static bt_tx_t +mic_tx;/,/^static int +mic_alc_n;/; \
	  /^static void mic_ptt_end\(void\) \{$$/,/^}$$/; /^static void mic_ptt_cut\(void\) \{$$/,/^}$$/; \
	  /^static void mic_tick_cb\(/,/^}$$/; /^static bool mic_ptt_begin\(/,/^}$$/; \
	  /^static bool side_ptt_key\(/,/^}$$/; /^static void btn_poll_cb\(/,/^}$$/' $< > $@

build/mic_source.inc: $(SRC)/btaudio.cpp | $(DIRS)
	awk '/^bool btaudio_mic_source\(/,/^}$$/' $< > $@

# Each radio's test in a folder of its own: they can run at the same time (make -j2)
build/x6100/%.o: BOARD = -DBOARD_DATA='"build/x6100/data"' -DRUN_DIR='"build/x6100/run"'
build/x6200/%.o: BOARD = -DBOARD_X6200=1 -DBOARD_DATA='"build/x6200/data"' -DRUN_DIR='"build/x6200/run"'

# The GUI's files as the PC build has them, without its warnings; the test's own with them
build/x6100/%.o: $(SRC)/%.c $(HDRS) | $(DIRS)
	$(CC) $(GUI) $(BOARD) -c -o $@ $<

build/x6200/%.o: $(SRC)/%.c $(HDRS) | $(DIRS)
	$(CC) $(GUI) $(BOARD) -c -o $@ $<

build/x6100/%.o: %.c $(HDRS) | $(DIRS)
	$(CC) $(CFLAGS) $(BOARD) -I build -c -o $@ $<

build/x6200/%.o: %.c $(HDRS) | $(DIRS)
	$(CC) $(CFLAGS) $(BOARD) -I build -c -o $@ $<

build/x6100/screen_part.o build/x6200/screen_part.o: build/ptt.inc build/mic_source.inc

build/bt_headset_x6100: $(OBJS:%=build/x6100/%)
	$(CC) -o $@ $^ $(LDFLAGS) $(LIBS)

build/bt_headset_x6200: $(OBJS:%=build/x6200/%)
	$(CC) -o $@ $^ $(LDFLAGS) $(LIBS)

run_x6100: build/bt_headset_x6100
	./build/bt_headset_x6100

run_x6200: build/bt_headset_x6200
	./build/bt_headset_x6200

# PulseAudio's two files with the patches buildroot has not put in them already (its list says), against PulseAudio's own
# headers. BlueZ's headers have to be there (bluetooth/bluetooth.h). What the test does not stand in for traps when it is
# called: weak functions for all that the two files want
PATCHES  := $(sort $(wildcard $(TOP)/buildroot/pulseaudio/*.patch))
BT       := src/modules/bluetooth
PA       := -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-unused-function $(GC) -D_GNU_SOURCE \
            -DPACKAGE='"pulseaudio"' -DPACKAGE_VERSION='"16.1"' -DHAVE_DBUS=1 -DHAVE_BLUEZ_5_NATIVE_HEADSET=1 \
            -DHAVE_ATOMIC_BUILTINS=1 -DHAVE_ATOMIC_BUILTINS_MEMORY_MODEL=1 -DPA_MODULE_NAME=module_bluez5_device \
            -include sys/socket.h -I build/pulse/$(BT) -I . -I $(PULSE)/$(BT) -I $(PULSE)/src \
            $(shell pkg-config --cflags dbus-1)

build/pulse/patched: $(PATCHES) $(if $(PULSE),$(PULSE)/$(BT)/backend-native.c $(PULSE)/$(BT)/module-bluez5-device.c)
	mkdir -p build/pulse/$(BT)
	for f in backend-native module-bluez5-device; do cat $(PULSE)/$(BT)/$$f.c > build/pulse/$(BT)/$$f.c || exit 1; done
	for p in $(PATCHES); do \
	  grep -qs "/$$(basename $$p)$$" $(PULSE)/.applied_patches_list || patch -s -d build/pulse -p1 < $$p || exit 1; done
	touch $@

build/pulse/%.o: %.c hfp_test.h build/pulse/patched
	$(CC) $(PA) -c -o $@ $<

build/pulse/traps.c: build/pulse/hfp_test.o build/pulse/hfp_source_test.o
	nm -u $^ | awk '$$2 ~ /^(pa|profile)_/ && !seen[$$2]++ \
	  {print "__attribute__((weak)) void " $$2 "(void) { __builtin_trap(); }"}' > $@

build/pulse/pa_util.o: pa_util.c build/pulse/patched
	$(CC) $(PA) -c -o $@ $<

build/hfp_test: build/pulse/hfp_test.o build/pulse/hfp_source_test.o build/pulse/pa_util.o build/pulse/traps.c
	$(CC) -o $@ $^ -Wl,--gc-sections -Wl,--wrap=socket $(shell pkg-config --libs dbus-1)

ifneq ($(PULSE),)
run_hfp: build/hfp_test
	./build/hfp_test
else
run_hfp:
	@echo "hfp: NOT RUN, buildroot/pulseaudio's patches are not tested: PULSE=<PulseAudio 16.1's source>"
endif

test: run_x6100 run_x6200 run_hfp

.PHONY: all test run_x6100 run_x6200 run_hfp
