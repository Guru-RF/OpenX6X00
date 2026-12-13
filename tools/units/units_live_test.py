#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Host test of Units changed while an app is open (#442, #397): the PC build's GUI, headless in host_shots' sandbox
(no network), and Units set on the GUI's own socket as the web server does (units_live_sock.py). For WSPR, Field Ops
(its NOTA list with the map, the second row chosen) and Flights:
  - "km": the app opened with Units Per app; "mi": opened with Units US (the look to match);
  - "live": opened with Units Per app (c0), Units set to US over the socket (c1), then to Metric (c2).
The part of the screen with the distances and their labels must be the same in c0 and "km", in c1 and "mi", in c2
and "km": the labels and the numbers change together, both ways, and the row chosen stays chosen. All data is made
here (reference list, grey map tiles, callsign N0CALL, locator JO20ep). WSPR has no decodes on a PC: its header is
looked at here, its cells by wspr_dist_test.c.

  python3 units_live_test.py <build dir> <out dir> [app ...]        (run from the repository's folder)
Prints one line a check and LIVE OK, or exits 1."""
import math, os, re, shutil, subprocess, sys
from PIL import Image, ImageChops, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SHOTS = os.path.join(HERE, "..", "screenshots", "host_shots.py")
SET = ["--set", "callsign=N0CALL", "--set", "qth=JO20ep"]
# app: the keys that open it, what to look at (left, top, right, bottom)
APPS = {
    "wspr": ("sleep 4; key APP; sleep 1; key MFK; sleep 1.5; mfk 7; sleep 0.5; key MFK; sleep 3", None),
    "field": ("sleep 4; key APP; sleep 1; mfk 2; sleep 0.5; key MFK; sleep 3; mfk 1; sleep 0.5; key MFK; sleep 2.5; "
              "mfk 1; sleep 1", None),
    "flights": ("sleep 4; key APP; sleep 1; mfk 20; sleep 0.5; key MFK; sleep 5", None),
}
# Left out: the clocks, the S-meter, WSPR's cycle counter, Field Ops' scrolling hint line and the knob's popup over it
ROI = {"wspr": [(10, 172, 790, 380)],                           # the table: its header and rows
       "field": [(0, 52, 800, 380)],                            # the map with its scale, the reference, the list
       "flights": [(0, 122, 800, 400), (0, 420, 160, 480)]}     # range, rings and list; the Range button


def field_data(out):
    """A reference list and grey map tiles around JO20ep"""
    refs = [("P", "ON-9001", "Synthetic Park A", 50.8600, 4.3650), ("P", "ON-9002", "Synthetic Park B", 50.8950, 4.4200),
            ("P", "ON-9003", "Synthetic Park C", 50.9500, 4.5500), ("P", "ON-9004", "Synthetic Park D", 51.3000, 5.2000),
            ("S", "ON/ON-901", "Synthetic Summit", 50.9000, 4.4000)]
    os.makedirs(out + "/field/tiles", exist_ok=True)
    with open(out + "/field/refs.tsv", "w") as f:
        for r in refs:
            f.write("%s\t%s\t%s\t%.4f\t%.4f\n" % r)
    open(out + "/field/tiles/credit.txt", "w").write("synthetic\n")
    for z, span in ((13, 4), (15, 6), (17, 8)):
        for la, lo in ((50.85, 4.35), (50.86, 4.365), (50.895, 4.42)):
            n = 1 << z
            cx, cy = int((lo + 180) / 360 * n), int((1 - math.asinh(math.tan(math.radians(la))) / math.pi) / 2 * n)
            for x in range(cx - span, cx + span + 1):
                for y in range(cy - span, cy + span + 1):
                    p = "%s/field/tiles/%d/%d/%d.jpg" % (out, z, x, y)
                    if os.path.exists(p):
                        continue
                    os.makedirs(os.path.dirname(p), exist_ok=True)
                    im = Image.new("RGB", (256, 256), (70, 90, 70))
                    ImageDraw.Draw(im).rectangle((0, 0, 255, 255), outline=(120, 140, 120))
                    im.save(p, "JPEG", quality=70)


def run(build, out, name, script, extra):
    d = os.path.join(out, name)
    r = subprocess.run([sys.executable, SHOTS, build, script, d] + SET + extra, capture_output=True, text=True,
                       timeout=240)
    open(d + ".log", "w").write(r.stdout + r.stderr)
    if r.returncode:
        print("FAIL %s: host_shots rc=%d (%s.log)" % (name, r.returncode, d))
    m = re.search(r"run folder: (\S+)", r.stdout + r.stderr)     # --keep: what the socket answered, then gone
    if m and "--keep" in extra:
        try:
            shutil.copy(m.group(1) + "/tmp/sock.log", d + "/sock.log")
        except OSError:
            pass
        shutil.rmtree(m.group(1), ignore_errors=True)
    return d


def same(a, b, rois):
    """None when a and b are the same in every part looked at, else where they first differ"""
    a, b = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
    for roi in rois:
        box = ImageChops.difference(a.crop(roi), b.crop(roi)).getbbox()
        if box:
            return (box[0] + roi[0], box[1] + roi[1], box[2] + roi[0], box[3] + roi[1])
    return None


def main():
    build, out, apps = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:] or list(APPS)
    failed = 0
    data = os.path.join(out, "data")
    field_data(data)
    for app in apps:
        keys, roi = APPS[app][0], ROI[app]
        extra = ["--data", data] if app == "field" else []
        km = run(build, out, app + "-km", keys + "; shot c0", extra)
        mi = run(build, out, app + "-mi", keys + "; shot c0", extra + ["--set", "units=2"])
        live = run(build, out, app + "-live", keys + "; shot c0; sleep 5; shot c1; sleep 5; shot c2; sleep 1",
                   extra + ["--keep", "--serve", "python3 %s/units_live_sock.py" % HERE])
        try:
            answers = open(live + "/sock.log").read().split("\n")[:-1]
        except OSError:
            answers = []
        ok = len(answers) == 2 and not re.search("nvalid|rror|usy", " ".join(answers))
        failed += not ok
        print("%s %s: the GUI took Units 2 then 1 over its socket  %s" % ("ok  " if ok else "FAIL", app, answers))
        checks = (("opened in km as the look to match", live + "/c0.png", km + "/c0.png", True),
                  ("km and mi looks differ (the test sees the units)", km + "/c0.png", mi + "/c0.png", False),
                  ("Units to US while open: as opened in US", live + "/c1.png", mi + "/c0.png", True),
                  ("Units to Metric while open: as opened in km", live + "/c2.png", km + "/c0.png", True))
        for what, a, b, want_same in checks:
            try:
                box = same(a, b, roi)
            except OSError as e:
                box = "no shot: %s" % e
                want_same = True
            ok = (box is None) == want_same
            failed += not ok
            print("%s %s: %s%s" % ("ok  " if ok else "FAIL", app, what, "" if ok else "  (differs in %s)" % (box,)))
    print("LIVE OK" if not failed else "%d failed" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
