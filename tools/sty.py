#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Makes a pack of arranger styles from tracks/*.txt: one Yamaha style file (.sty, SFF1) a record, in
build/styles/, and build/lofm-1-styles.zip of them all. A style is the record's beat for a keyboard player to
play the tune over: its drums, its bass and its keys' chords, which the keyboard moves to the chord held.
The tune, the bells and the other keyboard's line are not in it, and neither is the record's wear.

What becomes what:
  the section before the loop      Intro A (as many bars as it has, 8 at most)
  each different beat in the loop  Main A, B, C, D (one bar, round and round), and a Fill In that is the same bar
  the first of those, struck once  Ending A
A section with nobody in it but the tune, the bells or the other keyboard is left out, and a record that is
all such sections has no style.

The file's layout (a MIDI file, then a CASM section that says how each channel follows the chord) is not
published by Yamaha: this follows what JJazzLab's reader (YamJJazz, CASMDataReader.java) expects of it. Not yet
loaded into a keyboard.
Usage: python3 tools/sty.py [--check] [OUTDIR]"""
import glob, os, struct, sys, zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import track                                            # the tracks' own reader: a style is made of what it accepts

ROOT = track.ROOT
TPQ, STEP = 480, 120                                    # ticks a quarter note; a step is a sixteenth
CH_DRUMS, CH_BASS, CH_KEYS = 9, 10, 11                  # a style's own channels: 10 the rhythm, 11 the bass, 12 the first chord part
# General MIDI programs: a grand, an electric piano, a reed organ, nylon strings, a vibraphone, a string ensemble, a celesta
VOICE = {"piano": 0, "ep": 4, "organ": 20, "guitar": 24, "vibes": 11, "strings": 48, "celesta": 8, "harmonium": 20, "koto": 107}   # (the harmonium: a reed organ too)
BASS_VOICE = {"pluck": 32, "upright": 32}               # both an upright there: lofm's plucked string is made after one
KIT = {"sticks": 0, "brushes": 40, "darbuka": 0, "dhol": 0, "congas": 0}   # XG's Standard Kit and its Brush Kit (bank 127); the darbuka and dhol on the Standard Kit's congas and toms
# the drums' notes, as core/lofm.c's drum_note gives them over MIDI
KICK, RIM, SNARE, HAT, FOOT, OPEN, RIDE, SHAKER, SLEIGH = 36, 37, 38, 42, 44, 46, 51, 70, 83
STYLE_PARTS = track.PARTS["keys"] | track.PARTS["bass"] | track.PARTS["drums"]


class NoStyle(track.Bad):
    """a record with nothing a style holds: its loop has no keys' chords, no bass and no drums"""


def vlq(n):
    out = [n & 0x7F]
    while n > 0x7F:
        n >>= 7
        out.append(0x80 | (n & 0x7F))
    return bytes(reversed(out))


def step_ticks(t):
    """where each step starts, and the bar's end: the steps go in pairs, the first the longer (as lofm.c's step_secs)"""
    sw, at, out = t["swing"] / 100, 0.0, []
    for s in range(t["bar"]):
        out.append(int(round(at)))
        late = s & 2 if t["swing8"] else s & 1
        at += 2 * STEP * ((1 - sw) if late else sw)
    return out + [t["bar"] * STEP]


def vel(v):
    return max(1, min(127, int(round(v * 127))))


def bar_of(t, beat, parts, struck=False):
    """one bar of a beat as [(tick, channel, note, velocity, ticks long)]; struck: only what falls on the bar's
    first step, held to its end (an ending)"""
    at, b, ev = step_ticks(t), t["beats"][beat], []
    steps = range(1) if struck else range(t["bar"])

    def held(pat, s, part):                             # to the pattern's next note that sounds, or the bar's end
        n = s + 1
        while n < t["bar"] and (struck or pat[n] in ".n"):
            n += 1
        return max(1, int((at[n] - at[s]) * part))

    if parts & track.PARTS["drums"]:
        for s in steps:
            hit = lambda note, v: ev.append((at[s], CH_DRUMS, note, vel(v), min(60, at[s + 1] - at[s] - 1)))
            c = b["kick"][s]
            if c != ".":
                hit(KICK, int(c) / 9)
            c = b["snare"][s]
            if c == "r":
                hit(RIM, 0.55)
            elif c == "s":
                hit(SNARE, 0.55)
            elif c != ".":
                hit(SNARE, int(c) / 9)
            c = b["hat"][s]
            if c == "R":
                hit(RIDE, 0.36)
            elif c == "r":
                hit(RIDE, 0.19)
            elif c == "o":
                hit(OPEN, 0.3)
            elif c != ".":
                hit(HAT, int(c) / 9)
            for line, note, level in (("foot", FOOT, 1.0), ("sleigh", SLEIGH, 0.65), ("shaker", SHAKER, 1.0)):
                if b[line][s] != ".":
                    hit(note, int(b[line][s]) / 9 * level)
    # The pattern is written on C major 7, and the keyboard moves it to the chord held. 'n' (only where the chord
    # is a new one) sounds on the bar's first step alone: at a chord changed mid-bar the keyboard strikes the held
    # note again by itself (the retrigger rule, in CASM below). 'a' (a step below the next chord's root) is the
    # B below: the keyboard cannot know the next chord.
    if parts & track.PARTS["bass"]:
        for s in steps:
            c = b["bass"][s]
            if c != "." and (c != "n" or s == 0):
                ev.append((at[s], CH_BASS, 36 + {"5": 7, "o": 12, "a": -1}.get(c, 0), vel(0.8), held(b["bass"], s, 0.92)))
    if parts & track.PARTS["keys"]:
        for s in steps:
            c = b["comp"][s]
            if c != "." and (c != "n" or s == 0):
                v = vel((0.55 if c == "n" else int(c) / 9) * 0.72)
                ev += [(at[s], CH_KEYS, n, v, held(b["comp"], s, 0.96)) for n in track.chord("Cmaj7", t["voice"])[1]]
    return ev


