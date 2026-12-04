#!/usr/bin/env python3
"""Check the VOL and MFK lines in both black themes on the stub GUI (#415).

Run python3 tools/screenshots/check_knob_marks.py build-host after a host build.
Uses host_shots.py's private data directory, simulated front keys and screen dumps.

Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
SPDX-License-Identifier: LGPL-2.1-or-later
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image


# VOL starts on Volume with RF gain also listed. MFK starts on Zoom alone.
# Hold Squelch through none -> VOL -> MFK -> none, selecting it with each knob.
# On MFK 1:4, pressing RIT selects an unlisted control and deselects Zoom.
STEPS = """
shot volume
key F3
shot squelch
key F2
long F3
shot added
long F3
shot moved
key MFK
shot both
key MFK
shot left
long F3
shot removed
key F1
key F1
shot zoom
key F2
shot rit
key F4
shot zoom_again
"""


def check(theme, shots):
    def mark(shot, key):
        # Centre of the 3-pixel line above an F key on the 800x480 deck layout.
        with Image.open(shots / (shot + ".png")) as im:
            return im.getpixel((160 * key - 80, 429))

    errors = []
    vol_plain, vol_listed, vol_active = mark("volume", 3), mark("added", 3), mark("volume", 2)
    mfk_plain, mfk_listed, mfk_active = mark("zoom", 2), mark("moved", 3), mark("both", 3)
    for knob, colors in (("VOL", (vol_plain, vol_listed, vol_active)),
                         ("MFK", (mfk_plain, mfk_listed, mfk_active))):
        print(f"{theme} {knob} unassigned/listed/active: {colors}")
        for r, g, b in colors:
            if (r - b if knob == "VOL" else b - r) < 30:
                errors.append(f"{knob} hue at {(r, g, b)}")
        # Both hues have a strong green component. Check a visible brightness step
        # in the composited pixels on the gradient as well as on pure black.
        for dim, bright in zip(colors, colors[1:]):
            if bright[1] - dim[1] < 30:
                errors.append(f"{knob} brightness step {dim} -> {bright}")

    # Check that the selected control, its former slot and the other encoder
    # show the right state after each transition, including active without a bind.
    for shot, key, expected in (
        ("squelch", 2, vol_listed), ("squelch", 3, vol_active), ("volume", 4, vol_listed),
        ("both", 2, vol_active), ("left", 3, mfk_listed), ("removed", 3, vol_plain),
        ("zoom", 4, mfk_active), ("rit", 2, mfk_active), ("rit", 4, mfk_listed),
        ("zoom_again", 2, mfk_plain), ("zoom_again", 4, mfk_active),
    ):
        actual = mark(shot, key)
        if actual != expected:
            errors.append(f"{shot} F{key}: got {actual}, expected {expected}")
    for error in errors:
        print(f"FAIL {theme}: {error}")
    return not errors


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    passed = True
    for theme in ("Total Black", "Black Metal"):
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run([sys.executable, Path(__file__).with_name("host_shots.py"), sys.argv[1],
                            ";".join(STEPS.splitlines()), tmp, "--theme", theme,
                            "--set", "encoder_bind=V_V________M", "--set", "knob_press_next=1"], check=True)
            if not check(theme, Path(tmp)):
                passed = False
    sys.exit(0 if passed else 1)
