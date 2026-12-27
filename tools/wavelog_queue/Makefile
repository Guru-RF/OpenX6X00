# Host test of the Wavelog page's list of QSOs waiting and refused (#42): `make` runs it. rootfs/usr/sbin/x6100-wavelog
# as it is, against a stand-in Wavelog on 127.0.0.1 with a made-up key, then the web server's list of what it left, through
# bottle's WSGI app. See wavelog_queue_test.py for the cases. BOTTLE: a folder with bottle.py, as in tools/wavelog_live.
TOP    := ../..
BOTTLE ?= $(patsubst %/,%,$(dir $(firstword $(wildcard \
              $(TOP)/../AetherX6200Buildroot/build/build/python-bottle-*/bottle.py \
              $(TOP)/../AetherX6100Buildroot/build/build/python-bottle-*/bottle.py))))

all: test

test:
	BOTTLE=$(if $(BOTTLE),$(abspath $(BOTTLE))) python3 -I -B wavelog_queue_test.py

clean:

.PHONY: all test clean
