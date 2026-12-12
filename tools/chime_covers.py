#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The covers of the WIND CHIMES records, painted here in the manner of Louis le Brocquy: a scumbled off-white ground,
the place half-there in thin washes of grey and one earth colour, and the chime itself put down in a few strokes of
black ink, the brush running dry. Made as 480 x 480 masters (tracks/covers/NN-NAME.png), which the record store shows
as they are; track.py brings each down to the FM-1's 80 x 80 and 16 colours for the record. Nothing that matters is
in the bottom tenth (the FM-1 writes the record's name there), and no title is on any of them.
Usage: python3 tools/chime_covers.py [sheet.png]"""
import os, random, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tracks", "covers")
S = 480
INK = "1E1A18"


def hx(s):
    return np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], dtype=float)


def noise(rng, blur, sx=1.0, sy=1.0):
    """Soft noise 0..1; sx/sy stretch it (streaks along a brush's path)."""
    w, h = max(8, int(S / sx)), max(8, int(S / sy))
    n = Image.fromarray((np.random.default_rng(rng.randrange(1 << 30)).random((h, w)) * 255).astype(np.uint8))
    n = n.resize((S, S), Image.BICUBIC).filter(ImageFilter.GaussianBlur(blur))
    a = np.asarray(n, dtype=float)
    return (a - a.min()) / max(1, a.max() - a.min())


def lay(a, m, col, alpha=1.0):
    m = np.clip(m * alpha, 0, 1)[:, :, None]
    return a * (1 - m) + hx(col) * m


def ground(rng, base="EEE9DE", greys=("D9D2C4", "F7F4EC", "CFC6B6")):
    """The white ground: layer on layer of scumbled off-white, never flat."""
    a = np.ones((S, S, 3)) * hx(base)
    for g in greys:
        a = lay(a, np.clip((noise(rng, 18) - 0.45) * 2.4, 0, 1), g, 0.7)
    for _ in range(26):                                                     # broad strokes of white laid over it
        x, y, ang, ln = rng.uniform(-40, S), rng.uniform(-40, S), rng.uniform(-0.6, 0.6), rng.uniform(120, 300)
        dx, dy = np.cos(ang) * ln, np.sin(ang) * ln
        a = stroke(a, rng, [(x, y), (x + dx / 2, y + dy / 2 + rng.uniform(-15, 15)), (x + dx, y + dy)], rng.uniform(30, 60),
                   rng.choice(greys + (base,)), rng.uniform(0.25, 0.5), dry=0.9, taper=(0.2, 0.3))
    return a * (0.97 + 0.05 * noise(rng, 0.6)[:, :, None])


def wash(a, rng, shape, col, alpha=0.6, blur=26, ragged=0.5):
    """A thin wash over a rough shape, its edges broken by the ground showing through."""
    m = Image.new("L", (S, S), 0)
    shape(ImageDraw.Draw(m))
    m = np.asarray(m.filter(ImageFilter.GaussianBlur(blur)), dtype=float) / 255
    return lay(a, m * (1 - ragged + ragged * noise(rng, 6)), col, alpha)


def stroke(a, rng, pts, width, col=INK, alpha=0.92, dry=0.45, taper=(0.5, 0.25)):
    """One brushstroke along pts: full width that tapers at both ends, the bristles dragging dry towards the end."""
    p = np.array(pts, dtype=float)
    seg = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]
    n = max(2, int(seg[-1] / 1.5))
    t = np.linspace(0, 1, n)
    xs, ys = np.interp(t * seg[-1], seg, p[:, 0]), np.interp(t * seg[-1], seg, p[:, 1])
    m, far = Image.new("L", (S, S), 0), Image.new("L", (S, S), 0)
    d, fd = ImageDraw.Draw(m), ImageDraw.Draw(far)
    for ti, x, y in zip(t, xs, ys):
        k = min(1.0, ti / taper[0] + 0.35, (1 - ti) / taper[1] + 0.15)
        r = width * k / 2 * (0.85 + 0.3 * rng.random())
        d.ellipse([x - r, y - r, x + r, y + r], fill=255)
        fd.ellipse([x - width, y - width, x + width, y + width], fill=int(255 * ti))
    m = np.asarray(m.filter(ImageFilter.GaussianBlur(0.9)), dtype=float) / 255
    far = np.asarray(far, dtype=float) / 255
    dx, dy = abs(p[-1, 0] - p[0, 0]), abs(p[-1, 1] - p[0, 1])
    streak = noise(rng, 0.7, *((10, 1) if dx > dy else (1, 10)))          # bristle streaks along the stroke
    keep = np.clip((0.55 + 0.6 * streak - dry * far ** 1.5 * 1.3) * 3, 0, 1)   # solid, then drier the further it goes
    return lay(a, m * keep, col, alpha)


def chime(a, rng, x, y, lens=(150, 190, 230, 175, 130), gap=30, lean=0.0, ink=INK, w=13):
    """The chime in ink: a thread, a bar, five hanging strokes. lean pushes the lower ends sideways (the wind)."""
    a = stroke(a, rng, [(x + rng.uniform(-2, 2), 0), (x, y)], 2.4, ink, 0.7, dry=0.2)
    a = stroke(a, rng, [(x - 2.6 * gap, y + 2), (x, y - 2), (x + 2.6 * gap, y + 3)], w * 1.3, ink, 0.95, dry=0.55)
    for i, ln in enumerate(lens):
        tx = x + (i - 2) * gap + rng.uniform(-3, 3)
        top = y + 12 + rng.uniform(-2, 4)
        a = stroke(a, rng, [(tx, top), (tx + lean * ln * 0.5, top + ln * 0.55), (tx + lean * ln, top + ln)],
                   w * rng.uniform(0.8, 1.1), ink, 0.93, dry=rng.uniform(0.35, 0.7))
    return a


def gable_end(rng):
    a = ground(rng)
    a = wash(a, rng, lambda d: d.polygon([(270, 430), (270, 240), (380, 140), (500, 240), (500, 430)], fill=255), "8E8578", 0.55)
    a = wash(a, rng, lambda d: d.ellipse([340, 250, 420, 330], fill=255), "C99A52", 0.75, blur=20)
    a = stroke(a, rng, [(250, 252), (380, 132), (500, 238)], 7, "4A423A", 0.7, dry=0.6)
    a = wash(a, rng, lambda d: d.rectangle([0, 410, S, S], fill=255), "B8AE9C", 0.5, blur=30)
    return chime(a, rng, 140, 120)


def porch_light(rng):
    a = ground(rng, "ECE5D8")
    a = wash(a, rng, lambda d: d.ellipse([250, 100, 450, 300], fill=255), "D2A868", 0.45, blur=40)
    a = wash(a, rng, lambda d: d.ellipse([320, 170, 380, 230], fill=255), "B87A38", 0.8, blur=14)
    a = wash(a, rng, lambda d: d.rectangle([410, 40, 480, 440], fill=255), "6E6256", 0.55, blur=18)
    a = stroke(a, rng, [(0, 44), (240, 40), (480, 48)], 12, "3A322C", 0.8, dry=0.7)
    return chime(a, rng, 160, 52, lens=(160, 200, 245, 185, 140))


def bamboo(rng):
    a = ground(rng, "EEEDE2", ("DDE0CF", "F6F6EE", "D2D6C0"))
    for x in (40, 105, 350, 420):
        a = stroke(a, rng, [(x, -10), (x + rng.uniform(-12, 12), 240), (x + rng.uniform(-18, 18), 490)], rng.uniform(16, 26),
                   "8A9670", rng.uniform(0.35, 0.6), dry=0.8, taper=(0.1, 0.1))
    for _ in range(10):
        x, y, s = rng.choice((40, 105, 350, 420)), rng.uniform(30, 300), rng.choice((-1, 1))
        a = stroke(a, rng, [(x, y), (x + 40 * s, y + 10), (x + 75 * s, y + 30)], 9, "6F7C54", 0.55, dry=0.5, taper=(0.3, 0.6))
    return chime(a, rng, 230, 110, lens=(160, 200, 240, 185, 140), lean=0.08, ink="3C2E1E")


def storm_coming(rng):
    a = ground(rng, "DCD8D0", ("C4C0B8", "E8E6E0", "B2AEA6"))
    for y, al in ((60, 0.7), (120, 0.5), (30, 0.6)):
        a = wash(a, rng, lambda d, y=y: d.ellipse([-80, y - 70, 560, y + 70], fill=255), "5E5C60", al, blur=34)
    a = stroke(a, rng, [(370, 50), (335, 160), (372, 168), (320, 300)], 6, "F6F4EE", 0.9, dry=0.3, taper=(0.1, 0.4))
    for y in (250, 300, 350):
        a = stroke(a, rng, [(-20, y), (240, y - 30), (500, y - 10)], 5, "7A7874", 0.45, dry=0.7, taper=(0.4, 0.4))
    return chime(a, rng, 150, 40, lean=0.35)


def temple_bell(rng):
    a = ground(rng, "EAE3D6")
    a = stroke(a, rng, [(20, 210), (110, 175), (240, 160), (370, 175), (460, 210)], 26, INK, 0.9, dry=0.55, taper=(0.15, 0.15))
    a = stroke(a, rng, [(130, 160), (180, 100), (300, 100), (350, 160)], 12, "4A423A", 0.6, dry=0.6)
    a = wash(a, rng, lambda d: d.rectangle([130, 200, 350, 440], fill=255), "9A8E80", 0.4, blur=30)
    a = wash(a, rng, lambda d: d.ellipse([215, 250, 265, 310], fill=255), "B0542E", 0.85, blur=10)
    return chime(a, rng, 70, 210, lens=(90, 115, 140, 108, 80), gap=18, w=9)


def harbour_wind(rng):
    a = ground(rng, "E6E6E0", ("D2D6D6", "F2F2EE", "C2C8CA"))
    a = wash(a, rng, lambda d: d.rectangle([0, 300, S, S], fill=255), "6E7E88", 0.45, blur=24)
    for y in range(320, 420, 24):
        a = stroke(a, rng, [(rng.uniform(-30, 60), y), (rng.uniform(380, 500), y + rng.uniform(-6, 6))], 5, "4E5E6A", 0.55, dry=0.7)
    for bx, mh in ((60, 200), (230, 240)):
        a = stroke(a, rng, [(bx, 300), (bx + 70, 310), (bx + 140, 300)], 12, "3A3E42", 0.8, dry=0.5)
        a = stroke(a, rng, [(bx + 70, 304), (bx + 70, 304 - mh)], 3, INK, 0.8, dry=0.3)
    a = wash(a, rng, lambda d: d.ellipse([410, 110, 460, 160], fill=255), "C99A52", 0.8, blur=12)
    return chime(a, rng, 330, 60, lens=(80, 100, 124, 94, 72), gap=18, lean=0.2, w=9)


def lullaby(rng):
    a = ground(rng, "F0EAE4", ("E2D6D4", "F8F4F0", "DCCCCC"))
    a = wash(a, rng, lambda d: d.ellipse([260, 60, 420, 220], fill=255), "D8C08C", 0.35, blur=30)
    a = stroke(a, rng, [(360, 82), (318, 110), (312, 152), (340, 190), (372, 200)], 10, "6A5A50", 0.8, dry=0.4)
    a = wash(a, rng, lambda d: d.rectangle([0, 0, 70, S], fill=255), "B48C94", 0.35, blur=24)
    a = wash(a, rng, lambda d: d.rectangle([420, 0, S, S], fill=255), "B48C94", 0.35, blur=24)
    return chime(a, rng, 190, 60, lens=(130, 165, 200, 155, 115), gap=24, w=11, ink="2E2630")


def night_garden(rng):
    a = ground(rng, "E4E4DA", ("CED4C4", "F0F0E8", "B8C2B0"))
    a = stroke(a, rng, [(-20, 80), (160, 100), (300, 70), (500, 110)], 16, "3A3028", 0.85, dry=0.6, taper=(0.1, 0.2))
    for _ in range(9):
        x, y = rng.uniform(0, S), rng.uniform(60, 140)
        a = wash(a, rng, lambda d, x=x, y=y: d.ellipse([x - 40, y - 22, x + 40, y + 22], fill=255), "5E7452", 0.45, blur=14)
    a = wash(a, rng, lambda d: d.rectangle([0, 380, S, S], fill=255), "4E5E44", 0.5, blur=22)
    for _ in range(14):
        x, y = rng.uniform(20, 460), rng.uniform(180, 380)
        a = wash(a, rng, lambda d, x=x, y=y: d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=255), "C8B040", 0.85, blur=3, ragged=0.2)
    return chime(a, rng, 240, 92, lens=(130, 165, 200, 155, 115), gap=24, w=11)


