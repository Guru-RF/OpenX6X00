# Host test of radio.c's side of the X6200's WR12 (#134): `make` builds it and runs it. The real src/radio.c, compiled
# as the PC build compiles it for the X6200 (BOARD_X6200, HOST_BUILD), with the real hw_stub.c, base_guard.c,
# ham_bands.c and tx_ranges.c, and stand-ins for the settings, the WR12's driver and the rest of the GUI (fakes.c). What
# radio.c sends the base is caught on its way to hw_stub.c (--wrap); the radio's own thread is not started (--wrap of
# pthread_create): no packets, the base keys by itself only when the test says so, its data is taken as flowing (--wrap
# of base_no_data: these cases are the WR12's; tools/base_guard tests the no-data rule, #152), and the base log as
# free (--wrap of base_guard_log_free: its one line a second is base_guard's), the CW key's pin caught too (--wrap of
# hw_pin_set). radio.c is compiled inside radio_thread.c, which hands the test the radio thread's turn at the base's
# open TX (#176), and its readings of the base's supply (radio_tick, the packets the test's: --wrap of hw_flow_read)
# through the real bat_watch.c to the top bar and the battery model (#223), and the keepalive's block with what the
# base can do changed (#530: --wrap of hw_caps). See radio_wr12_test.c for the cases, fakes.h for the stand-ins;
# radio.c's log goes to radio_wr12_test.log here, removed after a run that passed.
# radio.c's headers want what the PC build has (host/README.md): LVGL beside src/ (LVGL), liquid-dsp's headers
# (DEPS, as host/build.sh puts them in build-host/deps), and libnm's (pkg-config).
TOP    := ../..
SRC    := $(TOP)/src
DEPS   ?= $(TOP)/build-host/deps
LVGL   ?= $(TOP)/lvgl
DEFS   := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DUSE_SDL=1 -DUSE_DRM=0 \
          -DUSE_FBDEV=0 -DBOARD_DATA='"$(CURDIR)/build"' -DBOARD_SHARE='"$(CURDIR)/build"' \
          -DBASE_GUARD_LOG='"$(CURDIR)/build/base_i2c.log"'
INC    := -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(LVGL) $(shell pkg-config --cflags libnm)
# radio.c as the PC build has it, without its warnings; the test's own files with them (but params/types.h's comment)
GUI    = -std=gnu11 -O1 -g -pthread $(DEFS) $(INC)
CFLAGS = $(GUI) -Wall -Wextra -Wno-comment
WRAPS  := -Wl,--wrap=hw_vfo_set_freq -Wl,--wrap=hw_set_i -Wl,--wrap=hw_set_f -Wl,--wrap=pthread_create \
          -Wl,--wrap=pthread_detach -Wl,--wrap=base_no_data -Wl,--wrap=base_guard_log_free -Wl,--wrap=hw_pin_set \
          -Wl,--wrap=hw_flow_read -Wl,--wrap=hw_caps

all: test

# Exercise the same supply transitions (power_test.c), and RTTY's carrier off the dial (carrier_test.c, #495), through
# radio.c on both boards; the waterfall's Cursor (cursor_test.c, #243) on the X6100, whose base has an IF shift. QO-100
# (qo100_test.c, #394) on both: the satellite's frequencies, the converters' IFs at the base and the line in the log,
# through the real qo100.c, field/flog.c and adif.c. FM (fm_test.c, #727, #734): the squelch of a base without one for FM
# on both, NFM's IF shift on the X6100.
COMMON := fakes.c ../speech/silent.c $(SRC)/hw/stub/hw_stub.c $(SRC)/base_guard.c $(SRC)/pa_bias.c $(SRC)/qo100.c \
          $(SRC)/cfg/ham_bands.c $(SRC)/cfg/tx_ranges.c $(SRC)/bat_watch.c
LOG    := $(SRC)/field/flog.c $(SRC)/adif.c

build/radio.o radio_wr12_test build/power_x6200 build/carrier_x6200 build/qo100_x6200 build/fm_x6200: \
    private DEFS += -DBOARD_X6200=1
