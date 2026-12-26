# Host test of the USB Bluetooth dongle (from OlivLoze's fork, F4OLI): `make` builds and runs it. bt_pick_test.c: what
# an adapter is on each radio and the one the GUI takes (src/bt_pick.h, header only, as bt_dev.c takes it);
# bt_dongle_test.py: rootfs/usr/sbin/bt-dongle against a stand-in sysfs, and against the GUI's rule on the same one, and
# btaudio-ctl sync against a stand-in pactl, all in build/ (removed after a pass).
# bt_keyboard_test drives keyboard discovery against a stand-in for BlueZ.
TOP      := ../..
SRC      := $(TOP)/src
CFLAGS   := -std=gnu11 -O1 -g -Wall -Wextra -I $(SRC)

all: test

bt_pick_test: bt_pick_test.c $(SRC)/bt_pick.h
	$(CC) $(CFLAGS) -o $@ bt_pick_test.c

bt_keyboard_test: bt_keyboard_test.c $(SRC)/bt_dev.c $(SRC)/bt_dev.h $(SRC)/bt_pick.h $(SRC)/board.h \
                  $(SRC)/tci_server.h $(SRC)/kbd_hyper.c $(SRC)/kbd_hyper.h
	$(CC) $(CFLAGS) -Wno-unused-parameter -DHOST_BUILD=1 -DBOARD_DATA='"."' -ffunction-sections -fdata-sections \
		$(shell pkg-config --cflags gio-unix-2.0) -o $@ $< $(SRC)/kbd_hyper.c \
		-Wl,--gc-sections $(shell pkg-config --libs gio-unix-2.0)

test: bt_pick_test bt_keyboard_test
	./bt_pick_test
	./bt_keyboard_test
	python3 -I -B bt_dongle_test.py

clean:
	rm -rf bt_pick_test bt_keyboard_test build

.PHONY: all test clean
