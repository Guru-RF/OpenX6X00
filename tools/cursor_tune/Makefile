# Host tests of Settings > Display > WATERFALL Cursor (#243): the main dial moves the line and the IF shift, the LO
# staying where it is until the line would leave the span received. `make` builds them and runs them. Nothing is
# transmitted. cursor_tune_test: the arithmetic (src/cfg/cursor_tune.h, the header alone), plain C. cursor_dial_test:
# the dial on the real src/cfg (the settings, their pending writes, the database code) with a database made in memory
# from sql/params.sql, with stand-ins for LVGL's log and async calls and for the GUI thread's check (stubs.cpp). The
# X6100's build: the X6200's base has no IF shift. NFM's own shift (#734, src/cfg/fm_shift.h) there too: its size, when
# it comes and goes, never saved. src/cfg's headers want LVGL beside src/ (LVGL) and ft8_lib's headers (DEPS, as
# host/build.sh puts them in build-host/deps). What radio.c sends: tools/radio_wr12, cursor_test.c and fm_test.c.
TOP      := ../..
SRC      := $(TOP)/src
DEPS     ?= $(TOP)/build-host/deps
LVGL     ?= $(TOP)/lvgl
# A host build names the data folder (board.h): settings_manager_api.cpp keeps the own TX list's file there (#247),
# which no case here reads
DEFS     := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DBOARD_DATA='"$(CURDIR)/build"'
INC      := -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(LVGL)
CFLAGS   := -std=gnu11 -O1 -g $(DEFS) $(INC)
CXXFLAGS := -std=gnu++17 -O1 -g $(DEFS) $(INC)
CFG      := $(patsubst $(SRC)/cfg/%.cpp,build/%.o,$(wildcard $(SRC)/cfg/*.cpp)) \
            $(patsubst $(SRC)/cfg/%.c,build/%.o,$(wildcard $(SRC)/cfg/*.c))
HEADERS  := $(wildcard $(SRC)/cfg/*.h) $(SRC)/board.h $(SRC)/radio_types.h
TEST     := cursor_dial_test.cpp stubs.cpp

all: test

cursor_tune_test: cursor_tune_test.c $(SRC)/cfg/cursor_tune.h
	$(CC) -std=gnu11 -O1 -g -Wall -Wextra -I $(SRC) -o $@ cursor_tune_test.c

build/%.o: $(SRC)/cfg/%.cpp $(HEADERS)
	mkdir -p build && $(CXX) $(CXXFLAGS) -c -o $@ $<

build/%.o: $(SRC)/cfg/%.c $(HEADERS)
	mkdir -p build && $(CC) $(CFLAGS) -c -o $@ $<

cursor_dial_test: $(TEST) $(HEADERS) $(CFG)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST) $(CFG) -lsqlite3 -lpthread

test: cursor_tune_test cursor_dial_test
	./cursor_tune_test
	./cursor_dial_test $(TOP)/sql/params.sql

clean:
	rm -rf cursor_tune_test cursor_dial_test build

.PHONY: all test clean
