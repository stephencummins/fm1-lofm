# Credits

LoFM-1 is by Stephen Cummins, under GPL-3.0-only (LICENSE).

- **fm1-base** by Charles Vestal (MPL-2.0), in `base/`, and **felucca-bsp** in `base/bsp`, which come from
  Felucca by Leo Kuroshita, Hügelton Instruments. `app/app.c` and `app/app.h` were begun from fm1-base's template
  and stay under MPL-2.0.
- **The drums** are recordings from **Virtuosity Drums** by Versilian Studios and Karoryfer Samples, a jazz kit
  played by Austin McMahon and recorded at Virtuosity Musical Instruments in Boston, released under CC0 1.0:
  <https://github.com/sfzinstruments/virtuosity_drums>. **The brushes** are from **Big Rusty Drums** by Karoryfer
  Samples, released under CC0 1.0: <https://github.com/sfzinstruments/karoryfer.big-rusty-drums>.
  `tools/samples/drums.txt` and `brushes.txt` name each recording and pin the commit; `tools/samples/fetch.sh` stops
  unless each library's LICENSE is the CC0 1.0 text.
- **The piano, the glockenspiel, the sleigh bells and the shaker** are recordings from **VCSL** (Versilian Community Sample
  Library) by Versilian Studios, released under CC0 1.0: <https://github.com/sgossner/VCSL>. The piano is the
  Knight upright, sampled by Simon Dalzell of Ivy Audio. `tools/samples/vcsl.txt` names each recording.
- **The vibraphone** (soft mallets), **the cowbell** and **the saxophone** (a saxello, a curved soprano) are also from **VCSL**.
- **The upright bass** is recordings from **D. Smolken's double bass**, played by Drogomir Smolken, released under
  CC0 1.0: <https://github.com/sfzinstruments/dsmolken.double-bass>. `tools/samples/bass.txt` names each recording.
- **The trumpet** (a Harmon mute in it) and **the strings** (sections of cellos and violas, played as a tape keyboard plays
  them) are recordings from **VSCO 2 Community Edition** by Versilian Studios,
  released under CC0 1.0: <https://github.com/sgossner/VSCO-2-CE>. `tools/samples/vsco.txt` names each recording.
  That library's LICENSE is the CC0 1.0 text without Creative Commons's opening notice; `tools/samples/fetch.py`
  accepts exactly those two texts.
- **The celesta** is made by the firmware (a bar's note and the steel's short ring over it): no recording.
- **The darbuka, the dhol, the tumbi, the harmonium, the koto, the shamisen, the kokyu and the congas** are made by the firmware too: no recordings.
- **In the Bleak Midwinter** is Gustav Holst's tune "Cranham" (1906; Holst died in 1934). The notes were checked
  against the Mutopia Project's public-domain score. The chords and the arrangement are LoFM-1's own.
- **VNL-1** by pianomansam is the earlier lofi firmware for the FM-1. LoFM-1 shares none of its code; storing
  sounds as 4-bit ADPCM is the same idea.

**O Come, All Ye Faithful** (Adeste Fideles) is by John Francis Wade, about 1743; the tune and the chord on each
beat follow the Mutopia Project's public-domain setting (WadeJF/adeste_fideles).

**O Holy Night** (Minuit, chrétiens) is by Adolphe Adam, 1847; the tune, the chords and the broken chords under it
follow the Mutopia Project's public-domain edition (AdamA/minuit_chretiens).

**Snowflake Lucy** is Stephen Cummins's own riff. **Ice Jazz** and **Tree Twinkle**
(`tracks/90-ice-jazz.txt`, `tracks/91-tree-twinkle.txt`) are LoFM-1's own.

## KEY OF KEYS (records 40 to 52)

Thirteen records from the store, each a piece for the keyboard (one, the Canon, for strings) whose composer died long enough ago for the music to be in the
public domain. The tunes are written out in `tracks/40-*.txt` to `tracks/52-*.txt` and were compared, note by note, with these:

- **Clair de Lune** (Debussy, 1905), **Gymnopedie No. 1** (Satie, 1888), **Fur Elise** and the **"Moonlight" Sonata**
  (Beethoven, 1810 and 1801), **Prelude in E minor** (Chopin, 1839): the Mutopia Project's editions (DebussyC/L75,
  SatieE/gymnopedie_1, BeethovenLv/WoO59, BeethovenLv/O27/moonlight, ChopinFF/O28/Chop-28-4).
