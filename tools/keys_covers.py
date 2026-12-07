#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The covers of the KEY OF KEYS records, drawn here: one small night or evening for each piece. Drawn at the FM-1's
own 80 x 80, sixteen colours or fewer, and kept three times that (tracks/covers/NN-NAME.png). Nothing that matters
is in the bottom tenth (the FM-1 writes the record's name there) and no title is on any of them.
Usage: python3 tools/keys_covers.py [sheet.png]"""
import math, os, random, sys
from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tracks", "covers")


def bands(d, cols, y0=0, y1=80, x0=0, x1=80):
    """A sky in flat bands, each edge broken into a row of every other pixel."""
    n = len(cols)
    for i, c in enumerate(cols):
        a, b = y0 + (y1 - y0) * i // n, y0 + (y1 - y0) * (i + 1) // n
        d.rectangle([x0, a, x1 - 1, b - 1], fill=c)
        if i:
            for x in range(x0, x1):
                if (x + a) % 2 == 0:
                    d.point((x, a), fill=cols[i - 1])


def stars(d, rng, n, col, y1=40, dim=None):
    for _ in range(n):
        d.point((rng.randrange(80), rng.randrange(2, y1)), fill=dim if dim and rng.random() < 0.5 else col)


def disc(d, cx, cy, r, col):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=col)


def keys(d, x0, y0, w, h, n, white, black, line):
    """A run of piano keys: n white ones, the black ones in their twos and threes."""
    kw = w / n
    d.rectangle([x0, y0, x0 + w - 1, y0 + h - 1], fill=white)
    for i in range(1, n):
        x = int(x0 + i * kw)
        d.line([x, y0, x, y0 + h - 1], fill=line)
        if i % 7 not in (3, 0):
            d.rectangle([x - 1, y0, x + 1, y0 + h * 3 // 5], fill=black)


def clair():
    """Clair de Lune: the moon over still water, its light lying on the water as a run of keys."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im); rng = random.Random(40)
    sky = [(0x0E, 0x12, 0x2E), (0x14, 0x1B, 0x40), (0x1C, 0x27, 0x55), (0x27, 0x36, 0x6A)]
    bands(d, sky, 0, 44)
    stars(d, rng, 26, (0xE8, 0xE4, 0xD0), 40, (0x6C, 0x78, 0xA8))
    disc(d, 52, 19, 9, (0xF6, 0xEE, 0xC8)); disc(d, 49, 16, 2, (0xDD, 0xD2, 0xA4)); disc(d, 56, 22, 1, (0xDD, 0xD2, 0xA4))
    d.polygon([(0, 44), (0, 39), (10, 35), (22, 38), (30, 41), (40, 44)], fill=(0x0A, 0x0D, 0x22))        # the far shore
    d.polygon([(58, 44), (66, 40), (74, 37), (80, 39), (80, 44)], fill=(0x0A, 0x0D, 0x22))
    bands(d, [(0x16, 0x20, 0x4A), (0x11, 0x18, 0x3A), (0x0C, 0x11, 0x2B)], 44, 80)
    for i, y in enumerate(range(46, 72, 3)):               # the moon's road: keys, wider as they come nearer
        w = 5 + i * 2
        d.rectangle([52 - w, y, 52 + w, y + 1], fill=(0xF6, 0xEE, 0xC8) if i % 2 == 0 else (0xB9, 0xB8, 0xC4))
        if i % 3 != 2:
            d.rectangle([52 - 1, y, 52 + 1, y + 1], fill=(0x0C, 0x11, 0x2B))
    for _ in range(18):                                    # ripples
        x, y = rng.randrange(80), rng.randrange(47, 72)
        d.line([x, y, x + rng.randrange(2, 5), y], fill=(0x27, 0x36, 0x6A))
    return im


def gymnopedie():
    """Gymnopedie No. 1: Paris roofs at dusk, one lit window, and a man with an umbrella under a lamp."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im)
    bands(d, [(0x3A, 0x2F, 0x5A), (0x6B, 0x45, 0x70), (0xA8, 0x5E, 0x78), (0xE0, 0x8A, 0x70), (0xF2, 0xB8, 0x80)], 0, 52)
    dark, mid = (0x1E, 0x18, 0x30), (0x2E, 0x26, 0x48)
    for x0, w, h in ((0, 14, 26), (14, 12, 34), (26, 16, 22), (42, 10, 30), (52, 15, 38), (67, 13, 24)):       # the roofs
        d.rectangle([x0, 60 - h, x0 + w - 1, 60], fill=mid if (x0 // 3) % 2 else dark)
        d.polygon([(x0, 60 - h), (x0 + w // 2, 60 - h - 5), (x0 + w - 1, 60 - h)], fill=dark)
        d.rectangle([x0 + w // 2 + 2, 60 - h - 8, x0 + w // 2 + 3, 60 - h - 2], fill=dark)                     # a chimney
    d.rectangle([57, 30, 59, 34], fill=(0xF6, 0xD8, 0x70))                                                     # the window
    d.rectangle([0, 60, 79, 79], fill=(0x24, 0x1D, 0x3A))
    for x in range(0, 80, 2):
        d.point((x, 60), fill=(0x3A, 0x2F, 0x5A))
    d.line([20, 40, 20, 64], fill=(0x0E, 0x0B, 0x1A)); d.line([20, 40, 23, 40], fill=(0x0E, 0x0B, 0x1A))       # the lamp
    disc(d, 24, 42, 1, (0xF6, 0xD8, 0x70))
    for i in range(8):                                                                                         # its light
        d.line([24 - i, 46 + i * 2, 24 + i, 46 + i * 2], fill=(0x4A, 0x3A, 0x5E))
    d.pieslice([30, 50, 44, 62], 180, 360, fill=(0x0E, 0x0B, 0x1A))                                            # the umbrella
    d.line([37, 56, 37, 66], fill=(0x0E, 0x0B, 0x1A))
    d.rectangle([35, 58, 38, 68], fill=(0x0E, 0x0B, 0x1A)); d.rectangle([36, 56, 37, 57], fill=(0xE0, 0x8A, 0x70))
    d.line([35, 69, 35, 71], fill=(0x0E, 0x0B, 0x1A)); d.line([38, 69, 38, 71], fill=(0x0E, 0x0B, 0x1A))
    return im


def gnossienne():
    """Gnossienne No. 1: a labyrinth, as at Knossos, in baked clay under a hot sky."""
    im = Image.new("RGB", (80, 80), (0x2A, 0x16, 0x12)); d = ImageDraw.Draw(im)
    clay, wall, sun = (0xC8, 0x6A, 0x3C), (0x5A, 0x24, 0x18), (0xF4, 0xC8, 0x6A)
    d.rectangle([4, 4, 75, 70], fill=clay)
    for i, m in enumerate(range(8, 38, 5)):                # the walls: squares within squares, a gap in each, turning
        d.rectangle([m, m - 2, 79 - m, 76 - m], outline=wall)
        d.rectangle([m + 1, m - 1, 78 - m, 75 - m], outline=wall)
        gx, gy = [(40, m - 2), (79 - m, 37), (40, 76 - m), (m, 37)][i % 4]
        d.rectangle([gx - 2, gy - 2, gx + 3, gy + 3], fill=clay)
    disc(d, 39, 37, 3, sun); d.point((39, 37), fill=wall)
    for x in range(4, 76, 4):                              # a key pattern round the edge
        d.rectangle([x, 4, x + 1, 5], fill=wall); d.rectangle([x, 69, x + 1, 70], fill=wall)
    return im


def waltz():
    """Waltz in C sharp minor: a ballroom floor, a chandelier, and two who are dancing."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im)
    bands(d, [(0x2A, 0x10, 0x24), (0x3C, 0x16, 0x30), (0x52, 0x1E, 0x3C)], 0, 46)
    gold, lit = (0xE8, 0xB8, 0x50), (0xFF, 0xF0, 0xB0)
    for x in (8, 71):                                      # curtains
        d.rectangle([x - 8, 0, x, 46], fill=(0x7A, 0x1C, 0x30))
        for y in range(0, 46, 2):
            d.point((x - 4, y), fill=(0x52, 0x1E, 0x3C))
    d.line([40, 0, 40, 8], fill=gold)                      # the chandelier
    d.polygon([(30, 14), (50, 14), (44, 9), (36, 9)], fill=gold)
    for x in range(30, 51, 4):
        d.line([x, 14, x, 17], fill=gold); d.point((x, 18), fill=lit); d.point((x, 12), fill=lit)
    for r in range(46, 80):                                # the floor: a board of squares, going away
        t = (r - 46) / 34.0
        size = 3 + t * 9
        for x in range(80):
            k = int((x - 40) / size + 40) + int(math.log(1 + t * 6) * 3)
            d.point((x, r), fill=(0xE8, 0xDC, 0xC8) if k % 2 else (0x1A, 0x10, 0x18))
    ink = (0x0C, 0x08, 0x10)
    d.polygon([(32, 62), (30, 44), (34, 40), (38, 44), (37, 62)], fill=ink); disc(d, 34, 37, 2, ink)           # him
    d.polygon([(40, 62), (43, 46), (45, 40), (49, 46), (54, 62)], fill=(0xD8, 0x4A, 0x60)); disc(d, 46, 37, 2, ink)   # her
    d.line([37, 44, 44, 42], fill=ink); d.line([36, 46, 43, 46], fill=ink)
    d.point((46, 35), fill=gold)
    return im


def flaxen():
    """The Girl with the Flaxen Hair: a girl in a field of flax, her hair on the wind."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im); rng = random.Random(44)
    bands(d, [(0x8C, 0xC4, 0xE0), (0xA8, 0xD4, 0xE4), (0xC8, 0xE4, 0xE4), (0xEE, 0xEE, 0xD8)], 0, 44)
    for cx, cy, w in ((14, 10, 9), (60, 16, 12), (36, 6, 6)):                                                  # clouds
        d.ellipse([cx - w, cy - 3, cx + w, cy + 3], fill=(0xFA, 0xFA, 0xF0))
    d.polygon([(0, 44), (0, 38), (20, 34), (44, 39), (62, 35), (80, 38), (80, 44)], fill=(0x6A, 0xA0, 0x78))   # far hills
    bands(d, [(0x8A, 0xB8, 0x60), (0x7A, 0xA8, 0x54), (0x62, 0x94, 0x4C)], 44, 80)
    for _ in range(60):                                    # flax in flower
        x, y = rng.randrange(80), rng.randrange(46, 72)
        d.point((x, y), fill=(0x6C, 0x8C, 0xE0)); d.point((x, y + 1), fill=(0x4A, 0x7A, 0x40))
    hair, hair2, skin, dress = (0xF2, 0xD0, 0x60), (0xD8, 0xAC, 0x40), (0xF4, 0xC8, 0xA0), (0xF8, 0xF4, 0xEC)
    d.polygon([(28, 70), (31, 50), (36, 46), (41, 50), (44, 70)], fill=dress)                                  # her dress
    disc(d, 36, 40, 4, skin)
    d.pieslice([31, 34, 41, 44], 150, 20, fill=hair)       # her hair, and the wind taking it
    for i, (dy, ln) in enumerate(((0, 22), (2, 26), (4, 20), (6, 24), (8, 17))):
        y = 38 + dy
        for k in range(ln):
            x = 40 + k
            yy = y + int(2.2 * math.sin(k * 0.45 + i))
            d.point((x, yy), fill=hair if (k + i) % 3 else hair2)
            d.point((x, yy + 1), fill=hair2 if (k + i) % 3 else hair)
    d.point((34, 40), fill=(0x4A, 0x3A, 0x30))
    return im


def moonlight():
    """The Moonlight Sonata: a piano in a dark room, and the moon in the window, on the lake."""
    im = Image.new("RGB", (80, 80), (0x0C, 0x0C, 0x16)); d = ImageDraw.Draw(im); rng = random.Random(45)
    d.rectangle([12, 6, 52, 46], fill=(0x18, 0x24, 0x48))                                                      # the window
    bands(d, [(0x10, 0x18, 0x38), (0x18, 0x24, 0x48), (0x22, 0x32, 0x5C)], 6, 32, 12, 53)
    for _ in range(10):
        d.point((rng.randrange(13, 52), rng.randrange(7, 26)), fill=(0xC8, 0xD0, 0xE8))
    disc(d, 40, 16, 6, (0xF0, 0xF0, 0xE0)); disc(d, 43, 14, 5, (0x10, 0x18, 0x38))                             # a crescent
    d.polygon([(12, 32), (22, 27), (30, 31), (40, 28), (52, 32)], fill=(0x0A, 0x10, 0x26))
    d.rectangle([12, 32, 52, 46], fill=(0x14, 0x20, 0x44))                                                     # the lake
    for y in range(34, 46, 2):
        d.line([37 - (y - 32) // 3, y, 40 + (y - 32) // 3, y], fill=(0xC8, 0xD0, 0xE8))
    frame = (0x3A, 0x30, 0x40)
    d.rectangle([11, 5, 53, 47], outline=frame); d.line([32, 5, 32, 47], fill=frame); d.line([11, 26, 53, 26], fill=frame)
    for i in range(14):                                    # the moon's light on the floor
        d.line([34 + i, 58 + i // 2, 62 + i, 58 + i // 2], fill=(0x1C, 0x1E, 0x34))
    ink, edge = (0x04, 0x04, 0x08), (0x5A, 0x5C, 0x78)
    d.polygon([(38, 48), (70, 44), (78, 50), (78, 56), (38, 56)], fill=ink)                                    # the piano
    d.line([38, 48, 70, 44], fill=edge); d.line([70, 44, 78, 50], fill=edge)
    d.polygon([(44, 47), (72, 30), (74, 32), (70, 44)], fill=ink); d.line([44, 47, 72, 30], fill=edge)         # its lid
    keys(d, 30, 56, 20, 4, 10, (0xE8, 0xE8, 0xE0), ink, (0x8A, 0x8A, 0x90))
    d.rectangle([30, 60, 78, 61], fill=ink)
    for x in (33, 60, 75):
        d.rectangle([x, 62, x + 1, 70], fill=ink)
    d.rectangle([20, 62, 28, 63], fill=ink); d.line([21, 64, 21, 70], fill=ink); d.line([27, 64, 27, 70], fill=ink)   # the stool
    return im


def elise():
    """Fur Elise: a music box with its key, a dancer turning on the lid."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im)
    bands(d, [(0xF6, 0xD4, 0xD8), (0xF2, 0xC4, 0xCC), (0xEC, 0xB0, 0xBE)], 0, 54)
    for x in range(4, 80, 12):                             # wallpaper
        for y in range(4, 52, 10):
            d.point((x + (y // 10 % 2) * 6, y), fill=(0xD8, 0x8C, 0xA0))
    d.rectangle([0, 54, 79, 79], fill=(0x8A, 0x5A, 0x48)); d.line([0, 54, 79, 54], fill=(0x6A, 0x40, 0x34))    # the table
    box, box2, gold = (0x3E, 0x8A, 0x8A), (0x2C, 0x6A, 0x70), (0xF0, 0xC4, 0x50)
    d.rectangle([22, 46, 58, 64], fill=box); d.rectangle([22, 60, 58, 64], fill=box2)
    d.rectangle([22, 46, 58, 47], fill=gold); d.rectangle([38, 53, 42, 57], fill=gold); d.point((40, 55), fill=box2)
    d.polygon([(22, 46), (26, 22), (62, 22), (58, 46)], fill=box2)                                             # the lid, open
    d.polygon([(26, 44), (29, 25), (59, 25), (56, 44)], fill=(0xC8, 0xE4, 0xE0))                               # its mirror
    d.line([32, 40, 44, 27], fill=(0xF4, 0xFA, 0xF8))
    skin, tutu = (0xF8, 0xD8, 0xC0), (0xFF, 0xFF, 0xFF)
    d.line([40, 38, 40, 46], fill=skin)                                                                        # the dancer
    d.polygon([(34, 38), (46, 38), (43, 36), (37, 36)], fill=tutu)
    d.rectangle([39, 31, 41, 36], fill=(0xE0, 0x60, 0x80)); disc(d, 40, 29, 1, skin)
    d.line([36, 28, 39, 32], fill=skin); d.line([44, 28, 41, 32], fill=skin); d.point((40, 27), fill=(0x5A, 0x38, 0x28))
    d.line([58, 55, 64, 55], fill=gold)                                                                        # the key
    d.ellipse([64, 51, 68, 55], outline=gold); d.ellipse([64, 55, 68, 59], outline=gold)
    for x, y in ((12, 30), (68, 20), (16, 14)):            # two or three notes let go
        d.rectangle([x, y, x + 1, y + 1], fill=(0xB0, 0x4A, 0x6A)); d.line([x + 2, y - 4, x + 2, y], fill=(0xB0, 0x4A, 0x6A))
    return im


def prelude():
    """Prelude in E minor: rain on the glass, a street lamp beyond it, and a candle on the sill."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im); rng = random.Random(47)
    bands(d, [(0x1E, 0x2A, 0x34), (0x26, 0x36, 0x42), (0x30, 0x44, 0x50), (0x3A, 0x50, 0x5C)], 0, 62)
    for x0, w, h in ((4, 18, 30), (26, 14, 22), (58, 20, 34)):                                                 # the houses over the way
        d.rectangle([x0, 62 - h, x0 + w, 62], fill=(0x16, 0x20, 0x2A))
    for x, y in ((9, 40), (15, 48), (64, 36), (71, 46)):
        d.rectangle([x, y, x + 2, y + 3], fill=(0xF4, 0xDC, 0x90))
    d.line([46, 30, 46, 62], fill=(0x2A, 0x1C, 0x16)); disc(d, 46, 28, 2, (0xF4, 0xDC, 0x90))                  # the lamp, and its halo
    for r, c in ((5, (0x5A, 0x74, 0x80)), (4, (0x8A, 0xA4, 0xB0))):
        d.ellipse([46 - r, 28 - r, 46 + r, 28 + r], outline=c)
    for _ in range(46):                                    # the rain running down
        x, y, ln = rng.randrange(80), rng.randrange(0, 58), rng.randrange(2, 7)
        d.line([x, y, x, y + ln], fill=(0x8A, 0xA4, 0xB0) if rng.random() < 0.4 else (0x5A, 0x74, 0x80))
        d.point((x, y + ln), fill=(0xC8, 0xDC, 0xE4))
    frame = (0x2A, 0x1C, 0x16)
    d.rectangle([0, 0, 79, 2], fill=frame); d.rectangle([0, 0, 2, 66], fill=frame); d.rectangle([77, 0, 79, 66], fill=frame)
    d.rectangle([38, 0, 40, 62], fill=frame); d.rectangle([0, 62, 79, 79], fill=(0x3C, 0x28, 0x1E))            # the sill
    d.line([0, 62, 79, 62], fill=(0x8A, 0x6A, 0x30))
    d.rectangle([18, 52, 22, 64], fill=(0xEE, 0xE6, 0xD0)); d.line([20, 49, 20, 51], fill=frame)               # the candle
    d.polygon([(20, 42), (18, 47), (20, 50), (22, 47)], fill=(0xF8, 0xB0, 0x40)); d.point((20, 47), fill=(0xF4, 0xDC, 0x90))
    d.ellipse([15, 64, 25, 67], fill=(0x8A, 0x6A, 0x30))
    return im


def gnossienne3():
    """Gnossienne No. 3: a desert at dusk, two palms, and footprints in pairs going off over the dune."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im)
    bands(d, [(0x3A, 0x2A, 0x4E), (0x6E, 0x3C, 0x5A), (0xB4, 0x58, 0x50), (0xE8, 0x8C, 0x4A), (0xF4, 0xC0, 0x70)], 0, 48)
    disc(d, 56, 40, 7, (0xF8, 0xE0, 0xA0))
    d.polygon([(0, 48), (30, 40), (58, 46), (80, 42), (80, 80), (0, 80)], fill=(0xC8, 0x8A, 0x4A))             # the far dune
    d.polygon([(0, 60), (26, 52), (52, 60), (80, 54), (80, 80), (0, 80)], fill=(0x9A, 0x62, 0x3A))             # the near one
    d.polygon([(0, 72), (40, 66), (80, 72), (80, 80), (0, 80)], fill=(0x6E, 0x42, 0x2C))
    dark = (0x2A, 0x1C, 0x26)
    for x, h in ((14, 26), (22, 20)):                                                                          # the palms
        d.line([x, 52, x + 2, 52 - h], fill=dark, width=1)
        for dx, dy in ((-7, 2), (-5, -3), (0, -5), (5, -3), (7, 2)):
            d.line([x + 2, 52 - h, x + 2 + dx, 52 - h + dy], fill=dark)
    for i in range(6):                                                                                         # steps, in pairs
        x, y = 34 + i * 7, 68 - i * 3
        d.point((x, y), fill=dark); d.point((x + 2, y - 1), fill=dark)
    return im


def gymnopedie3():
    """Gymnopedie No. 3: a park bench under a bare tree, the last leaves coming down, the lamps just lit."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im); rng = random.Random(49)
    bands(d, [(0x4A, 0x52, 0x6A), (0x6A, 0x70, 0x84), (0x9A, 0x98, 0x9C), (0xD0, 0xBC, 0xA4)], 0, 58)
    d.rectangle([0, 58, 79, 79], fill=(0x5A, 0x4A, 0x3A)); d.rectangle([0, 58, 79, 59], fill=(0x8A, 0x70, 0x50))
    dark = (0x22, 0x1E, 0x24)
    d.rectangle([20, 26, 22, 58], fill=dark)                                                                   # the tree
    for x0, y0, x1, y1 in ((21, 30, 8, 14), (21, 34, 36, 12), (21, 26, 24, 6), (12, 20, 4, 18), (30, 20, 42, 20), (28, 22, 30, 10)):
        d.line([x0, y0, x1, y1], fill=dark)
    for _ in range(14):
        x, y = rng.randrange(2, 78), rng.randrange(8, 70)
        d.point((x, y), fill=(0xE0, 0x8A, 0x3A) if rng.random() < 0.6 else (0xB4, 0x4A, 0x2A))
    d.rectangle([40, 50, 64, 51], fill=dark); d.rectangle([40, 44, 64, 45], fill=dark)                         # the bench
    d.line([42, 44, 42, 58], fill=dark); d.line([62, 44, 62, 58], fill=dark)
    d.line([72, 30, 72, 58], fill=dark); disc(d, 72, 28, 2, (0xF8, 0xE0, 0xA0))                                # the lamp
    d.ellipse([68, 24, 76, 32], outline=(0xD0, 0xBC, 0xA4))
    return im


def prelude_c():
    """Prelude in C: a round church window, its panes lit one after another like the notes of the chord."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im)
    d.rectangle([0, 0, 79, 79], fill=(0x24, 0x1E, 0x2C))
    for y in range(0, 80, 8):                                                                                  # the stones
        d.line([0, y, 79, y], fill=(0x34, 0x2C, 0x3E))
        for x in range((y // 8 % 2) * 8, 80, 16):
            d.line([x, y, x, y + 8], fill=(0x34, 0x2C, 0x3E))
    cols = [(0xF4, 0xD0, 0x60), (0xE8, 0x7A, 0x3A), (0xC8, 0x3A, 0x4A), (0x7A, 0x4A, 0xB0), (0x3A, 0x6A, 0xC8), (0x3A, 0xA8, 0xA0), (0x8A, 0xC8, 0x5A), (0xF4, 0xF0, 0xD8)]
    cx, cy, r = 40, 34, 26
    disc(d, cx, cy, r + 2, (0x10, 0x0C, 0x14))
    for i in range(16):
        a0, a1 = i * 22.5 - 90, (i + 1) * 22.5 - 90
        d.pieslice([cx - r, cy - r, cx + r, cy + r], a0, a1, fill=cols[i % 8])
    for i in range(16):
        a = math.radians(i * 22.5 - 90)
        d.line([cx, cy, cx + round(r * math.cos(a)), cy + round(r * math.sin(a))], fill=(0x10, 0x0C, 0x14))
    d.ellipse([cx - 14, cy - 14, cx + 14, cy + 14], outline=(0x10, 0x0C, 0x14))
    disc(d, cx, cy, 5, (0x10, 0x0C, 0x14)); disc(d, cx, cy, 3, (0xF4, 0xF0, 0xD8))
    return im


def canon():
    """Canon in D: three birds on a wire at sunrise, one behind another, and the same three again further off."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im)
    bands(d, [(0x3A, 0x4A, 0x7A), (0x7A, 0x6A, 0x9A), (0xD8, 0x8A, 0x8A), (0xF4, 0xB8, 0x70), (0xF8, 0xE0, 0xA0)], 0, 62)
    disc(d, 40, 62, 10, (0xF8, 0xF0, 0xD0))
    d.rectangle([0, 62, 79, 79], fill=(0x2A, 0x30, 0x3E))
    dark = (0x1A, 0x16, 0x20)
    d.rectangle([6, 14, 7, 62], fill=dark); d.rectangle([72, 20, 73, 62], fill=dark)                           # the poles
    d.line([2, 18, 11, 18], fill=dark); d.line([68, 24, 77, 24], fill=dark)
    for y0, y1, sag in ((18, 24, 8), (30, 34, 6)):                                                             # the wires
        pts = [(x, round(y0 + (y1 - y0) * (x - 6) / 66 + sag * math.sin(math.pi * (x - 6) / 66))) for x in range(6, 73)]
        d.line(pts, fill=dark)
        for k, bx in enumerate((22, 36, 50) if y0 == 18 else (30, 44, 58)):
            by = pts[bx - 6][1]
            d.ellipse([bx - 2, by - 5, bx + 2, by - 1], fill=dark); d.point((bx + 3, by - 4), fill=(0xF4, 0xB8, 0x70))
            d.line([bx - 2, by - 2, bx - 4, by], fill=dark)
    return im


def nocturne():
    """Nocturne in E flat: a balcony at night, a rose on the rail, the town's lights and a thin moon."""
    im = Image.new("RGB", (80, 80)); d = ImageDraw.Draw(im); rng = random.Random(52)
    bands(d, [(0x12, 0x14, 0x30), (0x1C, 0x20, 0x48), (0x2A, 0x2E, 0x60), (0x44, 0x3C, 0x74)], 0, 56)
    stars(d, rng, 26, (0xF4, 0xF0, 0xD8), 34, (0x8A, 0x8A, 0xB8))
    disc(d, 60, 14, 6, (0xF4, 0xF0, 0xD8)); disc(d, 57, 12, 6, (0x12, 0x14, 0x30))                             # the thin moon
    for x0, w, h in ((0, 12, 10), (12, 10, 16), (24, 14, 8), (40, 10, 14), (52, 16, 9), (70, 10, 13)):         # the town
        d.rectangle([x0, 56 - h, x0 + w, 56], fill=(0x0C, 0x0C, 0x1C))
        for _ in range(3):
            d.point((x0 + 1 + rng.randrange(w - 1), 56 - 1 - rng.randrange(h - 1)), fill=(0xF4, 0xC0, 0x60))
    stone = (0x8A, 0x8A, 0xB8)
    d.rectangle([0, 50, 79, 52], fill=stone)                                                                   # the rail
    for x in range(4, 80, 9):
        d.rectangle([x, 53, x + 2, 68], fill=stone); d.point((x + 1, 60), fill=(0x44, 0x3C, 0x74))
    d.rectangle([0, 68, 79, 79], fill=(0x44, 0x3C, 0x74)); d.line([0, 68, 79, 68], fill=stone)
    disc(d, 30, 47, 2, (0xC8, 0x3A, 0x4A)); d.point((30, 46), fill=(0xF4, 0x8A, 0x8A))                         # the rose
    d.line([32, 49, 40, 49], fill=(0x3A, 0x7A, 0x4A)); d.point((36, 48), fill=(0x3A, 0x7A, 0x4A))
    return im


COVERS = (("40-clair-de-lune", clair), ("41-gymnopedie", gymnopedie), ("42-gnossienne", gnossienne), ("43-waltz", waltz),
          ("44-flaxen-hair", flaxen), ("45-moonlight", moonlight), ("46-fur-elise", elise), ("47-prelude-e-minor", prelude),
          ("48-gnossienne-3", gnossienne3), ("49-gymnopedie-3", gymnopedie3), ("50-prelude-in-c", prelude_c),
          ("51-canon-in-d", canon), ("52-nocturne", nocturne))


def main():
    sheet = Image.new("RGB", (4 * 250 - 10, ((len(COVERS) + 3) // 4) * 250 - 10), (0x18, 0x18, 0x18))
    for i, (stem, draw) in enumerate(COVERS):
        im = draw()
        n = len(im.getcolors(6400))
        if n > 16:
            sys.exit(f"keys_covers.py: {stem} has {n} colours: 16 is the most a record keeps")
        big = im.resize((240, 240), Image.NEAREST)
        big.save(os.path.join(OUT, stem + ".png"))
        sheet.paste(big, ((i % 4) * 250, (i // 4) * 250))
        print(f"  {stem}: {n} colours")
    if len(sys.argv) > 1:
        sheet.save(sys.argv[1])


if __name__ == "__main__":
    main()
