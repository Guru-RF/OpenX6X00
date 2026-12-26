#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Run the waterfall renderer with the real regional and US plan tables."""
from pathlib import Path
from decimal import Decimal
import hashlib, os, re, shlex, sqlite3, subprocess, tempfile

here = Path(__file__).resolve().parent
root = here.parents[1]
src = root / "src"
real = (src / "spot_marks.c").read_text()
plan = (src / "band_plan.c").read_text()
header = (src / "calling_marks.h").read_text()
if not __debug__:
    raise SystemExit("Run without -O")

rows = re.findall(r'\{\s*(\d+), "([0-9.]+) ([^"]+)",\s*([A-Z0-9_ |]+),\s*(CM_\w+) \}', header)
assert len(rows) == 83 and [int(r[0]) for r in rows] == sorted(int(r[0]) for r in rows)
assert all(int(f) == Decimal(label) * 1000000 for f, label, *_ in rows)
assert all(kind in ("CM_CW", "CM_PHONE", "CM_DATA") for *_, kind in rows)
assert all(len(label+" "+suffix) < 24 for _, label, suffix, *_ in rows)
keys = ("CM_R1", "CM_R2", "CM_R3", "CM_US")
assert all(m == "CM_ALL" or set(m.split(" | ")).issubset(keys) for *_, m, kind in rows)
db = sqlite3.connect(":memory:")
db.executescript((root / "sql/params.sql").read_text())
for key, count in zip(keys, (49, 54, 55, 58)):
    catalog = [(int(f), label+" "+suffix, suffix) for f, label, suffix, m, _ in rows
               if m == "CM_ALL" or key in m.split(" | ")]
    by_hz = {f: label for f, label, _ in catalog}
    assert len(by_hz) == len(catalog) == count
    if key == "CM_R1":
        # Fingerprint of the 49 original dial labels in frequency order.
        old = ("\n".join(by_hz.values())+"\n").encode()
        assert hashlib.sha256(old).hexdigest() == "fe9c09ad8ef829db3316d0dbcc4fe94e82eca92cc174aedad39a12dba8af6d8a"
    for kind, name in enumerate(("FT8", "FT4")):
        actual = [f for f, _, k in catalog if k == name]
        expected = db.execute("SELECT freq FROM digital_modes WHERE type=? ORDER BY freq", (kind,))
        assert actual == [r[0] for r in expected]
    assert not set(by_hz).intersection({
        3600000, 3750000, 3985000, 7060000, 7110000, 7240000, 7275000, 14300000,
        18160000, 21360000, 14100000, 18110000, 21150000, 24930000, 28200000})
    assert by_hz[29600000] == "29.600 FM CALL"
    assert by_hz[50110000] == "50.110 DX"
    assert (51510000 in by_hz) == (key == "CM_R1")
    assert (7285000 in by_hz) == (key in ("CM_R2", "CM_US"))
    assert (7095000 in by_hz) == (key == "CM_R3")
    assert (50125000 in by_hz) == (key == "CM_US")
    assert (52525000 in by_hz) == (key == "CM_US")
    assert (21285000 in by_hz) == (key != "CM_R3")
    if key == "CM_R2":
        assert by_hz[1812000] == "1.812 CW QRP" and by_hz[14285000] == "14.285 SSB QRP/AM"
    if key == "CM_R3":
        assert by_hz[3690000] == "3.690 SSB QRP/DV" and by_hz[21295000] == "21.295 DX PHONE"
    print(key, len(by_hz), "unique frequencies before class filtering", flush=True)
db.close()
assert 'cfg_call_marks       = &cfg_sm.p_call_marks;' in (src/"cfg/cfg_api.cpp").read_text()
assert 'cfg_call_marks' in (src/"cfg/cfg_api.h").read_text()
assert 'make_param_switch(row, "Calling marks", cfg_sm.p_call_marks)' in (src/"settings_window.cpp").read_text()
assert '{"call_marks", &cfg_sm.p_call_marks, 0, 1}' in (src/"cfg_socket.cpp").read_text()
assert '["call_marks", "Calling marks"' in (root/"webserver/src/x6100_webserver/views/display.html").read_text()
params = (src / "cfg/settings_manager.h").read_text()
assert 'p_call_marks{"call_marks", false, 0, 1,' in params
assert 'DEFAULT_CALL_MARKS' not in params
screen = (src / "screen_main.c").read_text()
assert 'if (param_i_get(cfg_call_marks)) snap_hold = 0;' in screen
callback = screen.split("static void on_band_region_change(")[1].split("\n}")[0]
assert 'band_plan_reload();' in callback and 'spot_marks_refresh();' in callback
with tempfile.TemporaryDirectory() as td:
    d = Path(td)
    (d / "lvgl").mkdir()
    (d / "lvgl/lvgl.h").write_text("/* Display stubs are in marks.c */\n")
    tables = plan[plan.index("typedef struct {\n    int32_t   start, end;"):plan.index("static const theme_color_t colors")]
    lookups = ""
    for signature in ("int band_plan_now(void)", "int band_plan_region(void)", "uint32_t band_plan_gen(void)", "int band_plan_type(int32_t freq)"):
        start = plan.index(signature+" {")
        lookups += plan[start:plan.index("\n}", start)+2]+"\n"
    (d / "plans.inc").write_text(tables + "static bp_seg_t cur[128];\n" + lookups)
    body = real[real.index("#define WIDTH"):real.index("/* The call drawn")]
    body += real[real.index("bool spot_marks_crossed("):]
    (d / "tested.inc").write_text(body)
    vol = screen[screen.index("static knob_press_watch_t marker_watch;"):screen.index("static void knob_press_cb(")]
    assert "marker_poll(lv_tick_get(), false);" in screen
    (d / "marker_vol.inc").write_text(vol)
    flags = ["-std=c11", "-O1", "-pthread", "-D_POSIX_C_SOURCE=200809L", "-Wall", "-Werror",
             "-I"+str(d), "-I"+str(src)]
    sanitizer = os.environ.get("SANITIZE")
    if sanitizer:
        if sanitizer not in ("address", "undefined", "address,undefined"):
            raise SystemExit("SANITIZE must be address, undefined or address,undefined")
        flags += ["-fsanitize=" + sanitizer, "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
    subprocess.run([*shlex.split(os.environ.get("CC","cc")), *flags, str(here/"marks.c"), "-lm", "-o", str(d/"marks")], check=True, timeout=90)
    subprocess.run([str(d/"marks")], check=True, timeout=90)
    subprocess.run([*shlex.split(os.environ.get("CC","cc")), *flags, str(here/"vol.c"), "-o", str(d/"vol")], check=True, timeout=90)
    subprocess.run([str(d/"vol")], check=True, timeout=90)
