# Host test of the NAVTEX messages (src/navtex/navmsg.c) against the Python prototype (~/navtex_tr/corpus):
# `make` builds navmsg_dump and navtr_dump and compares what both cut out of the same SDR and radio logs, then the
# French of every line of the corpus in each language, then the English (NAVTR_CIBLE=en). gen_tables.py makes the C tables from the prototype's glossaries.
SRC    := ../../src
CFLAGS := -std=gnu11 -Wall -Wextra -O1 -g -I $(SRC)

all: test

navtr_dump: navtr_dump.c $(SRC)/navtex/navtr.c $(SRC)/navtex/navtr.h $(SRC)/navtex/navtr_tables.c $(SRC)/navtex/navtr_tables.h $(SRC)/navtex/rx.c
	$(CC) $(CFLAGS) -o $@ navtr_dump.c $(SRC)/navtex/navtr.c $(SRC)/navtex/navtr_tables.c $(SRC)/navtex/rx.c

navmsg_dump: navmsg_dump.c $(SRC)/navtex/navmsg.c $(SRC)/navtex/navmsg.h
	$(CC) $(CFLAGS) -o $@ navmsg_dump.c $(SRC)/navtex/navmsg.c

navtr_tr_dump: navtr_tr_dump.c $(SRC)/navtex/navtr.c $(SRC)/navtex/navtr.h $(SRC)/navtex/navtr_tables.c $(SRC)/navtex/rx.c $(SRC)/navtex/rx.h
	$(CC) $(CFLAGS) -o $@ navtr_tr_dump.c $(SRC)/navtex/navtr.c $(SRC)/navtex/navtr_tables.c $(SRC)/navtex/rx.c

navfu_dump: navfu_dump.c $(SRC)/navtex/navfu.c $(SRC)/navtex/navfu.h $(SRC)/navtex/navtr_tables.c
	$(CC) $(CFLAGS) -o $@ navfu_dump.c $(SRC)/navtex/navfu.c $(SRC)/navtex/navtr_tables.c

NAVPART_SRC := $(SRC)/navtex/navmsg.c $(SRC)/navtex/navstore.c $(SRC)/navtex/navtr.c $(SRC)/navtex/navtr_tables.c $(SRC)/navtex/rx.c $(SRC)/navtex/navfu.c
navpart_test: navpart_test.c $(NAVPART_SRC) $(SRC)/navtex/navstore.h $(SRC)/navtex/navmsg.h
	$(CC) $(CFLAGS) -fsanitize=address,undefined -o $@ navpart_test.c $(NAVPART_SRC) -lm

navauto: navauto.c $(NAVPART_SRC) $(SRC)/navtex/navstore.h
	$(CC) $(CFLAGS) -O2 -o $@ navauto.c $(NAVPART_SRC) -lm

rx_dump: rx_dump.c $(SRC)/navtex/rx.c $(SRC)/navtex/rx.h
	$(CC) $(CFLAGS) -o $@ rx_dump.c $(SRC)/navtex/rx.c

test: navmsg_dump navtr_dump navtr_tr_dump rx_dump navfu_dump navpart_test navauto
	python3 -I compare_msg.py
	python3 -I compare_tr.py
	python3 -I compare_rx.py
	python3 -I compare_tr_tr.py 5 10
	NAVTR_CIBLE=en python3 -I compare_tr.py
	NAVTR_CIBLE=en python3 -I compare_tr_tr.py 5 10
	python3 -I compare_fu.py 2 1
	for f in part/*.txt; do echo "pris en route : $$f"; ./navpart_test $$f /tmp/navpart_store.$$$$ || exit 1; done

# the damaged lines, longer: make fuzz
fuzz: navtr_dump navtr_tr_dump navfu_dump
	python3 -I fuzz_tr.py 1
	python3 -I compare_tr_tr.py 11 40
	NAVTR_CIBLE=en python3 -I fuzz_tr.py 2
	NAVTR_CIBLE=en python3 -I compare_tr_tr.py 12 40
	python3 -I compare_fu.py 9 6

clean:
	rm -f navmsg_dump navtr_dump navtr_tr_dump rx_dump navfu_dump navpart_test navauto

.PHONY: all test fuzz clean
