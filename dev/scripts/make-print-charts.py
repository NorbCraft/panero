#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Calibration charts for Print and Photo Sheet (dev/PRINT-PLAN.md §11).

Each chart has exactly the shape of one print size, so Panero prints it
without cutting anything. Printed at that size, its marks are real
millimetres: the black line is the edge, the rulers count mm from the
top-left corner, the circle must be round and the bars have the length
written on them.

Usage: make-print-charts.py OUTPUT_FOLDER   (needs python3-pil)
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

IN = 25.4
# name, width mm, height mm (short side first), pixels per mm, tint
CHARTS = [
    ("9x13", 3.5 * IN, 5 * IN, 300 / IN, (255, 246, 222)),
    ("10x15", 4 * IN, 6 * IN, 300 / IN, (226, 240, 255)),
    ("13x18", 5 * IN, 7 * IN, 300 / IN, (232, 248, 232)),
    ("15x20", 6 * IN, 8 * IN, 300 / IN, (248, 234, 248)),
    ("3.5x4.5", 35, 45, 20, (255, 238, 230)),
    ("5x6", 50, 60, 12, (220, 246, 236)),
]
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"


def number(v):
    return ("%.1f" % v).rstrip("0").rstrip(".")


def chart(name, wmm, hmm, k, tint, folder):
    size = (round(wmm * k), round(hmm * k))
    img = Image.new("RGB", size, tint)
    d = ImageDraw.Draw(img)
    px = lambda mm: round(mm * k)
    line = lambda mm: max(1, round(mm * k))
    small = min(wmm, hmm) < 60
    text_mm = 2.2 if small else 3.2
    font = ImageFont.truetype(FONT, px(text_mm))
    tiny = ImageFont.truetype(FONT, px(text_mm * 0.7))
    bold = ImageFont.truetype(BOLD, px(text_mm * 1.3))

    # The edge: 0.5 mm black, inside the photo.
    d.rectangle([0, 0, size[0] - 1, size[1] - 1], outline="black", width=line(0.5))

    # Rulers along the top and the left edge, 0 at the corner.
    for axis, length in ((0, wmm), (1, hmm)):
        for mm in range(1, int(length + 1e-6)):
            tick = 5 if mm % 10 == 0 else 3 if mm % 5 == 0 else 1.5
            a, b = px(mm), px(tick)
            w = line(0.2)
            if axis == 0:
                d.line([(a, 0), (a, b)], fill="black", width=w)
            else:
                d.line([(0, a), (b, a)], fill="black", width=w)
            if mm % 10 == 0 and length - mm > 4:
                label = str(mm // 10)
                if axis == 0:
                    d.text((a, px(5.6)), label, font=tiny, fill="black", anchor="mt")
                else:
                    d.text((px(5.8), a), label, font=tiny, fill="black", anchor="lm")

    cx, cy = wmm / 2, hmm / 2
    # The title, under the top ruler.
    top = 9 if not small else 7.5
    d.text((px(cx), px(top)), name.replace("x", " × ") + " cm", font=bold, fill="black", anchor="mt")
    real = "%s × %s mm" % (number(wmm), number(hmm))
    if wmm > 80:
        real += "  ·  %s × %s in" % (number(wmm / IN), number(hmm / IN))
    d.text((px(cx), px(top + text_mm * 1.9)), real, font=font, fill="black", anchor="mt")

    # A circle: round when printed, not an oval.
    diam = max(10, 10 * math.floor(min(wmm, hmm) * 0.4 / 10))
    r = diam / 2
    d.ellipse([px(cx - r), px(cy - r), px(cx + r), px(cy + r)], outline="black", width=line(0.3))
    arm = min(5, r / 2)
    d.line([(px(cx - arm), px(cy)), (px(cx + arm), px(cy))], fill="black", width=line(0.2))
    d.line([(px(cx), px(cy - arm)), (px(cx), px(cy + arm))], fill="black", width=line(0.2))
    d.text((px(cx), px(cy + r + 1)), "⌀ %d mm" % diam, font=font, fill="black", anchor="mt")

    # Bars of round lengths, horizontal and vertical, with end marks.
    bar_w = 10 * math.floor((wmm - 16) / 10)
    by = cy + r + 2 + text_mm * 2.2
    x0 = cx - bar_w / 2
    end = 2
    d.line([(px(x0), px(by)), (px(x0 + bar_w), px(by))], fill="black", width=line(0.3))
    for x in (x0, x0 + bar_w):
        d.line([(px(x), px(by - end)), (px(x), px(by + end))], fill="black", width=line(0.3))
    d.text((px(cx), px(by + end + 0.8)), "%d mm" % bar_w, font=font, fill="black", anchor="mt")

    bar_h = 10 * math.floor((hmm - 2 * (top + text_mm * 3)) / 10)
    bx = wmm - (4 if small else 7)
    y0 = cy - bar_h / 2
    d.line([(px(bx), px(y0)), (px(bx), px(y0 + bar_h))], fill="black", width=line(0.3))
    for y in (y0, y0 + bar_h):
        d.line([(px(bx - end), px(y)), (px(bx + end), px(y))], fill="black", width=line(0.3))
    label = Image.new("RGBA", d.textbbox((0, 0), "%d mm" % bar_h, font=font)[2:], (0, 0, 0, 0))
    ImageDraw.Draw(label).text((0, 0), "%d mm" % bar_h, font=font, fill="black")
    label = label.rotate(90, expand=True)
    img.paste(label, (px(bx - end - 1) - label.width, px(cy) - label.height // 2), label)

    if not small:
        d.text((px(cx), px(hmm - 5)), "black line = edge · rulers in mm from the top-left corner",
               font=tiny, fill="black", anchor="mb")
    out = folder / ("chart %s.png" % name)
    img.save(out, dpi=(k * IN, k * IN))
    print("%s  %d × %d px  %s ppi" % (out, size[0], size[1], number(k * IN)))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    for c in CHARTS:
        chart(*c, folder)


if __name__ == "__main__":
    main()
