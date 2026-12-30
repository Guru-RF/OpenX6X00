# Host test of src/hw/x6100/hw_x6100.c, what FM is at the X6100's base (#727, #734): `make` builds it and runs it. The PC
# build has the stub radio (hw_stub.c), so hw_x6100.c runs on a PC only here: the real hw_x6100.c and test_base.c, and
# the real X6100 control library (its src/control.c and src/low/control.c) built here as the shared library the radio
# has, so that hw_x6100.c's x6100_control_cmd sits in front of the library's as it does there. The base is the test's:
# the I2C transfers to it are caught on their way to the kernel (--wrap of open, close and ioctl, in the library) and
# kept by register. The library's pins and packet line (gpio.c, flow.c) are left out, stood in by the test. Nothing is
# transmitted.
# X6100_CONTROL: the library's sources, by default those of a buildroot tree built next to this repository
# (buildroot/local-build.sh; v0.16.3, the image's). See hw_x6100_test.c for the cases.
TOP           := ../..
SRC           := $(TOP)/src
X6100_CONTROL ?= $(firstword $(wildcard $(TOP)/../AetherX6100Buildroot/build/build/aether-x6100-control-v*))
BUS           := -Wl,--wrap=open -Wl,--wrap=close -Wl,--wrap=ioctl
# The library and hw_x6100.c as their builds have them, without their warnings; the test's own file with them
LIB           := -std=gnu11 -O1 -g -U_FORTIFY_SOURCE -I $(X6100_CONTROL)/include
CFLAGS        := $(LIB) -I $(SRC)

all: test

build/libaether_x6100_control.so: $(wildcard $(X6100_CONTROL)/src/*.c $(X6100_CONTROL)/src/low/control.c)
	@test -f "$(X6100_CONTROL)/src/low/control.c" || { echo "No X6100 control library sources at '$(X6100_CONTROL)':" \
	    "make X6100_CONTROL=<a buildroot tree>/build/build/aether-x6100-control-v0.16.3"; exit 1; }
	mkdir -p build && $(CC) $(LIB) -w -fPIC -fvisibility=hidden -shared -o $@ $(X6100_CONTROL)/src/control.c \
	    $(X6100_CONTROL)/src/low/control.c $(BUS)

build/hw_x6100.o: $(SRC)/hw/x6100/hw_x6100.c $(SRC)/hw/x6100/test_base.h $(SRC)/hw/hw.h $(SRC)/radio_types.h \
                  build/libaether_x6100_control.so
	$(CC) $(CFLAGS) -c -o $@ $(SRC)/hw/x6100/hw_x6100.c

hw_x6100_test: hw_x6100_test.c build/hw_x6100.o $(SRC)/hw/x6100/test_base.c $(SRC)/cfg/fm_shift.h
	$(CC) $(CFLAGS) -Wall -Wextra -o $@ hw_x6100_test.c build/hw_x6100.o $(SRC)/hw/x6100/test_base.c \
	    -rdynamic -L build -laether_x6100_control -Wl,-rpath,'$$ORIGIN/build' -ldl -lm

test: hw_x6100_test
	./hw_x6100_test

clean:
	rm -rf hw_x6100_test build

.PHONY: all test clean
