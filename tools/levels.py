#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Prints a WAV's level and where its energy sits, in 2.5 s pieces: a check on the mix without ears.
Bands: below 120 Hz, 120-500, 500-2k, 2k-6k, above 6k (percent of the piece's energy)."""
import sys, wave
import numpy as np

BANDS = [(20, 120), (120, 500), (500, 2000), (2000, 6000), (6000, 20000)]
brief = "--brief" in sys.argv          # one line a file: the whole of it
for path in [a for a in sys.argv[1:] if a != "--brief"]:
    w = wave.open(path); sr = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, 2).astype(float) / 32768
    m = x.mean(1); sec = int(sr * 2.5)
    print(f"{path}: {len(m) / sr:.1f} s, rms {np.sqrt((m ** 2).mean()):.3f}, peak {np.abs(x).max():.2f}")
    if brief:
        sp = np.abs(np.fft.rfft(m)) ** 2; f = np.fft.rfftfreq(len(m), 1 / sr); tot = sp.sum() + 1e-20
        print("   by band: " + " ".join(f"{100 * sp[(f >= a) & (f < b)].sum() / tot:4.0f}%" for a, b in BANDS))
        continue
    for i in range(0, len(m) - sec + 1, sec):
        s = m[i:i + sec]
        sp = np.abs(np.fft.rfft(s * np.hanning(len(s)))) ** 2; f = np.fft.rfftfreq(len(s), 1 / sr)
        tot = sp.sum() + 1e-20
        print(f"  {i / sr:5.1f} s  rms {np.sqrt((s ** 2).mean()):.3f}  peak {np.abs(s).max():.2f}  "
              + " ".join(f"{100 * sp[(f >= a) & (f < b)].sum() / tot:4.0f}%" for a, b in BANDS))
