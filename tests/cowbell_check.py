#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The two cowbells (the eighth black key, and the last: MORE COWBELL), struck over a record with no part playing:
each is heard, the second a good deal louder, on a record whose drums are turned down as on one whose are not."""
import os, struct, subprocess, sys, wave

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
os.makedirs(os.path.join(ROOT, "build", "sound"), exist_ok=True)
hands = os.path.join(ROOT, "build", "sound", "cowbell-hands.txt")
open(hands, "w").write("1.0 m 7 1\n1.1 m 7 0\n2.0 m 10 1\n2.1 m 10 0\n")
names = [l.split("\t")[1] for l in subprocess.run([os.path.join(ROOT, "build", "lfwav"), "--list"], capture_output=True, text=True, check=True).stdout.splitlines()]
bad = 0
for name in ("FIRST PRESSING", "IN THE BLEAK MIDWINTER"):          # drums as written; drums 9 dB down
    out = os.path.join(ROOT, "build", "sound", "cowbell.wav")
    # (no wow, no dust, no part of the band: only what the hand strikes)
    subprocess.run([os.path.join(ROOT, "build", "lfwav"), out, str(names.index(name)), "1", "0", "0", "0", "0", "0", hands], check=True, capture_output=True)
    w = wave.open(out); sr = w.getframerate(); x = struct.unpack("<%dh" % (w.getnframes() * 2), w.readframes(w.getnframes()))
    peak = lambda a, b: max(abs(v) for v in x[int(a * sr) * 2:int(b * sr) * 2]) / 32768.0
    quiet, one, more = peak(0.6, 1.0), peak(1.0, 1.4), peak(2.0, 2.4)
    ok = quiet < 0.02 and 0.08 < one < 0.5 and more > 1.8 * one
    bad += not ok
    print(f"  {'ok  ' if ok else 'FAIL'} cowbell on {name}: before {quiet:.3f}, cowbell {one:.3f}, more cowbell {more:.3f} ({more / max(one, 1e-9):.1f} times)")
sys.exit(1 if bad else 0)
