# LoFM-1

A lofi record player for the M-VAVE FM-1. A small band plays a tune onto a worn record (wow, flutter, crackle,
a narrow band, 8 bits at a third of the rate), with quiet drums and a bass behind it, and the record dips on each kick.

**Not released, and not yet tried on an FM-1.** So far: the sound engine, the track format, one track (In the
Bleak Midwinter) and two loops of its own (Ice Jazz, Tree Twinkle), and a plain firmware that builds and plays in fm1-base's simulator.

## Hear it

    sh tools/sound.sh            # every track to build/sound/NN-name.wav, and its levels
    sh tools/sound.sh 2 5        # twice round each track's loop; seed 5 (a different playing; 0 is the same every time)
    build/lfwav out.wav 0 1 0 0 0.8 0.8     # track 0 once, WOBBLE and DUST well up (see port/host/render.c)

## Build and test

    ./build.sh --host            # the firmware in the simulator (plain cc)
    sh tests/run_tests.sh        # the core's checks, then the simulator's script
    ./build.sh                   # the firmware itself: needs JieLi's toolchain (base/README.md)

The first build fetches the recordings the samples are made from (39 files, CC0 1.0) into `build/` and packs
them into `core/lf_samples.c` (144 KB): `tools/samples/`. The tracks are written in `tracks/` (its README has the
format) and made into `core/lf_tracks.c` by `tools/track.py`.

## On the FM-1 (in the simulator, for now)

| Control | Does |
|---|---|
| PLAY | puts the needle down, and lifts it |
| PRESET | chooses the record; left alone for twenty seconds, a record runs out at its end and the next goes on |
| K1 FILTER | left of the middle a low pass, right a high pass |
| K2 WOBBLE | how far the record's speed wanders |
| K3 DUST | crackle, hiss and a duller top |
| K4 CHOP | nothing yet |
| SAVE | keeps the knobs for this record: they come back with it |

MIDI out, over USB: the notes as they sound (channel 1 the keys, 2 the bass, 3 the bells, 10 the drums as General
MIDI) and the clock with start and stop, 24 ticks to four steps (in 6/8 a follower shows one and a half times the
written tempo).

## For a keyboard player

    python3 tools/sty.py         # build/styles/NN-name.sty, and build/lofm-1-styles.zip of them all

One Yamaha arranger style a record: its drums, its bass and its keys' chords, which the keyboard moves to the
chord held, for playing the tune over. The tune, the bells and the record's wear are not in a style. Each has an
intro (how the record begins), a main for each beat in the loop and a one-bar ending. Yamaha does not publish the
format: the files follow what JJazzLab's reader expects, and `tests/sty_test.py` reads each back. **Not yet
loaded into a keyboard.**

## Layout

- `core/` the music, no hardware in it: `lofm.c` (the band, the record, the mix), `lf_smp.c` (sample playback),
  `lf_samples.c` (the packed samples, made by `tools/samples/pack.py`), `lf_tracks.c` (made from `tracks/`)
- `app/` the firmware: screen, buttons, knobs, saved settings
- `tracks/` the tracks, as text
- `port/host/render.c` renders a track to a WAV
- `tools/sty.py` makes the pack of arranger styles
- `base/` fm1-base (a git submodule)

Licence: GPL-3.0-only. Credits: CREDITS.md.
