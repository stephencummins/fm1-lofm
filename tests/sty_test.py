#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""tools/sty.py's styles, read back: each must be a MIDI file a reader can walk, with its sections on bar lines,
every note let go inside its own section, and a CASM section that names the same sections.
Usage: python3 tests/sty_test.py"""
import glob, os, struct, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import sty, track

NAMES = (["Intro A", "Ending A"] + ["Main " + c for c in "ABCD"] + ["Fill In " + c * 2 for c in "ABCD"])
bad = []


def read(data):
    """-> (ticks a quarter, [(tick, bytes)], the CASM section's bytes)"""
    assert data[:8] == b"MThd\0\0\0\6" and struct.unpack(">HH", data[8:12]) == (0, 1)
    assert data[14:18] == b"MTrk"
    n = struct.unpack(">I", data[18:22])[0]
    trk, rest, i, tick, ev = data[22:22 + n], data[22 + n:], 0, 0, []
    while i < len(trk):
        d = 0
        while True:
            d, i = d << 7 | trk[i] & 0x7F, i + 1
            if trk[i - 1] < 0x80:
                break
        tick += d
        st = trk[i]
        assert st >= 0x80, "running status: a style has none"
        if st == 0xFF:
            ln = trk[i + 2]
            assert ln < 0x80
            size = 3 + ln
        elif st == 0xF0:
            size = 2 + trk[i + 1]
            assert trk[i + size - 1] == 0xF7
        else:
            size = 2 if st & 0xF0 in (0xC0, 0xD0) else 3
        ev.append((tick, trk[i:i + size]))
        i += size
    assert i == len(trk) and ev[-1][1] == b"\xff\x2f\x00"
    return struct.unpack(">H", data[12:14])[0], ev, rest


def check(path):
    t, _beats, secs, loop = track.build(path)
    try:
        data, parts = sty.style(t, secs, loop)
    except sty.NoStyle:                                 # nothing in its loop that a style holds: rightly none made
        assert not any(s["parts"] & sty.STYLE_PARTS and sty.bar_of(t, s["beat"], s["parts"] & sty.STYLE_PARTS) for s, *_ in secs[loop:])
        return 0
    tpq, ev, casm = read(data)
    bar = t["bar"] * tpq // 4
    marks = [(tick, e[3:].decode()) for tick, e in ev if e[:2] == b"\xff\x06"]
    assert [m for m in marks[:2]] == [(0, "SFF1"), (0, "SInt")], "the first markers"
    marks = marks[2:]
    assert marks and marks[0][0] == bar and all(m[0] % bar == 0 and m[1] in NAMES for m in marks), "sections on bar lines, known names"
    assert len(set(m[1] for m in marks)) == len(marks) and any(m[1] == "Main A" for m in marks)
    assert all(tick >= bar for tick, e in ev if e[0] & 0xF0 == 0x90), "a note in the set-up's bar"
    ends = [m[0] for m in marks[1:]] + [ev[-1][0]]
    on, notes = {}, 0
    for tick, e in ev:
        if e[0] & 0xF0 == 0x90:
            assert e[0] & 15 in (9, 10, 11) and e[2] > 0 and (e[0], e[1]) not in on, "a note struck twice, or off its channels"
            on[(e[0], e[1])] = next(k for k, end in enumerate(ends) if tick < end)
            notes += 1
        elif e[0] & 0xF0 == 0x80:
            k = on.pop((e[0] | 0x10, e[1]))
            assert tick < ends[k], "a note held over its section's end"
    assert not on and notes, "notes left on, or none"
    # the bass and the keys are written on C major 7: nothing else moves cleanly to another chord
    assert all(e[1] % 12 in (0, 4, 7, 11) for _, e in ev if e[0] in (0x9A, 0x9B)), "a note outside C major 7"
    # the CASM section: one CSEG, its Sdec naming the sections, a Ctab of 27 bytes a channel
    assert casm[:4] == b"CASM" and struct.unpack(">I", casm[4:8])[0] == len(casm) - 8
    cseg = casm[8:]
    assert cseg[:4] == b"CSEG" and struct.unpack(">I", cseg[4:8])[0] == len(cseg) - 8
    body, chans = cseg[8:], []
    assert body[:4] == b"Sdec"
    n = struct.unpack(">I", body[4:8])[0]
    assert body[8:8 + n].decode().split(",") == [m[1] for m in marks] == [p[0] for p in parts], "Sdec and the markers"
    body = body[8 + n:]
    while body:
        assert body[:8] == b"Ctab\0\0\0\x1b"
        c = body[8:35]
        assert 8 <= c[9] <= 15 and c[18] <= 11 and c[19] <= 0x22 and c[20] <= 1 and c[21] <= 5 and c[25] <= 5 and c[26] == 0, "a Ctab's values"
        chans.append(c[0])
        body = body[35:]
    assert chans == [9, 10, 11]
    assert set(track.KEYS) == set(sty.VOICE) and set(track.BASS) == set(sty.BASS_VOICE), "a voice the tracks may ask for has no program"
    return len(marks)


for f in sorted(glob.glob(os.path.join(ROOT, "tracks", "*.txt"))):
    try:
        check(f)
    except Exception as e:                              # (an assert's words, or whatever the reader fell over)
        bad.append(f"FAIL {os.path.basename(f)}: {e!r}, line {e.__traceback__.tb_next.tb_lineno if e.__traceback__.tb_next else '?'}")
print("\n".join(bad) if bad else "sty.py: every style reads back")
sys.exit(1 if bad else 0)
