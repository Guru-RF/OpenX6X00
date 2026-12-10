# Host test of the QRZ Logbook automatic upload (#64): `make` builds it and runs it. qrz_note_tool logs QSOs with the
# GUI's own writer (src/field/flog.c, field_log_add_upload: the upload note, then the QSO) and can die between the
# two; qrz_auto_test.py runs rootfs/usr/sbin/x6100-qrz on what it wrote, against a stand-in for QRZ's API on
# 127.0.0.1 with made-up keys. Nothing here talks to QRZ.com: run it in a network namespace with only loopback
# (unshare -rn sh -c 'ip link set lo up && make test') to have that enforced. See qrz_auto_test.py for the cases.
# qrz_auto_web_test.py (the Field Ops page's switch and its list of QSOs sent but not confirmed) needs
# BOTTLE=<a folder with bottle.py>, as tools/secrets. qrz_gui_probe.py, not run here, has the PC build's GUI log QSOs
# through its own save path in host_shots.py's sandbox.
SRC    := ../../src
TOP    := ../..
CFLAGS := -std=gnu11 -Wall -Wextra -O1 -g -I $(SRC)
BOTTLE ?= $(patsubst %/,%,$(dir $(firstword $(wildcard \
              $(TOP)/../AetherX6200Buildroot/build/build/python-bottle-*/bottle.py \
              $(TOP)/../AetherX6100Buildroot/build/build/python-bottle-*/bottle.py))))

all: test

qrz_note_tool: qrz_note_tool.c $(SRC)/field/flog.c $(SRC)/field/flog.h
	$(CC) $(CFLAGS) -o $@ qrz_note_tool.c $(SRC)/field/flog.c -lm -Wl,--wrap=fopen

test: qrz_note_tool
	python3 -I -B qrz_auto_test.py
	BOTTLE=$(if $(BOTTLE),$(abspath $(BOTTLE))) python3 -I -B qrz_auto_web_test.py

clean:
	rm -f qrz_note_tool

.PHONY: all test clean
