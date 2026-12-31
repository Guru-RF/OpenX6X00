#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Link the screen keys test into this checkout's host GUI and run with a private factory DB."""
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


def command(target):
    lines = subprocess.check_output(["ninja", "-t", "commands", target], cwd=build, text=True)
    return shlex.split(lines.splitlines()[-1].removeprefix(": && ").removesuffix(" && :"))


with tempfile.TemporaryDirectory(dir=build, prefix="screen-keys-") as tmp:
    work = Path(tmp)
    # Use the GUI's flags and link order, replacing only screen_main.c and the entry point.
    obj = "src/CMakeFiles/x6100_gui.dir/screen_main.c.o"
    cc = command(obj)
    for flag, value in [("-o", work / "test.o"), ("-MT", work / "test.o"), ("-MF", work / "test.d"),
                        ("-c", tests / "screen_keys_test.c")]:
        cc[cc.index(flag) + 1] = str(value)
    subprocess.run(cc + ["-I" + str(src), "-UNDEBUG"], cwd=build, check=True)
    link = [arg for arg in command("src/x6100_gui") if not arg.startswith("-Wl,--dependency-file=")]
    link[link.index(obj)] = str(work / "test.o")
    link[link.index("-o") + 1] = str(work / "test")
    wrap = ("main", "gps_config", "gps_configure", "bt_dev_get", "bt_dev_refresh", "radio_listen_only",
            "sdr_start", "sdr_stop", "sdr_send", "psk_rx_set_text_cb", "olivia_app_set_text_cb",
            "jtty_rx_start", "jtty_rx_stop")
    subprocess.run(link + ["-Wl,--wrap=" + f for f in wrap], cwd=build, check=True)

    deps = Path(cache["HOST_DEPS:PATH"]) / "lib"
    data = Path(cache["HOST_DATA_DIR:PATH"])
    (work / "data").mkdir()
    (work / "data/psk.conf").write_text("squelch_q=0\n")  # no spectrum feeding the squelch
    shutil.copyfile(build / "params.db", work / "data/params.db")
    result = subprocess.run([
        "bwrap", "--unshare-all", "--die-with-parent", "--clearenv", "--setenv", "LC_ALL", "C",
        "--ro-bind", "/usr", "/usr", "--ro-bind", "/lib", "/lib", "--ro-bind-try", "/lib64", "/lib64",
        "--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp", "--ro-bind", str(deps), str(deps),
        "--ro-bind", str(build / "share"), str(build / "share"), "--bind", str(work / "data"), str(data),
        "--ro-bind", str(work / "test"), "/test", "--chdir", str(data), "/test",
    ], timeout=15, stdout=subprocess.PIPE, text=True)
    # Keep factory database migration logs for failures only.
    print(result.stdout if result.returncode else result.stdout.strip().splitlines()[-1])
    sys.exit(result.returncode)
