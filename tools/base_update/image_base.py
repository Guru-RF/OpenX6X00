#!/usr/bin/env python3
"""OpenX6X00's own base in the X6200's card image: the newest x6200_bb_fw line of
rootfs/usr/share/x6100/base_releases.txt, that release's .xgf from Guru-RF/X6200-Baseband on GitHub, checked against
the line's size and SHA-256. buildroot/local-build.sh runs it; no base file is in this repository.

    image_base.py [--cache DIR] OVERLAY

OVERLAY is the image's root overlay. The file goes to its usr/share/x6100/base, alone: what an earlier build left there
goes. On the radio Settings > Info > Base firmware copies it to /mnt/base_update (src/dialog_base_update.c), which is
where that screen writes a base from. DIR keeps the file for the next build, which checks it again. Exit 1 without the
file, with another sum, or when the overlay has any other x6200_bb_fw file: the image build stops there.

The fetcher is the radio's own (rootfs/usr/sbin/x6x00-base-fetch). A new release of the base is published on GitHub
before the list gets its line: this asks for the file by that line only.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import argparse
import hashlib
import importlib.machinery
import importlib.util
import os
import shutil
import sys
import time

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LIST = os.path.join(TOP, "rootfs/usr/share/x6100/base_releases.txt")
IN_IMAGE = "usr/share/x6100/base"                   # IMAGE_DIR of src/dialog_base_update.c

sys.dont_write_bytecode = True                      # no __pycache__ in rootfs/, which goes into the image
loader = importlib.machinery.SourceFileLoader("x6x00_base_fetch", os.path.join(TOP, "rootfs/usr/sbin/x6x00-base-fetch"))
fetch = importlib.util.module_from_spec(importlib.util.spec_from_loader("x6x00_base_fetch", loader))
loader.exec_module(fetch)


def newest():
    """The list's line of OpenX6X00's own newest release"""
    rels = fetch.read_list(LIST)
    for r in rels:
        if fetch.is_ours(r) and r["version"] == fetch.ours_latest(rels):
            return r
    raise RuntimeError("no x6200_bb_fw line in %s" % LIST)


def right(r, data):
    return len(data) == r["xgf_size"] and hashlib.sha256(data).hexdigest() == r["xgf_sha256"]


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".part", "wb") as f:
        f.write(data)
    os.chmod(path + ".part", 0o644)
    os.replace(path + ".part", path)


def base_file(r, cache):
    """r's .xgf: the cache's when it is right, else GitHub's. The network gets three tries, a wrong sum one"""
    kept = os.path.join(cache, r["xgf"]) if cache else None
    if kept and os.path.exists(kept):
        with open(kept, "rb") as f:
            data = f.read()
        if right(r, data):
            return data, kept
    for wait in (2, 5, None):
        try:
            data = fetch.fetch_ours(r, r["xgf_sha256"], "the list")
            break
        except OSError as e:
            if wait is None:
                raise
            fetch.say("%s: %s; again in %d s" % (r["xgf"], e, wait))
            time.sleep(wait)
    if kept:
        write(kept, data)
    return data, fetch.OURS_FILE % (r["version"], r["xgf"])


def place(overlay, cache):
    if not os.path.isdir(overlay):
        raise RuntimeError("no overlay %s" % overlay)
    folder = os.path.join(overlay, IN_IMAGE)
    shutil.rmtree(folder, ignore_errors=True)
    r = newest()
    data, source = base_file(r, cache)
    path = os.path.join(folder, r["xgf"])
    write(path, data)
    with open(path, "rb") as f:
        if not right(r, f.read()):
            raise RuntimeError("%s is not what was written" % path)
    others = [os.path.join(d, n) for d, _, names in os.walk(overlay) for n in names
              if n.lower().startswith(fetch.OURS) and os.path.join(d, n) != path]
    if others:
        raise RuntimeError("another base file in the image: %s" % ", ".join(others))
    fetch.say("/%s/%s: OpenX6X00's own base %s, %d bytes, sha256 %s, from %s" %
              (IN_IMAGE, r["xgf"], r["version"], len(data), r["xgf_sha256"], source))


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--cache", metavar="DIR")
    ap.add_argument("overlay", metavar="OVERLAY")
    a = ap.parse_args(argv)
    try:
        place(a.overlay, a.cache)
    except Exception as e:
        shutil.rmtree(os.path.join(a.overlay, IN_IMAGE), ignore_errors=True)
        fetch.say("OpenX6X00's own base is NOT in the image: %s" % e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
