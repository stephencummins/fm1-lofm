# Tracks

One file a track; `tools/track.py` makes `core/lf_tracks.c` from them, in file-name order (so the number in front
sets the order on PRESET). It refuses a track that does not add up, and says which line.

    name    IN THE BLEAK MIDWINTER
    credit  Gustav Holst, 1906 (the tune "Cranham")
    bar     16          # steps in a bar: 16 (4/4, four steps a beat), 12 (6/8, six steps a beat) or 20 (5/4, four
                        # steps a beat: three beats and two, so a bar's second chord comes in on the fourth beat)
    tempo   72          # beats a minute
    shot    tree        # the picture: tree (the little tree at night), pond (the skaters), lot (trees for sale) walk (carol singers), flakes (catching snowflakes), window (indoors, the record player), snowman, sleigh, night (a still, starry night), or bleak (open fields at dusk, the wind blowing)
    weather snow        # optional: what falls or drifts over the cover as it plays: rain, snow, bubbles, smoke or
                        # motes (specks of light adrift). DUST brings more of it
    light   FFD26A flicker   # optional, four at most: one of the cover's colours and how it changes. flicker (a lamp
                        # that dips now and then), twinkle (single dots of the colour blink, each in its own
                        # time; a patch of it is left alone), pulse (brighter on the beat) or glow (a slow breath)
    swing   58          # 50 straight .. 66 a triplet: how long the first of each pair of steps is
                        # 'swing 66 eighths' swings the eighths instead (jazz, not hip-hop); bars of 16 or 20
    kit     brushes     # or sticks; or (Lo-FM 0.5) darbuka or dhol, made, not recorded: on them the kick is the
                        # dum (the dhol's bass skin), the snare the tek (its treble skin; 'r' a lighter ka) and
                        # the hats the other hand's light strokes between; or (0.6) congas: the kick the low
                        # drum, the snare the high one ('r' a slap, 's' a soft one), the hats heel and toe
    drums   -9          # optional: the drums louder or quieter on this record, in dB (0 if left out)
    keys    piano       # or ep (an electric piano), organ (a small one, for a hymn), guitar (nylon strings),
                        # vibes (a vibraphone, soft mallets), strings (cellos and violas on tape, as a Mellotron plays
                        # them), celesta (steel bars and felt hammers; `voice 60` or so sits its chords well),
                        # (0.5) harmonium (reeds and a bellows), (0.6) koto (thirteen strings, let ring; as
                        # the tune, see below)
    lead    trumpet     # optional: who plays the tune. trumpet (a Harmon mute in it; one note at a time, and a note
                        # lasts about a second and a half at most), sax (a soprano saxophone, played the same
                        # way), vibes, (0.5) tumbi (one bright steel string; a note
                        # @7 or harder, two steps or longer, is picked three times, TU-tu-tu), (0.6) koto, (0.6) shamisen (dry; a note @6 or harder
                        # and 0.4 s or longer is bent up a little and back), (0.6) kokyu (bowed: see below), or keys (the keys, if left out)
    bass    upright     # optional: a double bass, recorded. pluck (the plucked string the engine makes) if left out
    voice   52          # optional: the lowest note of the keys' chords (MIDI; 52 is the E below middle C)
    loop    head        # the section played after the last one

