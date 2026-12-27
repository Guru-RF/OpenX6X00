#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Build the GUI's marker code for both board profiles and test independent restarts."""
from pathlib import Path
import json
import os
import shlex
import sqlite3
import subprocess
import sys
import tempfile

here = Path(__file__).resolve().parent
root = here.parents[1]
sys.path.insert(0, str(root / "webserver/src"))
from x6100_webserver import markers


def run(*cmd):
    subprocess.run(cmd, cwd=root, check=True, timeout=120)


def web():
    sample = [[14300000, 'Net, "East"', 0, 2], [7090000, 'Grænn', 1, 4], [7090000, "West", 2, 1]]
    assert markers.from_csv("\ufeff" + markers.to_csv(sample)) == sample
    assert markers.check([]) == []
    assert markers.visible(sample, 1) == sample[:2]
    assert markers.visible(sample, 2) == [sample[0], sample[2]]
    assert markers.visible(sample, 3) == sample[:1]
    for region in (1, 2, 3):
        assert markers.replace_visible(sample, region, markers.visible(sample, region)) == sample
    assert markers.replace_visible(sample, 2, []) == [sample[1]]
    assert markers.replace_visible(sample, 1, [[7090000, "New", 1, 0]]) == [[7090000, "New", 1, 0], sample[2]]
    for edited in ([sample[2]], [[7090000, "Conflicts with Region 2", 0, 0]],
                   [[k, "New", 1, 0] for k in range(1, markers.LIMIT + 1)]):
        try:
            markers.replace_visible(sample, 1, edited)
        except ValueError:
            continue
        raise AssertionError(edited)
    for value in (None, {}, [[True, "X", 0, 1]], [[1, "X", False, 2]], [[1, "X", 3, 6]],
                  [[1, "X", 0, 2], [1, "Y", 1, 4]], [[1, "X", 1, 0], [1, "Y", 1, 4]],
                  [[k, "X", 0, 0] for k in range(1, 34)]):
        try:
            markers.check(value)
        except ValueError:
            continue
        raise AssertionError(value)
    header = ",".join(markers.HEADER) + "\n"
    for value in ("", "1,A,All,Green\n2,A,All,Red", "1,=A1,All,Blue", "1,A\0B,All,Blue",
                  "1,A,4,White", "1.2,A,All,Green", '1,"unclosed,All,Green', "1," + "æ"*13 + ",1,Yellow"):
        try:
            markers.from_csv(header + value)
        except ValueError:
            continue
        raise AssertionError(value)
    # Each two-byte letter expands to six bytes in the socket JSON.
    maximum = [[2_147_483_647 - i, "æ" * 12, 3, 5] for i in range(markers.LIMIT)]
    packet = json.dumps(dict(cmd="markers_set", region=3, before=maximum, rows=maximum))
    assert len(packet.encode()) + 1 < 8192
    print("PASS  web fields, CSV round trip, invalid rows and overlapping regions")


def build(d, board):
    # No GUI event loop or decoder. The settings manager still uses the real DB and write queue.
    (d / "ft8lib").mkdir()
    (d / "ft8lib/constants.h").write_text("#define FTX_PROTOCOL_FT8 0\n")
    (d / "lvgl").mkdir()
    (d / "lvgl/lvgl.h").write_text("""
#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef int lv_res_t;
typedef int lv_log_level_t;
typedef int16_t lv_coord_t;
typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_draw_ctx_t lv_draw_ctx_t;
typedef struct _lv_area_t lv_area_t;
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
    cc = shlex.split(os.environ.get("CC", "cc"))
    cxx = shlex.split(os.environ.get("CXX", "c++"))
    flags = ["-O1", "-pthread", "-I"+str(d), "-I"+str(d/"lvgl"), "-I.", "-Isrc",
             "-DHOST_BUILD", '-DBOARD_DATA="'+str(d)+'"', "-DBOARD_"+board,
             "-ffunction-sections", "-fdata-sections"]
    if os.environ.get("SANITIZE") == "undefined":
        flags += ["-fsanitize=undefined", "-fno-sanitize-recover=all"]

    def pkg(option):
        return shlex.split(subprocess.check_output(["pkg-config", option, "sqlite3", "glib-2.0"], text=True))

    flags += pkg("--cflags")
    objects = []
    for path in ["cfg/ham_bands.c", "cfg/tx_ranges.c", "cfg/smeter_att.c", "cfg/lo_offset.c",
                 "cfg/apps_list.c", "cfg/kbd_devices.c", "boot_cw.c", "cw_decoder/morse_code.c",
                 "cfg/db.cpp", "cfg/storage_policy.cpp", "cfg/pending_writes.cpp", "cfg/subject.cpp",
                 "cfg/settings_manager.cpp", "cfg/settings_manager_api.cpp", "cJSON.c", "custom_markers.cpp"]:
        obj = d / (Path(path).stem + ".o")
        compiler = [*cc, "-std=gnu11"] if path.endswith(".c") else [*cxx, "-std=c++20"]
        run(*compiler, *flags, "-c", "src/"+path, "-o", obj)
        objects.append(obj)
    gc = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    run(*cxx, "-std=c++20", *flags, here/"custom.cpp", *objects, gc, *pkg("--libs"), "-lm", "-o", d/"test")
    db = d/"params.db"
    con = sqlite3.connect(db)
    con.executescript((root/"sql/params.sql").read_text())
    con.close()
    for op in ("save", "reload", "empty"):
        run(d/"test", op, db)
    con = sqlite3.connect(db)
    con.execute("UPDATE params SET val='broken' WHERE name='marker_list_v1'")
    con.commit()
    con.close()
    run(d/"test", "damaged", db)
    print("PASS ", board, "dial selection, web requests, stale edits, disabled storage, reopen and delete")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    web()
    for board in ("X6200", "X6100"):
        with tempfile.TemporaryDirectory() as tmp:
            build(Path(tmp), board)
