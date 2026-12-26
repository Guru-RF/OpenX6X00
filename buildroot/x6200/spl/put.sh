#!/bin/bash
# OpenX6X00 - writes the SPL that build.sh makes into an X6200 card image: 24576 bytes at byte 8192, over the SPL of the
# U-Boot 2023.01 that buildroot builds. Every other byte stays, U-Boot 2023.01 itself (from byte 40960 on) included.
#
#   buildroot/x6200/spl/put.sh SPL IMAGE
#
# buildroot/local-build.sh runs it on every X6200 image. It looks before it writes, and leaves the image alone when
# SPL is not the one build.sh pins, when there is no SPL at byte 8192 or a longer one, whose end would stay behind, or
# when U-Boot is not at byte 40960, the one place where this SPL looks for it.
#
# SPDX-License-Identifier: LGPL-2.1-or-later
set -eo pipefail

die() { echo "buildroot/x6200/spl/put.sh: $*" >&2; exit 1; }
[ $# = 2 ] || { echo "usage: buildroot/x6200/spl/put.sh SPL IMAGE" >&2; exit 2; }
SPL=$1
IMAGE=$2
SPL_SHA256=$(sed -n 's/^SPL_SHA256=//p' "$(dirname "$0")/build.sh")
AT=8192 SIZE=24576 UBOOT_AT=40960

sha() { sha256sum | cut -d' ' -f1; }
hex() { od -An -v -tx1 -j "$1" -N "$2" "$IMAGE" | tr -d ' \n'; }     # OFFSET COUNT: those bytes of the image

[ "$(sha < "$SPL")" = "$SPL_SHA256" ] || die "$SPL is not the SPL build.sh makes (SHA-256 $SPL_SHA256)"
[ "$(hex $((AT + 4)) 8)" = 65474f4e2e425430 ] || die "$IMAGE has no SPL (eGON.BT0) at byte $AT"
OLD=$(od -An -tu4 --endian=little -j $((AT + 16)) -N 4 "$IMAGE" | tr -d ' ')
[ "$OLD" -le $SIZE ] || die "the SPL in $IMAGE is $OLD bytes long, this one $SIZE: the end of it would stay"
[ "$(hex $UBOOT_AT 4)" = 27051956 ] || die "$IMAGE has no U-Boot at byte $UBOOT_AT, where this SPL looks for it"

dd if="$SPL" of="$IMAGE" bs=$AT seek=1 conv=notrunc status=none
GOT=$(dd if="$IMAGE" bs=$AT skip=1 count=$((SIZE / AT)) status=none | sha)
[ "$GOT" = "$SPL_SHA256" ] || die "$IMAGE has something else at byte $AT after writing it (SHA-256 $GOT)"
echo "   $IMAGE: $SIZE bytes at byte $AT, sha256 $GOT"
