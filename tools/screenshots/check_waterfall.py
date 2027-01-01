#!/usr/bin/env python3
"""Check the Waterfall switch and full-screen RTTY text on the host GUI (#302, #774).

Run host/build.sh build, then python3 tools/screenshots/check_waterfall.py build-host.
"""
# SPDX-License-Identifier: LGPL-2.1-or-later
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image


# Start with no saved wf_show. Switch off from full screen, try DFL again,
# then repeat the on/off cycle in 2D via the web configurator's local socket.
# Finally, hold APP (assigned ACTION_APP_RTTY) and use the same DFL key with the decoder panel up.
STEPS = """
shot default
long DFL
shot full
display wf_show 0
sleep 1
shot off
long DFL
shot blocked
display wf_show 1
sleep 1
shot back
display wf_3d 0
sleep 1
shot flat
display wf_show 0
sleep 1
shot blank
display wf_show 1
sleep 1
shot restored
long APP
shot rtty
long DFL
shot text
long DFL
shot panel
long DFL
key F1
shot wake
key GEN
shot closed
"""


def check(folder):
    # RF.Guru, 800 x 480. Avoid the band plan, knob labels and button borders.
    frequency = (270, 70, 530, 110)
    buttons = (5, 425, 795, 475)
    with Image.open(folder / "default.png") as original:
        dial = original.crop(frequency)
        keys = original.crop(buttons)
    for name in ("default", "full", "off", "blocked", "back", "flat", "blank", "restored"):
        with Image.open(folder / (name + ".png")) as screen:
            # The stub's noise and carrier give both renderers many colours.
            # With Waterfall off the whole area is the plain theme background.
            area = screen.crop((180, 252, 680, 390))  # RX / SDR starts at x=688
            if name in ("off", "blocked", "blank"):
                if area.getcolors(1) is None:
                    sys.exit(f"{name}: waterfall area is not empty")
                if screen.crop(frequency) != dial or screen.crop(buttons) != keys:
                    sys.exit(f"{name}: frequency or buttons changed")
            elif area.getcolors(16) is not None:
                sys.exit(f"{name}: missing waterfall")

            # Only the unfilled spectrum trace is magenta, including its antialiased edges.
            trace = screen.crop((0, 116, 800, 192))
            colors = trace.getcolors(trace.width * trace.height)
            ink = sum(n for n, (r, g, b) in colors if r > 120 and b > 120 and g < 32)
            if name == "full":
                if ink:
                    sys.exit("DFL did not open the full-screen waterfall")
            elif ink < 400:
                sys.exit(f"{name}: missing spectrum line")
    print("Waterfall default, full screen, off and back on in 3D and 2D passed")

    # The 2D waterfall moves in the gaps between buttons. Compare the page name inside F1.
    page = (8, 425, 152, 475)
    with Image.open(folder / "default.png") as screen:
        home = screen.crop(page)
    with Image.open(folder / "rtty.png") as screen:
        rtty = screen.crop(page)
        if rtty == home:
            sys.exit("APP did not open RTTY")
    with Image.open(folder / "text.png") as screen:
        # With no RX audio, the panel is empty below the file status, all the way to the bottom left.
        if screen.crop((20, 60, 630, 470)).getcolors(1) is None:
            sys.exit("DFL did not open full-screen RTTY text")
        if screen.crop((15, 5, 270, 40)).getcolors(8) is not None:
            sys.exit("missing RTTY file status")
    for name in ("panel", "wake", "closed"):
        with Image.open(folder / (name + ".png")) as screen:
            if screen.crop(page) != (home if name == "closed" else rtty):
                sys.exit(f"{name}: wrong buttons after leaving full-screen text or RTTY")
    print("RTTY full screen, DFL and F1 back to the panel, GEN to exit passed")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([sys.executable, Path(__file__).with_name("host_shots.py"), sys.argv[1],
                        ";".join(STEPS.splitlines()), tmp, "--theme", "RF.Guru", "--set", "spectrum_show=1",
                        "--set", "spectrum_line_color=16711935", "--set", "spectrum_filled=0",
                        "--set", "spectrum_peak=0", "--set", "long_app=100"], check=True, timeout=90)
        check(Path(tmp))
