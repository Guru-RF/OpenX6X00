# Host test of Units (#442, #397): Settings > General > STATION > Units, one choice of metric or US units over each
# app's own. `make` builds them for both radios and runs them.
# - units_test: src/units.c, the choice over an app's own (Per app, Metric, US, a value that is none of them) and each
#   distance, speed, height, climb and map scale as the screens write it in both units (units_test.c); the setting a
#   stand-in.
# - ft8_miles_test: FT8/FT4's km or mi (decode_list_miles(), cut out of src/ft8/decode_list.c into build/, as
#   tools/meteo cuts station.c) under each Units and each FT8/FT4 info.
# - units_settings_test: the real src/cfg on a database made in memory from sql/params.sql, as tools/iambic_default:
#   Units stored and read back at the next start, a radio updated from before (no row: Per app, Weather units and
#   FT8/FT4 info kept), rows that are no choice, and what src/units.c makes of each through the setting's own handle.
#   src/cfg's headers want LVGL beside src/ (LVGL) and ft8_lib's headers (DEPS, as host/build.sh puts them in
#   build-host/deps).
# - wspr_dist_test: WSPR's distance column, its title and each row's number in the same units, also after Units
#   changes with the app open (dist_fill(), cut out of src/dialog_wspr.c into build/).
# - `make live` (not part of `test`: it runs the PC build of the GUI, build-host/, in tools/screenshots' sandbox, about
#   four minutes): units_live_test.py opens WSPR, Field Ops and Flights, changes Units over the GUI's own socket as
#   the web's Settings does, and compares each screen with the same one opened in those units, in both directions.
#   OUT=<folder> keeps its screenshots.
# Before src/units.c is there (the test written first) units_test and units_settings_test do not build and
# ft8_miles_test fails its Units cases.
TOP      := ../..
SRC      := $(TOP)/src
DEPS     ?= $(TOP)/build-host/deps
LVGL     ?= $(TOP)/lvgl
UNITS    := $(wildcard $(SRC)/units.c)
CFLAGS   := -std=gnu11 -Wall -Wextra -O1 -g -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE \
            -I $(TOP) -I $(SRC) -isystem $(LVGL)
DEFS     := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DBOARD_DATA='"$(CURDIR)/build"'
INC      := -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(LVGL)
SCFLAGS  := -std=gnu11 -O1 -g $(DEFS) $(INC)
CXXFLAGS := -std=gnu++17 -O1 -g $(DEFS) $(INC)
CFG_CPP  := $(wildcard $(SRC)/cfg/*.cpp)
CFG_C    := $(wildcard $(SRC)/cfg/*.c)
HEADERS  := $(wildcard $(SRC)/cfg/*.h) $(SRC)/board.h $(SRC)/radio_types.h $(wildcard $(SRC)/units.h)

all: test

units_test_x6100: units_test.c $(SRC)/units.c $(SRC)/units.h
	$(CC) $(CFLAGS) -o $@ units_test.c $(SRC)/units.c -lm

units_test_x6200: units_test.c $(SRC)/units.c $(SRC)/units.h
	$(CC) $(CFLAGS) -DBOARD_X6200=1 -o $@ units_test.c $(SRC)/units.c -lm

build/decode_list_miles.c: $(SRC)/ft8/decode_list.c
	mkdir -p build
	awk '/^bool decode_list_miles\(/,/^}/' $< > $@
	grep -q '^bool decode_list_miles(' $@ || { rm -f $@; echo "decode_list_miles not found in $<"; exit 1; }

ft8_miles_test: ft8_miles_test.c build/decode_list_miles.c $(UNITS) $(wildcard $(SRC)/units.h)
	$(CC) $(CFLAGS) -o $@ ft8_miles_test.c $(UNITS) -lm

build/wspr_dist_fill.c: $(SRC)/dialog_wspr.c
	mkdir -p build
	awk '/^static void dist_fill\(/,/^}/' $< > $@
	grep -q '^static void dist_fill(' $@ || { rm -f $@; echo "dist_fill not found in $<"; exit 1; }
	! grep -n 'units_us' $@

wspr_dist_test: wspr_dist_test.c build/wspr_dist_fill.c $(UNITS) $(wildcard $(SRC)/units.h)
	$(CC) $(CFLAGS) -o $@ wspr_dist_test.c $(UNITS) -lm

build/x6100/%.o: $(SRC)/cfg/%.c $(HEADERS)
	mkdir -p build/x6100 && $(CC) $(SCFLAGS) -c -o $@ $<

build/x6200/%.o: $(SRC)/cfg/%.c $(HEADERS)
	mkdir -p build/x6200 && $(CC) $(SCFLAGS) -DBOARD_X6200=1 -c -o $@ $<

build/x6100/units.o: $(SRC)/units.c $(HEADERS)
	mkdir -p build/x6100 && $(CC) $(SCFLAGS) -c -o $@ $<

build/x6200/units.o: $(SRC)/units.c $(HEADERS)
	mkdir -p build/x6200 && $(CC) $(SCFLAGS) -DBOARD_X6200=1 -c -o $@ $<

units_settings_x6100: units_settings_test.cpp stubs.cpp $(CFG_CPP) $(HEADERS) build/x6100/units.o \
                      $(patsubst $(SRC)/cfg/%.c,build/x6100/%.o,$(CFG_C))
	$(CXX) $(CXXFLAGS) -o $@ units_settings_test.cpp stubs.cpp $(CFG_CPP) $(filter build/%,$^) -lsqlite3 -lpthread -lm

units_settings_x6200: units_settings_test.cpp stubs.cpp $(CFG_CPP) $(HEADERS) build/x6200/units.o \
                      $(patsubst $(SRC)/cfg/%.c,build/x6200/%.o,$(CFG_C))
	$(CXX) $(CXXFLAGS) -DBOARD_X6200=1 -o $@ units_settings_test.cpp stubs.cpp $(CFG_CPP) $(filter build/%,$^) \
	    -lsqlite3 -lpthread -lm

test: units_test_x6100 units_test_x6200 ft8_miles_test wspr_dist_test units_settings_x6100 units_settings_x6200
	./units_test_x6100
	./units_test_x6200
	./ft8_miles_test
	./wspr_dist_test
	./units_settings_x6100 $(TOP)/sql/params.sql
	./units_settings_x6200 $(TOP)/sql/params.sql

OUT ?= build/live
live:
	python3 -I units_live_test.py $(TOP)/build-host $(OUT)

clean:
	rm -rf units_test_x6100 units_test_x6200 ft8_miles_test wspr_dist_test units_settings_x6100 units_settings_x6200 build

.PHONY: all test live clean
