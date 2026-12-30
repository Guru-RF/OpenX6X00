# The main screen's power row on the host build's LVGL, settings and a private copy of params.db.
TOP      := ../..
BUILD    ?= $(TOP)/build-host
DEPS     ?= $(BUILD)/deps
LVGL_LIB ?= $(BUILD)/lib/liblvgl.a
CFG_LIB  := $(BUILD)/src/cfg/libcfg.a
CFLAGS   := -std=gnu11 -Wall -Wextra -Wno-comment -O1 -g -ffunction-sections -fdata-sections \
            -DHOST_BUILD=1 -DBOARD_DATA='"."' -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_DRAW_NEON=0 \
            -I$(TOP) -I$(TOP)/src -I$(TOP)/src/cfg -I$(DEPS)/include -isystem $(TOP)/lvgl
TEST     := $(BUILD)/power_display_test

.PHONY: test clean
test: $(TEST)
	cp $(BUILD)/params.db $(TEST).db
	$(TEST) $(TEST).db >$(TEST).log
	tail -n 1 $(TEST).log

$(TEST): power_display_test.c Makefile $(TOP)/src/clock.c $(TOP)/src/clock.h $(CFG_LIB) $(LVGL_LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@.o $<
	$(CXX) -o $@ $@.o $(CFG_LIB) $(LVGL_LIB) -Wl,--gc-sections -lsqlite3 -lm -pthread

clean:
	rm -f $(TEST) $(TEST).o $(TEST).db $(TEST).log
