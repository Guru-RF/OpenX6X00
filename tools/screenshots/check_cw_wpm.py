#!/usr/bin/env python3
"""Check the decoder speed where it crosses the band plan in RF.Guru or Outdoor (#401).

Capture with host_shots.py on default host data and the default font:

  python3 tools/screenshots/cw_audio.py /tmp/wpm.raw --wpm 22
  python3 tools/screenshots/host_shots.py BUILD 'key CW;sleep 7;shot cw;key SSB;sleep 1;shot ssb' OUT \
      --theme RF.Guru --set band=7 --set band_id=7 --set spectrum_show=1 --set spectrum_height=60 \
      --set band_region=1 --set band_plan=1 --set cw_decoder=1 --set cw_tune_place=0 --rx-audio /tmp/wpm.raw
  python3 tools/screenshots/check_cw_wpm.py OUT/cw.png OUT/ssb.png

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import argparse

from PIL import Image


def luminance(rgb):
    channels = [v / 255 for v in rgb]
    r, g, b = [v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in channels]
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def check(cw, ssb):
    # At 14.100 MHz with a 60 px spectrum, the strip starts at y=212.
    # x=140 is in the same segment just beyond the label in both modes.
    strip = cw.getpixel((140, 220))
    restored = ssb.getpixel((140, 220))
    if strip == cw.getpixel((140, 206)) or restored == ssb.getpixel((140, 206)):
        raise SystemExit("FAIL: band plan missing beside the readout")

    passed = True
    for part, box in [("WPM", (16, 213, 68, 225)), ("digits", (98, 213, 124, 225))]:
        # Inside the glyph area the two most common colours are the backing and
        # solid strokes. The remaining colours come from antialiasing.
        crop = cw.crop(box)
        colors = sorted(crop.getcolors(crop.width * crop.height), reverse=True)
        if len(colors) < 2:
            raise SystemExit(f"FAIL: {part} missing over the band plan")
        low, high = sorted(luminance(rgb) for _, rgb in colors[:2])
        contrast = (high + 0.05) / (low + 0.05)
        bleed = sum(count for count, rgb in colors if rgb == strip)
        # In SSB both boxes fall on a plain stretch of the band plan.
        clear = ssb.crop(box).getcolors(1) == [(crop.width * crop.height, restored)]
        ok = contrast >= 4.5 and bleed == 0 and clear
        print(f"{'PASS' if ok else 'FAIL'} {part}: {contrast:.2f}:1 contrast, "
              f"{bleed} band-plan pixels in CW, clear in SSB={clear}")
        passed &= ok
    return passed


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("cw", help="CW screenshot with decoded 22 WPM")
    parser.add_argument("ssb", help="screenshot after pressing SSB")
    args = parser.parse_args()
    with Image.open(args.cw) as cw, Image.open(args.ssb) as ssb:
        raise SystemExit(0 if check(cw.convert("RGB"), ssb.convert("RGB")) else 1)
