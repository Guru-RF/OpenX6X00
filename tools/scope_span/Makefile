# Host test of the X6200 span buttons, PSD packets, Panel snapshot and LVGL scale, and of the S-meter readings that
# FM's squelch gets from the receiver's IQ (#727).
# Run after host/build.sh build for LVGL, liquid-dsp and ft8_lib's headers.
TOP      := ../..
SRC      := $(TOP)/src
DEPS     ?= $(TOP)/build-host/deps
LVGL_LIB ?= $(TOP)/build-host/lib/liblvgl.a
CPPFLAGS := -DHOST_BUILD=1 -DBOARD_X6200=1 -DBOARD_DATA='"$(CURDIR)/build"' -DLV_CONF_INCLUDE_SIMPLE \
            -DLV_LVGL_H_INCLUDE_SIMPLE -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(TOP)/lvgl
CFLAGS   := -O1 -g -ffunction-sections -fdata-sections -MMD -MP
CXXFLAGS := $(CFLAGS) -std=gnu++17
CPP      := $(wildcard $(SRC)/cfg/*.cpp) $(SRC)/radio_controls.cpp $(SRC)/dsp.cpp
C        := $(wildcard $(SRC)/cfg/*.c) $(SRC)/freq_scale.c
OBJ      := $(patsubst $(SRC)/%.cpp,build/%.o,$(CPP)) $(patsubst $(SRC)/%.c,build/%.o,$(C)) build/test.o

test: build/scope_span
	./build/scope_span $(TOP)/sql/params.sql

build/scope_span: $(OBJ) $(LVGL_LIB)
	$(CXX) -Wl,--gc-sections -o $@ $^ -L$(DEPS)/lib -Wl,-rpath,$(abspath $(DEPS))/lib -lliquid -lsqlite3 -lpthread -lm

build/test.o: test.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

build/%.o: $(SRC)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

build/%.o: $(SRC)/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf build

-include $(OBJ:.o=.d)
.PHONY: test clean
