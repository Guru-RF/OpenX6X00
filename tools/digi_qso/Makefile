# Host regression tests for the keyboard modes. Build the actual RTTY pages
# against a small stand-in for the screen, with the production log and ADIF.
SRC := ../../src
CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Wno-sign-compare -Wno-address -Wno-format-truncation -Wno-unused-function \
          -I ../qso_log/stub_include -I $(SRC) -DBOARD_DATA='"build"'
FILES := build/rtty_freq.inc build/rtty_send.inc build/digi_qso.inc build/psk.inc build/day.inc \
         build/psk_macro.c build/qso_log.c ../qso_log/build/canon.c \
         $(SRC)/rtty_macro.c $(SRC)/rtty_tx.c $(SRC)/cw_parse.c $(SRC)/qth/qth.c $(SRC)/adif.c $(SRC)/field/flog.c $(SRC)/field/refs.c

test: build/digi_qso_test
	rm -f build/qso_log.db build/day.adi build/activation.adi
	./build/digi_qso_test

# RTTY's logged frequency and the sideband it takes, PSK save callback and Field Ops log selection.
build/rtty_freq.inc: $(SRC)/rtty.c
	mkdir -p build
	awk '/^static int side\(/,/^}$$/; /^(static )?uint32_t rtty_(signal|log)_freq\(/,/^}$$/' $< > $@

build/psk.inc: $(SRC)/dialog_psk.c
	mkdir -p build
	awk '/^static void log_press_cb\(.*;$$/; /^static button_data_t btn_log =/,/^};$$/; \
	     /^static buttons_page_t page_6 =/,/^};$$/; /^static void log_press_cb\(.*\)$$/,/^}$$/' $< > $@

build/day.inc: $(SRC)/dialog_field.c Makefile
	mkdir -p build
	awk '/^typedef enum .* screen_t;|^#define PROG_LETTERS/; /Kept on the SD card/,/^static bool st_loaded;/; \
	     /^static void (state_load|ensure_state|parse_log_text)\(/,/^}$$/; /^static bool (ref_ok|log_add)\(/,/^}$$/; \
	     /^static bool activation_log_add\(.* {$$/,/^}$$/; \
	     /^static int32_t log_frequency\(/,/^}$$/; /^static void log_where\(/,/^}$$/; /^static char gma_ref\(/,/^}$$/; \
	     /^bool dialog_field_qso_log(_ref)?\(/,/^}$$/; /^(void|bool) dialog_field_day_log\(/,/^}$$/' $< > $@

# The screen and radio headers pull in LVGL, liquid and ft8lib.
build/%.inc: $(SRC)/%.c
	mkdir -p build
	sed '/^#include "/d' $< > $@

build/%.c: $(SRC)/%.c
	mkdir -p build
	cp $< $@

../qso_log/build/canon.c: $(SRC)/util.cpp
	$(MAKE) -C ../qso_log build/canon.c

build/digi_qso_test: digi_qso_test.c $(FILES) $(SRC)/digi_qso.h $(SRC)/qso_log.h
	$(CC) $(CFLAGS) -o $@ $< $(filter %.c,$(FILES)) -lsqlite3 -lm -pthread

clean:
	rm -rf build

.PHONY: test clean
