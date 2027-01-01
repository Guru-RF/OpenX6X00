#!/bin/sh
# SPDX-License-Identifier: LGPL-2.1-or-later
# Hack Regular from https://github.com/source-foundry/Hack/releases/tag/v3.003
# The live sony_N descriptors must be writable for font_select.c.
set -eu
cd "$(dirname "$0")/../.."
CONV=${LV_FONT_CONV:-npx -y lv_font_conv@1.5.3}
OUT=$PWD/src/fonts
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
FA=FontAwesome5-Solid+Brands+Regular.woff
cp "lvgl/scripts/built_in_font/$FA" "$W/"
cd "$W"
curl -fsSL https://github.com/source-foundry/Hack/releases/download/v3.003/Hack-v3.003-ttf.tar.gz -o hack.tar.gz
echo '7f592d091cbd2472f39af96e6c280cde3c27cab50a9c88746feb42918aa1888f  hack.tar.gz' | sha256sum -c -
tar -xzf hack.tar.gz --strip-components=1 ttf/Hack-Regular.ttf

# Keep the former Arial slot-to-pixel mapping. The slot number is a UI size,
# not the em size of every face (for example sony_24 used 19 px for Arial).
for pair in 14:11 16:13 18:14 20:15 22:18 24:19 26:21 28:22 30:24 \
            32:26 34:27 36:29 38:30 40:32 42:34 44:35 60:48; do
    n=${pair%:*}
    px=${pair#*:}
    chars=32-126
    icons=
    # Keep the symbol slots used as fallbacks by all families. Use LVGL's
    # Font Awesome plug for both plug codes, and Hack for the diagonal arrows.
    power='0xF1E6=>0xE55B,0xF1E6,0xF240-0xF244'
    case $n in
        20) icons=$power,0xF1EB ;;
        24|38) icons=$power,0xF1EB,0xF077-0xF078 ;;
        30) icons=$power ;;
    esac
    if [ "$n" = 38 ]; then chars=$chars,0x2196,0x2199; fi
    set -- --font Hack-Regular.ttf --range "$chars"
    if [ -n "$icons" ]; then set -- "$@" --font "$FA" --range "$icons"; fi
    file=sony_$n.c
    $CONV --bpp 4 --size "$px" --no-compress "$@" --format lvgl -o "$file"
    sed 's/^const lv_font_t sony_/lv_font_t sony_/; s/[[:blank:]]*$//' "$file" > "$OUT/$file"
done
