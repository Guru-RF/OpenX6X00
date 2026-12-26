#!/usr/bin/env python3
"""The SPL in the X6200's card image (buildroot/x6200/spl, issue #47), built from source and written into an image by
the two parts of buildroot/local-build.sh that do it for a release, run as they stand there:

- the SPL is the one of the card that started a radio which stays dark with the SPL of U-Boot 2023.01, byte for byte,
  and goes to byte 8192; every other byte of the image stays, and the X6100's image stays whole;
- the build stops, without an image to publish, when U-Boot's source cannot be had or is another file;
- put.sh leaves an image alone that is not what it expects.

    spl_test.py WORK_DIR

The first run downloads U-Boot's source and the compiler (108 MB) into $HOME/.cache/openx6x00/x6200-spl, as an image
build does. After that nothing goes to the network. The card images are random bytes, with the headers of an SPL and of
U-Boot where buildroot's U-Boot 2023.01 has them. Prints a line a case and exits 0 or 1.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import hashlib
import os
import random
import re
import shutil
import struct
import subprocess
import sys

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SPL_DIR = os.path.join(TOP, "buildroot/x6200/spl")
# Not read from build.sh: the SPL of the card of #47
KNOWN = "97343d7dd317cca5910d5c0f04283ea3b5bac1ab90ee1d39d4aa39e820e8bb68"
AT, SIZE, UBOOT_AT = 8192, 24576, 40960
SITES = ["https://sources.openwrt.org/u-boot-2017.11.tar.bz2", "https://sources.buildroot.net/u-boot-2017.11.tar.bz2"]
ON = "THE BUILD GOES ON\n"

work = os.path.join(os.path.abspath(sys.argv[1]), "spl_test")
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
fails = 0


def expect(ok, what, *more):
    global fails
    print("%s  %s" % ("pass" if ok else "FAIL", what), flush=True)
    if not ok:
        fails += 1
        for m in more:
            print("      %s" % (m,))


def write(path, data, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)
    os.chmod(path, mode)


def read(path):
    with open(path, "rb") as f:
        return f.read()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def card(spl=True, length=SIZE, uboot=True, size=4 << 20):
    img = bytearray(random.Random(47).randbytes(size))
    if spl:
        img[AT + 4:AT + 12] = b"eGON.BT0"
        img[AT + 16:AT + 20] = struct.pack("<I", length)
    if uboot:
        img[UBOOT_AT:UBOOT_AT + 4] = b"\x27\x05\x19\x56"
    return bytes(img)


# ---- the image build -------------------------------------------------------------------------------------------------

script = read(os.path.join(TOP, "buildroot/local-build.sh")).decode()
parts = list(re.finditer(r"^if \[ \$MODEL = x6200 \]; then\n(?:    .*\n)+?fi\n(?:cp .*\n)?", script, re.M))
build = [m for m in parts if "/x6200/spl/build.sh)" in m.group()]
put = [m for m in parts if "/x6200/spl/put.sh " in m.group()]
if len(build) != 1 or len(put) != 1 or "\ncp " not in put[0].group():
    sys.exit("buildroot/local-build.sh: its parts for the SPL are not where this test looks for them")
expect(build[0].end() < script.index('echo "== Configure"') and script.rindex("\nmake\n") < put[0].start(),
       "buildroot/local-build.sh: the SPL is built before the long part, and written after the last make")


def image_build(name, model, image, home, **env):
    """Those two parts, on a tree of their own: exit status, output, and the images they leave"""
    images = os.path.join(work, name, "br/build/images")
    write(images + "/sdcard.img", image)
    env = dict(os.environ, MODEL=model, GUI=TOP, BR=os.path.join(work, name, "br"), OUT="OpenX6X00-" + model, HOME=home,
               **env)
    r = subprocess.run(["bash", "-c", "set -eo pipefail\n%s%secho %s" % (build[0].group(), put[0].group(), ON)],
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return r.returncode, r.stdout, {n: read(os.path.join(images, n)) for n in os.listdir(images)}


def new_home(name, **cached):
    """A home whose cache has these files only"""
    home = os.path.join(work, name, "home")
    os.makedirs(home)
    for n, data in cached.items():
        write(os.path.join(home, ".cache/openx6x00/x6200-spl", n), data)
    return home


CACHE = os.path.join(os.environ["HOME"], ".cache/openx6x00/x6200-spl")
LOCAL = "OpenX6X00-x6200-local-sdcard.img"
OFFLINE = dict(https_proxy="http://127.0.0.1:9", HTTPS_PROXY="http://127.0.0.1:9", no_proxy="", NO_PROXY="")
whole = card()

rc, said, images = image_build("x6200", "x6200", whole, os.environ["HOME"])
img = images.get(LOCAL, b"")
spl = img[AT:AT + SIZE]
expect(rc == 0 and said.endswith(ON) and sha(spl) == KNOWN, "the X6200's image has U-Boot 2017.11's SPL, built from "
       "source: %d bytes at byte %d, sha256 %s" % (len(spl), AT, sha(spl)), said)
expect(img[:AT] == whole[:AT] and img[AT + SIZE:] == whole[AT + SIZE:], "      every other byte is as it was")
expect(images.get("sdcard.img") == img, "      and buildroot's own sdcard.img is the same image")
if fails:
    sys.exit("THE X6200 CARD IMAGE'S SPL: %d FAILED" % fails)

rc, said, images = image_build("x6100", "x6100", whole, new_home("x6100"), **OFFLINE)
expect(rc == 0 and said == ON and images == {"sdcard.img": whole, "OpenX6X00-x6100-local-sdcard.img": whole},
       "the X6100's image: not a byte changed, nothing built or downloaded", said)

rc, said, images = image_build("offline", "x6200", whole, new_home("offline"), **OFFLINE)
expect(rc != 0 and ON not in said and images == {"sdcard.img": whole} and all(u in said for u in SITES) and
       "could not be fetched" in said, "no network and nothing in the cache: the build stops and says so", said)

# A curl of the test's: it notes what it is asked for, and has an answer for some of it
curl = os.path.join(work, "bin/curl")
write(curl, b"""#!/bin/bash
url=${!#}
while [ "$1" != -o ]; do shift; done
echo "$url" >> "$ASKED"
from=$ANSWERS/$(cut -d/ -f3 <<< "$url")
[ -f "$from" ] && cp "$from" "$2" || exit 22
""", 0o755)


def with_answers(name, answers, **cached):
    d = os.path.join(work, name)
    os.makedirs(d + "/answers")
    for site, data in answers.items():
        write(os.path.join(d, "answers", site), data)
    r = image_build(name, "x6200", whole, new_home(name, **cached), ASKED=d + "/asked", ANSWERS=d + "/answers",
                    PATH="%s:%s" % (os.path.dirname(curl), os.environ["PATH"]))
    return r + (read(d + "/asked").decode().split(),)


source = read(os.path.join(CACHE, "u-boot-2017.11.tar.bz2"))
other = source[:-1] + bytes([source[-1] ^ 1])
rc, said, images, asked = with_answers("other_file", {"sources.openwrt.org": other, "sources.buildroot.net": b"<html>"},
                                       **{"u-boot-2017.11.tar.bz2": other})
expect(rc != 0 and ON not in said and images == {"sdcard.img": whole} and said.count("not the pinned file") == 2 and
       asked == SITES, "another file under the source's name, in the cache and on both sites: not used, no third "
       "site asked, and the build stops", said, asked)
gcc = {n: read(os.path.join(CACHE, n)) for n in os.listdir(CACHE) if n.startswith("armv7-eabihf--")}
rc, said, images, asked = with_answers("second_site", {"sources.buildroot.net": source}, **gcc)
expect(rc == 0 and images.get(LOCAL) == img and asked == SITES, "the first site does not answer: the second one's "
       "file, and the same image", said, asked)

# ---- put.sh on what is not an image for it ---------------------------------------------------------------------------

spl_file = os.path.join(work, "spl.bin")
write(spl_file, spl)


def put_on(image, spl_path=spl_file):
    """put.sh's exit status, its words and the image after it"""
    path = os.path.join(work, "card.img")
    write(path, image)
    r = subprocess.run(["bash", os.path.join(SPL_DIR, "put.sh"), spl_path, path], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True)
    return r.returncode, r.stdout, read(path)


rc, said, after = put_on(img)
expect(rc == 0 and after == img, "put.sh on an image that has this SPL already: the same image", said)
write(os.path.join(work, "wrong.bin"), spl[:-1] + b"\1")
for what, image, path, word in (
        ("no SPL at byte 8192", card(spl=False), spl_file, "no SPL"),
        ("a longer SPL there", card(length=SIZE + 8192), spl_file, "32768 bytes"),
        ("no U-Boot at byte 40960", card(uboot=False), spl_file, "no U-Boot"),
        ("an image cut short", whole[:UBOOT_AT], spl_file, "no U-Boot"),
        ("an empty image", b"", spl_file, "no SPL"),
        ("an SPL with one byte changed", whole, os.path.join(work, "wrong.bin"), "not the SPL")):
    rc, said, after = put_on(image, path)
    expect(rc == 1 and after == image and word in said, "put.sh, %s: it stops, and the image stays as it was" % what,
           said)

print("the X6200 card image's SPL: all pass" if not fails else "THE X6200 CARD IMAGE'S SPL: %d FAILED" % fails)
sys.exit(fails != 0)
