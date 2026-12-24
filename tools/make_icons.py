#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Draws metadata/icon{16,32,64}.png: a green blade over a dark round of stars. Original art.
#   tools/make_icons.py       needs Pillow
import random
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

B = 1024  # drawn large, then made small


def at(t):
    """A point on the sword's line: 0 is the end of the hilt, 1 the tip of the blade."""
    return 190 + t * 640, 850 - t * 690


def line(draw, a, b, width, fill, round_ends=True):
    draw.line([at(a), at(b)], fill=fill, width=width)
    for t in (a, b) if round_ends else ():
        x, y = at(t)
        draw.ellipse([x - width / 2, y - width / 2, x + width / 2, y + width / 2], fill=fill)


def icon(size):
    small = size <= 16
    image = Image.new("RGBA", (B, B), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle([24, 24, B - 24, B - 24], 200, fill=(13, 16, 34, 255))
    if not small:
        rng = random.Random(7)
        for _ in range(26):
            x, y, r = rng.randint(80, B - 80), rng.randint(80, B - 80), rng.choice((6, 8, 11))
            draw.ellipse([x - r, y - r, x + r, y + r], fill=(190, 200, 235, 255))
    shape = image.getchannel("A")
    for width, blur, colour in ((250, 60, (20, 170, 50, 170)), (150, 24, (50, 230, 80, 220))):
        glow = Image.new("RGBA", (B, B), colour[:3] + (0,))
        line(ImageDraw.Draw(glow), 0.36, 0.98, width, colour)
        image.alpha_composite(glow.filter(ImageFilter.GaussianBlur(blur)))
    draw = ImageDraw.Draw(image)
    line(draw, 0.34, 0.98, 100 if small else 74, (205, 255, 210, 255))
    line(draw, 0.0, 0.33, 150 if small else 116, (92, 98, 112, 255), False)
    if not small:
        line(draw, 0.0, 0.33, 60, (168, 176, 192, 255), False)
        for t in (0.03, 0.08, 0.13):
            line(draw, t, t + 0.02, 124, (38, 40, 50, 255), False)
        line(draw, 0.29, 0.34, 146, (206, 168, 74, 255), False)
    image.putalpha(ImageChops.multiply(image.getchannel("A"), shape))
    return image.resize((size, size), Image.LANCZOS)


if __name__ == "__main__":
    folder = Path(__file__).resolve().parent.parent / "metadata"
    for size in (16, 32, 64):
        icon(size).save(folder / f"icon{size}.png", optimize=True)