def plan(t, secs, loop):
    """-> [(the style section's name, bars, the bar's notes)]"""
    out, mains, seen_in = [], [], False
    for i, (s, bars, _ch, _tune, _bell, _arp) in enumerate(secs):
        key = (s["beat"], s["parts"] & STYLE_PARTS)
        if not bar_of(t, *key):
            continue
        if i < loop:
            if not seen_in:
                out.append(("Intro A", min(bars, 8), bar_of(t, *key)))
                seen_in = True
        elif key not in mains and len(mains) < 4:
            mains.append(key)
    if not mains:
        raise NoStyle("nothing in the loop for a style: no keys, bass or drums")
    for k, key in enumerate(mains):
        out.append((f"Main {'ABCD'[k]}", 1, bar_of(t, *key)))
    for k, key in enumerate(mains):
        out.append((f"Fill In {'ABCD'[k] * 2}", 1, bar_of(t, *key)))
    out.append(("Ending A", 1, bar_of(t, *mains[0], struck=True)))
    return out


def ctab(ch, name, bass=False, drums=False):
    """how a channel follows the chord (27 bytes): where it plays, the notes and chords it plays for (all), the
    chord its pattern is written on (C major 7), and the rules"""
    return struct.pack(">B8sBB2s5sBB6BB", ch, name.encode().ljust(8), ch, 0, b"\x0f\xff", b"\x07\xff\xff\xff\xff", 0, 0x02,
                       1 if drums else 0,               # the root: fixed (drums), or moved with the chord's
                       0 if drums else 3 if bass else 2,    # the notes: as written; the melody table with the bass on; the chord table
                       8 if bass else 6,                # roots up to here go up from C, the rest down: G# keeps the bass in A1..G#2, as lofm's
                       0, 127,                          # no limits
                       0 if drums else 4 if bass else 3,    # a chord changed under a held note: struck again (the bass at the new root)
                       0)


def chunk(name, data):
    return name + struct.pack(">I", len(data)) + data


