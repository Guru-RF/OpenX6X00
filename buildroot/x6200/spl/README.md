# The SPL of the X6200's card image

The SPL is the first stage of the boot loader. The processor reads it from byte 8192 of the card. It sets up the
clocks, the power chip and the memory, and loads U-Boot from byte 40960. The X6200's card image has the SPL of U-Boot
2017.11 there. U-Boot itself stays the 2023.01 that the X6200's buildroot tree builds. The X6100 has U-Boot 2026.07
with its own SPL, and nothing here is for it.

- `build.sh` builds the SPL from source, and stops unless it comes out byte for byte.
- `put.sh` writes it into a card image: 24576 bytes at byte 8192, and nothing else.
- `x6200_2017.11_defconfig` has U-Boot's options for it.

`buildroot/local-build.sh` runs both for every X6200 image, also in a buildroot tree built before. The update bundle
has no boot loader: a radio gets this one with a card image only.

## Why

Some X6200s stay dark with the card in (issue #47), also with the patches in `../uboot`. Where there is a console log,
the SPL of U-Boot 2023.01 stops after `DRAM: 1024 MiB`. Xiegu's own boot loader starts these radios. The SPL in it
(X6200 1.0.8) is that of U-Boot 2017.11 without a change: built from U-Boot's source as here, it is the same file, byte
for byte.

Why the SPL of 2023.01 stops is not known. The one radio that was tried with 2017.11's memory and clock values in it
stayed dark (#450). So the card has the old SPL, and not its values in the newer one.

## On radios

- One X6200, dark with v0.3.15, started from v0.3.16's card image with only this SPL changed (#47, 26 December 2026).
  It is one radio: others may still stay dark.
- No other start with this SPL and our U-Boot was recorded by then, on an X6200 that starts normally either.
- The memory runs at 384 MHz with it, as with Xiegu's firmware, and not at the 432 MHz of our 2023.01 SPL. That is so
  on every X6200 with the image, not only on those that stayed dark.

## The build

`build.sh` names its two downloads with their SHA-256: U-Boot's release tarball and Bootlin's toolchain with GCC 8.4.0.
Only that compiler gives these bytes. The buildroot tree's own (GCC 12) makes another binary of the same source, and
that one has not been tried on a radio.

U-Boot is under the GPL, version 2. The source of this SPL is that tarball, with the changes `build.sh` makes to it and
the options here.

## Checks

`make -C tools/x6200_spl` builds the SPL again, compares its SHA-256 and has it written into an image made for the test.
On a finished card image:

    dd if=OpenX6X00-x6200-local-sdcard.img bs=8192 skip=1 count=3 status=none | sha256sum

gives `97343d7dd317cca5910d5c0f04283ea3b5bac1ab90ee1d39d4aa39e820e8bb68`.
