# Actual cfg/db.cpp on an in-memory database made from the radio's default schema.
# Needs a C++17 compiler, SQLite development files and the LVGL submodule headers.
TOP      := ../..
SRC      := $(TOP)/src
LVGL     ?= $(TOP)/lvgl
BUILD    ?= build
CXXFLAGS := -std=gnu++17 -O1 -g -Wall -Wextra
LDLIBS   ?= -lsqlite3 -pthread
INC      := -I $(SRC) -I $(TOP) -I $(LVGL) -DLV_CONF_SKIP -DLV_DRAW_NEON=0

all: test

$(BUILD)/band_cache_test: band_cache_test.cpp $(SRC)/cfg/db.cpp $(SRC)/cfg/db.h $(SRC)/radio_types.h
	mkdir -p $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(INC) -o $@ band_cache_test.cpp $(SRC)/cfg/db.cpp $(LDFLAGS) $(LDLIBS)

test: $(BUILD)/band_cache_test
	$(BUILD)/band_cache_test $(TOP)/sql/params.sql

.PHONY: all test
