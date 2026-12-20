#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Three record packs, one for each of the music AISLING plays in SESH: TURF SMOKE (Irish, tracks/10-15),
TULIP GLASS (Turkish, tracks/92-97) and MUSTARD FIELD (Punjabi, tracks/30-35). All Lo-FM's own tunes, written by
hand here; this writes the track files.

Lo-FM has no fiddle or ney, so each pack suggests its music with what it has; the darbuka, the dhol, the tumbi and
the harmonium are Lo-FM 0.5's (TULIP GLASS and MUSTARD FIELD need 0.5):
- TURF SMOKE: the old modes (Dorian, Mixolydian, Aeolian), slow airs, a jig in six-eight and a reel taken slowly;
  a nylon guitar, a piano and the tape strings, the glockenspiel as a harp's high strings.
- TULIP GLASS: the makams Hicaz, Kurdi, Nihavend and Ussak as near as twelve notes come (Ussak's second is a little
  flat of the B played here), over Duyek (dum tek . tek dum . tek .) and Sofyan (dum . tek ka) on the darbuka;
  a soprano saxophone, the strings as an arabesk section, a nylon guitar for the oud.
- MUSTARD FIELD: inspired by Punjabi folk and bhangra. The dhol's chaal laid back (eight swung strokes, the bass on
  1, 6 and 7), chords on the off-beats as a harmonium pumps them, a tumbi with the tune in two, and the glockenspiel
  picking a tumbi's riff (the flat seventh, the home note six times, the second); Bhairavi (Phrygian), Pahari (the major
  pentatonic) and the minor's i and flat VII. Nothing sacred, no names of people or castes.
Usage: python3 tools/three_tracks.py"""
import os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from track import QUALITY  # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tracks")
PC = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
SHARP = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]

BEATS = {
    # Irish: an air or a reel in four, brushes; a jig in six-eight
    "reel": dict(kick="2.......1.......", snare="....2.......2...", hat="1.1.1.1.1.1.1.11",
                 comp="6.......n.......", bass="R.......5...a..."),
    "air": dict(kick="2...............", snare="........2.......", hat="1...1...1...1...",
                comp="6.......n.......", bass="R.......5......."),
    "jig": dict(kick="2.....1.....", snare="......2.....", hat="1.1.1.1.1.1.",
                comp="6.....n.....", bass="R.....5....."),
    # Turkish: Duyek (D.T...T.D...T... with ka between), Sofyan (D...T.k. twice), six-eight
    "duyek": dict(kick="3.......3.......", snare="..3.r.3...r.3.r.", hat="1...1...1...1...",
                  comp="6.......n.......", bass="R.......5......."),
    "sofyan": dict(kick="3.......3.......", snare="....3.r.....3.r.", shaker="..1...1...1...1.",
                   comp="6...n...6...n...", bass="R.......5......."),
    "six": dict(kick="3.....3.....", snare="....2.....2.", hat="1.1.1.1.1.1.",
                comp="6.....n.....", bass="R.....5....."),
    # Punjabi: chaal, eight swung eighths, the bass on 1, 6 and 7; the organ on the off-beats
    "chaal": dict(kick="3.........3.3...", snare="..r.r.r.r.....r.", hat="1.1.1.1.1.1.1.1.",
                  comp="..5...5...5...5.", bass="R.........5.R..."),
    "brush": dict(kick="2.......1.......", snare="....2.......2...", hat="1.1.1.1.1.1.1.1.",
                  comp="5.......n.......", bass="R.......5......."),
    "dadra": dict(kick="3.....2.....", snare="....2.....r.", hat="1.1.1.1.1.1.",
                  comp="..4.4...4.4.", bass="R.....5....."),
}


def tones(sym):
    """A chord's notes, root first: (pitch classes)."""
    m = re.fullmatch(r"([A-G])([#b]?)([^/]*)(/.*)?", sym)
    root = (PC[m.group(1)] + {"": 0, "#": 1, "b": -1}[m.group(2)]) % 12
    return [(root + i) % 12 for i in QUALITY[m.group(3)]], root