def style(t, secs, loop):
    """-> the .sty file's bytes"""
    six = t["bar"] == 12                                # 6/8: the tempo counts dotted quarters, a MIDI file plain ones
    bar, parts = t["bar"] * STEP, plan(t, secs, loop)
    meta = lambda kind, data: bytes([0xFF, kind]) + vlq(len(data)) + data
    ev = []                                             # (tick, order, bytes): at one tick the note offs, then a marker, then the rest
    for i, e in enumerate([
            meta(0x58, bytes([6, 3, 36, 8] if six else [t["bar"] // 4, 2, 24, 8])),
            meta(0x51, struct.pack(">I", int(round(60e6 / (t["tempo"] * (1.5 if six else 1.0)))))[1:]),
            meta(0x03, t["name"].encode("ascii", "replace")),
            meta(0x06, b"SFF1"), meta(0x06, b"SInt"),
            b"\xf0" + vlq(5) + bytes([0x7E, 0x7F, 0x09, 0x01, 0xF7]),                       # General MIDI on
            b"\xf0" + vlq(8) + bytes([0x43, 0x10, 0x4C, 0x00, 0x00, 0x7E, 0x00, 0xF7])]):   # XG on
        ev.append((0, 2 + i, e))
    # the drums' level on this record (dB) is their volume here: a controller's 40 log10(v / 127) dB
    for ch, msb, prog, vol in ((CH_DRUMS, 127, KIT[t["kit"]], min(127, int(round(100 * 10 ** (t["drums"] / 40))))),
                               (CH_BASS, 0, BASS_VOICE[t["bass"]], 100), (CH_KEYS, 0, VOICE[t["keys"]], 100)):
        ev.append((0, 20 + ch, bytes([0xB0 | ch, 0, msb, 0xB0 | ch, 32, 0, 0xC0 | ch, prog,
                                      0xB0 | ch, 7, vol, 0xB0 | ch, 10, 64, 0xB0 | ch, 91, 40])))
    at = bar                                            # the first bar is the set-up's; the sections follow, a bar line each
    for name, bars, notes in parts:
        ev.append((at, 1, meta(0x06, name.encode())))
        for k in range(bars):
            for tick, ch, note, v, ln in notes:
                on = at + k * bar + tick
                ev.append((on, 30, bytes([0x90 | ch, note, v])))
                ev.append((min(on + ln, at + (k + 1) * bar - 1), 0, bytes([0x80 | ch, note, 0])))
        at += bars * bar
    ev.append((at, 99, meta(0x2F, b"")))
    ev.sort(key=lambda e: (e[0], e[1]))
    trk, now = b"", 0
    for tick, _order, data in ev:
        i = 0                                           # (a channel's set-up is several messages at one tick)
        while i < len(data):
            n = len(data) - i if data[i] >= 0xF0 else 2 if data[i] & 0xF0 == 0xC0 else 3
            trk += vlq(tick - now) + data[i:i + n]
            now, i = tick, i + n
    casm = chunk(b"CASM", chunk(b"CSEG", chunk(b"Sdec", ",".join(p[0] for p in parts).encode())
                                + chunk(b"Ctab", ctab(CH_DRUMS, "Rhythm", drums=True))
                                + chunk(b"Ctab", ctab(CH_BASS, "Bass", bass=True)) + chunk(b"Ctab", ctab(CH_KEYS, "Chord1"))))
    return chunk(b"MThd", struct.pack(">HHH", 0, 1, TPQ)) + chunk(b"MTrk", trk) + casm, parts


README = """LoFM-1's records as arranger styles
===================================

One style file a record, for a Yamaha arranger keyboard (SFF1, the older style format: newer keyboards read it
too). Copy the .sty files to a USB stick and load them as user styles.

A style is the record's beat for you to play the tune over: its drums, its bass and its keys' chords, following
the chords you hold. The tune, the bells and the other keyboard's line are not in it: they are yours. The sounds
are the keyboard's own, so there is no worn record, no wobble and no dust.

In each: Intro A (how the record begins), Main A and on (each beat the record has; the Fill In beside each is
the same bar), and Ending A (one struck bar). The levels are the record's, which are quiet: turn the parts up
in the keyboard's mixer if you want them.

These were made by tools/sty.py from the tracks in https://github.com/stephencummins/fm1-lofm and have not yet
been loaded into a keyboard. Yamaha does not publish the format. If one will not load, or sounds wrong, please
say which keyboard: https://github.com/stephencummins/fm1-lofm/issues

The beats, the chords' patterns and these files: GPL-3.0-only, Stephen Cummins.

"""


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    out = args[0] if args else os.path.join(ROOT, "build", "styles")
    files = sorted(glob.glob(os.path.join(ROOT, "tracks", "*.txt")))    # never tracks/private: a recording is no beat to export
    made, lines = [], []
    try:
        for f in files:
            t, _beats, secs, loop = track.build(f)
            if t["record"]:
                continue
            try:
                data, parts = style(t, secs, loop)
            except NoStyle as e:                            # (a tune and its other keyboard alone: Fur Elise)
                lines.append(f"  {os.path.basename(f):26} {t['name']:26} no style: {e}")
                continue
            made.append((os.path.splitext(os.path.basename(f))[0] + ".sty", data))
            lines.append(f"  {made[-1][0]:26} {t['name']:26} {len(data):5} bytes: {', '.join(p[0] for p in parts)}")
    except track.Bad as e:
        sys.exit(f"sty.py: {e}")
    print("\n".join(lines))
    if "--check" in sys.argv:
        return
    os.makedirs(out, exist_ok=True)
    readme = README + "The records:\n" + "\n".join(lines) + "\n"
    for name, data in made:
        open(os.path.join(out, name), "wb").write(data)
    open(os.path.join(out, "README.txt"), "w").write(readme)
    with zipfile.ZipFile(os.path.join(os.path.dirname(os.path.abspath(out)), "lofm-1-styles.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in made + [("README.txt", readme.encode())]:     # (a fixed date: the same tracks make the same zip)
            z.writestr(zipfile.ZipInfo("lofm-1-styles/" + name, (2026, 1, 1, 0, 0, 0)), data)
    print(f"{len(made)} styles in {os.path.relpath(out)}/ and {os.path.relpath(os.path.dirname(os.path.abspath(out)))}/lofm-1-styles.zip")


if __name__ == "__main__":
    main()