- **Gnossienne No. 1** (Satie, 1890): the notes checked against the Mutopia Project's edition (SatieE/Gnossienne/no_1,
  whose typesetting is CC BY-SA 4.0; only the composer's notes are used here).
- **Waltz in C sharp minor, Op. 64 No. 2** (Chopin, 1847): the Brandus first edition as encoded by the Fryderyk Chopin
  Institute's Heritage in Open Access (pl-wnifc/humdrum-chopin-first-editions).
- **The Girl with the Flaxen Hair** (Debussy, 1910): a CC0 transcription in the PDMX collection, and the opening bars
  on Wikimedia Commons. The chords under it are Lo-FM's own.
- **Gnossienne No. 3** (Satie, 1890), **Gymnopedie No. 3** (Satie, 1888), **Prelude in C, BWV 846** (Bach, 1722),
  **Nocturne in E flat, Op. 9 No. 2** (Chopin, 1832): the Mutopia Project's editions (SatieE/Gnossienne/no_3,
  SatieE/gymnopedie_3, BachJS/BWV846/wtk1-prelude1, ChopinFF/O9/chopin_nocturne_op9_n2; the typesetting of the
  Gnossienne and the Nocturne is CC BY-SA, and only the composers' notes are used here).
- **Canon in D** (Pachelbel, about 1680): written out from the piece as it is known; its long notes and its quavers
  agree with the Mutopia Project's piano arrangement (PachelbelJ/CanonInD), octaves apart.

In each, what follows the composer's bars (the section called `play`) is Lo-FM's own. The covers are drawn by
`tools/keys_covers.py`.

## ELECTROJAZZ (records 60 to 73)

Fourteen records from the store: four of electroswing, **Gin Fizz**, **Spats**, **Penny Arcade** and **Shoeshine**
(`tracks/70-*.txt` to `tracks/73-*.txt`, which need Lo-FM 0.3.0 for their saxophone), and ten for late at night: **Night Bus**, **Acid Rain**, **Blue Circuit**, **Late Train Home**, **Rooftop Aerials**,
**Slow Dial**, **Corner Table**, **Tape Head**, **After Hours** and **Last Orders** (`tracks/60-*.txt` to
`tracks/69-*.txt`). Every tune, and its chords, is Lo-FM's own: nothing in them is taken from another piece. The
covers are drawn by `tools/jazz_covers.py`.

## TURF SMOKE, TULIP GLASS and MUSTARD FIELD (records 10 to 15, 92 to 97 and 30 to 35)

Eighteen records from the store, six in the old modes of Irish music, six in Turkish makams (as near as a piano's twelve
notes come to them) and six inspired by Punjabi folk and bhangra. Every tune is Lo-FM's own; the rhythms Düyek, Sofyan
and the chaal are traditional. They are made by an outsider to these traditions: corrections are welcome. The covers
are made by `tools/scene_covers.py` from the pictures in `tools/cover-art/`.

## ENGAWA (records 26 to 29 and 36 to 39)

Eight records, **Asagiri**, **Hanami**, **Fūrin**, **Matsuri**, **Yūdachi**, **Tsukimi**, **Kitakaze** and **Yuki**, after
the pieces of those names in AISLING's Engawa pack. Every tune is Lo-FM's own; the scales (Miyako, Hirajoshi and the
five-note ones) are traditional. They are made by an outsider to this music: corrections are welcome. The covers are
made from the pictures in `tools/cover-art/`.

## ADDIS (records 53 to 59 and 75)

BUNA, PIASSA LATE, RAIN ON TIN, ADEY ABEBA, MERKATO, ENTOTO, ABAY and LAST TAXI. Every tune is Lo-FM's own, in the
manner of Ethiopian jazz and copied from no recording; the scales (Tizita, Bati, Ambassel and Anchihoye) are traditional,
and here in equal temperament. They were made by an outsider and no Ethiopian musician has checked them yet: corrections
are welcome. The cover pictures were drawn with an image generator (Google's Gemini).
