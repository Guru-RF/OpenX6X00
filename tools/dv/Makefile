# The default target links only state and wire code. No resolver, socket,
# audio backend, helper, LVGL, or dependency downloads.
CC ?= cc
CFLAGS ?= -O2 -g
WARN = -std=gnu11 -Wall -Wextra -Werror
WIRE = ../../src/dv_config.c ../../dv/protocol.c ../../dv/ysf.c ../../dv/echo_list.c
HEADERS = ../../dv/echo_directory.h ../../dv/protocol.h ../../src/dv.h ../../src/tx_player.h
.PHONY: test speech clean

test: build/test
	./build/test
	python3 menus.py

build/test: test.c $(WIRE) $(HEADERS)
	mkdir -p build
	$(CC) $(CFLAGS) $(WARN) -I../../dv -I../../src test.c $(WIRE) -o $@

# Optional in-memory test with a previously built native dv_speech library.
# Build dependencies separately from the repository root (fetches pinned sources):
#   cmake -S dv -B build/dv && cmake --build build/dv --target dv_speech dv_gsm_codec
#   make -C tools/dv speech
NEO ?= ../../build/dv/_deps/dv_mbe-src
LIB ?= ../../build/dv/libdv_speech.a
GSM ?= ../../build/dv
speech:
	mkdir -p build
	$(CC) $(CFLAGS) $(WARN) -I../../dv -I$(NEO)/include -I$(GSM)/_deps/dv_gsm-src/inc speech_test.c ../../dv/speech.c \
		../../src/wf_proto.c $(WIRE) $(LIB) $(GSM)/libdv_gsm_codec.a -lm -o build/speech
	./build/speech

clean:
	rm -rf build

# Optional real windows. Reuse the LVGL built by tools/modes_menu/run.sh.
LVGL_LIB ?= ../modes_menu/build/lvgl/lib/liblvgl.a
.PHONY: ui
ui:
	mkdir -p build
	printf '%s\n' 'dstar peer.invalid 30051 C DCS999 E' 'ysf peer.invalid 42000' \
		'allstar peer.invalid 4569 123 456' 'echolink 456' > build/digital-voice.conf
	$(CC) $(CFLAGS) -std=gnu11 -DBOARD_DATA='"build"' -DLV_DRAW_NEON=0 -DLV_CONF_INCLUDE_SIMPLE \
		-DLV_LVGL_H_INCLUDE_SIMPLE -include ../../src/i18n.h -I../.. -I../../src -I../../lvgl \
		-I../modes_menu/build/deps ui.c ../../src/dv_config.c ../../src/fonts/sony_20.c \
		../../src/fonts/sony_22.c ../../src/fonts/sony_30.c $(LVGL_LIB) -lm -lpthread -o build/ui
	./build/ui
