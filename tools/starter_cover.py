#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FIRST PRESSING's cover, drawn here: a record with the needle down, as Lo-FM's mark has it, on the plum of the
night. Drawn at the FM-1's own 80 x 80 and kept three times that (tracks/covers/00-first-pressing.png)."""
import math, os
from PIL import Image

PLUM, DEEP, DISC, GROOVE, RED, CREAM, GOLD = (0x24, 0x1A, 0x3D), (0x18, 0x10, 0x2B), (0x0C, 0x0B, 0x10), (0x26, 0x24, 0x2E), (0xB8, 0x23, 0x2B), (0xF4, 0xF0, 0xE8), (0xF0, 0xC0, 0x40)
FONT = {"L": "100 100 100 100 111", "O": "111 101 101 101 111", "F": "111 100 110 100 100", "M": "10001 11011 10101 10001 10001", "I": "111 010 010 010 111",
        "R": "110 101 110 101 101", "S": "111 100 111 001 111", "T": "111 010 010 010 010", "P": "111 101 111 100 100", "E": "111 100 110 100 111",
        "N": "111 101 101 101 101", "G": "111 100 101 101 111", " ": "000 000 000 000 000", "-": "000 000 111 000 000"}


def text(im, x, y, s, c):
    for ch in s:
        for r, row in enumerate(FONT[ch].split()):
            for k, bit in enumerate(row):
                if bit == "1":
                    im.putpixel((x + k, y + r), c)
        x += len(FONT[ch].split()[0]) + 1                  # (the M is five across: at three it reads as an N or an H)


def main():
    im = Image.new("RGB", (80, 80), PLUM)
    for y in range(80):                                    # a floor of light under the record
        for x in range(80):
            if y > 58 and (x + y) % 2 == 0:
                im.putpixel((x, y), DEEP)
    cx, cy = 37.5, 41.5
    for y in range(80):
        for x in range(80):
            d = math.hypot(x - cx, y - cy)
            if d <= 27.5:
                c = DISC if int(d) % 3 else GROOVE         # the grooves
                if d <= 9.5:
                    c = RED
                if d <= 1.5:
                    c = CREAM
                if 15 < d < 26 and abs(math.atan2(y - cy, x - cx) + 0.9) < 0.16:
                    c = GROOVE if c == DISC else (0x4A, 0x46, 0x56)       # where the light catches it
                im.putpixel((x, y), c)
    for i in range(34):                                    # the arm, from its pivot down to the record
        x, y = 70 - i * 0.50, 12 + i * 0.86
        for dx in (0, 1):
            im.putpixel((int(x) + dx, int(y)), CREAM)
    for x in range(67, 74):
        for y in range(9, 15):
            im.putpixel((x, y), CREAM if (x, y) not in ((67, 9), (73, 9), (67, 14), (73, 14)) else PLUM)
    for x in range(51, 56):
        for y in range(40, 44):
            im.putpixel((x, y), GOLD)                      # the head
    text(im, 5, 5, "LO-FM", GOLD)
    # (no title on it: the FM-1 writes the record's name along the bottom of the picture, the store beside the sleeve)
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tracks", "covers", "00-first-pressing.png")
    im.resize((240, 240), Image.NEAREST).save(out)


if __name__ == "__main__":
    main()
