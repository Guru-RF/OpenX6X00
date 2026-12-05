#!/usr/bin/env bash
# Use the existing Linux builder; build a native headless LVGL unless one is supplied.
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
out="$repo/tools/apps_menu/build"
task_sysroot=${SYSROOT:-/build/AetherX6100Buildroot/build/host/arm-buildroot-linux-gnueabihf/sysroot}
task_lvgl=${LVGL_LIB:-$out/lvgl/lib/liblvgl.a}
mkdir -p "$out/deps"
cp -R "$task_sysroot/usr/include/liquid" "$task_sysroot/usr/include/ft8lib" "$out/deps/"
python3 "$repo/tools/apps_menu/prepare.py" "$repo" "$out"
if [ -z "${LVGL_LIB:-}" ]; then
  cmake -S "$repo/lvgl" -B "$out/lvgl" -DLV_CONF_PATH="$repo/lv_conf.h" \
    -DCMAKE_C_FLAGS="-DLV_DRAW_NEON=0 -I$repo -O1 -ffunction-sections -fdata-sections" > "$out/lvgl-build.log" 2>&1
  cmake --build "$out/lvgl" --target lvgl -j6 >> "$out/lvgl-build.log" 2>&1
fi
cc -std=gnu11 -O1 -g -ffunction-sections -fdata-sections -DLV_DRAW_NEON=0 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE \
  -include "$repo/src/i18n.h" -I "$repo" -I "$repo/src" -I "$repo/lvgl" -I "$out/deps" \
  "$out/test.c" "$repo/src/cfg/apps_list.c" "$repo"/src/fonts/sony_{16,20,22}.c \
  "$task_lvgl" -Wl,--gc-sections -lm -lpthread -o "$out/test"
"$out/test" "$out/menu.ppm"
