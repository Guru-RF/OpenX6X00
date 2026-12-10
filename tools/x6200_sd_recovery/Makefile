# Host test of the X6200 SD recovery tool (issue #47): x6200_sd_recovery.py makes, on a PC, a card image from the
# official X6200 release zip (checked against the release's SHA256SUMS) with the boot loader of Xiegu's X6200 1.0.8
# sdcard.img, which the user brings; package.py makes its release asset (the script, byte for byte). `make` runs
# test_x6200_sd_recovery.py: offline, on small images the test makes itself, no Xiegu or release image needed. See
# README.md for the replay on the real files.
RUN = mkdir -p build/tmp && TMPDIR=$(CURDIR)/build/tmp python3 -I -B test_x6200_sd_recovery.py

all: test

test:
	$(RUN)

clean:
	rm -rf build

.PHONY: all test clean
