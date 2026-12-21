#!/usr/bin/env python3
"""What the X6200's card image gets of OpenX6X00's own base (tools/base_update/image_base.py, run by
buildroot/local-build.sh): the .xgf of the newest x6200_bb_fw line of the list, and no other x6200_bb_fw file. On a small
checkout and buildroot tree made here, GitHub's answers a table (open_url replaced): nothing goes to the network.

    image.py WORK_DIR [x6200_bb_fw_1.2.4-rfg0.xgf]

With the published file, OpenX6X00's own list is gone through as well. Prints a line a case and exits 0 or 1.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import contextlib
import hashlib
import importlib.machinery
import importlib.util
import io
import os
import re
import shutil
import subprocess
import sys
import urllib.error

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
FILES = "https://github.com/Guru-RF/X6200-Baseband/releases/download/"
sys.dont_write_bytecode = True                      # no __pycache__ in rootfs/, which goes into the image

work = os.path.join(sys.argv[1], "image")
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
fails = 0


def expect(ok, what, *more):
    global fails
    print("%s  %s" % ("pass" if ok else "FAIL", what))
    if not ok:
        fails += 1
        for m in more:
            print("      %s" % (m,))


def sha(data):
    return hashlib.sha256(data).hexdigest()


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def read(path):
    with open(path, "rb") as f:
        return f.read()


def files(top):
    return sorted(os.path.relpath(os.path.join(d, n), top) for d, _, names in os.walk(top) for n in names)


def xgf(v):
    """Something the size of our .xgf, another for each version"""
    return hashlib.sha256(v.encode()).digest() * 21256


# ---- a checkout with a list of its own: three of our releases, not in order, and Xiegu's 1.0.8 -------------------------

gui = os.path.join(work, "gui")
for part in ("rootfs/usr/sbin/x6x00-base-fetch", "tools/base_update/image_base.py"):
    write(os.path.join(gui, part), read(os.path.join(TOP, part)))
LIST = os.path.join(gui, "rootfs/usr/share/x6100/base_releases.txt")
OURS = "%s 2026-12-21 x6200_bb_fw_%s.xgf %d %s - - -\n"
XIEGU = "1.0.8 2026-08-20 x6200_mcu_20260820141208.xgf 524288 %s 371310845 %s https://xiegu.eu/108.zip\n" % ("9" * 64, "c" * 64)
the_list = "# VERSION BUILT XGF_NAME ...\n" + XIEGU + "".join(
    OURS % (v, v, len(xgf(v)), sha(xgf(v))) for v in ("1.2.4-rfg9", "1.2.4-rfg10", "1.2.4-rfg0"))
write(LIST, the_list.encode())
NAME = "x6200_bb_fw_1.2.4-rfg10.xgf"
IN = "usr/share/x6100/base/"
URL = FILES + "v1.2.4-rfg10/" + NAME

loader = importlib.machinery.SourceFileLoader("image_base", os.path.join(gui, "tools/base_update/image_base.py"))
image = importlib.util.module_from_spec(importlib.util.spec_from_loader("image_base", loader))
loader.exec_module(image)
image.time.sleep = lambda s: None                   # between its tries

table, asked = {URL: xgf("1.2.4-rfg10")}, []


def net(url):
    asked.append(url)
    a = table.get(url)
    if a is None:
        raise urllib.error.URLError("no answer")
    if isinstance(a, list):                         # one answer after another
        a = a.pop(0)
        if a is None:
            raise urllib.error.URLError("no answer")
    f = io.BytesIO(a)
    f.geturl = lambda: url
    return f


image.fetch.open_url = net


def run(overlay, cache=None):
    """image_base.py's main: its exit status and its lines"""
    said = io.StringIO()
    asked.clear()
    with contextlib.redirect_stdout(said):
        rc = image.main((["--cache", cache] if cache else []) + [overlay])
    return rc, said.getvalue()


def overlay(name, **more):
    """The image's overlay, with some of the tree's own files in it"""
    top = os.path.join(work, name)
    write(os.path.join(top, "etc/openx6x00-image"), b"model=x6200\n")
    for path, data in more.items():
        write(os.path.join(top, path), data)
    return top


