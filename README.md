# Lo-FM

A lofi record player for the M-VAVE FM-1. A small band plays a tune onto a worn record (wow, flutter, crackle,
a narrow band, 8 bits at a third of the rate), with quiet drums and a bass behind it, and the record dips on each kick.

The FM-1 holds a crate of up to 32 records. One is built in; the rest come from the record store, a web page that
puts records on the FM-1 over USB, and from the record maker, a page where you write your own.

- The site, with the installer, the emulator, the record store and the record maker: <https://lofm.stephen8n.com/>
- 0.5.0 adds four instruments made by the firmware, with no recordings: a darbuka, a dhol, a tumbi and a harmonium.
  With them come three record packs: TURF SMOKE (Irish), TULIP GLASS (Turkish) and MUSTARD FIELD (inspired by Punjabi
  folk and bhangra). It also lets a record carry a smooth cover, and emptying a slot of the crate now works on the FM-1.
  A record with one of the new instruments, or with a smooth cover, needs 0.5.0.
  0.4.0 brought the covers to life (lights that flicker, twinkle and pulse; rain, snow, bubbles, smoke), added a bar of
  five beats and a phaser, and let DUST go right down to a clean record. A record in five needs 0.4.0 on the FM-1.
  0.3.0 added a saxophone, for the electroswing records in the store. 0.2.0 was the first release of the player. LoFM-1 0.1.0, the Christmas build with SNOW GNOMES built in, came before
  it; its eight records are now the store's first record pack.

## On the FM-1

| Control | Does |
|---|---|
| PLAY | puts the needle down, and lifts it |
| REC | this record comes round for ever, instead of the next going on by itself when left alone (the button lights; kept over a restart) |
| PRESET | chooses the record; left alone, a record runs out at its end and the next goes on |
| K1 FILTER | left of the middle a low pass, right a high pass |
| K2 WOBBLE | how far the record's speed wanders |
| K3 DUST | crackle, hiss and a duller top |
| K4 CHOP | the record cuts itself up, more and more |
| White keys | each is a slice of the last two bars: hold one and it plays over, hold several and they take turns |
| Black keys | each is a move for as long as it is held: half speed, backwards, no drums and others |
| SELECT | the tempo |
| SAVE | keeps the knobs for this record: they come back with it |
| ALGORITHM | the tips, one at a time |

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

## Records

A record is a small file (8 KB at most): a tune written as text, and its cover. `tracks/` holds the tracks and its
README the format; `tools/track.py` makes each into `build/records/NN-name.lfr`. The band a record can ask for: piano,
electric piano, organ, harmonium, guitar, vibraphone, tape strings, celesta or koto for the keys; a plucked or an upright bass;
a muted trumpet, saxophone, vibraphone, tumbi, koto, shamisen, kokyu or the keys for the tune; sticks, brushes, a darbuka, a dhol or congas;
glockenspiel, sleigh bells and a shaker.

A cover is 80 by 80 in 16 colours, or a small JPEG (a smooth cover, which can have weather but no lights).

- **The record store** (`store/index.html`) shows the packs' sleeves, reads the FM-1's crate over Web MIDI (Chrome or
  Edge) and puts records on and takes them off.
- **The record maker** (`store/make.html`) turns a track's text into a record in the browser, puts it on the FM-1 or
  saves its file, and starts a track from the beat of a Yamaha style file (`.sty`).
- `tools/crate.py` is the same exchange from a command line, and the tests' reference for it.

## Hear it without an FM-1

    sh tests/run_tests.sh                       # builds build/lfwav among the rest
    build/lfwav --list                          # the tracks, numbered
    build/lfwav out.wav 2 1                     # track 2, once round
    build/lfwav out.wav 2 1 0 0 0.8 0.8         # the same, WOBBLE and DUST well up (see port/host/render.c)

## Build and test

    ./build.sh --host            # the firmware in the simulator (plain cc)
    ./build.sh --web             # the firmware in the browser: app/build/emu/
    sh tests/run_tests.sh        # the core's checks, the record tools', then the simulator's scripts
    ./build.sh                   # the firmware itself: needs JieLi's toolchain (base/README.md)
    ./build.sh --release 0.5.0   # a release package

The first build fetches the recordings the samples are made from (CC0 1.0, each library's licence checked) into
`build/` and packs them into `core/lf_samples.c`: `tools/samples/`.

## Layout

- `core/` the music, no hardware in it: `lofm.c` (the band, the record, the mix), `lf_smp.c` (sample playback),
  `lf_samples.c` (the packed samples, made by `tools/samples/pack.py`), `lf_rec.c` (a record's file),
  `lf_pic.c` (unpacks a smooth cover),
  `lf_tracks.c` (the built-in record, made from `tracks/`)
- `app/` the firmware: screen, buttons, knobs, the crate, saved settings
- `tracks/` the tracks, as text, and their covers
- `store/` the record store and the record maker, and their tests
- `port/host/render.c` renders a track to a WAV
- `tools/sty.py` makes the pack of arranger styles
- `base/` fm1-base (a git submodule)

Licence: GPL-3.0-only. Credits: CREDITS.md.
