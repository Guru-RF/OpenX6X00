# Host test of the digital apps' TX level on the X6200 (src/tx_player.c, src/tx_level.c; #126 #123 #16 #591): `make`
# builds and runs it, `make verbose` prints each scenario's transmissions too. The real tx_player.c and tx_level.c send
# FT8 transmissions in a row to a model X6200 base (txlevel_test.c), then to a model X6100, also XARA's keys that are
# silent for 3 s first (#120): the level learned by one is where the next starts, as on the radio. Then the bench's
# X6200 with gdyuldin's base, FT8, FT4 and FT2 with the apps' own audio (#591), and with its 1.2.4-rfg8, whose ALC
# follows the drive. The sources are copied to
# build/ first: a quoted #include looks beside the including file before the -I paths, and the shims in stub_include
# must win over src/ (as in tools/tune). The clock is the test's own (--wrap=clock_gettime), moved on by the audio
# played: forty transmissions take no ten minutes. A scenario leaves out the fields it does not use (0).
SRC    := ../../src
CFLAGS := -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers -O1 -g -pthread -I stub_include
COPIED := tx_player.c tx_player.h tx_level.c tx_level.h audio.h radio_types.h base_notice_rule.h base_ours.h \
          ft8/gfsk.c ft8/gfsk.h
SHIMS  := $(wildcard stub_include/*.h stub_include/*/*.h)
SRCS   := txlevel_test.c build/tx_player.c build/tx_level.c

all: test

build/.copied: $(addprefix $(SRC)/,$(COPIED)) Makefile
	mkdir -p build && cp $(filter-out Makefile,$^) build/ && touch $@

# FT8's, FT4's and FT2's audio, the apps' own: without the test's warnings, as the GUI builds it
build/gfsk.o: build/.copied
	$(CC) -std=gnu11 -O1 -g -c -o $@ build/gfsk.c

txlevel_test: txlevel_test.c build/.copied build/gfsk.o $(SHIMS)
	$(CC) $(CFLAGS) -I build -o $@ $(SRCS) build/gfsk.o -lm -Wl,--wrap=clock_gettime

test: txlevel_test
	./txlevel_test

verbose: txlevel_test
	./txlevel_test -v

clean:
	rm -rf txlevel_test build

.PHONY: all test verbose clean
