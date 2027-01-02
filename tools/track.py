#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Makes core/lf_tracks.c from tracks/*.txt (in file-name order). The format is in tracks/README.md.
It refuses a track that does not add up: a bar of the wrong length, a chord it cannot spell, a pattern too short.
Usage: python3 tools/track.py [--check]"""
import glob, os, re, struct, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PC = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
# a chord's notes for the keys, as steps above its root, in the order they stack. The ninths and thirteenths leave
# the root to the bass.
QUALITY = {
    "": (0, 4, 7), "m": (0, 3, 7), "6": (0, 4, 7, 9), "m6": (0, 3, 7, 9), "69": (4, 7, 9, 2),
    "maj7": (0, 4, 7, 11), "m7": (0, 3, 7, 10), "7": (0, 4, 7, 10), "maj9": (4, 7, 11, 2), "m9": (3, 7, 10, 2),
    "9": (4, 7, 10, 2), "13": (10, 2, 4, 9), "7b9": (4, 7, 10, 1), "7#9": (4, 7, 10, 3), "7#5": (10, 4, 8), "dim": (0, 3, 6),
    "dim7": (0, 3, 6, 9), "m7b5": (0, 3, 6, 10), "sus4": (0, 5, 7), "sus2": (0, 2, 7), "7sus4": (0, 5, 7, 10),
    "add9": (0, 4, 7, 2),
}
SHOTS = ["tree", "pond", "lot", "walk", "flakes", "window", "snowman", "sleigh", "night", "bleak", "cover"]                       # the picture: core/lf_scene.h
KEYS = ["piano", "ep", "organ", "guitar", "vibes", "strings", "celesta", "harmonium", "koto"]    # core/lofm.h: LF_KEYS_*, in its order
KITS = ["sticks", "brushes", "darbuka", "dhol", "congas"]        # LF_KIT_* (darbuka, dhol, harmonium, tumbi: Lo-FM 0.5; koto, shamisen, kokyu, congas: 0.6)
BASS = ["pluck", "upright"]                                      # LF_BASS_*
LEAD = ["keys", "trumpet", "vibes", "sax", "tumbi", "koto", "shamisen", "kokyu"]                              # LF_LEAD_*
WEATHER = ["none", "rain", "snow", "bubbles", "smoke", "motes"]   # core/lf_scene.h: LF_WX_*, in its order
LIGHTS = ["flicker", "twinkle", "pulse", "glow"]                 # LF_LIGHT_*: 1 on
BEATS = {16: 4, 12: 2, 20: 5}                                   # beats in a bar, by its steps
PARTS = {"keys": 1, "bass": 2, "drums": 4, "tune": 8, "bells": 16, "arp": 32, "all": 63, "none": 0}
PATTERN = {"kick": "123456789", "snare": "123456789rs", "hat": "123456789oRr", "foot": "123456789",
           "shaker": "123456789", "sleigh": "123456789", "comp": "123456789n", "bass": "R5oan"}


class Bad(Exception):
    pass


def pc_of(name):
    m = re.fullmatch(r"([A-G])([#b]?)", name)
    if not m:
        raise Bad(f"'{name}' is not a note name")
    return (PC[m.group(1)] + {"": 0, "#": 1, "b": -1}[m.group(2)]) % 12


def chord(sym, low):
    """-> (the bass's note, the keys' notes): the keys' notes stacked upward from `low`, in the turn of the chord
    that sits nearest the middle of the keys' range"""
    m = re.fullmatch(r"([A-G][#b]?)([^/]*)(?:/([A-G][#b]?))?", sym)
    if not m or m.group(2) not in QUALITY:
        raise Bad(f"'{sym}' is not a chord this knows (it knows: {' '.join(q or 'major' for q in QUALITY)})")
    root, tones = pc_of(m.group(1)), QUALITY[m.group(2)]
    best = None
    for turn in range(len(tones)):
        notes, at = [], low
        for t in tones[turn:] + tones[:turn]:
            n = at + ((root + t - at) % 12)
            notes.append(n)
            at = n + 1
        score = abs((notes[0] + notes[-1]) / 2 - (low + 6))
        if best is None or score < best[0]:
            best = (score, notes)
    b = pc_of(m.group(3)) if m.group(3) else root
    return 33 + ((b - 33) % 12), best[1]


