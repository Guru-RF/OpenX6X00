# The main screen's Hide buttons timer and VOL on the host build's LVGL (#736).
TOP      := ../..
SRC      := $(TOP)/src
DEPS     ?= $(TOP)/build-host/deps
LVGL_LIB ?= $(TOP)/build-host/lib/liblvgl.a
FLAGS    := -O1 -g -ffunction-sections -fdata-sections -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE \
            -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_DRAW_NEON=0 -I $(TOP) -I $(SRC) -I $(SRC)/cfg \
            -I $(DEPS)/include -isystem $(TOP)/lvgl

.PHONY: test clean
test: build/x6100 build/x6200
	./build/x6100
	./build/x6200

build/x6200: FLAGS += -DBOARD_X6200=1
build/%.o: vol_hide_test.c $(SRC)/screen_main.c $(wildcard $(SRC)/*.h)
	mkdir -p build
	$(CC) -std=gnu11 $(FLAGS) $(shell pkg-config --cflags libnm) -c $< -o $@

build/x6100 build/x6200: build/%: build/%.o controls.cpp $(SRC)/vol_control.cpp $(LVGL_LIB)
	$(CXX) -std=gnu++17 $(FLAGS) $^ -Wl,--gc-sections -lm -o $@

clean:
	rm -rf build
