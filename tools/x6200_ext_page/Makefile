# Host test of the X6200's extended page (src/hw/x6200/ext_page.c): the page of gdyuldin's base firmware that CESSB
# is set through. Which base has it (the info block), the CESSB word, the command block (32 bytes, "not sent" in every
# word but the CESSB one), the order (the magic first, once for each start of the base), and that a base without the
# page (Xiegu's) is never written to. `make` builds it and runs it. See ext_page_test.c for the cases;
# tools/hw_x6200 has the same through the real hw_x6200.c and its I2C transfers.
# And of the start's notice on a base without it (src/base_notice_rule.h): when it comes up, from the reads of the info
# block to Cancel, see base_notice_test.c.
SRC    := ../../src
CFLAGS := -std=gnu11 -Wall -Wextra -Werror -O1 -g -pthread -I $(SRC)/hw/x6200

all: test

ext_page_test: ext_page_test.c $(SRC)/hw/x6200/ext_page.c $(SRC)/hw/x6200/ext_page.h $(SRC)/radio_types.h
	$(CC) $(CFLAGS) -o $@ ext_page_test.c $(SRC)/hw/x6200/ext_page.c -lm

base_notice_test: base_notice_test.c $(SRC)/base_notice_rule.h $(SRC)/hw/x6200/ext_page.c $(SRC)/hw/x6200/ext_page.h \
                  $(SRC)/radio_types.h
	$(CC) $(CFLAGS) -I $(SRC) -o $@ base_notice_test.c $(SRC)/hw/x6200/ext_page.c -lm

test: ext_page_test base_notice_test
	./ext_page_test
	./base_notice_test

clean:
	rm -f ext_page_test base_notice_test

.PHONY: all test clean
