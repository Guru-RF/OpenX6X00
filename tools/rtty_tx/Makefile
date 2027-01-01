# Host tests of RTTY: `make` builds and runs both, `make tx` and `make app` one of them. No radio.
# rtty_tx_test: the transmitter (src/rtty_tx.c, #312) and its macros (src/rtty_macro.c). ITA2 with its shifts, read back
# by receivers that unshift on space and that don't; the tones with Reverse; Center's range, and the carrier with the
# dial on the mark (#495); the presets (Ham, Weather and the defaults); the waveform's idle, diddles, framing and tail
# bit by bit (Goertzel), its length, the idle's frequency, the phase across the bit edges, the fades, the blocks; the
# macro file. No LVGL.
# rtty_app_test (#495): the app (src/rtty.c) with its saved settings, from a params.db made here: Center, the dial on
# the carrier or on the mark, what is sent, read and logged. See rtty_app_test.c. LVGL's headers beside src/ (LVGL),
# liquid-dsp (DEPS, as host/build.sh puts it in build-host/deps) and SQLite.
TOP    := ../..
SRC    := $(TOP)/src
DEPS   ?= $(TOP)/build-host/deps
LVGL   ?= $(TOP)/lvgl
# the macro file in a folder the test makes: rtty_macro.c takes its name from the test (test_path.h); params.c for
# the defaults the Weather preset must be, settings_manager.h for those of the TX filter
CFLAGS := -std=gnu11 -Wall -Wextra -O1 -g -I $(SRC) -DRTTY_MACROS_PATH=rtty_test_macros_path -include test_path.h \
          -DPARAMS_C='"$(SRC)/params/params.c"' -DSETTINGS_H='"$(SRC)/cfg/settings_manager.h"'
SRCS   := rtty_tx_test.c $(SRC)/rtty_tx.c $(SRC)/rtty_macro.c

# The app's files as the PC build has them, without its warnings; the test's own with them. The settings database's
# folders in build/, as tools/settings_keep has them, and its stand-ins for the rest of the GUI's
DEFS   := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_DRAW_NEON=0 \
          -DBOARD_DATA='"build/data"' -DBOARD_SHARE='"build/share"' -DKEEP_DIR='"build/sys"' \
          -DPARAMS_KEEP='"build/sys/params-good.db"' -DSPARE_DB='"build/sys/x6100-params.db"'
GUI    := -O1 -g -pthread $(DEFS) -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(LVGL)
OBJS   := $(addprefix build/,rtty.o rtty_tx.o util.o params/params.o params/common.o params/db.o params/db_keep.o \
          params/migrations.o key_bindings.o digi_textlog.o)

all: test

rtty_tx_test: $(SRCS) $(SRC)/rtty_tx.h $(SRC)/rtty_macro.h test_path.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) -lm

build/%.o: $(SRC)/%.c $(wildcard $(SRC)/*.h $(SRC)/params/*.h $(SRC)/cfg/*.h)
	mkdir -p $(dir $@) && $(CC) -std=gnu11 -w $(GUI) -c -o $@ $<

build/%.o: $(SRC)/%.cpp $(wildcard $(SRC)/*.h)
	mkdir -p $(dir $@) && $(CXX) -std=gnu++20 -w $(GUI) -c -o $@ $<

build/rtty_app_test: rtty_app_test.c ../settings_keep/stubs.c ../speech/silent.c $(OBJS)
	$(CC) -std=gnu11 -Wall -Wextra -Wno-comment $(GUI) -o $@ $^ -L $(DEPS)/lib -Wl,-rpath,$(abspath $(DEPS))/lib \
	    -Wl,--wrap=digi_textlog_rx -Wl,--wrap=digi_textlog_tx -lliquid -lsqlite3 -lm

test: tx app

tx: rtty_tx_test
	./rtty_tx_test

app: build/rtty_app_test
	./build/rtty_app_test $(TOP)/sql/params.sql

clean:
	rm -rf rtty_tx_test build

.PHONY: all test tx app clean
