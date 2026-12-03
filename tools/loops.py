#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Makes a recording into a record LoFM-1 can play whole: one channel, a low rate, 4-bit ADPCM, in tracks/private/loops/NAME.adpcm
(12 bytes of heading: "LFA1", the rate, the decoder's first index, how many samples; then the sound).
A track plays it with its 'record' line (tracks/README.md). Needs ffmpeg and numpy; run by hand, the result is kept.
Usage: python3 tools/loops.py IN.wav NAME [RATE]     (RATE 8000 unless given)"""
import os, struct, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "samples"))
from pack import read, encode

src, name = sys.argv[1], sys.argv[2]
rate = int(sys.argv[3]) if len(sys.argv) > 3 else 8000
x = read(src, rate)
x = x / np.abs(x).max() * 0.9
pcm = np.round(x * 32767).astype(int)
idx0 = 30
data, dec = encode(pcm, idx0)
err = dec / 32767 - x
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tracks", "private", "loops", name + ".adpcm")
open(out, "wb").write(b"LFA1" + struct.pack("<HBBI", rate, idx0, 0, len(pcm)) + data)
print(f"{name}: {len(pcm) / rate:.3f} s at {rate} Hz, {len(data) + 12} B, "
      f"{10 * np.log10((x ** 2).mean() / (err ** 2).mean()):.1f} dB over the coding's noise")
