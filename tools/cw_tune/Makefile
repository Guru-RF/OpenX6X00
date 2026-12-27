# Host test of the tone that the CW Tuner's bars, ZAP and the decoder follow, with the base's CW peak filter in the
# audio (src/cw_decoder; issue #606): `make` builds it and runs it. A keyed station in noise through a CW filter of 200
# to 6000 Hz and the peak of the X6200's open base (off, Q 1 to 10), with a little noise and offset after them: the
# receiver has to be on the station. A filter down to 0 Hz had it on 0 Hz instead, and the bars and the decoder dead.
# DEPS: liquid-dsp (host/build.sh puts it in build-host/deps).
SRC      := ../../src
DEPS     ?= ../../build-host/deps
CXXFLAGS := -std=c++17 -Wall -Wextra -O2 -g -I $(SRC)/cw_decoder -I $(SRC) -I $(DEPS)/include
DECODER  := morse_text.cpp tone_finder.cpp tone_lock.cpp key_detector.cpp element_timer.cpp receiver.cpp

all: test

cw_tune_test: cw_tune_test.cpp $(addprefix $(SRC)/cw_decoder/,$(DECODER) morse_code.c) $(wildcard $(SRC)/cw_decoder/*.h)
	mkdir -p build
	$(CC) -std=gnu11 -O2 -c -o build/morse_code.o $(SRC)/cw_decoder/morse_code.c
	$(CXX) $(CXXFLAGS) -o $@ cw_tune_test.cpp $(addprefix $(SRC)/cw_decoder/,$(DECODER)) build/morse_code.o \
		-L $(DEPS)/lib -Wl,-rpath,$(abspath $(DEPS))/lib -lliquid -lm

test: cw_tune_test
	./cw_tune_test

clean:
	rm -rf cw_tune_test build

.PHONY: all test clean
