#!/usr/bin/env python3
"""Count pixels of a colour family in a screenshot, optionally inside a box.
Usage: colour.py <png> <pink|firefly|glow> [x0 y0 x1 y1]  -> prints the count"""
import sys

from PIL import Image

img = Image.open(sys.argv[1]).convert("RGB")
kind = sys.argv[2]
box = tuple(int(v) for v in sys.argv[3:7]) if len(sys.argv) >= 7 else (0, 0, img.width, img.height)
px = img.crop(box).getdata()


def pink(r, g, b):  # #FF8CC6 flakes and tinted drifts: red well above green, blue above green
    return r > 150 and r - g > 40 and b - g > 15


def firefly(r, g, b):  # #C6FF3D: green highest, blue far below
    return g > 120 and g >= r and g - b > 60


def glow(r, g, b):  # faint yellow-green light added to a dark background around a firefly
    return g > 25 and g - b > 12 and g >= r


test = {"pink": pink, "firefly": firefly, "glow": glow}[kind]
print(sum(1 for (r, g, b) in px if test(r, g, b)))
