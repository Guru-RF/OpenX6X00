"""The glyphs of the versions on the boot logo (bootanim/boot_ver.c), from the fonts of its other lines: a version in
Inter Bold 17px, every printable ASCII character, as a base's version is the base's own text; and the words that never
change, each drawn whole: the two labels in Inter Medium 13px, "not known" in Inter Medium 17px.
Usage: python3 -I tools/logo/mkverfont.py assets/fonts bootanim/verfont.h

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

fontdir, out = sys.argv[1], sys.argv[2]
CHARS = "".join(chr(c) for c in range(0x20, 0x7f))
WORDS = (("ver_software", "SOFTWARE", "Inter-Medium.ttf", 13, 2),       # name, text, font, size, letter spacing
         ("ver_baseband", "BASEBAND", "Inter-Medium.ttf", 13, 2),
         ("ver_unknown", "not known", "Inter-Medium.ttf", 17, 1))
HEX = ".123456789abcdef"   # 16 levels, "." none, as mkcallfont.py's
BASE = 40                  # the baseline's row while drawing


def font(name, size):
    return ImageFont.truetype(os.path.join(fontdir, name), size)


def draw(text, f, spacing):
    """text on its own image, an empty column on each side: (image, width)"""
    w = round(sum(f.getlength(c) for c in text) + spacing * (len(text) - 1)) + 2
    im = Image.new("L", (w, 2 * BASE), 0)
    x = 1.0
    for c in text:
        ImageDraw.Draw(im).text((x, BASE), c, font=f, fill=255, anchor="ls")
        x += f.getlength(c) + spacing
    return im, w


def pixels(im, w, top, bottom):
    px = "".join(HEX[(im.getpixel((x, y)) * 15 + 127) // 255] for y in range(top, bottom) for x in range(w))
    return "\n    ".join('"%s"' % px[i:i + 110] for i in range(0, len(px), 110))


glyphs = [(c,) + draw(c, font("Inter-Bold.ttf", 17), 0) for c in CHARS]
boxes = [im.getbbox() for _, im, _ in glyphs if im.getbbox()]
top, bottom = min(b[1] for b in boxes), max(b[3] for b in boxes)
with open(out, "w") as f:
    f.write("/* Made by tools/logo/mkverfont.py from Inter Bold and Medium: do not edit. The versions on the boot "
            "logo\n"
            " * (boot_ver.c): row after row of a glyph's or a word's width, a pixel's ink '.' none, '1' to 'f' up to\n"
            " * full. up: the rows above the baseline */\n"
            "typedef struct {\n    uint8_t     w, h, up;\n    const char *px;\n} ver_ink_t;\n\n")
    f.write("static const ver_ink_t verfont[] = {     /* from ' ' to '~' */\n")
    for c, im, w in glyphs:
        f.write("    {%d, %d, %d,     /* %s */\n    %s},\n"
                % (w, bottom - top, BASE - top, c, pixels(im, w, top, bottom)))
    f.write("};\n")
    for name, text, ttf, size, spacing in WORDS:
        im, w = draw(text, font(ttf, size), spacing)
        _, t, _, b = im.getbbox()
        f.write("static const ver_ink_t %s = {%d, %d, %d,     /* %s */\n    %s};\n"
                % (name, w, b - t, BASE - t, text, pixels(im, w, t, b)))
        print(name, w, "x", b - t, "up", BASE - t)
print(len(glyphs), "glyphs,", bottom - top, "rows,", BASE - top, "above the baseline ->", out)
