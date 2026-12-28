# Host test of the MSG > CW beacon (#71): `make` builds and runs it. The rules alone (src/cw_beacon.c): the elements of
# a text in QRSS3 and QRSS6, their bands and frequencies, the schedule's start and end on the screen clock (UTC and a
# time zone with summer time). Then the real src/cw_encoder.c on its own thread as on the radio, keying a stand-in key
# and base (beacon_test.c): each element's time, the gaps where the radio receives, the beacon's pause, the TX time
# limit, every way it stops (a change of frequency or mode, the PTT key, the radio in TX from elsewhere, the limit, a
# stop asked), the key always let go after; a beacon waiting for its start, over after its sends or at its end time. A
# TCI client's text (#179): each send's number, done or not (stopped, refused), the speed steps of its text and their
# limits. A send at a speed of its own (cw_encoder_send_wpm, the CW Trainer's calls, #270): its dots, kept to 5-50 WPM,
# and the next send at KEY Speed again.
# `make guard` alone: the CW key's TX time limit itself (guard_test.c). The real keyer under src/radio.c's own CW key
# and the look its radio thread takes at the limit, taken out of it as they are (radio_key_part.c): a QRSS6 dash goes
# out whole, every other key-down is let go at 10 s, also right after that dash. It builds on a tree without QRSS6
# too, where the dash is let go at 10 s and the test fails.
# `make opera` alone: Opera's coding (src/opera.c, opera_test.c), its symbols against the example worked out in the
# published description and against a station received, the callsigns it takes and the time of each element.
# The sources are copied to build/ first: a quoted #include looks beside the including file before the -I paths, and
# the shims in stub_include must win over src/ (as in tools/tune). The clocks are the test's own (--wrap=clock_gettime,
# nanosleep, usleep, time): the keyer's sleeps move them on, a beacon of an hour takes no hour.
SRC    := ../../src
CFLAGS := -std=gnu11 -Wall -Wextra -O1 -g -pthread -I stub_include
OPERA  := $(notdir $(wildcard $(SRC)/opera.c $(SRC)/opera.h))     # none in a tree without Opera, for `make guard`
COPIED := cw_encoder.c cw_encoder.h cw_beacon.c cw_beacon.h cw_decoder.h board.h $(OPERA)
KEYER  := $(addprefix build/,cw_encoder.c cw_beacon.c $(filter %.c,$(OPERA)) cw_decoder/morse_code.c)
MORSE  := cw_decoder/morse_code.c cw_decoder/morse_code.h
SHIMS  := $(wildcard stub_include/*.h stub_include/*/*.h)

all: test

build/.copied: $(addprefix $(SRC)/,$(COPIED) $(MORSE))
	mkdir -p build/cw_decoder
	cp $(addprefix $(SRC)/,$(COPIED)) build/
	cp $(addprefix $(SRC)/,$(MORSE)) build/cw_decoder/
	touch $@

beacon_test: beacon_test.c build/.copied $(SHIMS)
	$(CC) $(CFLAGS) -I build -o $@ beacon_test.c $(KEYER) \
		-Wl,--wrap=clock_gettime,--wrap=nanosleep,--wrap=usleep,--wrap=time

# The CW key of radio.c: what it keeps, its functions, and the radio thread's look at the TX time limit
build/radio_key.inc: $(SRC)/radio.c
	mkdir -p build
	awk '/^static [a-z0-9_ ]+ +morse_[a-z_]+;/ { sub(/;.*/, ";"); print } \
	  /^(static )?(bool|void|unsigned) (radio_set_morse_key|radio_morse_key|morse_)[a-z_]*\(.*\{$$/,/^}$$/' $< > $@

build/guard_test: guard_test.c radio_key_part.c radio_key_part.h build/radio_key.inc build/.copied $(SHIMS)
	$(CC) $(CFLAGS) -I build -o $@ guard_test.c radio_key_part.c $(KEYER) \
		-Wl,--wrap=clock_gettime,--wrap=nanosleep,--wrap=usleep,--wrap=time \
		-Wl,--wrap=pthread_create,--wrap=pthread_join

guard: build/guard_test
	./build/guard_test

build/opera_test: opera_test.c build/.copied $(SHIMS)
	$(CC) $(CFLAGS) -I build -o $@ opera_test.c build/opera.c build/cw_beacon.c build/cw_decoder/morse_code.c

opera: build/opera_test
	./build/opera_test

test: guard opera beacon_test
	./beacon_test

clean:
	rm -rf beacon_test build

.PHONY: all guard opera test clean
