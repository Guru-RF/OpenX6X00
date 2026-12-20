# Host test of the waterfall without planes (src/waterfall_view.c's image path: the PC build, fbdev, a single DRM
# plane, #206): `make` builds it and runs it. wf_image_test.c includes the real waterfall_view.c whole and runs it on
# the PC build's LVGL (LVGL_LIB, as host/build.sh leaves it in build-host/lib), its rows through waterfall_data() as
# the DSP thread gives them, with liquid-dsp's vector maths (DEPS, as host/build.sh puts it in build-host/deps). What
# the waterfall reaches of the rest of the GUI (the parameters and their observers, the scheduler, the theme, the
# frequency scale) the test stands in for, but the LO offsets of src/cfg/lo_offset.c, which it takes as they are; the
# rest of waterfall_view.c drops out of the link (--gc-sections). A link error names what it now reaches: a stand-in
# for it goes in the test. The 3D's trace shapes are src/wf3d_shape.c's own (no LVGL, as in tools/d3_colmajor); the
# close-up (src/closeup_view.c, the X6100's strip over the 3D) is a stand-in that is never shown. See wf_image_test.c
# for the cases.
TOP      := ../..
SRC      := $(TOP)/src
DEPS     ?= $(TOP)/build-host/deps
LVGL     ?= $(TOP)/lvgl
LVGL_LIB ?= $(TOP)/build-host/lib/liblvgl.a
DEFS     := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DUSE_SDL=1 -DUSE_DRM=0 -DUSE_FBDEV=0
INC      := -I $(TOP) -I $(SRC) -I $(SRC)/cfg -I $(DEPS)/include -isystem $(LVGL)
GC       := -ffunction-sections -fdata-sections
# waterfall_view.c inside the test: its unused parameters, the functions no case reaches and its signed and unsigned
# compared are no warning, as the PC build gives none for them (nor params/types.h's comment, as in tools/radio_wr12)
CFLAGS   := -std=gnu11 -O1 -g -pthread -Wall -Wextra -Wno-comment -Wno-unused-parameter -Wno-unused-function \
            -Wno-sign-compare \
            $(DEFS) $(INC) $(GC)

all: test

wf_image_test: wf_image_test.c $(SRC)/waterfall_view.c $(SRC)/cfg/lo_offset.c $(SRC)/wf3d_shape.c $(wildcard $(SRC)/*.h) \
               $(SRC)/cfg/lo_offset.h $(LVGL_LIB)
	$(CC) $(CFLAGS) -o $@ wf_image_test.c $(SRC)/cfg/lo_offset.c $(SRC)/wf3d_shape.c $(LVGL_LIB) $(DEPS)/lib/libliquid.a \
	    -Wl,--gc-sections -lm -pthread

test: wf_image_test
	./wf_image_test

# The same cases under the address and undefined-behaviour sanitizers, and under the thread sanitizer: the 3D picture
# is drawn on a thread of its own (the image freed while it draws, a word read by two threads). LVGL and liquid-dsp
# are the PC build's, not instrumented
asan tsan: SAN = $(if $(filter asan,$@),address$(comma)undefined,thread)
asan tsan: wf_image_test.c $(SRC)/waterfall_view.c $(SRC)/cfg/lo_offset.c $(SRC)/wf3d_shape.c $(LVGL_LIB)
	$(CC) $(CFLAGS) -fsanitize=$(SAN) -o wf_image_test.$@ wf_image_test.c $(SRC)/cfg/lo_offset.c $(SRC)/wf3d_shape.c $(LVGL_LIB) \
	    $(DEPS)/lib/libliquid.a -lm -pthread
	./wf_image_test.$@

comma := ,

clean:
	rm -f wf_image_test wf_image_test.asan wf_image_test.tsan

.PHONY: all test asan tsan clean
