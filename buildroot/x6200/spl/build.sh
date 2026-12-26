#!/bin/bash
# OpenX6X00 - the X6200 card's SPL, the first stage of its boot loader: U-Boot 2017.11's, built from U-Boot's release
# tarball with the options in x6200_2017.11_defconfig, for the X6200s that stay dark with the card in (issue #47;
# README.md here).
#
#   buildroot/x6200/spl/build.sh        prints the SPL's path on stdout, and nothing else
#
# buildroot/local-build.sh runs it for every X6200 image, in the build container and on the GitHub runner, and put.sh
# writes the SPL into the image. It is built each time, in some ten seconds. Only the two downloads, U-Boot's source
# and the compiler, are kept, in $HOME/.cache/openx6x00/x6200-spl: each is used with its pinned SHA-256 only, and the
# same file put there by hand will do.
#
# The SPL has to come out as SPL_SHA256, byte for byte, or this stops, and the image build with it: another compiler
# makes another binary of the same source, and none of those has been tried on a radio.
#
# Needs gcc, make, curl and bzip2, on x86_64 Linux (the compiler's).
#
# SPDX-License-Identifier: LGPL-2.1-or-later
set -eo pipefail
exec 3>&1 1>&2          # stdout is the SPL's path only: everything else goes to stderr

HERE=$(cd "$(dirname "$0")" && pwd)
SPL_SHA256=97343d7dd317cca5910d5c0f04283ea3b5bac1ab90ee1d39d4aa39e820e8bb68
SPL_DATE=1758034441     # in its banner, "U-Boot SPL 2017.11 (Sep 16 2025 - 14:54:01)", and so part of those bytes
# U-Boot's release tarball: the same file on both sites
UBOOT=u-boot-2017.11
UBOOT_SHA256=6a018fd3caf58f3dcfa23ee989a82bd35df03af71872b9dca8c6d758a0d26c05
UBOOT_URLS=(https://sources.openwrt.org/$UBOOT.tar.bz2 https://sources.buildroot.net/$UBOOT.tar.bz2)
# Bootlin's toolchain with GCC 8.4.0 and binutils 2.32
GCC=armv7-eabihf--glibc--stable-2020.02-2
GCC_SHA256=72993db0eb4b1d0f9896200eb6645e02affe039009d41749418082004a554fbc
GCC_URLS=(https://toolchains.bootlin.com/downloads/releases/toolchains/armv7-eabihf/tarballs/$GCC.tar.bz2)

die() { echo "buildroot/x6200/spl/build.sh: $*"; exit 1; }
sha() { sha256sum < "$1" | cut -d' ' -f1; }

[ $# = 0 ] || { echo "usage: buildroot/x6200/spl/build.sh"; exit 2; }
[ "$(uname -m)" = x86_64 ] || die "the pinned compiler is for x86_64 PCs, not $(uname -m)"
CACHE=$HOME/.cache/openx6x00/x6200-spl
mkdir -p "$CACHE"
W=$(mktemp -d "$CACHE/work.XXXXXX")
trap 'rm -rf "$W"' EXIT     # a download or a build that fails leaves nothing in the cache

fetch() {   # FILE SHA256 URL...: into the cache, from the first site that gives the pinned file, unless it is there
    local file=$CACHE/$1 sum=$2 url
    shift 2
    [ -f "$file" ] && [ "$(sha "$file")" = "$sum" ] && return 0
    for url in "$@"; do
        echo "== $url"
        curl -fsSL --connect-timeout 20 --retry 2 -o "$W/download" "$url" || continue
        [ "$(sha "$W/download")" = "$sum" ] && { mv -f "$W/download" "$file"; return 0; }
        echo "   not the pinned file: its SHA-256 is $(sha "$W/download")"
    done
    die "${file##*/} could not be fetched, and there is no X6200 image without it. Try again later, or put the file" \
        "with SHA-256 $sum at $file"
}
fetch $UBOOT.tar.bz2 $UBOOT_SHA256 "${UBOOT_URLS[@]}"
fetch $GCC.tar.bz2 $GCC_SHA256 "${GCC_URLS[@]}"

cd "$W"
tar -xjf "$CACHE/$GCC.tar.bz2"
tar -xjf "$CACHE/$UBOOT.tar.bz2"
cd $UBOOT
# make 4.3 and later pass the backslash of "\#" in a recipe on: the # from a variable instead
sed -i -e '1i pound := \\#' -e 's/\\#include/$(pound)include/' scripts/Makefile.lib
# On a PC with swig, as the GitHub runner is, the tools' build adds a Python module that the SPL does not need, and
# stops where Python's headers are missing
sed -i '/which swig/d' tools/Makefile
# Of the device tree the SPL has the name only (U-Boot takes from it which kernel device tree to load from the card,
# boot.cmd's fdtfile): the source of any board with this processor will do
cp arch/arm/dts/sun8i-r16-parrot.dts arch/arm/dts/sun8i-r16-x6200.dts
sed -i 's/sun8i-r16-parrot\.dtb/& sun8i-r16-x6200.dtb/' arch/arm/dts/Makefile
cp "$HERE/x6200_2017.11_defconfig" configs/

# With nothing of the caller's environment, which could change the bytes (ARCH, LOCALVERSION, MAKEFLAGS).
# -fcommon: with a GCC from 10 on, U-Boot's own dtc does not link without it
uboot_make() {
    env -i PATH="$PATH" LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=$SPL_DATE \
        make CROSS_COMPILE="$W/$GCC/bin/arm-buildroot-linux-gnueabihf-" HOSTCC="gcc -fcommon" "$@" >> "$W/make.log" 2>&1
}
echo "== U-Boot 2017.11's SPL for the X6200, with GCC 8.4.0"
uboot_make x6200_2017.11_defconfig && uboot_make -j8 spl/sunxi-spl.bin ||
    { tail -30 "$W/make.log"; die "it did not build"; }
GOT=$(sha spl/sunxi-spl.bin)
[ "$GOT" = $SPL_SHA256 ] || die "the SPL came out with SHA-256 $GOT, not $SPL_SHA256: not one for a card"

OUT=$CACHE/sunxi-spl-2017.11-${SPL_SHA256:0:12}.bin
mv -f spl/sunxi-spl.bin "$OUT"
echo "== $(wc -c < "$OUT") bytes, sha256 $GOT"
echo "$OUT" >&3
