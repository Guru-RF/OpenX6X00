#!/usr/bin/env bash
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
out="$repo/tools/script_metrics/build"
mkdir -p "$out"
cmake -S "$repo/lvgl" -B "$out/lvgl" -DLV_CONF_PATH="$repo/lv_conf.h" \
  -DCMAKE_C_FLAGS="-DLV_DRAW_NEON=0 -I$repo -O1" > "$out/lvgl-build.log" 2>&1
cmake --build "$out/lvgl" --target lvgl -j6 >> "$out/lvgl-build.log" 2>&1
cc -std=gnu11 -O1 -g -fsanitize=address,undefined -DLV_DRAW_NEON=0 -DLV_CONF_INCLUDE_SIMPLE \
  -I "$repo" -I "$repo/lvgl" "$repo/tools/script_metrics/test.c" \
  "$out/lvgl/lib/liblvgl.a" -lm -lpthread -o "$out/test"
ASAN_OPTIONS=detect_leaks=0 "$out/test" "$repo/rootfs/usr/share/x6100/fonts/NotoSansCJKsc-GB2312.otf" "$repo/assets/fonts/Inter-Medium.ttf"
