# Host test of what the radio says after a version was taken back (rootfs/usr/sbin/x6100-update): `make` runs it, the
# updater's own code on a folder of its own under build/tmp for each case. The start loop's step back, the one of a
# version that could not use the settings file, the one by hand and the one of an install cut short: the reason and
# the sentence in last.json, "notice" giving it once, "status" giving it, and last.json as earlier updaters wrote it.
# See rollback_test.py for the cases. bundle_test.py: what mkbundle.py, beside it, puts in each model's bundle (no
# PulseAudio module: a card image's only), and the updater putting that in place and taking it back over a synthetic card.
# check_test.py: what "check" says while the latest release has no bundle for this radio yet (#760).
RUN = mkdir -p build/tmp && TMPDIR=$(CURDIR)/build/tmp python3 -I -B rollback_test.py && \
	TMPDIR=$(CURDIR)/build/tmp python3 -I -B bundle_test.py && \
	TMPDIR=$(CURDIR)/build/tmp python3 -I -B check_test.py

all: test

test:
	$(RUN)

clean:
	rm -rf build

.PHONY: all test clean
