# The production UDP server and cat.cpp with the TCI host test's radio,
# PulseAudio tone source and playback file. No sound device or radio.
SRC := ../../src
TCI := ../tci
PORT ?= 35121
PYTHON ?= python3
COPIED := board.h radio_types.h cat.cpp cat.h cat_link.h common/queue.h cfg/ham_bands.c cfg/ham_bands.h \
          cfg/scope_zoom.h control_owner.c control_owner.h wfview.c wfview.h wfview_config.c wf_proto.c wf_proto.h \
          network_tx.c network_tx.h tx_player.h scheduler.h tci_server.h tci_ask.h cw_encoder.h cw_beacon.h \
          remote_sessions.h cw_decoder/morse_code.h cw_decoder/morse_code.c dsp.h helpers.h
FLAGS := -I stub_include -I $(TCI)/stub_include -I build -pthread -O1 -g -Wall -DTCI_STUBS_NO_MAIN \
         -DWF_LOOPBACK -DWF_PORT=$(PORT) -DBOARD_DATA='"."' $(EXTRA)
CSRC := build/wfview.c build/wfview_config.c build/wf_proto.c build/network_tx.c build/control_owner.c \
        build/cfg/ham_bands.c build/cw_decoder/morse_code.c $(TCI)/stubs.c host.c

all: test

build/.copied: $(addprefix $(SRC)/,$(COPIED)) Makefile
	mkdir -p build/cfg build/common build/cw_decoder
	cd $(SRC) && cp --parents $(COPIED) $(CURDIR)/build
	touch $@

build/X6200: FLAGS += -DBOARD_X6200
build/X6100 build/X6200: build/.copied host.c $(TCI)/stubs.c $(wildcard stub_include/*.h stub_include/cfg/*.h) Makefile
	mkdir -p $@.obj
	for source in $(CSRC); do $(CC) -std=gnu11 $(FLAGS) -c $$source -o $@.obj/$$(basename $$source).o || exit 1; done
	$(CXX) -std=gnu++17 $(FLAGS) -Wno-unused-function build/cat.cpp $@.obj/*.o -Wl,--wrap=clock_gettime -o $@ -lm

test: build/X6100 build/X6200
	$(PYTHON) -I -B test.py $(PORT) X6100
	$(PYTHON) -I -B test.py $(PORT) X6200

web:
	$(PYTHON) -I -B web_test.py

clean:
	rm -rf build

.PHONY: all test web clean
