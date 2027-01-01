# Host test of the X6200's extended page (src/hw/x6200/ext_page.c): the page of gdyuldin's base firmware that CESSB,
# the TX filter and the CW peak are set through. Which base has it (the info block), the three words, the command block
# (32 bytes, "not sent" in every word it is not for), the order (the magic first: for CESSB once for each start of the
# base, for the two others before every block), and that a base without the page (Xiegu's) is never written to. Also
# that the GUI's defaults for the X6200, read from src/cfg/settings_manager.h, are the base's own start values, but for
# CESSB's. `make` builds it and runs it. See ext_page_test.c for the cases; tools/hw_x6200 has the same through the real
# hw_x6200.c and its I2C transfers.
# And of the start's notice on a base older than the one OpenX6X00 goes with (src/base_notice_rule.h): when it comes
# up, from the reads of the info block to Cancel, and which release its Flash now chooses, on a base older than Xiegu's
# 1.0.8 that one (src/base_gate.h), see base_notice_test.c.
SRC    := ../../src
LIST   := ../../rootfs/usr/share/x6100/base_releases.txt
CFLAGS := -std=gnu11 -Wall -Wextra -Werror -O1 -g -pthread -I $(SRC)/hw/x6200

all: test

ext_page_test: ext_page_test.c $(SRC)/hw/x6200/ext_page.c $(SRC)/hw/x6200/ext_page.h $(SRC)/radio_types.h
	$(CC) $(CFLAGS) -DSRC='"$(SRC)"' -o $@ ext_page_test.c $(SRC)/hw/x6200/ext_page.c -lm

base_notice_test: base_notice_test.c $(SRC)/base_notice_rule.h $(SRC)/base_gate.h $(SRC)/base_ours.h \
                  $(SRC)/hw/x6200/ext_page.c $(SRC)/hw/x6200/ext_page.h $(SRC)/radio_types.h
	$(CC) $(CFLAGS) -I $(SRC) -DLIST='"$(LIST)"' -o $@ base_notice_test.c $(SRC)/hw/x6200/ext_page.c -lm

test: ext_page_test base_notice_test
	./ext_page_test
	./base_notice_test

clean:
	rm -f ext_page_test base_notice_test

.PHONY: all test clean