build/radio.o build/radio_x6100.o: radio_thread.c $(SRC)/radio.c $(wildcard $(SRC)/*.h $(SRC)/hw/*.h $(SRC)/cfg/*.h)
	mkdir -p build && $(CC) $(GUI) -c -o $@ radio_thread.c

radio_wr12_test: radio_wr12_test.c build/radio.o
build/power_x6200: power_test.c build/radio.o
build/power_x6100: power_test.c build/radio_x6100.o
build/carrier_x6200: carrier_test.c build/radio.o
build/carrier_x6100: carrier_test.c build/radio_x6100.o
build/cursor_x6100: cursor_test.c build/radio_x6100.o
build/fm_x6200: fm_test.c build/radio.o
build/fm_x6100: fm_test.c build/radio_x6100.o
build/qo100_x6200: qo100_test.c build/radio.o $(LOG)
build/qo100_x6100: qo100_test.c build/radio_x6100.o $(LOG)
# adif.c cuts a longer call or name to the day's log's fields and keeps an old helper, as tools/adif compiles it
build/qo100_x6200 build/qo100_x6100: private CFLAGS += -Wno-format-truncation -Wno-unused-function
radio_wr12_test build/power_x6200 build/power_x6100 build/carrier_x6200 build/carrier_x6100 build/cursor_x6100 \
build/qo100_x6200 build/qo100_x6100 build/fm_x6200 build/fm_x6100: $(COMMON) fakes.h
	$(CC) $(CFLAGS) -o $@ $(filter %.c %.o,$^) -lm $(WRAPS)

test: radio_wr12_test build/power_x6100 build/power_x6200 build/carrier_x6100 build/carrier_x6200 build/cursor_x6100 \
      build/qo100_x6100 build/qo100_x6200 build/fm_x6100 build/fm_x6200
	./radio_wr12_test
	./build/power_x6100
	./build/power_x6200
	./build/carrier_x6100
	./build/carrier_x6200
	./build/cursor_x6100
	./build/qo100_x6100
	./build/qo100_x6200
	./build/fm_x6100
	./build/fm_x6200

# QO-100 alone
qo100: build/qo100_x6100 build/qo100_x6200
	./build/qo100_x6100
	./build/qo100_x6200

# FM alone
fm: build/fm_x6100 build/fm_x6200
	./build/fm_x6100
	./build/fm_x6200

clean:
	rm -rf radio_wr12_test radio_wr12_test.log build

.PHONY: all test qo100 fm sdr clean

# Main screen web SDRs, with both radios' PTT paths and no outside connections.
build/sdr_x6200: private DEFS += -DBOARD_X6200=1
build/sdr_x6200: build/radio.o
build/sdr_x6100: build/radio_x6100.o
build/sdr_x6100 build/sdr_x6200: sdr_test.c $(SRC)/sdr.c $(COMMON) fakes.h
	$(CC) $(CFLAGS) -o $@ $(filter %.c %.o,$^) -lm $(WRAPS)

sdr: build/sdr_x6100 build/sdr_x6200
	./build/sdr_x6100
	./build/sdr_x6200
	python3 -I -B sdr_protocol_test.py

test: sdr

# Mic Shy uses the real voice apps' PTT dispatcher. Drop the unused network and LVGL code.
build/mic_shy_x6200: private DEFS += -DBOARD_X6200=1
build/mic_shy_x6200: build/radio.o
build/mic_shy_x6100: build/radio_x6100.o
build/mic_shy_x6100 build/mic_shy_x6200: mic_shy_test.c $(SRC)/mic_shy.c $(SRC)/voice_net.c $(SRC)/voice_ptt.c $(COMMON) fakes.h
	$(CC) $(GUI) -ffunction-sections -fdata-sections -o $@ $(filter %.c %.o,$^) -lm $(WRAPS) -Wl,--wrap=vnet_current,--gc-sections

.PHONY: mic_shy
mic_shy: build/mic_shy_x6100 build/mic_shy_x6200
	./build/mic_shy_x6100
	./build/mic_shy_x6200

test: mic_shy