COVERS = (("80-gable-end", gable_end), ("81-porch-light", porch_light), ("82-bamboo", bamboo),
          ("83-storm-coming", storm_coming), ("84-temple-bell", temple_bell), ("85-harbour-wind", harbour_wind),
          ("86-lullaby", lullaby), ("87-night-garden", night_garden))


def main():
    sheet = Image.new("RGB", (4 * 250 - 10, 4 * 250 - 10), (0x18, 0x18, 0x18))
    for i, (stem, paint) in enumerate(COVERS):
        im = Image.fromarray(np.clip(paint(random.Random(80 + i)), 0, 255).astype(np.uint8))
        im.save(os.path.join(OUT, stem + ".png"), optimize=True)
        sheet.paste(im.resize((240, 240), Image.LANCZOS), ((i % 4) * 250, (i // 4) * 250))
        small = im.resize((80, 80), Image.LANCZOS).quantize(16, method=Image.MEDIANCUT, kmeans=8, dither=Image.NONE)
        sheet.paste(small.convert("RGB").resize((240, 240), Image.NEAREST), ((i % 4) * 250, 500 + (i // 4) * 250))
        print(f"  {stem}")
    stale = os.path.join(OUT, "lights.json")
    if os.path.exists(stale):
        os.remove(stale)
    if len(sys.argv) > 1:
        sheet.save(sys.argv[1])


if __name__ == "__main__":
    main()
