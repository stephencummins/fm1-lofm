#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Renders the piano record's tune alone (track 1 of every track compiled, 01-midwinter) and measures the pitch of every note in the sound against the notes written in
build/lf_all_tracks.c: a check that the samples, their zones and the rate they are played at are right.
Usage: python3 tests/pitch_check.py  (after tools/sound.sh has built build/lfwav)"""
import os, re, subprocess, sys, wave
import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
out = os.path.join(ROOT, "build", "pitch_check.wav")
subprocess.run([os.path.join(ROOT, "build", "lfwav"), out, "1", "1", "0", "0", "0.0", "0.0", "8"], check=True, capture_output=True)
w = wave.open(out); sr = w.getframerate()
x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, 2).astype(float).mean(1) / 32768
c = open(os.path.join(ROOT, "build", "lf_all_tracks.c")).read()       # every track compiled; t1 is the piano's (01-midwinter)
t = re.search(r"static const LfTrack t1 = \{ .*?, (\d+), LF_KIT_\w+, LF_KEYS_\w+, \d+, \d+, \d+, ([\d.]+)f, ([\d.]+)f", c)
steps, bpm, swing = int(t.group(1)), float(t.group(2)), float(t.group(3))
secs = [(int(a), n != "0", n) for a, n in re.findall(r"^    \{ (\d+), \d+, \d+, t1_c\d+, (t1_n\d+|0), ", c, re.M)]
bar = 4 * 60 / bpm; pair = bar / (steps / 2)
t_of = lambda st: (st // steps) * bar + ((st % steps) // 2) * pair + (swing * pair if st % 2 else 0)
start, bad, total = 0.9, 0, 0
for bars, has, name in secs:
    if has:
        notes = [tuple(int(v) for v in m) for m in re.findall(r"\{ (\d+), (\d+), (\d+), \d+ \}", re.search(name + r"\[\] = \{(.*?)\};", c).group(1))]
        for at, n, ln in notes:
            t0 = start + t_of(at) + 0.07
            dur = min(0.45, t_of(at + ln) - t_of(at) - 0.05)
            s = x[int(t0 * sr):int((t0 + dur) * sr)]; s = s * np.hanning(len(s))
            sp = np.abs(np.fft.rfft(s, 65536)); f = np.fft.rfftfreq(65536, 1 / sr)
            want = 440 * 2 ** ((n - 69) / 12)
            band = (f > want * 0.7) & (f < want * 1.45)
            got = 69 + 12 * np.log2(f[band][np.argmax(sp[band])] / 440)
            total += 1
            if abs(got - n) >= 0.5:
                bad += 1; print(f"  note {n} at step {at} sounds {got:.2f}")
        break                                    # the first section with a tune is enough
    start += bars * bar
print(f"pitch: {total - bad} of {total} notes sound at the written pitch")
sys.exit(1 if bad or not total else 0)
