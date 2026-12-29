# Standalone host test, no LVGL or radio required.
SRC := ../../src
CFLAGS ?= -O2 -g

test: build/feld_hell_test
	./$<

build/feld_hell_test: feld_hell_test.c $(SRC)/feld_hell.c $(SRC)/feld_hell.h
	mkdir -p build
	$(CC) $(CFLAGS) -UNDEBUG -std=gnu11 -Wall -Wextra -I$(SRC) -o $@ $(filter %.c,$^) -lm

clean:
	rm -rf build

.PHONY: test clean
