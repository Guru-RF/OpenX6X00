# Offline, after building the host GUI with -DBUILD_HFDL=ON (README.md).
TOP := ../..
SRC := $(TOP)/src
HOST ?= $(TOP)/build-host
CACHED_DEPS := $(shell sed -n 's/^HOST_DEPS:PATH=//p' $(HOST)/CMakeCache.txt 2>/dev/null)
DEPS ?= $(or $(CACHED_DEPS),$(HOST)/deps)
DECODER ?= $(abspath $(HOST)/third-party/hfdl/dumphfdl)
CFLAGS := -std=gnu11 -O1 -g -ffunction-sections -fdata-sections -DLV_DRAW_NEON=0 \
    -DHOST_BUILD=1 -DBOARD_DATA='"build"' -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -include $(SRC)/i18n.h \
    -DDUMPHFDL='"$(DECODER)"' -I$(TOP) -I$(TOP)/lvgl -I$(SRC) -I$(DEPS)/include
SOURCES := hfdl_test.c $(addprefix $(SRC)/,hfdl.c hfdl_decoder.c cJSON.c dialog_flights.c app_frame.c \
    live_map.c map_geo.c map_draw.c units.c qth/qth.c fonts/sony_14.c fonts/sony_16.c fonts/sony_18.c fonts/sony_20.c fonts/sony_22.c)

test:
	sha256sum -c capture.sha256
	test -x "$(DECODER)"
	mkdir -p build
	$(CC) $(CFLAGS) $(SOURCES) $(HOST)/lib/liblvgl.a -Wl,--gc-sections -pthread -lm -o build/hfdl_test
	timeout 30 build/hfdl_test

clean:
	rm -f build/hfdl_test

.PHONY: test clean
