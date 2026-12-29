# The default target links only state and wire code. No resolver, socket,
# audio backend, helper, LVGL, or dependency downloads.
CC ?= cc
CFLAGS ?= -O2 -g
WARN = -std=gnu11 -Wall -Wextra -Werror
WIRE = ../../src/dv_config.c ../../dv/protocol.c ../../dv/ysf.c
HEADERS = ../../dv/protocol.h ../../src/dv.h ../../src/tx_player.h
.PHONY: test speech clean

test: build/test
	./build/test

build/test: test.c $(WIRE) $(HEADERS)
	mkdir -p build
	$(CC) $(CFLAGS) $(WARN) -I../../dv -I../../src test.c $(WIRE) -o $@

# Optional in-memory test with a previously built native dv_speech library.
# Build dependencies separately from the repository root (fetches pinned sources):
#   cmake -S dv -B build/dv && cmake --build build/dv --target dv_speech
#   make -C tools/dv speech
NEO ?= ../../build/dv/_deps/dv_mbe-src
LIB ?= ../../build/dv/libdv_speech.a
speech:
	mkdir -p build
	$(CC) $(CFLAGS) $(WARN) -I../../dv -I$(NEO)/include speech_test.c ../../dv/speech.c \
		../../src/wf_proto.c $(WIRE) $(LIB) -lm -o build/speech
	./build/speech

clean:
	rm -rf build
