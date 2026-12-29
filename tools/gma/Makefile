# The radio's own ADIF writer and a stand-in HTTPS connection. No account or network needed.
SRC := ../../src
.PHONY: test clean

test: build/log_qso
	TMPDIR=$(CURDIR)/build python3 -I -B gma_test.py

build/log_qso: log_qso.c $(SRC)/field/flog.c $(SRC)/field/flog.h
	mkdir -p build
	$(CC) -std=gnu11 -Wall -Wextra -I $(SRC) -o $@ log_qso.c $(SRC)/field/flog.c -lm

clean:
	rm -rf build