def notes(text, steps, what):
    """'A4:6 Bb4:2 -:8 | ...' -> [(at, note, len, vel)], and how many bars"""
    out, bars = [], [b for b in text.split("|")]
    if bars and not bars[-1].strip():
        bars.pop()
    base = 0                                            # (a note may run over the bar line: bars are then written together)
    for bi, b in enumerate(bars):
        at = 0
        for tok in b.split():
            m = re.fullmatch(r"(?:([A-G][#b]?)(-?\d)|-):(\d+)(?:@([1-9]))?", tok)
            if not m:
                raise Bad(f"{what}, bar {bi + 1}: '{tok}' is not NOTE:STEPS (as A4:6, Bb4:2@7, or -:4 for a rest)")
            ln = int(m.group(3))
            if m.group(1):
                n = pc_of(m.group(1)) + 12 * (int(m.group(2)) + 1)
                if not 21 <= n <= 108 or not 1 <= ln <= 255:
                    raise Bad(f"{what}, bar {bi + 1}: '{tok}' is out of range")
                out.append((base + at, n, ln, int(m.group(4) or 6)))
            at += ln
        if at == 0 or at % steps:
            raise Bad(f"{what}, bar {bi + 1} is {at} steps long, not {steps}" + ("" if at < steps else f" or a multiple of {steps}"))
        base += at
    return out, base // steps


def parse(path):
    t = {"name": None, "credit": "", "bar": 16, "tempo": 76.0, "swing": 58.0, "kit": "sticks", "keys": "piano",
         "voice": 52, "loop": None, "swing8": 0, "record": None, "shot": "tree", "drums": 0.0, "bass": "pluck", "lead": "keys", "weather": "none", "lights": [],
         "beats": {}, "sections": []}
    cur, where = None, ""
    for ln, raw in enumerate(open(path), 1):
        line = "" if raw.lstrip().startswith("#") else re.sub(r"\s#\s.*$", "", raw).rstrip()   # (a sharp is not a comment)
        if not line.strip():
            continue
        try:
            key, _, rest = line.strip().partition(" ")
            rest = rest.strip()
            if not line[0].isspace():
                cur = None
                if key in ("name", "credit", "kit", "keys", "loop", "shot", "bass", "lead", "weather"):
                    t[key] = rest
                elif key == "light":                    # "light FFD26A flicker": a colour of the cover, and how it changes
                    w = rest.split()
                    if len(w) != 2 or not re.fullmatch(r"[0-9A-Fa-f]{6}", w[0]) or w[1] not in LIGHTS:
                        raise Bad("light is a colour of the cover (six figures, as FFD26A), then " + ", ".join(LIGHTS[:-1]) + " or " + LIGHTS[-1])
                    t["lights"].append((w[0].upper(), w[1]))
                elif key in ("bar", "voice"):
                    t[key] = int(rest)
                elif key in ("tempo", "drums"):
                    t[key] = float(rest)
                elif key == "record":                   # "record loops/NAME.adpcm 8": a recording, and how many bars it is
                    w = rest.split()
                    if len(w) != 2 or not w[1].isdigit() or not 1 <= int(w[1]) <= 64:
                        raise Bad("record is a file made by tools/loops.py, then how many bars long it is")
                    t["record"] = (w[0], int(w[1]))
                elif key == "swing":                    # "swing 66 eighths": the eighths swing, not the sixteenths
                    w = rest.split()
                    t["swing"] = float(w[0])
                    if len(w) > 1:
                        if w[1] not in ("eighths", "sixteenths"):
                            raise Bad("swing is a number, then 'eighths' or 'sixteenths' if you say which")
                        t["swing8"] = int(w[1] == "eighths")
                elif key == "beat":
                    cur = t["beats"][rest] = {"_kind": "beat"}
                elif key == "section":
                    w = rest.split()
                    cur = {"_kind": "section", "name": w[0], "beat": None, "parts": 63, "chords": "", "tune": "", "bells": "", "arp": ""}
                    i = 1
                    while i < len(w):
                        if w[i] == "like":
                            src = next((s for s in t["sections"] if s["name"] == w[i + 1]), None)
                            if not src:
                                raise Bad(f"section '{w[i + 1]}' is not written yet")
                            cur.update({k: src[k] for k in ("beat", "parts", "chords", "tune", "bells", "arp")})
                            i += 2
                        elif w[i] == "beat":
                            cur["beat"] = w[i + 1]
                            i += 2
                        elif w[i] == "parts":
                            cur["parts"] = 0
                            i += 1
                            while i < len(w) and w[i] in PARTS:
                                cur["parts"] |= PARTS[w[i]]
                                i += 1
                        else:
                            raise Bad(f"'{w[i]}' is not 'like', 'beat' or 'parts'")
                    t["sections"].append(cur)
                else:
                    raise Bad(f"'{key}' is not a setting, 'beat' or 'section'")
            elif cur is None:
                raise Bad("an indented line outside a beat or a section")
            elif cur["_kind"] == "beat":
                if key not in PATTERN:
                    raise Bad(f"'{key}' is not a beat's line ({' '.join(PATTERN)})")
                cur[key] = rest
            else:
                if key not in ("chords", "tune", "bells", "arp"):
                    raise Bad(f"'{key}' is not a section's line (chords, tune, bells, arp)")
                if key in ("tune", "bells", "arp") and cur.get("_own_" + key) is None:
                    cur[key] = ""            # a copied section's line is replaced, not added to
                    cur["_own_" + key] = 1
                if key == "chords" and cur.get("_own_chords") is None:
                    cur["chords"] = ""
                    cur["_own_chords"] = 1
                cur[key] += (" | " if cur[key].strip() and not cur[key].rstrip().endswith("|") else " ") + rest   # a new line is a new bar
        except (Bad, ValueError, IndexError) as e:
            raise Bad(f"{os.path.basename(path)}:{ln}: {e}")
    return t


