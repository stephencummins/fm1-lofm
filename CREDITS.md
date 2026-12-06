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
- **The vibraphone** (soft mallets) and **the cowbell** are also from **VCSL**.
- **The upright bass** is recordings from **D. Smolken's double bass**, played by Drogomir Smolken, released under
  CC0 1.0: <https://github.com/sfzinstruments/dsmolken.double-bass>. `tools/samples/bass.txt` names each recording.
- **The trumpet** (a Harmon mute in it) and **the strings** (sections of cellos and violas, played as a tape keyboard plays
  them) are recordings from **VSCO 2 Community Edition** by Versilian Studios,
  released under CC0 1.0: <https://github.com/sgossner/VSCO-2-CE>. `tools/samples/vsco.txt` names each recording.
  That library's LICENSE is the CC0 1.0 text without Creative Commons's opening notice; `tools/samples/fetch.py`
  accepts exactly those two texts.
- **The celesta** is made by the firmware (a bar's note and the steel's short ring over it): no recording.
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
