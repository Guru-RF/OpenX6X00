# Host test of src/remote_psd.c, the Panel's raw spectrum frame ("psd?"): `make` builds it and runs it.
TOP      := ../..
SRC      := $(TOP)/src
CFLAGS   := -std=gnu11 -O1 -g -Wall -Wextra -I $(SRC)

all: test

remote_psd_test: remote_psd_test.c $(SRC)/remote_psd.c $(SRC)/remote_psd.h
	$(CC) $(CFLAGS) -o $@ remote_psd_test.c $(SRC)/remote_psd.c -lm

test: remote_psd_test
	./remote_psd_test

clean:
	rm -f remote_psd_test

.PHONY: all test clean
