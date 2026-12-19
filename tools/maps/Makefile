# Host test of Field Ops' offline maps (rootfs/usr/sbin/x6100-maps): the download takes only a source whose provider's
# terms are on record as allowing bulk downloads, none so far, and never a non-commercial one (#506); the maps on the
# card stay. x6100-maps' own code on a folder of its own under build/tmp, its tiles from a server of the test's own on
# the loopback, nothing else reachable. See maps_test.py for the cases.
RUN = mkdir -p build/tmp && TMPDIR=$(CURDIR)/build/tmp python3 -I -B maps_test.py

all: test

test:
	$(RUN)

clean:
	rm -rf build

.PHONY: all test clean