def arp(chords, steps, octave=5, at=4):
    """The other keyboard, a few notes of each bar's (first) chord in its second half: a harp's or a piano's."""
    out = []
    for bar in chords.split("|"):
        pcs, root = tones(bar.split()[0])
        notes = [root] + [p for p in pcs if p != root][:2]
        half = steps // 2
        each = half // 3
        toks = [f"-:{steps - 3 * each}"] + [f"{SHARP[p]}{octave + (1 if p < notes[0] else 0)}:{each}@{at}" for p in notes]
        out.append(" ".join(toks))
    return out


def lines(key, bars, per=4):
    return [f"  {key:<6} " + " | ".join(b.strip() for b in bars[i:i + per]) for i in range(0, len(bars), per)]


def bars_of(s):
    return [b.strip() for b in s.split("|")]


def write(r):
    steps = r["bar"]
    head = [f"# {r['name'].title()}: a tune of Lo-FM's own, for the {r['pack']} pack. {r['about']}",
            "# Written by tools/three_tracks.py.",
            f"name    {r['name']}", "credit  Lo-FM", "shot    cover"]
    if r.get("weather"):
        head.append(f"weather {r['weather']}")
    for l in r.get("lights", []):
        head.append(f"light   {l}")
    head += [f"bar     {steps}", f"tempo   {r['tempo']}", f"swing   {r.get('swing', 56)}", f"kit     {r.get('kit', 'brushes')}",
             f"drums   {r.get('drums', -14)}", f"keys    {r['keys']}"]
    if r.get("lead"):
        head.append(f"lead    {r['lead']}")
    head += [f"bass    {r.get('bass', 'upright')}", f"voice   {r.get('voice', 50)}", "loop    head", ""]
    beat = BEATS[r["beat"]]
    head.append("beat alone")
    head.append(f"  comp   {beat['comp']}")
    head.append("")
    head.append("beat main")
    for k, v in beat.items():
        head.append(f"  {k:<6} {v}")
    head.append("")
    chords = bars_of(r["chords"])
    tune = bars_of(r["tune"])
    if r.get("lead") == "tumbi":                 # (Lo-FM 0.5) the tumbi picks its accented notes three times: the first of each
        def accent(bar):                         # bar's notes and any held two beats or more
            out, first = [], True
            for tok in bar.split():
                if tok.startswith("-") or "@" in tok:
                    out.append(tok); continue
                n = int(tok.split(":")[1])
                out.append(tok + ("@7" if first or n >= 8 else "@5")); first = False
            return " ".join(out)
        tune = [accent(b) for b in tune]
    assert len(chords) == len(tune) == 8, r["name"]
    riff = bars_of(r["riff"]) if r.get("riff") else None
    # in: the first four bars' chords alone (with the riff, where there is one)
    head.append("section in beat alone parts keys" + (" bells" if riff else ""))
    head += lines("chords", chords[:4])
    if riff:
        head += lines("bells", (riff * 4)[:4])
    head.append("")
    head.append("section head beat main parts keys tune bass drums")
    head += lines("chords", chords)
    head += lines("tune", tune)
    head.append("")
    # play: the tune again, with the riff or the other keyboard over it
    if riff:
        head.append("section play like head parts keys tune bass drums bells")
        head += lines("bells", (riff * 8)[:8])
    else:
        head.append("section play like head parts all")
        head += lines("arp", arp(r["chords"], steps))
    head.append("")
    # drift: no tune, the band and (Punjabi) the riff
    head.append("section drift beat main parts keys bass drums" + (" bells" if riff else ""))
    head += lines("chords", chords)
    if riff:
        head += lines("bells", (riff * 8)[:8])
    head.append("")
    path = os.path.join(OUT, f"{r['num']:02d}-{r['slug']}.txt")
    with open(path, "w") as f:
        f.write("\n".join(head))
    return path


