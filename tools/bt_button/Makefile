# Host test of what the headset's play/pause button does as a PTT (src/bt_button.h, Settings > Bluetooth > BUTTON PTT,
# #506): `make` builds it and runs it. Header only, no PC build needed.
TOP    := ../..
SRC    := $(TOP)/src
CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Werror -I $(SRC)

all: test

bt_button_test: bt_button_test.c $(SRC)/bt_button.h
	$(CC) $(CFLAGS) -o $@ bt_button_test.c

test: bt_button_test
	./bt_button_test

clean:
	rm -f bt_button_test

.PHONY: all test clean
