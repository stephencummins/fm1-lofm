#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Packs the recordings tools/samples/drums.txt, brushes.txt, vcsl.txt, bass.txt and vsco.txt name (fetched by fetch.sh) into core/lf_samples.c: each
piece mono (a drum's close and overhead microphones mixed), cut from its first sound to the length given, faded out, brought to one
peak, and stored as 4-bit IMA ADPCM (two samples a byte, the earlier in the low nibble; core/lf_smp.c plays it).
Needs ffmpeg (to read FLAC and change the rate) and numpy. Usage: python3 tools/samples/pack.py"""
import os, subprocess, sys
import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
SRC = os.path.join(ROOT, "build", "samples-src")
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
        107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
        4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
        22385, 24623, 27086, 29794, 32767]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]


def read(path, rate):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(rate), "-f", "f32le", "-"],
                         check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype="<f4").astype(np.float64)


def encode(pcm, idx0):
    """-> (bytes, the decoder's output, for measuring)"""
    pred, idx, out, dec = 0, idx0, bytearray((len(pcm) + 1) // 2), np.zeros(len(pcm))
    for i, s in enumerate(pcm):
        step = STEP[idx]
        d = int(s) - pred
        code = 8 if d < 0 else 0
        d = abs(d)
        q = step >> 3
        if d >= step: code |= 4; d -= step; q += step
        if d >= step >> 1: code |= 2; d -= step >> 1; q += step >> 1
        if d >= step >> 2: code |= 1; q += step >> 2
        pred = max(-32768, min(32767, pred - q if code & 8 else pred + q))
        idx = max(0, min(88, idx + INDEX[code & 7]))
        out[i >> 1] |= code << (4 * (i & 1))
        dec[i] = pred
    return bytes(out), dec


def pitch(x, rate):
    """the MIDI note a recording sounds, from how soon it repeats (autocorrelation over its first 0.7 s after the
    strike): the first repeat that is nearly as strong as the strongest, so not a whole number of periods later.
    A bar of metal or a low string may still answer an octave out, so only the note's name is checked"""
    s = x[int(0.05 * rate):int(0.75 * rate)]
    s = s - s.mean()
    f = np.fft.rfft(s, 2 * len(s))
    ac = np.fft.irfft(np.abs(f) ** 2)[:len(s)]
    ac = ac / (len(s) - np.arange(len(s)))
    below = np.where(ac < 0)[0]
    lo, hi = max(int(rate / 2500), int(below[0]) if len(below) else 0), int(rate / 25)
    top = np.max(ac[lo:hi])
    lag = lo + int(np.argmax(ac[lo:hi] > 0.85 * top))
    while lag + 1 < hi and ac[lag + 1] > ac[lag]:
        lag += 1
    a, b, c = ac[lag - 1], ac[lag], ac[lag + 1]                 # the true top of the peak, between samples
    if a - 2 * b + c < 0:
        lag += 0.5 * (a - c) / (a - 2 * b + c)
    return 69 + 12 * np.log2(rate / lag / 440.0)


def lowpass(x, rate, hz):
    """nothing much left above hz (a recording with a great deal up there packs noisily, and the record lets
    little of it through)"""
    X = np.fft.rfft(x)
    X *= 1.0 / np.sqrt(1.0 + (np.fft.rfftfreq(len(x), 1.0 / rate) / hz) ** 8)
    return np.fft.irfft(X, len(x))


def tape(x, rate, down, hz, drive, shelf):
    """a drum as an old tape gives it back: run slow (so lower, and longer), more under 110 Hz, pushed until its
    peaks round, and little left above hz. This is where the drums' warmth is made."""
    x = np.interp(np.arange(0, len(x) - 1, 2 ** (-down / 12.0)), np.arange(len(x)), x)
    if shelf:
        X = np.fft.rfft(x)
        X *= 1.0 + (10 ** (shelf / 20.0) - 1.0) / (1.0 + (np.fft.rfftfreq(len(x), 1.0 / rate) / 110.0) ** 4)
        x = np.fft.irfft(X, len(x))
    x = x / np.max(np.abs(x))
    return lowpass(np.tanh(drive * x) / np.tanh(drive), rate, hz)


def prepare(x, rate, secs, fade):
    peak = np.max(np.abs(x))
    start = max(0, int(np.argmax(np.abs(x) > peak * 0.02)) - rate // 1000)   # 1 ms before the first sound
    x = x[start:start + int(secs * rate)].copy()
    n = max(1, int(len(x) * fade))
    x[-n:] *= np.linspace(1.0, 0.0, n) ** 2
    return np.round(x / np.max(np.abs(x)) * 30000.0)


def prepare_loop(x, rate, secs, at):
    """a held note that goes round: cut from where it has begun to speak (a bow takes its time; a tape keyboard's
    note is there at once), its end blended into what came just before `at` seconds, so that going from the end
    back to there is going on with the same sound, and every such note brought to one loudness, not one peak.
    -> (the samples, the loop's first sample)"""
    w = rate // 20
    env = np.sqrt(np.convolve(x ** 2, np.ones(w) / w, "same"))
    first = int(np.argmax(np.abs(x) > np.max(np.abs(x)) * 0.02))
    start = max(first, int(np.argmax(env > 0.25 * np.max(env[first:first + 2 * rate]))) - rate // 25)
    x = x[start:start + int(secs * rate)].copy()
    n, lp, rise = len(x), int(at * rate), rate // 50
    x[:rise] *= np.linspace(0.0, 1.0, rise)
    k = min(int(0.3 * rate), lp, (n - lp) // 2)
    t = np.linspace(0.0, np.pi / 2, k)
    x[n - k:] = x[n - k:] * np.cos(t) + x[lp - k:lp] * np.sin(t)
    gain = min(0.25 * 30000.0 / np.sqrt(np.mean(x[lp:] ** 2)), 30000.0 / np.max(np.abs(x)))
    return np.round(x * gain), lp


def main():
    pieces = []
    def add(name, rate, x, root, loop=0):
        best = min(range(0, 89, 4), key=lambda i: np.sum((encode(x[:256], i)[1] - x[:256]) ** 2))
        data, dec = encode(x, best)
        snr = 10 * np.log10(np.sum(x ** 2) / max(1.0, np.sum((dec - x) ** 2)))
        note = ""
        if root:
            got = pitch(dec, rate)
            note = f"  sounds {got:6.2f}, root {root}" + ("" if min((got - root) % 12, (root - got) % 12) < 0.5 else "  <-- DISAGREES")
        pieces.append((name, rate, len(x), best, data, root, loop))
        print(f"  {name:11} {rate:6} Hz {len(x) / rate:5.2f} s {len(data):6} B  start index {best:2}  {snr:4.1f} dB{note}")
    for manifest, sub in (("drums.txt", "virt"), ("brushes.txt", "rusty")):
        for line in open(os.path.join(ROOT, "tools", "samples", manifest)):
            if line.startswith("#") or not line.strip(): continue
            name, rate, secs, close, oh, ohl, down, hz, drive, shelf = line.split()
            rate, secs, ohl = int(rate), float(secs), float(ohl)
            a = read(os.path.join(SRC, sub, close.replace("/", "_")), rate)
            b = read(os.path.join(SRC, sub, oh.replace("/", "_")), rate)
            n = min(len(a), len(b))
            add(name, rate, prepare(tape(a[:n] + ohl * b[:n], rate, float(down), float(hz), float(drive), float(shelf)), rate, secs, 0.2), 0)
    for manifest, sub in (("vcsl.txt", "vcsl"), ("bass.txt", "smolken"), ("vsco.txt", "vsco")):
        for line in open(os.path.join(ROOT, "tools", "samples", manifest)):
            if line.startswith("#") or not line.strip(): continue
            name, rate, secs, root, f, *more = [c.strip() for c in line.split("|")]
            rate, secs, root = int(rate), float(secs), int(root)
            x = read(os.path.join(SRC, sub, f.replace("/", "_")), rate)
            if more:                                            # a sixth column: nothing kept above so many Hz
                x = lowpass(x, rate, float(more[0]))
            if len(more) > 1:                                   # a seventh: a held note, going round from so many seconds in
                y, lp = prepare_loop(x, rate, secs, float(more[1]))
                add(name, rate, y, root, lp)
                continue
            add(name, rate, prepare(x, rate, secs, 0.45 if root else 0.2), root)
    with open(os.path.join(ROOT, "core", "lf_samples.c"), "w") as f:
        f.write("/* SPDX-License-Identifier: GPL-3.0-only */\n/* Made by tools/samples/pack.py from tools/samples/"
                "drums.txt, brushes.txt, vcsl.txt, bass.txt and vsco.txt: do not edit. The drums are Virtuosity Drums\n   (Versilian Studios and Karoryfer Samples), the brushes Karoryfer Samples' Big Rusty Drums; the piano, "
                "the bells, the vibraphone and the saxophone are from Versilian Studios' VCSL; the upright bass is\n   D. Smolken's "
                "double bass; the trumpet, the cellos and the violas are from Versilian Studios' VSCO 2 Community Edition. All CC0 1.0. */\n"
                '#include "lf_smp.h"\n\n')
        for name, rate, n, idx0, data, root, loop in pieces:
            f.write(f"static const uint8_t d_{name}[{len(data)}] = {{")
            for i in range(0, len(data), 24):
                f.write("\n    " + ",".join(str(b) for b in data[i:i + 24]) + ",")
            f.write("\n};\n")
        f.write("\nconst LfSmp lf_smp[LF_SMP_N] = {\n")
        for name, rate, n, idx0, data, root, loop in pieces:
            f.write(f"    {{ d_{name}, {n}, {rate}, {idx0}, {root}, {loop} }},   /* LF_{name.upper()} */\n")
        f.write("};\n")
    with open(os.path.join(ROOT, "core", "lf_samples.h"), "w") as f:
        f.write("/* Made by tools/samples/pack.py: do not edit. */\n#ifndef LF_SAMPLES_H\n#define LF_SAMPLES_H\nenum { "
                + ", ".join("LF_" + p[0].upper() for p in pieces) + ", LF_SMP_N };\n#endif\n")
    print(f"core/lf_samples.c: {len(pieces)} pieces, {sum(len(p[4]) for p in pieces)} bytes")


if __name__ == "__main__":
    sys.exit(main())