# ---- TURF SMOKE (Irish) ----------------------------------------------------------------------------------------------
P1 = "TURF SMOKE"
R = [
    dict(num=10, slug="soft-day", name="SOFT DAY", pack=P1, bar=16, tempo=72, keys="guitar", lead="vibes", beat="air",
         weather="rain", about="D Dorian. A soft day, as they say in the west for a drizzle that never quite stops.",
         chords="Dm9 | C | G | Dm9 | Dm9 | C | Am7 | Dm9",
         tune="A4:4 D5:4 E5:4 F5:4 | E5:6 D5:2 C5:4 E5:4 | D5:6 B4:2 G4:8 | A4:12 -:4 | "
              "A4:4 D5:4 F5:4 A5:4 | G5:6 E5:2 C5:8 | E5:4 C5:4 A4:4 B4:4 | D5:12 -:4"),
    dict(num=11, slug="half-door", name="HALF DOOR", pack=P1, bar=12, tempo=58, keys="piano", beat="jig", voice=48,
         lights=["FBF5E2 glow"], about="G Mixolydian, a jig taken slowly: the top half of the door open to the yard.",
         chords="G | F | G | Dm | G | F | C | G",
         tune="G4:2 B4:2 D5:2 G5:4 D5:2 | F5:2 E5:2 D5:2 C5:4 A4:2 | B4:2 G4:2 B4:2 D5:2 C5:2 B4:2 | A4:4 G4:2 F4:4 A4:2 | "
              "G4:2 B4:2 D5:2 G5:4 A5:2 | F5:2 A5:2 F5:2 C5:4 F5:2 | E5:2 D5:2 C5:2 E5:2 D5:2 B4:2 | G5:8 -:4"),
    dict(num=12, slug="currach", name="CURRACH", pack=P1, bar=16, tempo=64, keys="strings", beat="air", voice=47,
         weather="motes", about="E Aeolian, a slow air on the strings, the piano under it: a tarred canvas boat going out.",
         chords="Em | G | D | Em | Am | Em | D | Em",
         tune="E5:8 G5:4 F#5:4 | G5:4 B5:4 A5:4 G5:4 | F#5:8 D5:4 E5:4 | E5:12 -:4 | "
              "A5:6 G5:2 E5:8 | G5:4 F#5:4 E5:4 D5:4 | D5:4 E5:4 F#5:4 A5:4 | E5:12 -:4"),
    dict(num=13, slug="bog-cotton", name="BOG COTTON", pack=P1, bar=16, tempo=76, keys="piano", lead="vibes", beat="reel",
         lights=["FCF3DB twinkle"], about="D major. The white tufts that stand up out of a bog in June.",
         chords="D | G | D | A | Bm | G | A7sus4 A7 | D",
         tune="F#5:4 A5:4 B5:2 A5:2 F#5:4 | G5:6 F#5:2 E5:4 D5:4 | F#5:4 A5:4 D6:4 A5:4 | E5:12 -:4 | "
              "F#5:4 D5:4 B4:4 D5:4 | E5:4 G5:4 B5:4 A5:4 | G5:4 F#5:4 E5:4 C#5:4 | D5:12 -:4"),
    dict(num=14, slug="slow-reel", name="SLOW REEL", pack=P1, bar=16, tempo=84, keys="guitar", beat="reel", swing=56,
         about="A Dorian. A reel's running eighths, at half the speed a session would take them.",
         chords="Am | G | Am | D | Am | G | Em | Am",
         tune="A4:2 B4:2 C5:2 A4:2 E5:4 A4:2 C5:2 | B4:2 G4:2 D5:2 G4:2 B4:2 G4:2 D5:4 | "
              "A4:2 B4:2 C5:2 D5:2 E5:4 F#5:2 G5:2 | A5:2 F#5:2 D5:2 F#5:2 E5:4 D5:4 | "
              "E5:2 A5:2 A5:2 G5:2 E5:4 D5:2 C5:2 | D5:2 G5:2 G5:2 F#5:2 D5:4 B4:2 G4:2 | "
              "B4:2 C5:2 D5:2 E5:2 G5:2 E5:2 D5:2 B4:2 | A4:12 -:4"),
    dict(num=15, slug="long-evening", name="LONG EVENING", pack=P1, bar=12, tempo=50, keys="piano", beat="jig", voice=47,
         weather="smoke", about="G major in six-eight, a lullaby by the fire on a summer night that will not get dark.",
         chords="G | C | G | D | Em | C | D | G",
         tune="D5:6 B4:4 G4:2 | E5:6 G5:6 | D5:4 B4:2 G4:6 | A4:12 | "
              "B4:6 E5:4 D5:2 | C5:4 E5:2 G5:6 | F#5:4 E5:2 D5:4 A4:2 | G4:10 -:2"),
]

