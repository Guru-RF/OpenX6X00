# Host tests of Tailscale's helper (rootfs/usr/sbin/x6100-tailscale), its own code under `make`:
# - download_test.py: the download, against a web server on 127.0.0.1 serving a small tarball made like Tailscale's,
#   which cuts the link where a case says: a try that broke off goes on where it stopped (#262).
# - upgrade_test.py: a firmware update that pins a newer Tailscale (#416): the supervisor with the version before's
#   program on the card keeps it running while the pinned one is downloaded, then starts that; a download that fails,
#   breaks off or does not match keeps the earlier one; restart and x6100-update confirm hand over to the new script.
#   TS_SCRIPT= and TS_UPDATER= run it on another x6100-tailscale and x6100-update (the ones before #416 fail it).
# See each file for its cases.
PY = mkdir -p build/tmp && TMPDIR=$(CURDIR)/build/tmp python3 -I -B

all: test

test:
	$(PY) download_test.py
	$(PY) upgrade_test.py

clean:
	rm -rf build

.PHONY: all test clean
