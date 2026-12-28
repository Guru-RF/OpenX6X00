# Host test of the broadcast stations' lookup (src/broadcast_db.c): the lookup by the frequency index against the scan
# of the whole list, on the EiBi list the image ships. `make` builds it and runs it. See broadcast_db_test.c.
SRC    := ../../src
CFLAGS := -std=gnu11 -Wall -Wextra -O1 -g -I $(SRC)
DB_FLAGS := -DBOARD_DATA='"."' -DBOARD_SHARE='"../../rootfs/usr/share/x6100"'

all: test

broadcast_db_test: broadcast_db_test.c $(SRC)/broadcast_db.c $(SRC)/broadcast_db.h
	$(CC) $(CFLAGS) $(DB_FLAGS) -o $@ broadcast_db_test.c -lm

build/swl_list_test: swl_list_test.c $(SRC)/swl_list.c $(SRC)/swl_list.h $(SRC)/broadcast_db.c $(SRC)/broadcast_db.h
	mkdir -p build
	$(CC) $(CFLAGS) -DBOARD_DATA='"build"' -DBOARD_SHARE='"build"' -o $@ swl_list_test.c $(SRC)/swl_list.c $(SRC)/broadcast_db.c -lm

swl: build/swl_list_test
	./build/swl_list_test

test: broadcast_db_test swl
	./broadcast_db_test

clean:
	rm -f broadcast_db_test broadcast.csv build/swl_list_test build/broadcast.csv

.PHONY: all test swl clean