# ---- TULIP GLASS (Turkish) -------------------------------------------------------------------------------------------
P2 = "TULIP GLASS"
R += [
    dict(num=92, slug="ferry-wake", name="FERRY WAKE", pack=P2, bar=16, tempo=80, keys="guitar", lead="sax", kit="darbuka", beat="duyek",
         about="Hicaz on A, over Duyek: the white water behind a ferry crossing to the other shore.",
         chords="A7 | Bb | A | Dm | Gm | A | Bb | A",
         tune="A4:4 Bb4:4 C#5:4 D5:4 | E5:6 F5:2 E5:4 D5:4 | C#5:6 Bb4:2 A4:8 | D5:4 F5:4 A5:4 G5:4 | "
              "G5:6 F5:2 E5:4 D5:4 | C#5:4 D5:4 E5:4 C#5:4 | D5:4 C#5:2 Bb4:2 C#5:4 Bb4:4 | A4:8 -:8"),
    dict(num=93, slug="lodos", name="LODOS", pack=P2, bar=16, tempo=76, keys="strings", kit="darbuka", beat="sofyan", voice=50,
         lights=["F8D2A1 glow"], about="Kurdi on D, over Sofyan, the strings as an arabesk section: the warm south-westerly that piles the water up.",
         chords="Dm | Eb | Cm | Dm | Gm | F | Eb | Dm",
         tune="D5:4 Eb5:4 F5:4 G5:4 | G5:6 F5:2 Eb5:8 | Eb5:4 D5:4 C5:4 Eb5:4 | D5:12 -:4 | "
              "Bb5:4 A5:4 G5:4 F5:4 | A5:6 G5:2 F5:8 | G5:4 F5:4 Eb5:4 D5:2 Eb5:2 | D5:12 -:4"),
    dict(num=94, slug="tulip-glass", name="TULIP GLASS", pack=P2, bar=16, tempo=70, keys="piano", lead="sax", kit="darbuka", beat="duyek",
         lights=["A72918 glow"], about="Nihavend on G, over Duyek: tea in the narrow-waisted glass, too hot to hold by anything but its rim.",
         chords="Gm | Cm | D7 | Gm | Eb | Cm | D7 | Gm",
         tune="D5:4 G5:4 F#5:2 G5:2 A5:4 | Bb5:6 A5:2 G5:8 | F#5:4 A5:4 C6:4 A5:4 | G5:8 -:8 | "
              "Eb5:4 G5:4 Bb5:4 G5:4 | C5:4 Eb5:4 G5:4 F5:2 Eb5:2 | D5:4 F#5:4 A5:4 C5:4 | G5:8 -:8"),
    dict(num=95, slug="backgammon", name="BACKGAMMON", pack=P2, bar=16, tempo=92, keys="vibes", kit="darbuka", beat="sofyan", voice=52,
         about="Ussak on A (its second a little flat of the B here), over Sofyan: dice and counters at a cafe table.",
         chords="Am | G | F | Em | Am | Dm | G | Am",
         tune="C5:2 B4:2 A4:4 B4:2 C5:2 D5:4 | B4:2 C5:2 D5:4 C5:2 B4:2 A4:4 | C5:4 F5:4 E5:2 D5:2 C5:4 | B4:8 G4:4 B4:4 | "
              "E5:2 D5:2 C5:4 D5:2 E5:2 F5:4 | E5:2 D5:2 C5:4 B4:4 A4:4 | G4:4 A4:4 B4:4 C5:2 B4:2 | A4:12 -:4"),
    dict(num=96, slug="gull-roof", name="GULL ROOF", pack=P2, bar=12, tempo=62, keys="guitar", lead="vibes", beat="six",
         about="Hicaz on D, in six-eight: the gulls that stand on every roof by the water.",
         chords="D | Eb | Cm | D | Gm | Cm | Eb D | D",
         tune="D5:2 Eb5:2 F#5:2 G5:4 F#5:2 | Eb5:2 F#5:2 G5:2 A5:4 G5:2 | G5:2 F#5:2 Eb5:2 C5:6 | D5:10 -:2 | "
              "Bb5:2 A5:2 G5:2 D5:4 G5:2 | C6:2 Bb5:2 A5:2 G5:4 Eb5:2 | F#5:2 G5:2 A5:2 G5:2 F#5:2 Eb5:2 | D5:10 -:2"),
    dict(num=97, slug="last-ferry", name="LAST FERRY", pack=P2, bar=16, tempo=64, keys="ep", kit="darbuka", beat="duyek", voice=48,
         lights=["B18D79 glow"], about="Nihavend on C, over a slow Duyek: the last boat home, the lights of the far shore.",
         chords="Cm | Fm | G7 | Cm | Ab | Fm | G7 | Cm",
         tune="G4:4 C5:4 D5:4 Eb5:4 | F5:6 Eb5:2 D5:4 C5:4 | B4:4 D5:4 F5:4 Eb5:2 D5:2 | C5:12 -:4 | "
              "Eb5:4 Ab5:4 G5:4 F5:4 | Ab5:6 G5:2 F5:4 Eb5:4 | D5:4 F5:4 Ab5:2 G5:2 B4:4 | C5:12 -:4"),
]