def build(path):
    t, base = parse(path), os.path.basename(path)
    steps = t["bar"]
    try:
        if not t["name"]:
            raise Bad("no name")
        if steps not in (12, 16, 20):
            raise Bad("bar must be 16 (four beats), 12 (two beats of three) or 20 (five beats)")
        if t["kit"] not in KITS or t["keys"] not in KEYS:
            raise Bad("kit is " + ", ".join(KITS) + "; keys is " + ", ".join(KEYS))
        if t["bass"] not in BASS or t["lead"] not in LEAD:
            raise Bad("bass is " + " or ".join(BASS) + "; lead is " + ", ".join(LEAD))
        if not -24.0 <= t["drums"] <= 6.0:
            raise Bad("drums is how loud the drums are, in dB: -24 to 6 (0 if left out)")
        if t["weather"] not in WEATHER:
            raise Bad("weather is one of: " + ", ".join(WEATHER))
        if len(t["lights"]) > 4:
            raise Bad("a cover has four lights at most")
        if t["shot"] not in SHOTS:
            raise Bad("shot is one of: " + ", ".join(SHOTS))
        if t["record"]:                                 # its length and its bars give the tempo
            f = os.path.join(os.path.dirname(path), t["record"][0])
            if not os.path.isfile(f):
                raise Bad(f"record: no file {t['record'][0]}")
            raw = open(f, "rb").read()
            if raw[:4] != b"LFA1" or len(raw) < 12:
                raise Bad(f"record: {t['record'][0]} was not made by tools/loops.py")
            rate, idx0, _, n = struct.unpack("<HBBI", raw[4:12])
            if len(raw) - 12 != (n + 1) // 2:
                raise Bad(f"record: {t['record'][0]} is cut short")
            t["rec"] = (raw[12:], n, rate, idx0)
            t["tempo"] = t["record"][1] * BEATS[steps] * 60 / (n / rate)
        if not 40 <= t["tempo"] <= 200 or not 50 <= t["swing"] <= 70:
            raise Bad("tempo is 40..200, swing 50..70")
        if t["swing8"] and steps == 12:
            raise Bad("the eighths swing only in a bar of 16 or 20")
        if not t["beats"] or not t["sections"]:
            raise Bad("a track needs a beat and a section")
        beats = list(t["beats"])
        for name, b in t["beats"].items():
            for k, ok in PATTERN.items():
                p = b.setdefault(k, "." * steps)
                if len(p) != steps or any(c not in ok + "." for c in p):
                    raise Bad(f"beat {name}: {k} '{p}' must be {steps} of '{ok}' or '.'")
        secs = []
        for s in t["sections"]:
            what = f"section {s['name']}"
            if s["beat"] is None:
                s["beat"] = beats[0]
            if s["beat"] not in t["beats"]:
                raise Bad(f"{what}: no beat called '{s['beat']}'")
            ch, last = [], None
            bars = [b.split() for b in s["chords"].split("|")]
            if bars and not bars[-1]:
                bars.pop()
            for bi, b in enumerate(bars):
                if len(b) not in (1, 2):
                    raise Bad(f"{what}, bar {bi + 1}: one chord or two, not {len(b)}")
                for sym in (b if len(b) == 2 else b * 2):
                    if sym == "%":
                        if last is None:
                            raise Bad(f"{what}: '%' with no chord before it")
                    else:
                        last = chord(sym, t["voice"])
                    ch.append(last)
            if not 1 <= len(bars) <= 64:
                raise Bad(f"{what}: {len(bars)} bars of chords (1..64)")
            tune, tb = notes(s["tune"], steps, what + " tune")
            bell, bb = notes(s["bells"], steps, what + " bells")
            arp, ab = notes(s["arp"], steps, what + " arp")
            if max(tb, bb, ab) > len(bars):
                raise Bad(f"{what}: {max(tb, bb, ab)} bars of notes over {len(bars)} bars of chords")
            secs.append((s, len(bars), ch, tune, bell, arp))
        loop = 0
        if t["loop"]:
            names = [s["name"] for s in t["sections"]]
            if t["loop"] not in names:
                raise Bad(f"loop: no section called '{t['loop']}'")
            loop = names.index(t["loop"])
    except Bad as e:
        raise Bad(f"{base}: {e}" if not str(e).startswith(base) else str(e))
    return t, beats, secs, loop


