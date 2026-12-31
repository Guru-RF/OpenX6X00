# Host test of Field Ops' references and log modes (src/field/flog.c, issues #81, #154) and NOTA's nearest
# (src/field/refs.c): `make` builds it and runs
# it. See field_refs_test.c for the cases; log_box_test.c the reference typed in Log QSO; x6100_field_test.py checks rootfs/usr/sbin/x6100-field's list readers.
# contests_test.py runs the helper on contests.ics, then contests_test reads the saved list offline.
SRC    := ../../src
CFLAGS := -std=gnu11 -Wall -Wextra -O1 -g -I $(SRC)

all: test

# Log QSO's box: gma_ref(), wca_pad() and log_ok() as dialog_field.c has them
log_box.inc: $(SRC)/dialog_field.c
	awk '/^static char gma_ref\(/,/^}$$/; /^static bool wca_pad\(/,/^}$$/; /^static bool log_ok\(/,/^}$$/' $< > $@

log_box_test: log_box_test.c log_box.inc $(SRC)/field/flog.c $(SRC)/field/flog.h $(SRC)/field/refs.c $(SRC)/field/refs.h
	$(CC) $(CFLAGS) -Wno-format-truncation -o $@ log_box_test.c $(SRC)/field/flog.c $(SRC)/field/refs.c -lm

field_refs_test: field_refs_test.c $(SRC)/field/flog.c $(SRC)/field/flog.h $(SRC)/field/refs.c $(SRC)/field/refs.h
	$(CC) $(CFLAGS) -o $@ field_refs_test.c $(SRC)/field/flog.c $(SRC)/field/refs.c -lm

contests_test: contests_test.c $(SRC)/field/contests.c $(SRC)/field/contests.h
	$(CC) $(CFLAGS) -o $@ contests_test.c $(SRC)/field/contests.c

test: field_refs_test log_box_test contests_test
	./field_refs_test
	./log_box_test
	python3 x6100_field_test.py
	python3 -B contests_test.py

clean:
	rm -f field_refs_test log_box_test log_box.inc contests_test

.PHONY: all test clean