REST = ["etc/openx6x00-image"]

ov, cache = overlay("fresh"), os.path.join(work, "cache")
rc, said = run(ov, cache)
expect(rc == 0 and files(ov) == REST + [IN + NAME] and read(os.path.join(ov, IN, NAME)) == xgf("1.2.4-rfg10"),
       "the image has the newest listed release of ours (rfg10, after rfg9), and no other x6200_bb_fw file", said, files(ov))
expect(asked == [URL], "      asked for: that .xgf of Guru-RF/X6200-Baseband, nothing else", asked)
expect(os.stat(os.path.join(ov, IN, NAME)).st_mode & 0o777 == 0o644, "      every account of the radio can read it")
ov = overlay("again")
rc, said = run(ov, cache)
expect(rc == 0 and files(ov) == REST + [IN + NAME] and asked == [], "the next build has it from its cache, checked: nothing "
       "asked", said, asked)
write(os.path.join(cache, NAME), xgf("1.2.4-rfg10")[:-1] + b"\0")
rc, said = run(ov, cache)
expect(rc == 0 and asked == [URL] and read(os.path.join(ov, IN, NAME)) == xgf("1.2.4-rfg10") ==
       read(os.path.join(cache, NAME)), "      a damaged copy in the cache is not used: fetched again", said, asked)

old = {IN + "x6200_bb_fw_1.2.4-rfg9.xgf": xgf("1.2.4-rfg9"), IN + "x6200_bb_fw_v1.2.4.xgf": b"his"}
ov = overlay("older", **old)
rc, said = run(ov)
expect(rc == 0 and files(ov) == REST + [IN + NAME], "what an earlier build left there is gone", said, files(ov))

for what, answer in (("one byte wrong", xgf("1.2.4-rfg10")[:-1] + b"\0"), ("cut short", xgf("1.2.4-rfg10")[:-32]),
                     ("another release's file", xgf("1.2.4-rfg9")), ("a page", b"<!DOCTYPE html>"), ("no answer", None)):
    table[URL] = answer
    ov, empty = overlay("wrong_" + what.replace(" ", "_"), **old), os.path.join(work, "cache_" + what.replace(" ", "_"))
    rc, said = run(ov, empty)
    expect(rc == 1 and files(ov) == REST and files(empty) == [] and "NOT in the image" in said and
           (answer is None or sha(answer) in said), "%s: the build stops (exit 1), no base file in the image or the cache" %
           what, said, files(ov))
    expect(asked == [URL] * (3 if answer is None else 1), "      %s" % ("the network is tried three times" if answer is None
           else "a wrong file is not tried again"), asked)
table[URL] = [None, xgf("1.2.4-rfg10")]
ov = overlay("second_try")
rc, said = run(ov)
expect(rc == 0 and files(ov) == REST + [IN + NAME] and asked == [URL] * 2, "no answer once, then the file: in the image", said)
table[URL] = xgf("1.2.4-rfg10")

for other in ("usr/firmware/x6200_bb_fw_v1.2.4.xgf", "root/X6200_BB_FW_1.2.4-rfg10.XGF"):
    ov = overlay("other_" + os.path.basename(other), **{other: b"his"})
    rc, said = run(ov)
    expect(rc == 1 and other in said and files(ov) == sorted(REST + [other]), "another base file in the image's tree (/%s): "
           "the build stops and names it" % other, said, files(ov))
rc, said = run(os.path.join(work, "nowhere"))
expect(rc == 1 and not os.path.exists(os.path.join(work, "nowhere")) and asked == [], "no such overlay: the build stops", said)
write(LIST, XIEGU.encode())
rc, said = run(overlay("no_line"))
expect(rc == 1 and asked == [], "a list without a line of ours: the build stops", said)
write(LIST, the_list.encode())

# ---- its part of buildroot/local-build.sh, run as it stands there ------------------------------------------------------

script = read(os.path.join(TOP, "buildroot/local-build.sh")).decode()
part = [m for m in re.finditer(r"^if \[ \$MODEL = x6200 \]; then\n(?:    .*\n)+?fi\n", script, re.M)
        if "image_base.py" in m.group()]