# ---- MUSTARD FIELD (Punjabi) -----------------------------------------------------------------------------------------
P3 = "MUSTARD FIELD"
R += [
    dict(num=30, slug="rooftop", name="ROOFTOP", pack=P3, bar=16, tempo=90, swing="64 eighths", keys="harmonium", kit="dhol", beat="chaal",
         bass="pluck", voice=52, lights=["F7B294 twinkle"],
         about="A minor's i and flat VII, over a laid-back chaal: string lights on a flat roof, a harmonium pumping the chords.",
         chords="Am | G | Am | G | Am | G | F G | Am",
         tune="E5:4 E5:2 D5:2 C5:4 D5:4 | B4:4 D5:4 B4:4 G4:4 | A4:4 C5:4 E5:4 G5:2 E5:2 | D5:12 -:4 | "
              "E5:2 G5:2 A5:4 G5:2 E5:2 D5:4 | D5:2 E5:2 G5:4 E5:2 D5:2 B4:4 | C5:4 A4:4 B4:4 D5:4 | A4:12 -:4",
         riff="G5:2@5 A5:2@6 A5:2@4 A5:2@5 A5:2@4 A5:2@5 A5:2@4 B5:2@5 | -:16"),
    dict(num=31, slug="kite-string", name="KITE STRING", pack=P3, bar=16, tempo=96, swing="64 eighths", keys="piano",
         lead="tumbi", kit="dhol", beat="chaal", bass="pluck", voice=50,
         about="Pahari on D, over the chaal: a kite high over the fields, its string cutting the wind.",
         chords="D | Bm | G | A | D | A | G | D",
         tune="F#5:2 A5:2 B5:4 A5:2 F#5:2 E5:4 | D5:4 E5:4 F#5:8 | B5:2 A5:2 B5:4 D6:4 B5:4 | A5:12 -:4 | "
              "F#5:4 A5:4 B5:2 A5:2 F#5:4 | E5:4 F#5:2 E5:2 A4:8 | B4:4 D5:4 E5:4 F#5:4 | D5:12 -:4",
         riff="-:16 | B5:2@5 D6:2@6 D6:2@4 D6:2@5 D6:2@4 D6:2@5 D6:2@4 E6:2@5"),
    dict(num=32, slug="mustard-field", name="MUSTARD FIELD", pack=P3, bar=16, tempo=84, swing="62 eighths", keys="guitar",
         kit="dhol", beat="chaal", voice=47, weather="motes",
         about="Pahari on G, the chaal at a walk: yellow to the edge of everything in February.",
         chords="G | C | G | D | Em | C | D | G",
         tune="B4:4 D5:4 E5:2 D5:2 B4:4 | E5:4 G5:4 E5:4 D5:4 | D5:4 B4:4 A4:4 G4:4 | A4:12 -:4 | "
              "B4:4 E5:4 G5:4 E5:4 | G5:6 E5:2 D5:8 | A4:4 B4:4 D5:4 A4:4 | G4:12 -:4",
         riff="E5:2@5 G5:2@6 G5:2@4 G5:2@5 G5:2@4 G5:2@5 G5:2@4 A5:2@5 | -:16"),
    dict(num=33, slug="tubewell", name="TUBEWELL", pack=P3, bar=16, tempo=100, swing="64 eighths", keys="ep", kit="dhol", beat="chaal",
         lead="tumbi", bass="pluck", voice=52,
         about="Bhairavi on E (its second and sixth flat), the chaal at full tilt: the farm's pump running water into the fields.",
         chords="Em | F | G F | Em | Am | F | G F | Em",
         tune="E5:2 F5:2 G5:4 F5:2 E5:2 D5:4 | C5:4 F5:4 E5:2 F5:2 A5:4 | G5:4 F5:4 E5:4 D5:4 | E5:12 -:4 | "
              "A5:4 G5:2 F5:2 E5:4 C5:4 | F5:4 E5:2 D5:2 C5:4 A4:4 | B4:4 D5:4 C5:4 B4:2 C5:2 | E5:12 -:4",
         riff="D5:2@5 E5:2@6 E5:2@4 E5:2@5 E5:2@4 E5:2@5 E5:2@4 F5:2@5 | -:16"),
    dict(num=34, slug="monsoon", name="MONSOON", pack=P3, bar=16, tempo=70, keys="piano", lead="vibes", beat="brush",
         voice=50, weather="rain",
         about="D minor, i flat VII flat VI: the rains arriving, no drum but the brushes.",
         chords="Dm | C | Bb | C | Dm | C | Bb C | Dm",
         tune="A4:4 D5:4 E5:4 F5:4 | E5:6 D5:2 C5:8 | D5:4 F5:4 Bb5:4 A5:4 | G5:12 -:4 | "
              "F5:4 E5:4 D5:4 A4:4 | C5:4 E5:4 G5:4 E5:4 | F5:4 D5:4 E5:4 C5:4 | D5:12 -:4"),
    dict(num=35, slug="moonrise", name="MOONRISE", pack=P3, bar=12, tempo=56, keys="harmonium", lead="vibes", beat="dadra",
         voice=48, lights=["FCCC84 glow"],
         about="Bhairavi on A, in six: the moon coming up over the village, the harmonium holding the drone.",
         chords="Am | Bb | Gm | Am | Am | Bb | Gm | Am",
         tune="E5:6 F5:4 E5:2 | D5:4 C5:2 Bb4:6 | C5:4 Bb4:2 G4:6 | A4:10 -:2 | "
              "A4:2 C5:2 E5:2 G5:4 F5:2 | F5:4 E5:2 D5:6 | D5:2 E5:2 F5:2 E5:4 D5:2 | A4:10 -:2",
         riff="-:6 E5:2@4 F5:2@4 E5:2@4 | -:12"),
]


if __name__ == "__main__":
    for r in R:
        print(write(r))