def emit(tracks, covers=None):
    o = ["/* SPDX-License-Identifier: GPL-3.0-only */", "/* Made by tools/track.py from the files in tracks/: do not edit. */",
         '#include "lofm.h"', ""]
    for ti, (t, beats, secs, loop) in enumerate(tracks):
        p = f"t{ti}"
        o.append(f"/* {t['name']} */")
        o.append(f"static const LfBeat {p}_beat[] = {{")
        for b in beats:
            bb = t["beats"][b]
            o.append("    { " + ", ".join(f'"{bb[k]}"' for k in ("kick", "snare", "hat", "foot", "shaker", "sleigh", "comp", "bass")) + f" }},   /* {b} */")
        o.append("};")
        for si, (s, bars, ch, tune, bell, arp) in enumerate(secs):
            o.append(f"static const LfChord {p}_c{si}[] = {{ " + ", ".join(
                "{ %d, { %s } }" % (r, ", ".join(str(n) for n in (ns + [0] * 4)[:4])) for r, ns in ch) + " };")
            for nm, arr in (("n", tune), ("b", bell), ("a", arp)):
                if arr:
                    o.append(f"static const LfNote {p}_{nm}{si}[] = {{ " + ", ".join("{ %d, %d, %d, %d }" % x for x in arr) + " };")
        o.append(f"static const LfSection {p}_sec[] = {{")
        for si, (s, bars, ch, tune, bell, arp) in enumerate(secs):
            o.append(f"    {{ {bars}, {beats.index(s['beat'])}, {s['parts']}, {p}_c{si}, "
                     + (f"{p}_n{si}, {len(tune)}, " if tune else "0, 0, ") + (f"{p}_b{si}, {len(bell)}, " if bell else "0, 0, ")
                     + (f"{p}_a{si}, {len(arp)}" if arp else "0, 0") + f" }},   /* {s['name']} */")
        o.append("};")
        rec = "0, 0"
        if t.get("rec"):
            data, n, rate, idx0 = t["rec"]
            o.append(f"static const uint8_t {p}_recd[] = {{")
            o.extend("    " + ",".join(str(b) for b in data[i:i + 40]) + "," for i in range(0, len(data), 40))
            o.append("};")
            o.append(f"static const LfSmp {p}_rec = {{ {p}_recd, {n}, {rate}, {idx0}, 0 }};")
            rec = f"&{p}_rec, {t['record'][1]}"
        esc = lambda x: x.replace("\\", "\\\\").replace('"', '\\"')
        o.append(f'static const LfTrack {p} = {{ "{esc(t["name"])}", "{esc(t["credit"])}", {t["bar"]}, '
                 f'LF_KIT_{t["kit"].upper()}, LF_KEYS_{t["keys"].upper()}, {len(secs)}, {loop}, {t["swing8"]}, '
                 f'{t["tempo"]:.4f}f, {t["swing"] / 100:.3f}f, {p}_beat, {p}_sec, {rec}, {SHOTS.index(t["shot"])}, {10 ** (t["drums"] / 20):.4f}f, '
                 f'LF_BASS_{t["bass"].upper()}, LF_LEAD_{t["lead"].upper()} }};')
        o.append("")
    covers = covers or [None] * len(tracks)
    for i, c in enumerate(covers):                          # a cover, as a record's file keeps it (core/lf_rec.h)
        if c:
            o.append(f"static const uint8_t t{i}_cover[] = {{")
            o.extend("    " + ",".join(str(b) for b in c[k:k + 40]) + "," for k in range(0, len(c), 40))
            o.append("};")
    fx = [fx_of(tracks[i][0], c) for i, c in enumerate(covers)]
    for i, f in enumerate(fx):                              # and what moves on it
        if f:
            o.append(f"static const uint8_t t{i}_fx[] = {{ " + ",".join(str(b) for b in f) + " };")
    o.append("const uint8_t *const lf_fx[] = { " + ", ".join(f"t{i}_fx" if f else "0" for i, f in enumerate(fx)) + " };")
    o.append("const LfTrack *const lf_tracks[] = { " + ", ".join(f"&t{i}" for i in range(len(tracks))) + " };")
    o.append("const uint8_t *const lf_covers[] = { " + ", ".join(f"t{i}_cover" if c else "0" for i, c in enumerate(covers)) + " };")
    o.append(f"const int lf_ntracks = {len(tracks)};")
    return "\n".join(o) + "\n"


