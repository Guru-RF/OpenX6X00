# Host test of who reads CW, DeepCW by default or the classic decoder, on the main screen and in the CW Console:
# `make` builds it for both radios and runs it. The real src/cw.cpp, src/cw_deep.c with src/deepcw and the image's
# weight file, src/cw_decoder, src/cfg on a database made in memory from sql/params.sql, and the Decoder button, cut
# from src/button_bar.cpp into build/ as tools/iambic_default does with the KEY button, its press and the knob the real
# src/radio_controls.cpp (whose other knobs' functions are names for the link, that test's other_knobs.c). DeepCW's
# thread runs on the test's clock: the linker gives it the test's time, sleep and model run (WRAP). See
# cw_reader_test.cpp for the cases. DEPS: liquid-dsp and ft8_lib's headers (host/build.sh puts them in build-host/deps).
TOP      := ../..
SRC      := $(TOP)/src
DEPS     ?= $(TOP)/build-host/deps
LVGL     ?= $(TOP)/lvgl
# The weight file is looked for in share/x6100 of the folder it runs in: the image's in rootfs/usr, none here
DEFS     := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DBOARD_DATA='"$(CURDIR)/build"' \
            -DBOARD_SHARE='"share/x6100"'
INC      := -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(SRC)/cw_decoder -I $(DEPS)/include -isystem $(LVGL)
CFLAGS   := -std=gnu11 -O2 -g $(DEFS) $(INC)
CXXFLAGS := -std=gnu++17 -O1 -g -ffunction-sections -fdata-sections $(DEFS) $(INC)
WRAP     := pthread_create pthread_cond_wait clock_gettime nanosleep deepcw_model_run deepcw_feed deepcw_step
LIBS     := -Wl,--gc-sections $(WRAP:%=-Wl,--wrap=%) -L $(DEPS)/lib -Wl,-rpath,$(abspath $(DEPS))/lib -lliquid \
            -lsqlite3 -lpthread -lm
HEADERS  := $(wildcard $(SRC)/cfg/*.h $(SRC)/deepcw/*.h $(SRC)/cw_decoder/*.h) $(SRC)/board.h $(SRC)/radio_types.h \
            $(SRC)/cw.h $(SRC)/cw_deep.h $(SRC)/cw_decoder.h $(SRC)/radio_controls.h
CPP      := cw radio_controls $(patsubst $(SRC)/%.cpp,%,$(wildcard $(SRC)/cfg/*.cpp $(SRC)/cw_decoder/*.cpp))
C        := cw_decoder cw_deep deepcw/deepcw_model deepcw/deepcw_stream \
            $(patsubst $(SRC)/%.c,%,$(wildcard $(SRC)/cfg/*.c $(SRC)/cw_decoder/*.c))
OBJS     := $(CPP:%=%.o) $(C:%=%.o) other_knobs.o cw_reader_test.o

all: test

build/decoder_button.inc: $(SRC)/button_bar.cpp
	mkdir -p build && awk '/^static const char \*text\(/,/^}$$/; /^static button_data_t knob(_toggle)?\(/,/^}$$/; \
	  /^static button_data_t btn_cw_decoder =/,/CTRL_CW_DECODER,/' $< > $@

# $(1): the board, $(2): its define
define board
build/$(1)/%.o: $(SRC)/%.cpp $(HEADERS)
	mkdir -p $$(dir $$@) && $(CXX) $(CXXFLAGS) $(2) -c -o $$@ $$<

build/$(1)/%.o: $(SRC)/%.c $(HEADERS)
	mkdir -p $$(dir $$@) && $(CC) $(CFLAGS) $(2) $$(if $$(findstring deepcw_model,$$@),-O3 -ffast-math) -c -o $$@ $$<

build/$(1)/other_knobs.o: ../iambic_default/other_knobs.c
	mkdir -p $$(dir $$@) && $(CC) $(CFLAGS) -c -o $$@ $$<

build/$(1)/cw_reader_test.o: cw_reader_test.cpp build/decoder_button.inc $(HEADERS)
	mkdir -p $$(dir $$@) && $(CXX) $(CXXFLAGS) $(2) -Wall -Wextra -Wno-unused-parameter -Wno-comment -Wno-missing-field-initializers -I . -c -o $$@ $$<

cw_reader_$(1): $(OBJS:%=build/$(1)/%)
	$(CXX) -o $$@ $$^ $(LIBS)

test-$(1): cw_reader_$(1)
	cd $(TOP)/rootfs/usr && for w in fresh classic off; do \
	  $(CURDIR)/cw_reader_$(1) ../../sql/params.sql $$$$w || exit 1; done
	./cw_reader_$(1) $(TOP)/sql/params.sql missing
endef
$(eval $(call board,x6100,))
$(eval $(call board,x6200,-DBOARD_X6200=1))

test: test-x6100 test-x6200

clean:
	rm -rf cw_reader_x6100 cw_reader_x6200 build

.PHONY: all test test-x6100 test-x6200 clean
