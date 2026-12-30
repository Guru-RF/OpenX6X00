# Host test of the quick QSO log's box on a radio without a USB keyboard (src/cw_field.c, #381): `make` builds it and
# runs it, for the X6100 and with -DBOARD_X6200=1. The real cw_field.c and text_popup.c with the fonts they draw with,
# and screen_main.c's front_key_cb, page_key and key table taken out as they are (SCREEN_MAIN, front_key_part.c),
# on the PC build's LVGL (LVGL_LIB, as host/build.sh leaves it in build-host/lib); the rest of the GUI is stood in for
# in the test, and a link error names what they now reach. LVGL's headers beside src/ (LVGL), liquid-dsp's for the
# GUI's headers (DEPS). See quick_log_test.c for the cases.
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
FILES    := cw_field cw_encoder cw_macro text_popup fonts/sony_16 fonts/sony_36 fonts/sony_44
HDRS     := $(wildcard $(SRC)/*.h)
SCREEN_MAIN ?= $(SRC)/screen_main.c

all: test

# The GUI's files as the PC build has them, without its warnings; the test's own file with them
build/x6100/%.o: $(SRC)/%.c $(HDRS)
	mkdir -p $(dir $@) && $(CC) $(GUI) -c -o $@ $<

build/x6200/%.o: $(SRC)/%.c $(HDRS)
	mkdir -p $(dir $@) && $(CC) $(GUI) -DBOARD_X6200=1 -c -o $@ $<

# The main screen's front keys as screen_main.c has them: the key table, key_group(), page_key(), what front_key_cb
# keeps of a press, and front_key_cb. FORCE: another SCREEN_MAIN is taken as well, whatever its date
build/front_key_cb.inc: FORCE
	mkdir -p build && awk '/^static keypad_key_t woke_/; /^static const struct \{$$/,/^};$$/; \
	  /^static buttons_page_t \*\*key_group\(/,/^}$$/; /^static bool page_key\(/,/^}$$/; \
	  /^static void front_key_cb\(/,/^}$$/' $(SCREEN_MAIN) > $@

PART := front_key_part.c front_key_part.h build/front_key_cb.inc
# LVGL's malloc and free through the test, which gives a window the log box's old memory
WRAP := -Wl,--wrap=malloc,--wrap=free

quick_log_x6100: quick_log_test.c $(PART) $(FILES:%=build/x6100/%.o) $(LVGL_LIB)
	$(CC) $(CFLAGS) -I build -o $@ quick_log_test.c front_key_part.c $(FILES:%=build/x6100/%.o) $(LVGL_LIB) \
	  $(WRAP) -Wl,--gc-sections -lm -pthread

quick_log_x6200: quick_log_test.c $(PART) $(FILES:%=build/x6200/%.o) $(LVGL_LIB)
	$(CC) $(CFLAGS) -I build -DBOARD_X6200=1 -o $@ quick_log_test.c front_key_part.c $(FILES:%=build/x6200/%.o) \
	  $(LVGL_LIB) $(WRAP) -Wl,--gc-sections -lm -pthread

# Cluster lookup and log handoff with the real parser and ADIF formatter (#277).
QSO_SRC := $(SRC)/cw_field.c $(SRC)/dialog_cluster.c $(SRC)/cluster/client.c $(SRC)/cluster/spots.c \
           $(SRC)/field/flog.c $(SRC)/cb.c $(SRC)/dxcc.c

build/cluster_qso_test: cluster_qso_test.c $(QSO_SRC) $(HDRS) $(wildcard $(SRC)/cluster/*.h $(SRC)/field/*.h)
	mkdir -p build
	$(CC) $(GUI) $(shell pkg-config --cflags libnm) -DCTY_SD='"/nonexistent/cty.dat"' -DCLUSTER_CONF='"$(CURDIR)/build/cluster-qso.conf"' \
	  -o $@ cluster_qso_test.c $(QSO_SRC) -Wl,--gc-sections -lm

# The Quick Log parser, without the window or the upload workers.
build/cw_macro.inc: $(SRC)/dialog_field.c Makefile
	mkdir -p build
	awk '/^static bool (ref_ok|is_cw)\(/,/^}$$/; \
	  /^static const char \*adif_mode\(/,/^}$$/; /^static void (log_where|parse_log_text)\(/,/^}$$/; \
	  /^bool dialog_field_qso_log_ref\(/,/^}$$/' $< > $@

MACRO_SRC := $(SRC)/cw_macro.c $(SRC)/cw_field.c $(SRC)/field/flog.c
build/cw_macro_test: cw_macro_test.c build/cw_macro.inc $(MACRO_SRC) $(HDRS) $(SRC)/field/flog.h
	$(CC) $(GUI) -o $@ cw_macro_test.c $(MACRO_SRC) -Wl,--gc-sections -lm

test: quick_log_x6100 quick_log_x6200 build/cluster_qso_test build/cw_macro_test
	./build/cw_macro_test
	./build/cluster_qso_test
	./quick_log_x6100
	./quick_log_x6200

clean:
	rm -rf quick_log_x6100 quick_log_x6200 build

FORCE:

.PHONY: all test clean FORCE
