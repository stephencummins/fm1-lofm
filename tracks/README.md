# Tracks

One file a track; `tools/track.py` makes `core/lf_tracks.c` from them, in file-name order (so the number in front
sets the order on PRESET). It refuses a track that does not add up, and says which line.

    name    IN THE BLEAK MIDWINTER
    credit  Gustav Holst, 1906 (the tune "Cranham")
    bar     16          # steps in a bar: 16 (4/4, four steps a beat) or 12 (6/8, six steps a beat)
    tempo   72          # beats a minute
    swing   58          # 50 straight .. 66 a triplet: how long the first of each pair of steps is
    kit     brushes     # or sticks
    keys    piano       # or ep (an electric piano)
    voice   52          # optional: the lowest note of the keys' chords (MIDI; 52 is the E below middle C)
    loop    head        # the section played after the last one

A **beat** is one bar of patterns, a character a step, `.` for nothing:

| Line | Characters |
|---|---|
| `kick` | `1`–`9` how hard |
| `snare` | `1`–`9` the snare (the brush, in the brushes kit), `r` a rim click, `s` a brush stir |
| `hat` | `1`–`9` closed, `o` open, `R` the ride |
| `foot` | `1`–`9` the hi-hat closed with the foot |
| `comp` | `1`–`9` the keys play the chord |
| `bass` | `R` the root, `5` its fifth, `o` the root an octave up, `a` a step below the next chord's root |

A **section** is some bars of chords, with a tune and bells over them if it has any:

    section head beat main parts keys tune bass drums
      chords Fmaj9 | Dm9 | Gm9 C13 | C7sus4 C9
      tune   A4:6 Bb4:2 C5:4 A4:4 | G4:8 F4:8 | G4:6 A4:2 G4:4 D4:4 | G4:12 -:4

- `parts` says who plays: `keys` (the chords), `tune`, `bass`, `drums`, `bells`, or `all`.
- `chords`: bars are divided by `|`; one chord fills the bar, two share it; `%` repeats the last. The chords it
  knows are in `QUALITY` at the top of `tools/track.py`. `F/A` puts another note in the bass.
- `tune` and `bells`: `NOTE:STEPS`, middle C is `C4`; `-:4` is a rest; `@1`–`@9` after it is how hard (6 if left
  out). Every bar must come to the bar's length.
- A second `chords`, `tune` or `bells` line carries on from the first.
- `section again like head parts all` copies a section; lines under it replace the copied ones.

`sh tools/sound.sh` renders every track to `build/sound/`.
