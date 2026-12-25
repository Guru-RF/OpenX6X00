# Host test of RTTY's text boxes with the knob and the front keys only, no USB keyboard (#498): `make` builds it and
# runs it, for the X6100 and with -DBOARD_X6200=1. The real rtty_send.c and text_popup.c with the macros, the QSO state
# and the fonts they use, and screen_main.c's front_key_cb, page_key, close_apps and main_screen_keys_enable taken out
# as they are (main_part.c), on the PC build's LVGL (LVGL_LIB, as host/build.sh leaves it in build-host/lib); the rest
# of the GUI is stood in for in the test, and a link error names what they now reach. LVGL's headers beside src/ (LVGL),
# liquid-dsp's for the GUI's headers (DEPS). See rtty_keyboard_test.c for the cases.
#
# Other sources, as those before a fix: `make SRC=/folder/src OUT=/folder/build`.
TOP      := ../..
SRC      := $(TOP)/src
OUT      := build
DEPS     ?= $(TOP)/build-host/deps
LVGL     ?= $(TOP)/lvgl
LVGL_LIB ?= $(TOP)/build-host/lib/liblvgl.a
DEFS     := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_DRAW_NEON=0 \
            -DBOARD_DATA='"$(OUT)"'
INC      := -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(LVGL)
GC       := -ffunction-sections -fdata-sections
GUI      := -std=gnu11 -O1 -g -pthread $(DEFS) $(INC) $(GC)
CFLAGS   := $(GUI) -Wall -Wextra -Wno-comment
FILES    := rtty_send text_popup rtty_macro rtty_tx psk_macro digi_qso cw_parse qth/qth \
            fonts/sony_16 fonts/sony_36 fonts/sony_44
HDRS     := $(wildcard $(SRC)/*.h)
TEST     := rtty_keyboard_test.c main_part.c

all: test

# The GUI's files as the PC build has them, without its warnings; the test's own files with them
$(OUT)/x6100/%.o: $(SRC)/%.c $(HDRS)
	mkdir -p $(dir $@) && $(CC) $(GUI) -c -o $@ $<

$(OUT)/x6200/%.o: $(SRC)/%.c $(HDRS)
	mkdir -p $(dir $@) && $(CC) $(GUI) -DBOARD_X6200=1 -c -o $@ $<

# The main screen's side as screen_main.c has it: an app closed, the key table, key_group(), page_key(), what
# front_key_cb keeps of a press, front_key_cb, and the knob taken from the spectrum and given back
$(OUT)/main_screen.inc: $(SRC)/screen_main.c
	mkdir -p $(OUT) && awk '/^static lv_timer_t \*timer_once\(/,/^}$$/; /^static void close_apps\(void\) \{$$/,/^}$$/; \
	  /^void main_screen_close_app\(void\) \{$$/,/^}$$/; /^static keypad_key_t woke_/; \
	  /^static const struct \{$$/,/^};$$/; /^static buttons_page_t \*\*key_group\(/,/^}$$/; \
	  /^static bool page_key\(/,/^}$$/; /^static void front_key_cb\(/,/^}$$/; /^static lv_timer_t \*keys_timer;/; \
	  /^static void keys_enable_cb\(/,/^}$$/; /^void main_screen_keys_enable\(/,/^}$$/' $< > $@

$(OUT)/rtty_keyboard_x6100: $(TEST) main_part.h $(OUT)/main_screen.inc $(FILES:%=$(OUT)/x6100/%.o) $(LVGL_LIB)
	$(CC) $(CFLAGS) -I $(OUT) -o $@ $(TEST) $(FILES:%=$(OUT)/x6100/%.o) $(LVGL_LIB) -Wl,--gc-sections -lm -pthread

$(OUT)/rtty_keyboard_x6200: $(TEST) main_part.h $(OUT)/main_screen.inc $(FILES:%=$(OUT)/x6200/%.o) $(LVGL_LIB)
	$(CC) $(CFLAGS) -I $(OUT) -DBOARD_X6200=1 -o $@ $(TEST) $(FILES:%=$(OUT)/x6200/%.o) $(LVGL_LIB) \
	  -Wl,--gc-sections -lm -pthread

test: $(OUT)/rtty_keyboard_x6100 $(OUT)/rtty_keyboard_x6200
	$(OUT)/rtty_keyboard_x6100
	$(OUT)/rtty_keyboard_x6200

clean:
	rm -rf build

.PHONY: all test clean
