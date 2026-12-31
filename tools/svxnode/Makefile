# Host tests of the SvxLink repeater (Settings > General > SVXLINK REPEATER, #193): `make` builds and runs them. No
# radio, no sound device, and no network but 127.0.0.1. See README.md.
SRC     := ../../src
NODE    := ../../svxnode
PYTHON  ?= python3
CFLAGS  := -std=gnu11 -Wall -Wextra -Werror -O1 -g $(EXTRA)
SAN     ?= -fsanitize=address,undefined
# The radio's own sources, copied so that they find the shims of stub_include before the GUI's headers beside them
REAL    := node.c node.h node_conf.c node_conf.h node_rules.c node_rules.h voice_net.c voice_net.h voice_link.c \
           voice_link.h mic_shy.c mic_shy.h voice.h voice_ptt.c voice_ptt.h svx_proto.c svx_proto.h ctcss.c ctcss.h olivia_resamp.c \
           olivia_resamp.h cfg/ham_bands.c cfg/ham_bands.h cfg/tx_ranges.h cfg/cfg_api.h cfg/computed_api.h \
           cfg/parameter_api.h cfg/subject_api.h cfg/atu_cache_api.h cfg/settings_manager_api.h \
           cfg/encoder_bind_types.h audio.h board.h cw_beacon.h cw_encoder.h gui_events.h i18n.h msg_box.h radio.h \
           radio_types.h scheduler.h tx_player.h
HOST_C  := $(filter %.c,$(REAL))

all: test

test: build/host build/x6100-svxnode build/unit
	build/unit recorded/reflector-26.05.txt
	$(PYTHON) -B test.py

build/.copied: $(addprefix $(SRC)/,$(REAL))
	mkdir -p build/src/cfg
	cd $(SRC) && cp --parents $(REAL) $(CURDIR)/build/src
	touch $@

build/host: build/.copied host.c $(shell find stub_include -type f) Makefile
	$(CC) $(CFLAGS) -Wno-unused-variable $(SAN) -pthread -DBOARD_DATA='"."' -I stub_include -I build/src -o $@ host.c \
	    $(addprefix build/src/,$(HOST_C)) -lm

build/x6100-svxnode: $(wildcard $(NODE)/*.c $(NODE)/*.h) $(SRC)/node_conf.c $(SRC)/node_conf.h Makefile
	mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -o $@ $(NODE)/*.c $(SRC)/node_conf.c -lssl -lcrypto -lopus -lresolv

build/unit: unit.c $(NODE)/udpcrypt.c $(NODE)/udpcrypt.h $(NODE)/wire.c $(NODE)/wire.h Makefile
	mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -o $@ unit.c $(NODE)/udpcrypt.c $(NODE)/wire.c -lcrypto

clean:
	rm -rf build

.PHONY: all test clean
