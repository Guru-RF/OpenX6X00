# Host test of the CW Console (src/dialog_cw_console.c, src/cw_console_qso.c): `make` builds it and runs it.
# The real dialog, its text model, cw_parse.c and recolor_rows.c on the PC build's LVGL (LVGL_LIB, as host/build.sh
# leaves it in build-host/lib), as tools/cw_kbd does for the CW Keyboard. The keyer, the rest of the GUI and what reads
# the band (cw.cpp: DeepCW or the classic decoder, tools/cw_reader) are stood in for: the test gives the text read and
# counts what reaches the keyer. See cw_console_test.c for the cases.
TOP      := ../..
SRC      := $(TOP)/src
DEPS     ?= $(TOP)/build-host/deps
LVGL     ?= $(TOP)/lvgl
LVGL_LIB ?= $(TOP)/build-host/lib/liblvgl.a
DEFS     := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_DRAW_NEON=0
INC      := -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(LVGL)
GC       := -ffunction-sections -fdata-sections
GUI      := -std=gnu11 -O1 -g -pthread $(DEFS) $(INC) $(GC)
CFLAGS   := $(GUI) -Wall -Wextra -Wno-comment
SIZES    := 14 16 18 20 22 24 26 28 30 32 34 36 38 40 42 44 60
FONTS    := $(foreach f,sony roboto dejavu arial rcond codec latin1,$(foreach n,$(SIZES),fonts/$(f)_$(n))) \
            $(foreach n,12 14 16 18 20 22 24 28 32 44,fonts/pixel_$(n))
FILES    := text_popup cw_macro dialog_cw_console cw_console_qso cw_parse recolor_rows fonts/font_select $(FONTS)
OBJS     := $(FILES:%=build/%.o)

all: test

build/%.o: $(SRC)/%.c $(wildcard $(SRC)/*.h)
	mkdir -p $(dir $@) && $(CC) $(GUI) -c -o $@ $<

cw_console_test: cw_console_test.c $(OBJS) $(LVGL_LIB)
	$(CC) $(CFLAGS) -o $@ cw_console_test.c ../speech/silent.c $(OBJS) $(LVGL_LIB) -Wl,--gc-sections -lm -pthread

test: cw_console_test
	./cw_console_test

clean:
	rm -rf cw_console_test build

.PHONY: all test clean
