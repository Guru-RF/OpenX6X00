#!/usr/bin/env python3
"""Check the filled VOL/MFK field on an unmodified host GUI. Run with BUILD_DIR OUTPUT_DIR."""
# SPDX-License-Identifier: LGPL-2.1-or-later
import argparse
from pathlib import Path
import subprocess
import sys

from PIL import Image, ImageChops


def fields(path):
    # The popup is centered. Its vertical padding is clear of text and frame.
    # A full-height strip of backing behind the active field reaches above its glyphs.
    with Image.open(path) as shot:
        text = shot.convert("RGB").crop((125, 285, 675, 338))
    background = Image.new("RGB", text.size, text.getpixel((0, 0)))
    ink = ImageChops.difference(text, background)
    bounds = ink.getbbox()
    if not bounds:
        raise ValueError(f"{path.name}: empty popup")
    row = ink.crop((0, bounds[1], ink.width, bounds[1] + 1))
    start, _, stop, _ = row.getbbox()
    if stop - start < 12 or row.crop((start, 0, stop, 1)).convert("L").getextrema()[0] == 0:
        raise ValueError(f"{path.name}: missing solid selection background")
    return ink, start, stop, bounds


def check(folder, knob):
    masks = []
    for state in ("select", "edit", "turned"):
        ink, start, stop, (left, top, right, bottom) = fields(folder / f"{knob}-{state}.png")
        if state == "select":
            if start != left or stop >= right:
                raise ValueError(f"{knob}: control name should have the filled background")
        else:
            if start <= left or stop != right:
                raise ValueError(f"{knob}: value should have the filled background")
            name = ink.crop((left, top, start, bottom))
            value = ink.crop((start, top, right, bottom))
            masks.append((name.crop(name.getbbox()), value))
    (name, value), (new_name, new_value) = masks
    if name != new_name or value == new_value:
        raise ValueError(f"{knob}: a detent should change only the value")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    steps = []
    for knob in ("VOL", "MFK"):
        steps.extend([f"key {knob}", f"shot {knob}-select", f"key {knob}", f"shot {knob}-edit",
                      f"{knob.lower()} 1", f"shot {knob}-turned"])
    for theme in ("RF.Guru", "Outdoor", "1bit"):
        folder = args.output / theme
        subprocess.run([sys.executable, Path(__file__).with_name("host_shots.py"), args.build,
                        ";".join(steps), folder, "--theme", theme, "--set", "knob_info=0",
                        "--set", "knob_press_next=0", "--set", "encoder_bind=V__________M"], check=True,
                       timeout=90)
        for knob in ("VOL", "MFK"):
            check(folder, knob)
            print(f"{theme} {knob} passed")


if __name__ == "__main__":
    main()
