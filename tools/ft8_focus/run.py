#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Run the real host GUI's input and FT8 code with a headless, receive-only entry point."""
import json
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

build = Path(sys.argv[1]).resolve()
tests = Path(__file__).resolve().parent
src = tests.parents[1] / "src"
cache = dict(line.split("=", 1) for line in (build / "CMakeCache.txt").read_text().splitlines()
             if "=" in line and not line.startswith(("//", "#")))
if cache["HOST_BUILD:BOOL"] != "ON" or Path(cache["CMAKE_HOME_DIRECTORY:INTERNAL"]) != src.parent:
    sys.exit("BUILD must be this checkout's HOST_BUILD=ON Ninja build")

deps = Path(cache["HOST_DEPS:PATH"]).resolve() / "lib"
data = Path(cache["HOST_DATA_DIR:PATH"]).resolve()
rules = {entry["output"]: entry for entry in json.loads(
    subprocess.check_output(["ninja", "-t", "compdb", "-x"], cwd=build))}

# Keep the release's compile flags, transitive libraries and link order. Replace
# translation units whose private GUI state the fixtures need.
def compile_fixture(original, fixture, work):
    obj = f"src/CMakeFiles/x6100_gui.dir/{original}.c.o"
    args = shlex.split(rules[obj]["command"])
    output = work / (original + ".o")
    for flag, value in [("-o", output), ("-MT", output), ("-MF", output.with_suffix(".d")),
                        ("-c", tests / fixture)]:
        if flag in args:
            args[args.index(flag) + 1] = str(value)
    subprocess.run(args + ["-I" + str(src), "-UNDEBUG"], cwd=build, check=True)
    return obj, str(output)


with tempfile.TemporaryDirectory(dir=build, prefix="ft8-focus-") as tmp:
    work = Path(tmp)
    # Ninja surrounds the single compiler-driver link command with shell no-ops.
    link = shlex.split(rules["src/x6100_gui"]["command"].removeprefix(": && ").removesuffix(" && :"))
    link = [arg for arg in link if not arg.startswith("-Wl,--dependency-file=")]
    if sys.argv[2:] == ["log_power"]:
        fixtures = [("ft8_window", "log_power.c"), ("js8_window", "log_js8.c"), ("screen_main", "screen.c")]
        wraps = ["main", "ft8_udp_log_record", "ft8_udp_log_qso"]
    else:
        fixtures = [("ft8_window", "ft8_focus_test.c"), ("screen_main", "screen.c"),
                    ("dialog_wspr", "wspr.c"), ("dialog_cluster", "cluster.c"),
                    ("wefax_bulletin", "wefax.c"), ("remote_server", "remote.c"),
                    ("radio", "swr.c")]
        wraps = ("main panel_update_visibility radio_set_digi_cap radio_set_ptt mem_save mem_load "
                 "main_screen_lock_mode ft8_udp_init radio_set_modem radio_set_pwr "
                 "tx_player_base_gain_offset audio_worker_create tx_player_stream dialog_field_day_log clock_gettime "
                 "wspr_decode_iq wsprnet_post").split()
    for original, fixture in fixtures:
        obj, replacement = compile_fixture(original, fixture, work)
        link[link.index(obj)] = replacement
    exe = work / "ft8_focus_test"
    link[link.index("-o") + 1] = str(exe)
    subprocess.run(link + ["-Wl,--wrap=" + name for name in wraps], cwd=build, check=True)

    # Show the program only packaged assets, a fresh factory DB and its own FIFOs.
    runtime = work / "data"
    runtime.mkdir()
    shutil.copyfile(build / "params.db", runtime / "params.db")
    result = subprocess.run([
        "bwrap", "--unshare-all", "--die-with-parent", "--clearenv", "--setenv", "LC_ALL", "C",
        "--ro-bind", "/usr", "/usr", "--ro-bind", "/lib", "/lib", "--ro-bind-try", "/lib64", "/lib64",
        "--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp", "--ro-bind", str(deps), str(deps),
        "--ro-bind", str(build / "share"), str(build / "share"), "--bind", str(runtime), str(data),
        "--ro-bind", str(exe), "/test", "--chdir", str(data), "/test", *sys.argv[2:],
    ], timeout=20)
    sys.exit(result.returncode)