expect(len(part) == 1 and "\nset -eo pipefail\n" in script and part[0].end() < script.index('echo "== Configure"') and
       script.count("image_base.py --cache") == 1, "buildroot/local-build.sh: in the X6200's part, before anything is built")


def build(name, model, cached):
    """That part in a tree of its own, on a network that answers nothing: its exit status, its lines, the tree"""
    top = os.path.join(work, name)
    write(os.path.join(top, "board/rootfs-overlay/etc/openx6x00-image"), b"")
    write(os.path.join(top, "br/build/target/" + IN + "x6200_bb_fw_1.2.4-rfg9.xgf"), b"an earlier build's")
    if cached:
        write(os.path.join(top, "home/.cache/openx6x00/base", NAME), xgf("1.2.4-rfg10"))
    env = dict(os.environ, MODEL=model, GUI=gui, BR=top + "/br", BOARD=top + "/board", HOME=top + "/home",
               https_proxy="http://127.0.0.1:9", HTTPS_PROXY="http://127.0.0.1:9", no_proxy="", NO_PROXY="")
    r = subprocess.run(["bash", "-c", "set -eo pipefail\n" + part[0].group() + "echo THE BUILD GOES ON\n"], env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return r.returncode, r.stdout, files(top + "/board/rootfs-overlay"), files(top + "/br")


if part:
    rc, said, ov, br = build("build_ok", "x6200", True)
    expect(rc == 0 and ov == ["etc/openx6x00-image", IN + NAME] and br == [] and "THE BUILD GOES ON" in said,
           "      the X6200's image: that one file in the overlay, an earlier build's gone from target/", said, ov, br)
    rc, said, ov, br = build("build_off", "x6200", False)
    expect(rc != 0 and ov == ["etc/openx6x00-image"] and "THE BUILD GOES ON" not in said and "NOT in the image" in said,
           "      no file to be had: the build stops there", said, ov)
    rc, said, ov, br = build("build_x6100", "x6100", True)
    expect(rc == 0 and ov == ["etc/openx6x00-image"] and said == "THE BUILD GOES ON\n", "      the X6100's image: nothing", said)

# ---- what is in this repository, and the published file by OpenX6X00's own list ------------------------------------------

stray = [p for d in ("rootfs", "buildroot", "images", "src") for p in files(os.path.join(TOP, d))
         if p.lower().endswith(".xgf") or os.path.basename(p).lower().startswith("x6200_bb_fw")]
expect(stray == [], "no base file among this repository's own files for the image", stray)

real = image.fetch.read_list(os.path.join(TOP, "rootfs/usr/share/x6100/base_releases.txt"))
mine = [r for r in real if image.fetch.is_ours(r) and r["version"] == image.fetch.ours_latest(real)]
expect(len(mine) == 1 and mine[0]["xgf"] == "x6200_bb_fw_%s.xgf" % mine[0]["version"], "OpenX6X00's list has one line for its "
       "newest release", mine)
image.LIST = os.path.join(TOP, "rootfs/usr/share/x6100/base_releases.txt")
if len(sys.argv) > 2 and sha(read(sys.argv[2])) == mine[0]["xgf_sha256"]:
    url = FILES + "v%s/%s" % (mine[0]["version"], mine[0]["xgf"])
    table.clear()
    table[url] = read(sys.argv[2])
    ov = overlay("published")
    rc, said = run(ov)
    expect(rc == 0 and files(ov) == REST + [IN + mine[0]["xgf"]] and asked == [url], "      its published file goes in, from %s"
           % url, said, asked)
    table[url] = table[url][:-1] + bytes([table[url][-1] ^ 1])
    ov = overlay("published_wrong")
    rc, said = run(ov)
    expect(rc == 1 and files(ov) == REST, "      one bit of it changed: the build stops", said)

print("OpenX6X00's base in the card image (fixture): all pass" if not fails else "BASE IN THE CARD IMAGE: %d FAILED" % fails)
sys.exit(fails != 0)
