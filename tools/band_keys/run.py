#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Offline BAND regression tests. No network, radio, firmware image or user DB."""
import datetime
import importlib.util
import os
from pathlib import Path
import shlex
import sqlite3
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
WEB = ROOT / "webserver/src/x6100_webserver"
AUDIT = ROOT / "docs/audit/repro-2026-10-24"
sys.dont_write_bytecode = True


def stamp(s):
    print(datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"), s, flush=True)


def run(*args, capture=False):
    return subprocess.run(args, cwd=ROOT, text=True, check=True, timeout=90,
                          stdout=subprocess.PIPE if capture else None).stdout


def section(src, begin, end):
    i = src.index(begin)
    return src[i:src.index(end, i)]


def function(src, begin):
    return section(src, begin, "\n}\n") + "\n}\n"


def prepare(d):
    # Only the async GUI calls, logging and unrelated FT8 constant need stubs.
    (d / "ft8lib").mkdir()
    (d / "ft8lib/constants.h").write_text("#define FTX_PROTOCOL_FT8 0\n")
    (d / "lvgl").mkdir()
    (d / "lvgl/lvgl.h").write_text(r"""
#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef int lv_res_t;
typedef int lv_log_level_t;
typedef int16_t lv_coord_t;
typedef struct _lv_obj_t lv_obj_t;
typedef void (*lv_async_cb_t)(void *);
#define LV_RES_OK 1
#define LV_LOG_ERROR(...) ((void)0)
#define LV_LOG_USER(...) ((void)0)
#define LV_LOG_INFO(...) ((void)0)
#define LV_LOG_TRACE(...) ((void)0)
#define LV_LOG_WARN(...) ((void)0)
#ifdef __cplusplus
extern "C" {
#endif
lv_res_t lv_async_call(lv_async_cb_t, void *);
lv_res_t lv_async_call_cancel(lv_async_cb_t, void *);
#ifdef __cplusplus
}
#endif
""")
    # Exercise the real callbacks, not a second implementation of the navigation rules.
    panel = (ROOT / "src/remote_server.c").read_text()
    screen = (ROOT / "src/screen_main.c").read_text()
    strip = (ROOT / "src/freq_strip.c").read_text()
    (d / "band_name.inc").write_text(function(strip, "static const char *band_name("))
    (d / "band_keys.inc").write_text(
        "static void panel_band(const pcmd_t *p) {\n    switch (p->id) {\n" +
        section(panel, "        case P_BAND:", "        case P_VFO:") + "    }\n}\n" +
        function(screen, "static void band_step(bool up) {"))
    assert "knob_turn(ud.dir, 0, false);" in screen
    assert all("freq_shift(" + d + "1, 0, false);" in screen for d in "+-")
    (d / "tuning.inc").write_text(
        function(screen, "static bool cw_mode(void) {") +
        section(screen, "static uint16_t freq_accel(uint16_t dt) {", "/* VOL's press with Knob press"))
    settings = (ROOT / "src/settings_window.cpp").read_text()
    buttons = (ROOT / "src/button_bar.cpp").read_text()
    radio = (ROOT / "src/radio.c").read_text()
    # Use the GUI callbacks and the radio's TX choice with the same live band parameters.
    assert ".hold = agc_hold" in section(buttons, "static button_data_t btn_agc =", ";\n")
    (d / "tx_shift.inc").write_text(
        section(settings, "static void tx_shift_cb(", "static uint8_t make_tx_shift(") +
        function(settings, "static uint8_t make_tx_shift(") +
        function(screen, "static bool toggle_param(") +
        function(screen, "void main_screen_toggle_split(") +
        function(buttons, "static void agc_hold(") +
        function(radio, "static int32_t vfo_freq(bool in_use) {") +
        function(radio, "static int32_t tx_vfo_freq(void) {") +
        function(radio, "static qo100_t sat_conv(void) {") +
        function(radio, "int32_t radio_tx_freq(void) {"))
    (d / "group_picker.inc").write_text(
        section(settings, "static constexpr struct BandGroupChoice", "static uint8_t make_station("))
    assert 'param_switch(row++, 1, 1, SMALL_3, cfg_sm.p_band_key_mode);' in settings
    assert '{"band_key_mode", &cfg_sm.p_band_key_mode, 0, 1}' in (ROOT / "src/cfg_socket.cpp").read_text()
    assert 'wl_row_label(row, "Main dial follows mode");' in settings
    assert 'param_switch(row++, 1, 1, SMALL_3, cfg_sm.p_dial_follow_mode);' in settings
    assert '{"dial_follow_mode", &cfg_sm.p_dial_follow_mode, 0, 1}' in (ROOT / "src/cfg_socket.cpp").read_text()
    plan = (ROOT / "src/band_plan.c").read_text()
    # Run the live reload path too, including the strip inferred from edited band names.
    # Only location lookup and the display refresh are supplied by the test.
    (d / "plan.c").write_text(
        '#define _GNU_SOURCE\n#include "src/band_plan.h"\n#include "src/cfg/settings_manager_api.h"\n'
        '#include <stdatomic.h>\n#include <stdlib.h>\n#include <pthread.h>\n#include <string.h>\n#include <strings.h>\n' +
        section(plan, "#define MAX_SEG ", "#define OPA ") +
        section(plan, "typedef struct {\n    int32_t   start, end;", "static const theme_color_t colors") +
        section(plan, "static int             plan_id", "/* The callsign's country, for Auto") +
        '#define param_i_get(x) selected\nstatic int selected;\nstatic bool pacific;\n'
        'static bool find_where(where_t *w) { *w = (where_t){.region=region_of(selected), .pacific=pacific}; return true; }\n'
        'static void where_last(where_t *w) { abort(); }\nstatic void band_info_reload(void) {}\n' +
        section(plan, "static bp_type_t type_from_name(", "uint32_t band_plan_gen(void)") +
        'void reload_plan(int id, bool west) { selected = id; pacific = west; band_plan_reload(); }\n'
        'void set_plan(int id) {\n'
        '    plan_id = id; here.pacific = false; ncur = plan_build(id, false, cur);\n'
        '    nbuiltin = ncur; memcpy(builtin, cur, ncur * sizeof(cur[0]));\n}\n' +
        section(plan, 'bool band_plan_segment(', 'bool band_plan_is_cw('))


def compile_tests(d, board):
    cc = shlex.split(os.environ.get("CC", "cc"))
    cxx = shlex.split(os.environ.get("CXX", "c++"))
    common = ["-O1", "-g", "-pthread", "-I" + str(d), "-I" + str(d / "lvgl"), "-I.", "-Isrc",
              "-DHOST_BUILD", '-DBOARD_DATA="' + str(d) + '"', "-DBOARD_" + board, "-ffunction-sections", "-fdata-sections"]
    sanitizers = os.environ.get("SANITIZE")
    if sanitizers:
        if sanitizers not in ("address", "undefined", "address,undefined"):
            raise SystemExit("SANITIZE must be address, undefined or address,undefined")
        common += ["-fsanitize=" + sanitizers, "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
    cflags = shlex.split(run("pkg-config", "--cflags", "sqlite3", capture=True))
    libs = shlex.split(run("pkg-config", "--libs", "sqlite3", capture=True))
    gc = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    objects = []
    for path in [d / "plan.c", "src/cfg/ham_bands.c", "src/cfg/tx_ranges.c", "src/cfg/smeter_att.c",
                 "src/cfg/lo_offset.c", "src/cfg/apps_list.c", "src/cfg/kbd_devices.c", "src/boot_cw.c", "src/cw_decoder/morse_code.c",
                 "src/qo100.c", "src/cluster/spots.c",
                 "src/cfg/db.cpp", "src/cfg/storage_policy.cpp", "src/cfg/pending_writes.cpp",
                 "src/cfg/subject.cpp", "src/cfg/parameter_api.cpp", "src/cfg/settings_manager.cpp", "src/cfg/settings_manager_api.cpp"]:
        obj = d / (Path(path).stem + ".o")
        compiler = [*cc, "-std=gnu11"] if str(path).endswith(".c") else [*cxx, "-std=c++20"]
        run(*compiler, *common, *cflags, "-c", path, "-o", obj)
        objects.append(obj)
    run(*cc, "-std=gnu11", *common, *cflags, "-Werror", "-Wall", "-c", HERE / "dial.c", "-o", d / "dial.o")
    for name, source in [("legacy", AUDIT / "band-keys.cpp"), ("keys", HERE / "test.cpp")]:
        extra = [d / "dial.o"] if name == "keys" else []
        run(*cxx, "-std=c++20", *common, *cflags, source, *objects, *extra, gc, *libs, "-lm", "-o", d / name)


def check_legacy(d):
    out = run(d / "legacy", capture=True)
    assert "same=1" in out and "state again=1" in out and "same as on A=1" in out, out
    assert "B=30000000 A=29500000 band=10m" in out, out
    assert "80m, 60m, 40m CW, 40m SSB, 30m, 20m CW, 20m SSB, 17m, 15m, 12m, CB A, CB B, CB C, CB D, 10m, 6m" in out, out
    for line in out.splitlines():
        if "dial outside the band chosen:" in line:
            assert line.endswith(": 0"), line
    stamp("PASS legacy #168, independent VFOs, lock, CAT and reverse split")


def check_web():
    spec = importlib.util.spec_from_file_location("freq_lists", WEB / "freq_lists.py")
    lists = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(lists)
    db = sqlite3.connect(":memory:")
    db.executescript((ROOT / "sql/params.sql").read_text())

    def row(name):
        return next(b for b in lists.bands(db) if b["name"] == name)

    def bad(value):
        try:
            lists.update_band(db, 9, value)
        except lists.Invalid:
            return
        raise AssertionError("accepted invalid group")

    original = row("15m")
    lists.update_band(db, 9, dict(original, group=" Portable "))
    assert row("15m")["group"] == "Portable"
    lists.update_band(db, 9, original)  # an old client
    saved = row("15m")
    assert saved["group"] == "Portable" and saved["params"] == original["params"]
    for x in ("None", "ALL", "aLL", 1, None, "A\nB", "123", "A" * 17, "<p>"):
        bad(dict(original, group=x))
    bad(dict(original, params={"band_group": 12}))
    assert row("15m") == saved
    lists.update_band(db, 9, dict(saved, group=""))
    assert row("15m") == original
    # New row, then delete and undo with the same payload as list_editor.js.
    data = dict(name="Example", start_freq=22100000, stop_freq=22200000,
                params={"vfoa_mode": 2}, type=0, group="Home 2-X_y")
    lists.add_band(db, data)
    back = row("Example")
    assert back["group"] == data["group"] and not back["type"]
    lists.delete_band(db, back.pop("id"))
    lists.add_band(db, back)
    assert row("Example")["group"] == data["group"]
    db.close()
    stamp("PASS web add, edit, old clients, invalid names, clear, delete and undo")
    run("node", HERE / "editor.js", WEB)
    stamp("PASS Bands editor serialization and independent dial and BAND switches")


def main():
    if not __debug__:
        raise SystemExit("Run without -O")
    check_web()
    for board in ("X6200", "X6100"):
        with tempfile.TemporaryDirectory(prefix="openx-band-") as folder:
            d = Path(folder)
            stamp("Building offline " + board + " tests")
            prepare(d)
            compile_tests(d, board)
            check_legacy(d)
            for case in ("name", "walk", "groups", "picker", "vfo", "plan", "region", "us_phone", "split", "shift", "tx_shift", "carrier",
                         "outside", "occupied", "dial", "dial_regions", "controls", "rows", "dial_plans",
                         "save", "reload", "restore"):
                run(d / "keys", case, d / "test.db")
                stamp("PASS " + board + " " + case)


if __name__ == "__main__":
    main()
