#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The covers of the ELECTROJAZZ records, drawn here: one small piece of a town at night for each tune. Drawn at the
FM-1's own 80 x 80, sixteen colours or fewer, and kept three times that (tracks/covers/NN-NAME.png). Nothing that
matters is in the bottom tenth (the FM-1 writes the record's name there) and no title is on any of them.
Usage: python3 tools/jazz_covers.py [sheet.png]"""
import math, os, random, sys
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from keys_covers import bands, stars, disc

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tracks", "covers")
INK = (0x0A, 0x0A, 0x14)
LAMP = (0xFF, 0xD3, 0x6B)
CREAM = (0xF2, 0xE8, 0xC8)


def new(seed):
    im = Image.new("RGB", (80, 80)); return im, ImageDraw.Draw(im), random.Random(seed)


def skyline(d, rng, y, col, lit=None, lo=6, hi=22, x0=0, x1=80):
    """A row of flat-topped buildings standing on y, some windows lit."""
    x = x0
    while x < x1:
        w, h = rng.randrange(6, 13), rng.randrange(lo, hi)
        d.rectangle([x, y - h, x + w - 1, y], fill=col)
        if lit:
            for wy in range(y - h + 2, y - 1, 3):
                for wx in range(x + 1, x + w - 1, 3):
                    if rng.random() < 0.3:
                        d.point((wx, wy), fill=lit)
        x += w


def night_bus():
    """Night Bus: a double-decker going by, its windows the only light in the street."""
    im, d, rng = new(60)
    bands(d, [(0x10, 0x10, 0x2A), (0x17, 0x16, 0x38), (0x21, 0x1C, 0x46)], 0, 50)
    stars(d, rng, 14, CREAM, 22, (0x5A, 0x58, 0x88))
    disc(d, 66, 11, 5, CREAM)
    skyline(d, rng, 52, (0x0C, 0x0C, 0x1E), (0x8A, 0x70, 0x3C), 14, 30)
    d.rectangle([0, 52, 79, 79], fill=(0x18, 0x17, 0x26))                              # the road
    for x in range(2, 80, 14):
        d.line([x, 68, x + 6, 68], fill=(0x4A, 0x48, 0x60))
    d.rectangle([12, 28, 63, 60], fill=(0xB8, 0x2E, 0x36))                             # the bus
    d.rectangle([12, 43, 63, 44], fill=(0x7C, 0x1C, 0x26))
    for x in range(15, 60, 8):
        d.rectangle([x, 31, x + 5, 38], fill=LAMP)
        d.rectangle([x, 47, x + 5, 53], fill=LAMP)
    d.rectangle([55, 47, 60, 59], fill=(0x7C, 0x1C, 0x26))                             # its door
    d.rectangle([24, 33, 26, 38], fill=INK); d.point((25, 32), fill=INK)               # one passenger, upstairs
    disc(d, 22, 61, 3, INK); disc(d, 52, 61, 3, INK)
    d.point((22, 61), fill=(0x4A, 0x48, 0x60)); d.point((52, 61), fill=(0x4A, 0x48, 0x60))
    d.rectangle([64, 54, 70, 56], fill=(0xFF, 0xF0, 0xB0))                             # the lamps' light on the road
    d.line([72, 30, 72, 60], fill=INK); d.rectangle([70, 28, 74, 29], fill=LAMP)       # the stop
    return im


def acid_rain():
    """Acid Rain: rain coming down slantwise, lit green and yellow, over the roofs and into a puddle."""
    im, d, rng = new(61)
    bands(d, [(0x0E, 0x16, 0x1A), (0x12, 0x20, 0x22), (0x18, 0x2C, 0x2A), (0x22, 0x3A, 0x30)], 0, 56)
    skyline(d, rng, 58, (0x08, 0x0E, 0x10), (0xC8, 0xE0, 0x4A), 12, 34)
    d.rectangle([0, 58, 79, 79], fill=(0x0C, 0x14, 0x16))
    d.ellipse([14, 62, 66, 76], fill=(0x18, 0x2C, 0x2A))                               # the puddle
    for r, (cx, cy) in ((6, (30, 68)), (4, (50, 70)), (3, (40, 65))):
        d.ellipse([cx - r, cy - r // 2, cx + r, cy + r // 2], outline=(0x7A, 0xC8, 0x5A))
    for _ in range(46):                                                                # the rain
        x, y, n = rng.randrange(-8, 80), rng.randrange(0, 60), rng.randrange(3, 7)
        d.line([x, y, x + n // 2, y + n], fill=(0xC8, 0xE0, 0x4A) if rng.random() < 0.35 else (0x7A, 0xC8, 0x5A))
    d.line([8, 20, 8, 58], fill=(0x08, 0x0E, 0x10)); d.line([8, 20, 14, 20], fill=(0x08, 0x0E, 0x10))    # a street lamp
    d.rectangle([12, 21, 15, 22], fill=(0xF0, 0xF8, 0x9A))
    d.polygon([(10, 24), (17, 24), (22, 40), (5, 40)], fill=(0x2E, 0x50, 0x3A))
    return im


def blue_circuit():
    """Blue Circuit: a town laid out as a circuit board, its tracks lit blue, one junction glowing."""
    im, d, rng = new(62)
    d.rectangle([0, 0, 79, 79], fill=(0x08, 0x10, 0x2A))
    dim, mid, hot = (0x16, 0x2C, 0x66), (0x2C, 0x5C, 0xC0), (0x7C, 0xC4, 0xFF)
    for _ in range(14):                                                                # tracks: along, then a turn
        x, y, col = rng.randrange(4, 76, 4), rng.randrange(4, 70, 4), rng.choice((dim, dim, mid))
        for _ in range(rng.randrange(2, 5)):
            if rng.random() < 0.5:
                nx, ny = max(2, min(77, x + rng.choice((-16, -8, 8, 16)))), y
            else:
                nx, ny = x, max(2, min(70, y + rng.choice((-12, -8, 8, 12))))
            d.line([x, y, nx, ny], fill=col); x, y = nx, ny
        d.rectangle([x - 1, y - 1, x + 1, y + 1], fill=mid); d.point((x, y), fill=(0x08, 0x10, 0x2A))
    for x, y, w, h in ((10, 12, 14, 8), (50, 44, 18, 10), (54, 10, 10, 10)):           # the chips
        d.rectangle([x, y, x + w, y + h], fill=(0x10, 0x18, 0x38), outline=mid)
        for k in range(x + 2, x + w, 3):
            d.point((k, y - 1), fill=hot); d.point((k, y + h + 1), fill=hot)
    d.line([24, 40, 40, 40], fill=hot); d.line([40, 40, 40, 24], fill=hot); d.line([40, 40, 50, 50], fill=hot)
    disc(d, 40, 40, 4, mid); disc(d, 40, 40, 2, hot); d.point((40, 40), fill=CREAM)    # the junction
    return im


def late_train():
    """Late Train Home: the last train at an empty platform, the clock over it."""
    im, d, rng = new(63)
    bands(d, [(0x12, 0x10, 0x24), (0x1A, 0x16, 0x32), (0x26, 0x1E, 0x40)], 0, 40)
    stars(d, rng, 12, CREAM, 18, (0x5A, 0x50, 0x80))
    d.rectangle([0, 14, 79, 17], fill=(0x30, 0x28, 0x3A))                              # the canopy
    for x in (10, 40, 70):
        d.line([x, 17, x, 56], fill=(0x30, 0x28, 0x3A))
    d.rectangle([36, 19, 44, 27], fill=INK); disc(d, 40, 23, 3, CREAM)                 # the clock, gone eleven
    d.line([40, 23, 40, 21], fill=INK); d.line([40, 23, 38, 22], fill=INK)
    d.rectangle([0, 32, 66, 54], fill=(0x2A, 0x5A, 0x6A))                              # the carriage
    d.rectangle([0, 32, 66, 34], fill=(0x1C, 0x40, 0x4E)); d.rectangle([0, 49, 66, 50], fill=(0xE8, 0xC8, 0x5A))
    for x in range(3, 60, 11):
        d.rectangle([x, 37, x + 7, 45], fill=LAMP)
    d.rectangle([48, 37, 54, 53], fill=(0x1C, 0x40, 0x4E)); d.rectangle([49, 39, 53, 44], fill=LAMP)   # the door
    d.rectangle([16, 40, 18, 45], fill=INK); d.point((17, 39), fill=INK)               # someone going home
    d.polygon([(66, 32), (72, 36), (74, 54), (66, 54)], fill=(0x1C, 0x40, 0x4E)); d.point((72, 50), fill=(0xFF, 0x5A, 0x4A))
    d.rectangle([0, 55, 79, 57], fill=INK)
    d.rectangle([0, 58, 79, 79], fill=(0x3A, 0x34, 0x44))                              # the platform
    d.line([0, 60, 79, 60], fill=(0xE8, 0xC8, 0x5A))
    for x in range(0, 80, 8):
        d.point((x, 66), fill=(0x50, 0x48, 0x5C))
    return im


def rooftop_aerials():
    """Rooftop Aerials: chimneys and television aerials against the last of the light."""
    im, d, rng = new(64)
    bands(d, [(0x2A, 0x1C, 0x4A), (0x5A, 0x2C, 0x5E), (0x9C, 0x40, 0x5A), (0xD8, 0x6C, 0x4A), (0xF2, 0xA8, 0x5A)], 0, 56)
    disc(d, 58, 46, 7, (0xFF, 0xD8, 0x8A))
    roof = (0x14, 0x0E, 0x22)
    d.polygon([(0, 80), (0, 50), (14, 40), (30, 52), (30, 80)], fill=roof)
    d.polygon([(26, 80), (26, 56), (44, 44), (62, 56), (62, 80)], fill=roof)
    d.polygon([(58, 80), (58, 52), (70, 46), (80, 52), (80, 80)], fill=roof)
    for x, y in ((6, 40), (38, 44), (68, 44)):                                         # chimneys
        d.rectangle([x, y, x + 4, y + 10], fill=roof); d.rectangle([x - 1, y, x + 5, y + 1], fill=roof)
    for x, y, h in ((18, 43, 20), (48, 47, 24), (74, 49, 16), (30, 53, 14)):           # aerials
        d.line([x, y, x, y - h], fill=roof)
        for k, w in enumerate((5, 4, 3, 2)):
            d.line([x - w, y - h + 2 + k * 3, x + w, y - h + 2 + k * 3], fill=roof)
    for x, y in ((8, 58), (14, 58), (34, 62), (46, 66), (66, 60)):                     # lit windows
        d.rectangle([x, y, x + 2, y + 3], fill=LAMP)
    d.line([20, 28, 26, 30], fill=roof); d.line([26, 30, 31, 27], fill=roof)           # a bird going over
    return im


def slow_dial():
    """Slow Dial: an old wireless in the dark, its dial the one warm thing in the room."""
    im, d, rng = new(65)
    d.rectangle([0, 0, 79, 79], fill=(0x16, 0x10, 0x14))
    d.rectangle([0, 62, 79, 79], fill=(0x2A, 0x1C, 0x1A))                              # the shelf
    d.rectangle([8, 18, 71, 62], fill=(0x5A, 0x34, 0x24)); d.rectangle([8, 18, 71, 20], fill=(0x7A, 0x4A, 0x30))
    d.rectangle([12, 24, 40, 56], fill=(0x3A, 0x22, 0x1A))                             # the speaker's cloth
    for y in range(26, 56, 3):
        d.line([14, y, 38, y], fill=(0x7A, 0x4A, 0x30))
    disc(d, 56, 36, 11, (0xFF, 0xD3, 0x6B)); disc(d, 56, 36, 9, (0xF8, 0xB8, 0x4A))    # the dial
    for a in range(200, 341, 20):
        r = math.radians(a)
        d.point((56 + round(8 * math.cos(r)), 36 + round(8 * math.sin(r))), fill=(0x5A, 0x34, 0x24))
    d.line([56, 36, 51, 30], fill=(0xB8, 0x2E, 0x36)); d.point((56, 36), fill=INK)     # the needle
    disc(d, 49, 54, 2, CREAM); disc(d, 63, 54, 2, CREAM)                               # the knobs
    d.rectangle([14, 62, 17, 64], fill=INK); d.rectangle([62, 62, 65, 64], fill=INK)
    d.polygon([(44, 22), (68, 22), (78, 2), (34, 2)], fill=(0x22, 0x18, 0x18))         # its glow on the wall
    return im


def corner_table():
    """Corner Table: a table for one by the window, a cup, a lamp, the street outside."""
    im, d, rng = new(66)
    d.rectangle([0, 0, 79, 79], fill=(0x3A, 0x22, 0x2A))                               # the wall
    d.rectangle([6, 8, 50, 46], fill=(0x14, 0x18, 0x38))                               # the window, night in it
    skyline(d, rng, 46, (0x0C, 0x0E, 0x22), (0xE8, 0xC8, 0x5A), 8, 20, 6, 50)
    d.rectangle([50, 8, 52, 46], fill=(0x3A, 0x22, 0x2A)); disc(d, 40, 15, 3, CREAM)
    d.rectangle([4, 6, 52, 8], fill=(0x6A, 0x40, 0x34)); d.rectangle([4, 46, 52, 48], fill=(0x6A, 0x40, 0x34))
    d.line([28, 8, 28, 46], fill=(0x6A, 0x40, 0x34)); d.rectangle([4, 6, 5, 48], fill=(0x6A, 0x40, 0x34))
    d.line([64, 0, 64, 20], fill=INK); d.polygon([(58, 26), (70, 26), (67, 20), (61, 20)], fill=(0xD8, 0x6C, 0x4A))   # the lamp
    d.rectangle([62, 27, 66, 28], fill=LAMP)
    d.rectangle([0, 66, 79, 79], fill=(0x22, 0x14, 0x1A))                              # the floor
    d.ellipse([30, 52, 74, 60], fill=(0xA8, 0x6A, 0x44)); d.rectangle([51, 60, 53, 72], fill=(0x6A, 0x40, 0x34))      # the table
    d.rectangle([46, 72, 58, 73], fill=(0x6A, 0x40, 0x34))
    d.rectangle([48, 49, 54, 54], fill=CREAM); d.rectangle([55, 50, 56, 52], fill=CREAM); d.line([46, 55, 56, 55], fill=CREAM)   # the cup
    d.point((50, 46), fill=(0xB8, 0xA8, 0xA8)); d.point((51, 44), fill=(0xB8, 0xA8, 0xA8)); d.point((50, 42), fill=(0xB8, 0xA8, 0xA8))
    d.rectangle([14, 56, 26, 58], fill=(0x6A, 0x40, 0x34)); d.rectangle([14, 44, 15, 72], fill=(0x6A, 0x40, 0x34))     # the chair
    d.rectangle([25, 58, 26, 72], fill=(0x6A, 0x40, 0x34))
    return im


def tape_head():
    """Tape Head: a reel-to-reel machine, the tape running across the head."""
    im, d, rng = new(67)
    d.rectangle([0, 0, 79, 79], fill=(0x1A, 0x1C, 0x22))
    d.rectangle([4, 6, 75, 70], fill=(0x8A, 0x8C, 0x90)); d.rectangle([4, 6, 75, 8], fill=(0xB8, 0xBA, 0xBC))
    d.rectangle([4, 54, 75, 70], fill=(0x3A, 0x3C, 0x44))
    for cx, full in ((22, 13), (57, 8)):                                               # the reels
        disc(d, cx, 28, 15, (0x2A, 0x2C, 0x32)); disc(d, cx, 28, full, (0x7A, 0x4A, 0x30)); disc(d, cx, 28, 5, (0xD8, 0xDA, 0xDC))
        for a in (30, 150, 270):
            r = math.radians(a + (20 if cx > 40 else 0))
            d.line([cx, 28, cx + round(13 * math.cos(r)), 28 + round(13 * math.sin(r))], fill=(0xD8, 0xDA, 0xDC))
        disc(d, cx, 28, 1, INK)
    d.line([10, 38, 30, 50], fill=(0x7A, 0x4A, 0x30)); d.line([30, 50, 50, 50], fill=(0x7A, 0x4A, 0x30))   # the tape's path
    d.line([50, 50, 64, 34], fill=(0x7A, 0x4A, 0x30))
    d.rectangle([35, 46, 44, 52], fill=(0x2A, 0x2C, 0x32)); d.rectangle([38, 49, 41, 50], fill=(0xFF, 0x5A, 0x4A))    # the head
    disc(d, 30, 50, 1, (0xD8, 0xDA, 0xDC)); disc(d, 50, 50, 1, (0xD8, 0xDA, 0xDC))
    for x in (12, 22, 32):                                                             # the keys
        d.rectangle([x, 59, x + 6, 65], fill=(0xD8, 0xDA, 0xDC))
    d.rectangle([42, 59, 48, 65], fill=(0xFF, 0x5A, 0x4A))
    disc(d, 62, 62, 5, LAMP); d.line([62, 62, 65, 59], fill=INK)                       # the meter
    return im


def after_hours():
    """After Hours: an electric piano in an empty room, one lamp left on over it."""
    im, d, rng = new(68)
    d.rectangle([0, 0, 79, 79], fill=(0x12, 0x0E, 0x1C))
    d.polygon([(40, 10), (10, 64), (70, 64)], fill=(0x2A, 0x20, 0x34))                 # the lamp's light
    d.polygon([(40, 10), (22, 64), (58, 64)], fill=(0x40, 0x30, 0x44))
    d.line([40, 0, 40, 6], fill=INK); d.polygon([(35, 10), (45, 10), (42, 6), (38, 6)], fill=(0xB8, 0x2E, 0x36))
    d.rectangle([38, 11, 42, 12], fill=LAMP)
    d.rectangle([0, 64, 79, 79], fill=(0x24, 0x1A, 0x22))                              # the floor
    d.rectangle([18, 42, 62, 50], fill=(0x18, 0x14, 0x18)); d.rectangle([18, 40, 62, 42], fill=(0x8A, 0x8C, 0x90))    # the piano
    d.rectangle([20, 46, 60, 49], fill=CREAM)
    for x in range(22, 60, 3):
        d.line([x, 46, x, 49], fill=(0x8A, 0x8C, 0x90))
    for x in range(21, 59, 3):
        if (x - 21) // 3 % 7 not in (2, 6):
            d.rectangle([x + 1, 46, x + 2, 47], fill=INK)
    d.line([22, 50, 18, 66], fill=(0x8A, 0x8C, 0x90)); d.line([58, 50, 62, 66], fill=(0x8A, 0x8C, 0x90))              # its legs
    d.rectangle([34, 56, 46, 58], fill=(0x6A, 0x40, 0x34)); d.line([36, 58, 34, 68], fill=(0x6A, 0x40, 0x34))         # the stool
    d.line([44, 58, 46, 68], fill=(0x6A, 0x40, 0x34))
    d.rectangle([66, 30, 72, 44], fill=(0x24, 0x1A, 0x22)); d.rectangle([67, 32, 71, 36], fill=(0x40, 0x30, 0x44))    # a door, shut
    return im


def last_orders():
    """Last Orders: the bar at closing: bottles on the shelves, the bell, two stools."""
    im, d, rng = new(69)
    d.rectangle([0, 0, 79, 79], fill=(0x2A, 0x16, 0x1A))
    d.rectangle([6, 8, 73, 44], fill=(0x18, 0x0E, 0x12))                               # the back of the bar
    glass = ((0x4A, 0x9A, 0x5A), (0xD8, 0x9A, 0x3A), (0xB8, 0x2E, 0x36), (0x7C, 0xC4, 0xE0), CREAM)
    for y in (22, 40):
        d.line([6, y, 73, y], fill=(0x6A, 0x40, 0x34))
        x = 9
        while x < 70:
            h = rng.randrange(7, 12)
            c = rng.choice(glass)
            d.rectangle([x, y - h + 3, x + 2, y - 1], fill=c); d.point((x + 1, y - h + 2), fill=c); d.point((x + 1, y - h + 1), fill=c)
            x += rng.randrange(4, 7)
    disc(d, 62, 13, 4, CREAM); d.line([62, 13, 62, 10], fill=INK); d.line([62, 13, 60, 11], fill=INK)   # nearly eleven
    d.rectangle([0, 50, 79, 56], fill=(0xA8, 0x6A, 0x44)); d.rectangle([0, 50, 79, 51], fill=(0xD8, 0x9A, 0x3A))      # the counter
    d.rectangle([0, 57, 79, 79], fill=(0x3E, 0x22, 0x20))
    d.line([20, 0, 20, 4], fill=INK); d.polygon([(16, 10), (24, 10), (22, 4), (18, 4)], fill=LAMP); d.point((20, 11), fill=INK)   # the bell
    d.rectangle([34, 44, 38, 49], fill=(0xD8, 0x9A, 0x3A)); d.rectangle([34, 43, 38, 44], fill=CREAM)   # one pint left
    for x in (22, 54):                                                                 # the stools
        d.rectangle([x - 5, 62, x + 5, 63], fill=(0xB8, 0x2E, 0x36)); d.line([x, 64, x, 74], fill=INK)
        d.line([x - 4, 74, x + 4, 74], fill=INK)
    return im


def gin_fizz():
    """Gin Fizz: a tall glass on the bar, bubbles going up, a slice on its rim, the room's lamps behind."""
    im, d, rng = new(70)
    bands(d, [(0x2A, 0x10, 0x30), (0x3C, 0x16, 0x3A), (0x52, 0x1E, 0x40)], 0, 60)
    for x, y in ((10, 12), (26, 7), (58, 10), (70, 18), (16, 26)):
        disc(d, x, y, 2, LAMP); d.point((x, y), fill=CREAM)
    d.rectangle([0, 60, 79, 79], fill=(0x1C, 0x0C, 0x14)); d.rectangle([0, 60, 79, 61], fill=(0xC8, 0x8A, 0x4A))   # the bar
    d.rectangle([31, 22, 49, 60], fill=(0xB8, 0xE0, 0xD0)); d.rectangle([33, 30, 47, 58], fill=(0x7A, 0xC8, 0xB0))   # the glass, the drink
    d.rectangle([31, 22, 32, 60], fill=CREAM); d.rectangle([48, 22, 49, 60], fill=CREAM)
    for _ in range(14):
        d.point((rng.randrange(34, 47), rng.randrange(31, 57)), fill=CREAM)
    d.pieslice([44, 14, 58, 28], 180, 360, fill=(0xF2, 0xD0, 0x4A)); d.line([44, 21, 58, 21], fill=CREAM)   # the slice of lemon
    d.line([38, 10, 42, 40], fill=(0xE8, 0x4A, 0x5A)); d.line([39, 10, 43, 40], fill=(0xE8, 0x4A, 0x5A))    # the straw
    return im


def spats():
    """Spats: a pair of two-tone shoes on a dance floor of black and white squares, mid step."""
    im, d, rng = new(71)
    d.rectangle([0, 0, 79, 79], fill=(0x5A, 0x12, 0x22))                               # the curtain
    for x in range(0, 80, 8):
        d.line([x, 0, x, 40], fill=(0x42, 0x0C, 0x18))
    for j in range(5):                                                                  # the floor
        for i in range(-1, 11):
            if (i + j) % 2:
                d.rectangle([i * 8 + j * 2, 40 + j * 8, i * 8 + j * 2 + 7, 47 + j * 8], fill=CREAM)
            else:
                d.rectangle([i * 8 + j * 2, 40 + j * 8, i * 8 + j * 2 + 7, 47 + j * 8], fill=INK)
    for x, y in ((18, 50), (44, 42)):                                                   # the shoes
        d.rectangle([x, y - 14, x + 7, y], fill=(0x2A, 0x2A, 0x3A))                     # a trouser leg
        d.rectangle([x - 1, y, x + 9, y + 6], fill=CREAM)                               # the spat
        d.point((x + 7, y + 2), fill=INK); d.point((x + 7, y + 4), fill=INK)
        d.rectangle([x - 1, y + 6, x + 18, y + 10], fill=INK); d.rectangle([x + 12, y + 5, x + 18, y + 6], fill=INK)
        d.rectangle([x + 13, y + 7, x + 18, y + 8], fill=CREAM)
        d.rectangle([x - 1, y + 11, x + 3, y + 12], fill=(0x8A, 0x5A, 0x3A))
    return im


def penny_arcade():
    """Penny Arcade: the arcade's front at night, its arch all bulbs, a machine glowing inside."""
    im, d, rng = new(72)
    bands(d, [(0x0C, 0x10, 0x30), (0x14, 0x1A, 0x44), (0x20, 0x24, 0x58)], 0, 80)
    stars(d, rng, 14, CREAM, 14)
    d.rectangle([8, 18, 71, 79], fill=(0x8A, 0x1E, 0x2E)); d.rectangle([16, 34, 63, 79], fill=(0x1A, 0x0C, 0x1C))   # the front, the way in
    d.pieslice([16, 20, 63, 48], 180, 360, fill=(0x1A, 0x0C, 0x1C))
    for k in range(13):                                                                 # the bulbs round the arch
        a = math.pi * (1 + k / 12)
        x, y = 39.5 + 27 * math.cos(a), 34 + 17 * math.sin(a)
        d.rectangle([x - 1, y - 1, x, y], fill=LAMP if k % 2 else (0xFF, 0x7A, 0x5A))
    for y in range(38, 72, 6):
        d.rectangle([11, y, 12, y + 1], fill=LAMP); d.rectangle([67, y, 68, y + 1], fill=LAMP)
    d.rectangle([32, 46, 47, 72], fill=(0x2E, 0x8A, 0x8A)); d.rectangle([34, 49, 45, 58], fill=(0xB8, 0xF0, 0xE0))  # the machine
    d.rectangle([37, 52, 42, 55], fill=(0xFF, 0x7A, 0x5A)); d.rectangle([38, 62, 41, 63], fill=INK)
    d.rectangle([48, 54, 49, 60], fill=CREAM); disc(d, 49, 53, 1, (0xFF, 0x7A, 0x5A))                                # its handle
    return im


def shoeshine():
    """Shoeshine: the stand on the corner under a street lamp, the chair up on its box, brushes waiting."""
    im, d, rng = new(73)
    bands(d, [(0x10, 0x14, 0x34), (0x1E, 0x1C, 0x46), (0x3A, 0x22, 0x50)], 0, 58)
    skyline(d, rng, 58, (0x0C, 0x0C, 0x20), (0xE8, 0xC8, 0x5A), 10, 30)
    d.rectangle([0, 58, 79, 79], fill=(0x2A, 0x24, 0x34)); d.line([0, 58, 79, 58], fill=(0x52, 0x4A, 0x62))          # the pavement
    d.rectangle([12, 14, 13, 58], fill=INK); d.rectangle([8, 10, 17, 13], fill=INK); d.rectangle([10, 14, 15, 17], fill=LAMP)   # the lamp
    d.polygon([(10, 18), (15, 18), (24, 58), (2, 58)], fill=(0x52, 0x40, 0x5A))                                       # its light
    d.rectangle([12, 14, 13, 58], fill=INK)
    d.rectangle([36, 50, 66, 64], fill=(0x8A, 0x3A, 0x2A)); d.rectangle([36, 50, 66, 51], fill=(0xD8, 0x6C, 0x4A))    # the box
    d.rectangle([44, 30, 62, 50], fill=(0x2E, 0x8A, 0x8A)); d.rectangle([44, 30, 46, 50], fill=(0x1E, 0x5A, 0x62))    # the chair
    d.rectangle([42, 42, 64, 44], fill=(0xC8, 0x8A, 0x4A))
    d.rectangle([68, 58, 76, 64], fill=(0xC8, 0x8A, 0x4A)); d.rectangle([69, 55, 75, 57], fill=INK)                   # the foot rest, a brush
    d.rectangle([26, 60, 32, 64], fill=CREAM); d.rectangle([27, 58, 31, 59], fill=INK)                               # the tin of polish
    return im


def five_flights_up():
    """Five Flights Up: a tall house at night, a fire escape zig-zagging up its side, one window lit at the top."""
    im, d, rng = new(74)
    bands(d, [(0x0E, 0x12, 0x2E), (0x16, 0x1A, 0x40), (0x22, 0x22, 0x52)], 0, 80)
    stars(d, rng, 12, CREAM, 30, (0x5A, 0x58, 0x88))
    disc(d, 14, 12, 5, CREAM)
    skyline(d, rng, 72, (0x0C, 0x0C, 0x1E), (0x8A, 0x70, 0x3C), 8, 20)
    d.rectangle([30, 8, 62, 72], fill=(0x3A, 0x22, 0x2A)); d.rectangle([30, 8, 62, 9], fill=(0x6A, 0x40, 0x34))      # the house
    for k in range(5):                                                                  # five floors: a landing and a flight each
        y = 60 - k * 11
        d.rectangle([36, y - 6, 41, y - 1], fill=LAMP if k == 4 else (0x1C, 0x12, 0x1C))   # the window: the top one lit
        d.line([44, y, 60, y], fill=(0x8A, 0x8C, 0x90))                                 # the landing
        d.line([44, y - 3, 60, y - 3], fill=(0x5A, 0x58, 0x88))                         # its rail
        a, b = (46, 58) if k % 2 == 0 else (58, 46)
        d.line([a, y + 11 if k else 72, b, y], fill=(0x8A, 0x8C, 0x90))                 # the flight up to it
    d.rectangle([37, 14, 38, 16], fill=INK)                                            # somebody at the top window
    d.rectangle([0, 72, 79, 79], fill=(0x18, 0x17, 0x26))                              # the street
    d.rectangle([34, 64, 39, 72], fill=(0x24, 0x1A, 0x22))                             # the door
    return im


COVERS = (("60-night-bus", night_bus), ("61-acid-rain", acid_rain), ("62-blue-circuit", blue_circuit),
          ("63-late-train-home", late_train), ("64-rooftop-aerials", rooftop_aerials), ("65-slow-dial", slow_dial),
          ("66-corner-table", corner_table), ("67-tape-head", tape_head), ("68-after-hours", after_hours),
          ("69-last-orders", last_orders),
          ("70-gin-fizz", gin_fizz), ("71-spats", spats), ("72-penny-arcade", penny_arcade), ("73-shoeshine", shoeshine),
          ("74-five-flights-up", five_flights_up))


def main():
    sheet = Image.new("RGB", (4 * 250 - 10, ((len(COVERS) + 3) // 4) * 250 - 10), (0x18, 0x18, 0x18))
    for i, (stem, draw) in enumerate(COVERS):
        im = draw()
        n = len(im.getcolors(6400))
        if n > 16:
            sys.exit(f"jazz_covers.py: {stem} has {n} colours: 16 is the most a record keeps")
        big = im.resize((240, 240), Image.NEAREST)
        big.save(os.path.join(OUT, stem + ".png"))
        sheet.paste(big, ((i % 4) * 250, (i // 4) * 250))
        print(f"  {stem}: {n} colours")
    if len(sys.argv) > 1:
        sheet.save(sys.argv[1])


if __name__ == "__main__":
    main()
