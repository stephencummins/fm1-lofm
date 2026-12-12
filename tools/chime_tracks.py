#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The WIND CHIMES records (tracks/80 to 87), written out: Lo-FM's own tunes, each with a wind chime on the bells.

The chords and tunes are written here by hand. The chime is not: five tubes of the glockenspiel, struck by a wind
that rises and falls (a slow random walk, seeded by the record so every build writes the same file). A gust strikes
two to six tubes close together, mostly a tube's neighbours, the way a clapper swings among them; between gusts a
tube may sound alone, softly. Each record's `wind` sets how hard it blows, `tubes` the five notes.
The covers are white grounds (tools/chime_covers.py): pale weather would vanish on them, so only STORM COMING
(rain, under a grey sky) and TEMPLE BELL (smoke) have any, and none has a light.
Usage: python3 tools/chime_tracks.py      (writes tracks/80-*.txt .. tracks/87-*.txt)"""
import json, os, random

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tracks")


def chime(seed, bars, steps, tubes, wind, swing=0.25, soft=0):
    """`bars` bars of a bells line: the wind (0 still .. 1 a storm) walks; gusts strike tubes, neighbours mostly."""
    rng = random.Random(seed)
    w, out, tube = wind, [], rng.randrange(len(tubes))
    for _ in range(bars):
        w = min(1.0, max(0.05, w + rng.uniform(-swing, swing) * (0.5 + wind)))
        hits = {}
        if rng.random() < 0.35 + 0.6 * w:                       # a gust this bar
            n = 2 + int(rng.random() * 4 * w + rng.random())
            at = rng.randrange(steps)
            for _ in range(n):
                tube = max(0, min(len(tubes) - 1, tube + rng.choice((-2, -1, -1, 1, 1, 2))))
                if at < steps and at not in hits:
                    v = max(1, min(9, round(2 + 6 * w + rng.uniform(-1.5, 1)) - soft))
                    hits[at] = (tubes[tube], v)
                at += rng.choice((1, 1, 2, 2, 3))
        elif rng.random() < 0.5:                                # a tube alone, softly
            tube = rng.randrange(len(tubes))
            hits[rng.randrange(steps)] = (tubes[tube], max(1, 2 + round(2 * w) - soft))
        toks, s = [], 0
        for at in sorted(hits):
            if at > s:
                toks.append(f"-:{at - s}")
            nxt = min([a for a in hits if a > at] + [steps])
            note, v = hits[at]
            toks.append(f"{note}:{nxt - at}@{v}")
            s = nxt
        if s < steps:
            toks.append(f"-:{steps - s}")
        out.append(" ".join(toks))
    return out


def lines(key, bars, per=4):
    return [f"  {key:<6} " + " | ".join(bars[i:i + per]) for i in range(0, len(bars), per)]


R = [
    dict(num=80, slug="gable-end", name="GABLE END", tempo=70, bar=16, keys="piano", voice=50, kit="brushes", drums=-12,
         bass="upright", weather="none", swing=56,
         about="D Mixolydian. The chime at the end of the house in a steady breeze, a piano by the window.",
         chords="D9 | Cmaj9 | Gmaj9 | Am7 D9 | D9 | Cmaj9 | Em7 | A7sus4",
         tune=["-:4 F#5:4 A5:4 E5:4", "E5:6 D5:2 C5:8", "-:4 B4:4 D5:4 G5:4", "E5:8 F#5:8",
               "A5:6 G5:2 F#5:4 E5:4", "G5:6 E5:2 C5:8", "-:4 D5:4 E5:4 G5:4", "A5:12 -:4"],
         tubes=["D6", "E6", "F#6", "A6", "B6"], wind=0.5,
         comp="5.......n.......", kick="3.........2.....", snare="....3.......3...", hat="2.1.2.1.2.1.2.11",
         bassl="R.......5...a..."),
    dict(num=81, slug="porch-light", name="PORCH LIGHT", tempo=60, bar=16, keys="ep", voice=48, kit="sticks", drums=-16,
         bass="upright", weather="none", swing=58,
         about="A minor. A chime by the door in the still evening air, struck only when the wind finds it.",
         chords="Am9 | Fmaj9 | Dm9 | E7sus4 E7 | Am9 | Fmaj9 | Dm9 G13 | Cmaj9 E7",
         tune=["-:4 E5:4 C5:4 B4:4", "A4:8 -:4 C5:4", "F5:6 E5:2 D5:4 C5:4", "B4:12 -:4",
               "-:4 E5:4 G5:4 A5:4", "G5:6 E5:2 C5:8", "D5:4 F5:4 E5:4 D5:4", "C5:8 B4:8"],
         tubes=["A5", "C6", "E6", "G6", "A6"], wind=0.22,
         comp="5.......n.......", kick="2..........1....", snare="....r.......r...", hat="1.1.1.1.1.1.1.1.",
         bassl="R.........5...a."),
    dict(num=82, slug="bamboo", name="BAMBOO", tempo=84, bar=16, keys="guitar", voice=52, kit="sticks", drums=-10,
         bass="pluck", weather="none", swing=60,
         about="G pentatonic. A nylon guitar, and the chime in quick gusts through the bamboo.",
         chords="Gadd9 | Em7 | Cadd9 | D | Gadd9 | Em7 | Am7 | D7sus4",
         tune=["D5:2 E5:2 G5:4 E5:4 D5:4", "B4:6 A4:2 G4:8", "E5:2 G5:2 A5:4 G5:4 E5:4", "D5:12 -:4",
               "G5:2 A5:2 B5:4 A5:4 G5:4", "E5:6 D5:2 B4:8", "A4:2 B4:2 D5:4 E5:4 D5:4", "G4:12 -:4"],
         tubes=["G5", "A5", "B5", "D6", "E6"], wind=0.6, soft=1,
         comp="5...3...5...3...", kick="3.....2...3.....", snare="....3.......3..2", hat="2121212121212121",
         bassl="R.....5.R...5..a"),
    dict(num=83, slug="storm-coming", name="STORM COMING", tempo=72, bar=16, keys="strings", voice=47, kit="sticks",
         drums=-8, bass="upright", weather="rain", swing=54,
         about="E Phrygian. Strings low and uneasy, and the chime thrashing as the gusts build and drop away.",
         chords="Em9 | Fmaj7 | Em9 | Dm7 | Em9 | Fmaj7 | Cmaj7 | Bdim",
         tune=["-:4 B4:4 C5:4 B4:4", "A4:8 G4:4 F4:4", "E4:4 G4:4 B4:4 E5:4", "D5:12 -:4",
               "-:4 E5:4 F5:4 E5:4", "C5:8 A4:8", "G4:4 C5:4 E5:4 G5:4", "F5:8 B4:8"],
         tubes=["E6", "F6", "G6", "A6", "B6"], wind=0.85, swing_w=0.45,
         comp="5.......5...3...", kick="4.......3.4.....", snare="....5.......5...", hat="3.2.3.2.3.2.3.2o",
         bassl="R.......R.5...a."),
    dict(num=84, slug="temple-bell", name="TEMPLE BELL", tempo=60, bar=16, keys="organ", voice=45, kit="brushes",
         drums=-20, bass="pluck", weather="smoke", swing=50,
         about="B minor. An organ held very low, a huge room, and chimes that ring a long time, struck now and then.",
         chords="Bm9 | Gmaj7 | Bm9 | Em9 | Bm9 | Gmaj7 | Em9 | F#7sus4",
         tune=["-:8 F#5:8", "D5:16", "-:8 B4:4 C#5:4", "E5:16", "-:8 F#5:4 A5:4", "F#5:16", "-:8 E5:4 D5:4", "C#5:16"],
         tubes=["B5", "D6", "E6", "F#6", "A6"], wind=0.15,
         comp="5...............", kick="2...............", snare="........2.......", hat="................",
         bassl="R.......5......."),
    dict(num=85, slug="harbour-wind", name="HARBOUR WIND", tempo=76, bar=16, keys="ep", lead="vibes", voice=48,
         kit="sticks", drums=-12, bass="upright", weather="none", swing=58,
         about="C Dorian. Vibraphone over an electric piano, the wind off the water and bright chimes on the boats.",
         chords="Cm9 | F9 | Cm9 | F9 | Ebmaj7 | Dm7 | Cm9 | F9",
         tune=["G5:4 Eb5:4 F5:4 G5:4", "A5:6 G5:2 F5:8", "Eb5:4 C5:4 D5:4 Eb5:4", "F5:12 -:4",
               "G5:6 Bb5:2 G5:4 Eb5:4", "F5:6 D5:2 A4:8", "C5:4 Eb5:4 G5:4 Bb5:4", "A5:8 -:8"],
         tubes=["C6", "D6", "F6", "G6", "A6"], wind=0.55,
         comp="5.......n.......", kick="3..........2....", snare="....3.......3...", hat="2.1.2.1.2.1.2.1R",
         bassl="R.......5...a..."),
    dict(num=86, slug="lullaby", name="LULLABY", tempo=52, bar=12, keys="celesta", voice=60, kit="brushes", drums=-18,
         bass="pluck", weather="none", swing=50,
         about="F major, in six. A celesta, and the chime at the window, softly, as if not to wake anyone.",
         chords="Fmaj7 | Dm7 | Gm7 | C7 | Fmaj7 | Dm7 | Gm7 C7 | Fmaj7",
         tune=["C5:6 A4:6", "F5:4 E5:2 D5:6", "Bb4:6 D5:6", "C5:12", "C5:6 F5:6", "A5:4 G5:2 F5:6", "D5:6 E5:6", "F5:12"],
         tubes=["A5", "C6", "D6", "F6", "G6"], wind=0.2, soft=1,
         comp="5.....3.....", kick="2...........", snare="......2.....", hat="1.1.1.1.1.1.",
         bassl="R.....5....."),
    dict(num=87, slug="night-garden", name="NIGHT GARDEN", tempo=66, bar=16, keys="piano", voice=50, kit="brushes",
         drums=-14, bass="upright", weather="none", swing=56,
         about="C Lydian. A piano in the dark garden, fireflies, and a chime in the apple tree.",
         chords="Cmaj9 | D9 | Em7 | Cmaj9 | Am9 | D9 | Em7 | Cmaj9",
         tune=["-:4 G5:4 E5:4 B4:4", "F#5:8 E5:4 D5:4", "E5:6 G5:2 B5:8", "A5:12 -:4",
               "-:4 C5:4 E5:4 A5:4", "F#5:6 A5:2 D5:8", "B4:4 D5:4 F#5:4 A5:4", "G5:12 -:4"],
         tubes=["C6", "D6", "E6", "G6", "A6"], wind=0.35,
         comp="5.......n.......", kick="2.........2.....", snare="....2.......2...", hat="1.1.1.1.1.1.1.1.",
         bassl="R.......5...a..."),
]


def write(r):
    steps = r["bar"]
    chords = [c.strip() for c in r["chords"].split("|")]
    bells = chime(r["num"], 20, steps, r["tubes"], r["wind"], r.get("swing_w", 0.25), r.get("soft", 0))
    t = [f"# {r['name'].title()}: a tune of Lo-FM's own, for the WIND CHIMES pack. {r['about']}",
         "# The chime is five tubes of the glockenspiel, struck by gusts: tools/chime_tracks.py writes this file.",
         f"name    {r['name']}", "credit  Lo-FM", "shot    cover"]
    if r["weather"] != "none":
        t.append(f"weather {r['weather']}")
    if r.get("light"):                                           # the cover's colour for it: tools/chime_covers.py
        kept = json.load(open(os.path.join(OUT, "covers", "lights.json")))[f"{r['num']}-{r['slug']}"]
        t.append(f"light   {kept} {r['light']}")
    t += [f"bar     {steps}", f"tempo   {r['tempo']}", f"swing   {r['swing']}",
          f"kit     {r['kit']}", f"drums   {r['drums']}", f"keys    {r['keys']}", f"voice   {r['voice']}"]
    if r.get("lead"):
        t.append(f"lead    {r['lead']}")
    t += [f"bass    {r['bass']}", "loop    head", "",
          "beat alone", f"  comp   {r['comp']}", "",
          "beat main", f"  kick   {r['kick']}", f"  snare  {r['snare']}"]
    if set(r["hat"]) != {"."}:
        t.append(f"  hat    {r['hat']}")
    t += [f"  comp   {r['comp']}", f"  bass   {r['bassl']}", ""]
    # in: the keys and the chime alone, four bars
    t += ["section in beat alone parts keys bells", *lines("chords", chords[:4]), *lines("bells", bells[0:4]), ""]
    # head: everyone, the tune, eight bars
    t += ["section head beat main parts all", *lines("chords", chords), *lines("tune", r["tune"]), *lines("bells", bells[4:12]), ""]
    # drift: no tune, the chime has the room, eight bars
    t += ["section drift beat main parts keys bass drums bells", *lines("chords", chords), *lines("bells", bells[12:20])]
    with open(os.path.join(OUT, f"{r['num']}-{r['slug']}.txt"), "w") as f:
        f.write("\n".join(t) + "\n")


if __name__ == "__main__":
    for r in R:
        write(r)
        print(f"  tracks/{r['num']}-{r['slug']}.txt")
