#!/bin/sh
# Host-only. Uses the LVGL submodule and the headers from host/build.sh build.
set -eu
cd "$(dirname "$0")/.."
build=${HOST_BUILD_DIR:-build-host}
mkdir -p "$build"
work=$(mktemp -d "$build/swrscan.XXXXXX")
trap 'rm -rf "$work"' EXIT

cc -std=c11 -Wall -Wextra -Werror tools/swrscan_test.c -o "$work/swrscan_test"
"$work/swrscan_test"

# Discard unused drawing code. The window test supplies all radio and UI calls.
cc -std=gnu11 -O1 -Wall -Wno-comment -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -DHOST_BUILD=1 -DBOARD_X6200=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE \
    -DBOARD_DATA='"."' -I . -I src -I src/cfg -I "$build/deps/include" -isystem lvgl \
    tools/swrscan_window_test.c src/cfg/ham_bands.c -lm -o "$work/swrscan_window_test"
(cd "$work" && ./swrscan_window_test)