def crc32(b):
    import zlib
    return zlib.crc32(b) & 0xFFFFFFFF


def cover_of(path):
    """A cover picture as the record keeps it: 16 colours and 80 x 80 pixels (core/lf_rec.h); None without a file."""
    if not path or not os.path.isfile(path):
        return None
    from PIL import Image
    im = Image.open(path).convert("RGB")
    if im.size != (80, 80):
        side = min(im.size)
        im = im.crop(((im.width - side) // 2, (im.height - side) // 2, (im.width + side) // 2, (im.height + side) // 2))
        # a master that is the cover's own pixels enlarged a whole number of times comes back exactly; any other is averaged down
        im = im.resize((80, 80), Image.BOX if side % 80 == 0 else Image.LANCZOS)
    if len(im.getcolors(6400) or range(17)) <= 16:          # 16 colours or fewer: the cover's own, untouched
        q = im.convert("P", palette=Image.ADAPTIVE, colors=16, dither=Image.NONE)
    else:                                                   # more: the 16 that suit it best (k-means from a median cut)
        q = im.quantize(16, method=Image.MEDIANCUT, kmeans=8, dither=Image.NONE)
    pal = (q.getpalette() or [])[:48] + [0] * 48
    out = bytearray()
    for i in range(16):
        r, g, b = pal[3 * i:3 * i + 3]
        out += struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3)
    px = list(q.getdata())
    for i in range(0, 6400, 2):
        out.append((px[i] & 15) << 4 | (px[i + 1] & 15))
    return bytes(out)


JPEG = b"\xff\xd8"


def smooth_or(stem):
    """A record's cover for its file: the smooth one (tools/smooth_covers.py) if it has one, else the 80 x 80 one."""
    path = os.path.join(ROOT, "tracks", "covers", "smooth", stem + ".jpg")
    if os.path.exists(path):
        return open(path, "rb").read()
    return cover_of(os.path.join(ROOT, "tracks", "covers", stem + ".png"))


def fx_of(t, cover):
    """What moves on a cover, as the record keeps it after the cover (core/lf_rec.h); nothing if nothing does."""
    if not cover or (t["weather"] == "none" and not t["lights"]):
        return b""
    if cover[:2] == JPEG and t["lights"]:
        raise Bad(f"{t['name']}: lights need the 16 colours, and its cover is a smooth one")
    if cover[:2] == JPEG:
        return b"FX" + bytes([WEATHER.index(t["weather"]), 0])
    pal = struct.unpack("<16H", cover[:32])
    used = {b >> 4 for b in cover[32:]} | {b & 15 for b in cover[32:]}
    out = bytearray(b"FX" + bytes([WEATHER.index(t["weather"]), len(t["lights"])]))
    for hexa, how in t["lights"]:
        r, g, b = int(hexa[0:2], 16), int(hexa[2:4], 16), int(hexa[4:6], 16)
        v = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
        at = [i for i in sorted(used) if pal[i] == v]
        if not at:
            have = " ".join(f"{(p >> 11) * 255 // 31:02X}{(p >> 5 & 63) * 255 // 63:02X}{(p & 31) * 255 // 31:02X}" for p in (pal[i] for i in sorted(used)))
            raise Bad(f"{t['name']}: light {hexa}: the cover has no such colour (it has: {have})")
        out += bytes([at[0], LIGHTS.index(how) + 1])
    return bytes(out)


def pack(track, cover=None):
    """One track as a record's file (core/lf_rec.h): what the record store sends to an FM-1."""
    t, beats, secs, loop = track
    if t.get("rec"):
        raise Bad(f"{t['name']}: a track with a recording cannot be a record's file")
    steps = t["bar"]
    body = bytearray(44)                                    # the header, filled in at the end
    def put(b, even=False):
        if even and len(body) & 1:
            body.append(0)
        at = len(body)
        body.extend(b)
        return at
    name = put(t["name"].encode("ascii") + b"\0")
    credit = put(t["credit"].encode("ascii") + b"\0")
    pats = {}
    def pat(x):                                             # the same pattern is kept once
        if x not in pats:
            pats[x] = put(x.encode("ascii") + b"\0")
        return pats[x]
    btab = b"".join(struct.pack("<8H", *(pat(t["beats"][b][k]) for k in ("kick", "snare", "hat", "foot", "shaker", "sleigh", "comp", "bass")))
                    for b in beats)
    stab = bytearray()
    for s, bars, ch, tune, bell, arp in secs:
        c = put(b"".join(bytes([r] + (ns + [0] * 4)[:4]) for r, ns in ch))
        where = []
        for arr in (tune, bell, arp):
            where += [put(b"".join(struct.pack("<HBBBB", a, n, l, v, 0) for a, n, l, v in arr), even=True) if arr else 0, len(arr)]
        stab += struct.pack("<BBBBH6HH", bars, beats.index(s["beat"]), s["parts"], 0, c, *where, 0)
    b_at = put(btab, even=True)
    s_at = put(stab, even=True)
    smooth = bool(cover) and cover[:2] == JPEG
    c_at = put((b"JP" + struct.pack("<H", len(cover)) if smooth else b"") + cover, even=True) if cover else 0
    put(fx_of(t, cover), even=smooth and t["weather"] != "none")                                    # straight after the cover
    if t["shot"] == "cover" and not cover:
        raise Bad(f"{t['name']}: shot cover, and no picture in tracks/covers")
    if len(body) > 8192:
        raise Bad(f"{t['name']}: {len(body)} bytes as a record: 8192 is the most")
    f32 = lambda text: struct.pack("<f", float(text))        # the same figures the C has (emit below)
    body[12:44] = (bytes([steps, KITS.index(t["kit"]), KEYS.index(t["keys"]), len(secs),
                          loop, t["swing8"], len(beats), SHOTS.index(t["shot"])])
                   + f32(f"{t['tempo']:.4f}") + f32(f"{t['swing'] / 100:.3f}") + f32(f"{10 ** (t['drums'] / 20):.4f}")
                   + struct.pack("<5HBB", name, credit, b_at, s_at, c_at, BASS.index(t["bass"]), LEAD.index(t["lead"])))
    body[0:8] = b"LFR1" + struct.pack("<HH", len(body), 2 if smooth else 1)
    body[8:12] = struct.pack("<I", crc32(bytes(body[12:])))
    return bytes(body)


def main():
    files = glob.glob(os.path.join(ROOT, "tracks", "*.txt"))
    if not os.environ.get("LOFM_PUBLIC"):                   # tracks/private: not in the repo, and never in a release
        files += glob.glob(os.path.join(ROOT, "tracks", "private", "*.txt"))
    files.sort(key=os.path.basename)
    try:
        tracks = [build(f) for f in files]
    except Bad as e:
        sys.exit(f"track.py: {e}")
    if "--check" not in sys.argv:
        # The firmware carries only the records named in tracks/builtin.list (core/lf_tracks.c, with their covers):
        # the rest reach an FM-1 from the record store, as files. This computer's tools and tests are given every
        # track compiled (build/lf_all_tracks.c).
        stem = lambda f: os.path.splitext(os.path.basename(f))[0]
        cover = lambda f: cover_of(os.path.join(ROOT, "tracks", "covers", stem(f) + ".png"))
        own = [l.split("#")[0].strip() for l in open(os.path.join(ROOT, "tracks", "builtin.list"))]
        own = [s for s in own if s]
        missing = [s for s in own if s not in map(stem, files)]
        if missing or not own:
            sys.exit(f"track.py: tracks/builtin.list: {', '.join(missing) or 'no record named'}")
        mine = [(f, tr) for f, tr in zip(files, tracks) if stem(f) in own]
        mine.sort(key=lambda x: own.index(stem(x[0])))
        os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
        open(os.path.join(ROOT, "core", "lf_tracks.c"), "w").write(emit([tr for _, tr in mine], [cover(f) for f, _ in mine]))
        open(os.path.join(ROOT, "build", "lf_all_tracks.c"), "w").write(emit(tracks).replace('#include "lofm.h"', '#include "../core/lofm.h"'))
        out = os.path.join(ROOT, "build", "records")           # and each as a record's file, with its cover if it has one
        os.makedirs(out, exist_ok=True)
        for f, tr in zip(files, tracks):
            if "private" in f or tr[0].get("rec"):
                continue
            stem = os.path.splitext(os.path.basename(f))[0]
            try:
                rec = pack(tr, smooth_or(stem))
            except Bad as e:
                sys.exit(f"track.py: {e}")
            open(os.path.join(out, stem + ".lfr"), "wb").write(rec)
    for f, (t, beats, secs, loop) in zip(files, tracks):
        bars = sum(s[1] for s in secs)
        secs_long = bars * BEATS[t["bar"]] * 60 / t["tempo"]
        print(f"  {os.path.basename(f):22} {t['name']:26} {bars:3} bars, {secs_long:5.0f} s, {len(secs)} sections, back to '{secs[loop][0]['name']}'")


if __name__ == "__main__":
    main()
