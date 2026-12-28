# Host only. Build the production expander against the test settings, without the radio or LVGL.
SRC := ../../src
STUB := ../qso_log/stub_include
CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -I $(STUB) -I $(SRC) -DBOARD_DATA='"build"'

test: build/psk_macro_test build/digi_history_test
	./build/psk_macro_test
	./build/digi_history_test

build/psk_macro.c: $(SRC)/psk_macro.c
	mkdir -p build
	cp $< $@

build/psk_macro_test: psk_macro_test.c build/psk_macro.c $(SRC)/psk_macro.h $(SRC)/digi_qso.h $(STUB)/params/params.h
	$(CC) $(CFLAGS) -o $@ $< build/psk_macro.c

build/digi_history_test: digi_history_test.c $(SRC)/digi_history.c $(SRC)/digi_history.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $< $(SRC)/digi_history.c

clean:
	rm -rf build

.PHONY: test clean
