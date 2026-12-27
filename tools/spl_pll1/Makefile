# Host test of how the X6200's boot loader changes the processor's PLL (buildroot/x6200/uboot, #47): `make` builds it
# and runs it. U-Boot's own clock_sun6i.c, taken from the release tarball buildroot builds it from and patched with what
# local-build.sh hands buildroot, runs on a clock unit of the test's: its register accesses and waits are kept in order,
# and the PLL's lock bit comes early, late, with the last look at it, or never. stub_include/ stands in for the parts of
# U-Boot the file needs around it. See spl_pll1_test.c for the cases.
# UBOOT: the tarball, by default the one in the X6200's buildroot tree next to this repository (its SHA-256 is checked
# against local-build.sh's). PATCHES: what goes on it, by default every patch in buildroot/x6200/uboot; the test fails
# without 0002 (PATCHES="$(ls ../../buildroot/x6200/uboot/0001-*)"), and without any (PATCHES=). 0003 changes
# dram_sun8i_a33.c, which is unpacked only for the patch to apply: the test does not build it
TOP     := ../..
V       := u-boot-2023.01
UBOOT   ?= $(TOP)/../AetherX6200Buildroot/buildroot/dl/uboot/$(V).tar.bz2
PATCHES ?= $(sort $(wildcard $(TOP)/buildroot/x6200/uboot/*.patch))
SHA     := $(shell sed -n "s/^ *2023.01. sha=\([0-9a-f]*\) ;;.*/\1/p" $(TOP)/buildroot/local-build.sh)
CFLAGS  := -std=gnu11 -O1 -g

all: test

# Every time: make cannot see that PATCHES changed
build/clock_sun6i.o:
	@test -f "$(UBOOT)" || { echo "No U-Boot tarball at '$(UBOOT)':" \
	    "make UBOOT=<an X6200 buildroot tree>/buildroot/dl/uboot/$(V).tar.bz2"; exit 1; }
	@echo "$(SHA)  $(UBOOT)" | sha256sum -c --quiet -
	rm -rf build && mkdir -p build/include/asm
	tar -xjf $(UBOOT) -C build $(V)/arch/arm/mach-sunxi/clock_sun6i.c $(V)/arch/arm/include/asm/arch-sunxi \
	    $(V)/include/linux/kconfig.h $(V)/include/hang.h $(V)/arch/arm/mach-sunxi/dram_sun8i_a33.c
	@set -e; for p in $(PATCHES); do echo "patch: $$p"; \
	    patch -s -p1 -d build/$(V) -t -N --no-backup-if-mismatch < "$$p"; done
	ln -s ../../$(V)/arch/arm/include/asm/arch-sunxi build/include/asm/arch
	$(CC) $(CFLAGS) -I stub_include -I build/include -I build/$(V)/include -c -o $@ \
	    build/$(V)/arch/arm/mach-sunxi/clock_sun6i.c

build/spl_pll1_test: spl_pll1_test.c build/clock_sun6i.o
	$(CC) $(CFLAGS) -Wall -Wextra -o $@ $^

test: build/spl_pll1_test
	./build/spl_pll1_test

clean:
	rm -rf build

.PHONY: all test clean build/clock_sun6i.o
