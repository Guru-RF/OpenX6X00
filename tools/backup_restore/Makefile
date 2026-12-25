# Host test of the Backup page's memory slots (webserver apps.py, #462): `make` runs it, a backup downloaded and
# restored through bottle's WSGI app, with the web server's own code. params.db is in a new folder under build/tmp for
# each case; the GUI's stop and start are left out. See backup_restore_test.py for the cases.
# BOTTLE: a folder with bottle.py, as in tools/channels.
# `make v0315` runs the same test on v0.3.15's web server (git archive into build/), which has to fail it: a radio with
# rows older firmware left in the memory table could not restore its own backup.
TOP       := ../..
BOTTLE    ?= $(patsubst %/,%,$(dir $(firstword $(wildcard \
                 $(TOP)/../AetherX6200Buildroot/build/build/python-bottle-*/bottle.py \
                 $(TOP)/../AetherX6100Buildroot/build/build/python-bottle-*/bottle.py))))
WEBSERVER ?=
RUN        = mkdir -p build/tmp && TMPDIR=$(CURDIR)/build/tmp BOTTLE=$(if $(BOTTLE),$(abspath $(BOTTLE))) \
             WEBSERVER=$(WEBSERVER) python3 -I -B backup_restore_test.py

all: test

test:
	$(RUN)

v0315: WEBSERVER = $(CURDIR)/build/v0315/webserver/src
v0315:
	rm -rf build/v0315 && mkdir -p build/v0315
	git -C $(TOP) archive v0.3.15 webserver/src | tar -x -C build/v0315
	if $(RUN) > build/v0315.log 2>&1; then echo "v0.3.15 passes the test: it should fail it"; exit 1; fi
	for t in test_own_backup test_backup_made_before; do \
	    grep -q "^FAIL: $$t " build/v0315.log || { echo "v0.3.15 did not fail $$t"; exit 1; }; done
	grep -qx "FAILED (failures=2)" build/v0315.log || { echo "v0.3.15 failed otherwise"; exit 1; }
	@echo "v0.3.15 fails the test, as it should"

clean:
	rm -rf build

.PHONY: all test v0315 clean
