# Host tests of the CW Console's DeepCW reader (src/deepcw): `make` builds them and runs them. No ONNX, no Python:
# the model in C as the radio runs it, with the weight file of the image.
# - deepcw_model_test: the C model against ONNX Runtime's output for e04's model_narrow.onnx on three inputs
#   (fixture.bin, made once by make_fixture.py), and weight files that must not load (cut, longer, another layout);
# - deepcw_stream_test: keyed CW in noise through the reader a second at a time: the text, once, down to -4 dB,
#   nothing on noise, the flush at the start of a transmission.
# `make bench` times the model on this machine. The weight file itself comes from e04's model with export_weights.py
# (needs the onnx and numpy packages; see its head).
SRC     := ../../src
WEIGHTS := ../../rootfs/usr/share/x6100/deepcw/narrow.bin
CFLAGS  := -std=gnu11 -Wall -Wextra -O2 -g -I $(SRC)
# the model as the GUI compiles it (src/CMakeLists.txt)
MODEL   := -std=gnu11 -Wall -Wextra -O3 -ffast-math -I $(SRC)

all: test

build/deepcw_model.o: $(SRC)/deepcw/deepcw_model.c $(SRC)/deepcw/deepcw_model.h
	mkdir -p build && $(CC) $(MODEL) -c -o $@ $<

build/deepcw_stream.o: $(SRC)/deepcw/deepcw_stream.c $(wildcard $(SRC)/deepcw/*.h)
	mkdir -p build && $(CC) $(CFLAGS) -c -o $@ $<

deepcw_model_test: deepcw_model_test.c build/deepcw_model.o
	$(CC) $(CFLAGS) -o $@ $^ -lm

deepcw_stream_test: deepcw_stream_test.c build/deepcw_model.o build/deepcw_stream.o
	$(CC) $(CFLAGS) -o $@ $^ -lm

test: deepcw_model_test deepcw_stream_test
	./deepcw_model_test $(WEIGHTS) fixture.bin
	./deepcw_stream_test $(WEIGHTS)

bench: deepcw_model_test
	./deepcw_model_test $(WEIGHTS) fixture.bin bench

clean:
	rm -rf deepcw_model_test deepcw_stream_test build

.PHONY: all test bench clean
