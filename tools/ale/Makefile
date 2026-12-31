# Host tests of 2G ALE (src/ale*.c, #272): `make -j3` builds and runs them all, side by side, in a quarter of a minute;
# `make run_link_test` one of them. No radio, no LVGL.
# README.md says what each one shows and where its expected values come from.
# ale_tx.c is copied to build/ first: a quoted #include looks beside the including file before the -I paths, and the
# headers in stub_include must win over src/ (as in tools/beacon).
SRC    := ../../src
CFLAGS := -std=gnu11 -Wall -Wextra -O2 -g -pthread
CORE   := $(addprefix $(SRC)/,ale.c ale_modem.c ale_ear.c ale_lqa.c ale_link.c ale_setup.c)
DEPS   := test.h Makefile $(wildcard $(SRC)/ale*.h)

all: test

ale_test link_test: %: %.c $(CORE) $(DEPS)
	$(CC) $(CFLAGS) -I$(SRC) -o $@ $< $(CORE) -lm

tx_test: tx_test.c $(CORE) $(SRC)/ale_tx.c $(SRC)/tx_player.h $(DEPS) $(wildcard stub_include/*.h)
	mkdir -p build
	cp $(SRC)/ale_tx.c $(SRC)/tx_player.h build/
	$(CC) $(CFLAGS) -Istub_include -Ibuild -idirafter $(SRC) -o $@ tx_test.c build/ale_tx.c $(CORE) -lm

# One way on the air: of the ALE files only ale_tx.c may call tx_player.c, and none keys the radio, moves its transmitter,
# sets its power or writes to the base by itself
paths:
	! grep -nE 'tx_player_|radio_set_(ptt|modem|pwr|tx_freq|tx_mode|morse|tune)|radio_start_|x6[12]00_|hw_set|cfg_pwr' \
		$(filter-out $(SRC)/ale_tx.c,$(wildcard $(SRC)/ale*.[ch] $(SRC)/dialog_ale*.[ch]))
	! grep -nE 'radio_set_|tx_player_set_pwr|x6[12]00_|hw_set|cfg_pwr' $(SRC)/ale_tx.c

TESTS  := run_ale_test run_link_test run_tx_test

$(TESTS): run_%: %
	./$<

# Only the filter and shutdown functions, without the window or the rest of the GUI.
build/power_test: power_test.c $(SRC)/dialog_ale.c $(SRC)/screen_main.c Makefile
	mkdir -p build
	awk '/^#define (RX|TX)_(LOW|HIGH) /; /^(static )?void (usb|filters|dialog_ale_poweroff)\(/,/^}$$/' $(SRC)/dialog_ale.c > build/power.inc
	awk '/^static void power_off\(void\) {/,/^}$$/' $(SRC)/screen_main.c >> build/power.inc
	$(CC) $(CFLAGS) -Ibuild -o $@ $<

test: $(TESTS) paths build/power_test
	./build/power_test

clean:
	rm -rf ale_test link_test tx_test build

.PHONY: all test paths clean $(TESTS)