A koto's tune is played with the left hand too: a note of 0.8 s or longer that is @6 or harder is pushed up a
semitone and let back, where the scale (the notes the record's tunes use) has a note there; any other long one wavers. A note @8 or harder is led into by a sweep across the strings: leave the three steps before it empty.

A kokyu slides: a note that touches the one before is slid to from it, and a note after a rest comes up from a little
under. Long notes swell, and waver once settled. Leave a rest where the bow should lift.

A **beat** is one bar of patterns, a character a step, `.` for nothing:

| Line | Characters |
|---|---|
| `kick` | `1`–`9` how hard |
| `snare` | `1`–`9` the snare (the brush, in the brushes kit), `r` a rim click, `s` a brush stir |
| `hat` | `1`–`9` closed, `o` open, `R` the ride, `r` the ride played softly |
| `foot` | `1`–`9` the hi-hat closed with the foot |
| `shaker` | `1`–`9` a shaker |
| `sleigh` | `1`–`9` sleigh bells |
| `comp` | `1`–`9` the keys play the chord; `n` only where the chord is a new one |
| `bass` | `R` the root, `5` its fifth, `o` the root an octave up, `a` a step below the next chord's root, `n` the root, only where the chord is a new one |

A **section** is some bars of chords, with a tune and bells over them if it has any:

    section head beat main parts keys tune bass drums
      chords Fmaj9 | Dm9 | Gm9 C13 | C7sus4 C9
      tune   A4:6 Bb4:2 C5:4 A4:4 | G4:8 F4:8 | G4:6 A4:2 G4:4 D4:4 | G4:12 -:4

- `parts` says who plays: `keys` (the chords), `tune`, `bass`, `drums`, `bells`, `arp`, or `all`.
- `chords`: bars are divided by `|`; one chord fills the bar, two share it; `%` repeats the last. The chords it
  knows are in `QUALITY` at the top of `tools/track.py`. `F/A` puts another note in the bass.
- `tune` and `bells`: `NOTE:STEPS`, middle C is `C4`; `-:4` is a rest; `@1`–`@9` after it is how hard (6 if left
  out). Every bar must come to the bar's length.
- `arp` is a third line of notes, for the other keyboard: the electric piano when `keys` is `piano`, the piano
  under anything else (a guitar plays its own).
- A note that runs over a bar line: write those bars together, with no `|` between them (`D4:32` is two bars).
- A second `chords`, `tune`, `bells` or `arp` line carries on from the first.
- `parts none`: nobody plays (for a track that is a recording, below).

## A recording as the record

A track can be a recording played whole, with the record's wear and the knobs over it:

    record  loops/mistletoes.adpcm 8      # the file, and how many bars long it is

Such tracks live in `tracks/private/` (the track's file, and `loops/` beside it), which is not in the repo and is
left out of a release: a recording is only as free to share as everything in it. Make the file with
`python3 tools/loops.py IN.wav NAME` (one channel, 8 kHz, 4-bit: about 4 KB a second, so
eight bars are near 100 KB of the FM-1's 581). Its length and its bars give the tempo, so there is no `tempo`
line. It starts again every time its bars come round. The track still needs a beat and a section with chords:
give it `beat none` and `parts none` to leave the recording alone, or let the band join it.
- `section again like head parts all` copies a section; lines under it replace the copied ones.

`sh tools/sound.sh` renders every track to `build/sound/`.

## Which records the firmware carries, and covers

`builtin.list` names the records compiled into the firmware (one, FIRST PRESSING): they play on an FM-1 that holds
nothing from the record store. Every track is also made into a record's file (`build/records/NAME.lfr`), which is
what the store puts on an FM-1.

A record's cover is `covers/NAME.png`: square, 240 pixels or more across. The store shows it large; the record's
file carries it at 80 by 80 in 16 colours, and that is the picture on the FM-1's screen while the record plays. A
record with no cover shows a plain sleeve.

From Lo-FM 0.5 a record can carry a smooth cover instead: `covers/smooth/NAME.jpg`, a baseline JPEG of 200 by 200,
small enough for the whole record to stay within 8 KB. `tools/smooth_covers.py NAME` makes one from
`tools/cover-art/NAME.jpg`, at the best quality that fits. The store still shows `covers/NAME.png`. A smooth cover can
have `weather` but no `light`, and an older Lo-FM refuses the record.

The FM-1 writes the record's name along the bottom of the picture and
puts its lamps along the top, so keep the title off the cover and anything that matters out of its bottom tenth. (`shot` in a track's file named a scene the Christmas edition drew in
code; this firmware draws none, and shows the cover.)
