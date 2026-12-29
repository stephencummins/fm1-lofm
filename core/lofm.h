/* SPDX-License-Identifier: GPL-3.0-only */
/* LoFM-1's sound: a band plays a track, the keys and bells go onto "the record" (wow, flutter, crackle, a narrow
   band, 8 bits at a third of the rate), and quiet drums and a bass play over it, the record dipping on each kick.
   No hardware in here: the firmware (app/) and the simulator's renderer (port/host/render.c) both call it.
   The records are written in tracks/NAME.txt. tools/track.py makes each into a record's file for the record store
   (lf_rec.h), and the few the firmware carries into core/lf_tracks.c. */
#ifndef LOFM_H
#define LOFM_H
#include <stdint.h>
#include "lf_smp.h"

typedef struct { uint8_t root; uint8_t n[4]; } LfChord;        /* the bass's note; the keys' notes (0: none) */
typedef struct { uint16_t at; uint8_t note, len, vel; } LfNote;   /* at, len: in steps, from the section's start; vel 1..9 */

/* A beat: a bar of patterns, a character a step ('.': nothing):
     kick   '1'..'9' how hard
     snare  '1'..'9' the snare (the brush, in the brushes kit), 'r' a rim click, 's' a brush stir
     hat    '1'..'9' closed, 'o' open, 'R' the ride
     foot   '1'..'9' the hi-hat closed with the foot
     shaker '1'..'9' a shaker
     sleigh '1'..'9' sleigh bells
     comp   '1'..'9' the keys play the chord, 'n' only where the chord is a new one
     bass   'R' the root, '5' its fifth, 'o' the root an octave up, 'a' a step below the next chord's root,
            'n' the root, only where the chord is a new one */
typedef struct { const char *kick, *snare, *hat, *foot, *shaker, *sleigh, *comp, *bass; } LfBeat;

typedef struct {
    uint8_t bars, beat, parts;           /* how long; which beat; which parts play (LF_P_*) */
    const LfChord *chord;                /* two a bar: its first half, its second (in five: its three beats, its two) */
    const LfNote *tune; uint16_t n_tune; /* the tune, on the keys */
    const LfNote *bell; uint16_t n_bell; /* the glockenspiel's notes */
    const LfNote *arp; uint16_t n_arp;   /* and a line for the other keyboard: the piano under an electric piano, or the other way */
} LfSection;

typedef struct {
    const char *name, *credit;
    uint8_t steps;                       /* a bar: 16 (4/4), 20 (5/4: three beats and two), four steps a beat; or 12 (6/8, six steps a beat) */
    uint8_t kit, keys;                   /* LF_KIT_*, LF_KEYS_* */
    uint8_t n_sections, loop_to;         /* after the last section, the one played next */
    uint8_t swing8;                      /* 1: the swing is of the eighths (jazz), not of the sixteenths (hip-hop); not in 6/8 */
    float bpm, swing;                    /* beats a minute; 0.5 straight .. 0.66 */
    const LfBeat *beat;
    const LfSection *section;
    const LfSmp *rec; uint8_t rec_bars, shot;  /* a recording that is the record itself, started again every rec_bars bars (NULL: none); shot: the picture (lf_scene.h) */
    float drums;                         /* the drums' level on this record: 1 as they are, 0.355 is 9 dB down */
    uint8_t bass, lead;                  /* LF_BASS_*: who plays the bass's line; LF_LEAD_*: who plays the tune */
} LfTrack;
enum { LF_KIT_STICKS, LF_KIT_BRUSHES, LF_KIT_DARBUKA, LF_KIT_DHOL, LF_KIT_CONGAS, LF_KIT_N };   /* (0.5) the darbuka and the dhol, made, not recorded:
       on them the kick is the dum (the dhol's bass skin), the snare the tek (its treble skin; 'r' the ka, a lighter one) and
       the hats the other hand's light strokes; (0.6) two congas, made: the kick the low drum's open tone, the snare the
       high one's ('r' a slap, 's' a soft one), the hats the heel and toe of the hand, between */
enum { LF_KEYS_PIANO, LF_KEYS_EP, LF_KEYS_ORGAN, LF_KEYS_GUITAR,     /* the upright piano; an electric piano; a small organ, for a hymn; a guitar with nylon strings */
       LF_KEYS_VIBES, LF_KEYS_STRINGS, LF_KEYS_CELESTA,              /* a vibraphone, soft mallets; strings on tape, as a tape keyboard plays them; a celesta */
       LF_KEYS_HARMONIUM, LF_KEYS_KOTO, LF_KEYS_N };                 /* (0.5) a harmonium: reeds and a bellows; (0.6) a koto */
enum { LF_BASS_PLUCK, LF_BASS_UPRIGHT, LF_BASS_N };                  /* the plucked string the engine makes; a double bass, recorded */
enum { LF_LEAD_KEYS, LF_LEAD_TRUMPET, LF_LEAD_VIBES, LF_LEAD_SAX, LF_LEAD_TUMBI, LF_LEAD_KOTO, LF_LEAD_SHAMISEN, LF_LEAD_KOKYU, LF_LEAD_N };    /* the tune on the keys; on a trumpet with a Harmon mute; on the vibraphone; on a saxophone;
       (0.5) on a tumbi, the single bright string of Punjabi folk, its accented notes picked three times; (0.6) on a koto, its long notes bent by the left hand; or on a shamisen, struck, dry, its accents bent a little; or on a kokyu, bowed, sliding from note to note */

enum { LF_FILTER, LF_WOBBLE, LF_DUST, LF_CHOP, LF_KNOBS };   /* FILTER -1 low pass .. 0 off .. 1 high pass; the rest 0..1 */
enum { LF_P_KEYS = 1, LF_P_BASS = 2, LF_P_DRUMS = 4, LF_P_TUNE = 8, LF_P_BELLS = 16, LF_P_ARP = 32, LF_P_ALL = 63 };   /* (a recording, LfTrack.rec, is no part: it always plays) */

void lf_init(float sr, uint32_t seed);          /* seed 0: every playing the same, for measuring */
void lf_play(const LfTrack *t);                 /* the needle down at the track's start */
void lf_seed(uint32_t seed);                    /* another playing from here on: no two alike */
void lf_knob(int knob, float v);
void lf_speed(float m);                         /* the tempo, times m (0.75 .. 1.3; 1 as written): from the next step */
void lf_parts(unsigned mask);                   /* which parts may play (LF_P_*): a part left out finishes its notes */
void lf_render(float *lr, int n);               /* n frames, left and right in turn, -1..1 */

/* The chopper's hands. Call these from where lf_render is called (the audio's side), not from beside it.
   A slice is a pair of steps: 16 of them in two bars of four (12 in two bars of three: keys 12..15 are 0..3 again). */
enum { LF_M_STOP, LF_M_HALF, LF_M_REVERSE, LF_M_STUTTER,      /* held: the tape stops; half speed; backwards; the last step over and over */
       LF_M_NODRUMS, LF_M_NOBASS, LF_M_ALONE,                 /* held: the drums out; the bass out; the keys alone */
       LF_M_COWBELL, LF_M_SKIP, LF_M_PHASER,                  /* struck: a cowbell; the needle skips. Held: a phaser on the record */
       LF_M_MORE,                                             /* struck: more cowbell, a good deal louder */
       LF_MOVES };
void lf_slice(int k, int down);                 /* a white key, 0..15: its slice, for as long as it is held; several, in turn */
void lf_move(int move, int down);
int lf_bar(void);                               /* bars played since lf_play (-1 before the first) */
int lf_section(void);                           /* the section playing */
int lf_slot(void);                              /* the slice heard: 0 .. steps-1 over two bars (-1 before the first) */
int lf_chops(int *at);                          /* how often CHOP has put something else in a slice's place since lf_play; at: the last such place */
float lf_kick(void);                            /* 1 at a kick, falling */
float lf_beat(void);                            /* where the music HEARD is, in beats from the start: it goes back with a slice
                                                   played again, backwards with the record, and stops with the tape */
int lf_loops(void);                             /* how many times the track has come round to loop_to */

/* A record left alone runs out instead of coming round: with lf_once(1) the music stops at the end of the last
   section (the surface goes on turning), and lf_ended counts the frames since. lf_play starts the next. */
void lf_once(int on);
int lf_ended(void);                             /* frames since the record ran out; 0 while it plays */

/* MIDI out: the notes as they sound and the clock, for whoever is listening. After each lf_render (and after
   lf_quiet) take them with lf_midi, in order. Notes: the keys (comp, tune, the other keyboard) on LF_CH_KEYS, the
   bass, the bells, and the drums as General MIDI on channel 10. The clock: start (FA) just before the first
   note, then six ticks (F8) a step, evenly through the swing, and stop (FC) from lf_quiet or when the record
   runs out. With six steps a beat (6/8) that is 36 ticks a beat: the clock counts quarter notes. */
enum { LF_CH_KEYS = 0, LF_CH_BASS = 1, LF_CH_BELLS = 2, LF_CH_DRUMS = 9 };
typedef struct { uint16_t at; uint8_t st, d1, d2; } LfMidi;   /* at: the frame of the last lf_render it belongs to */
int lf_midi(LfMidi *m);                         /* the next message; 0: no more */
void lf_quiet(void);                            /* the needle lifts: every note off, the clock stopped; nothing more till lf_play */
int lf_sounding(void);                          /* the notes on and not yet off */

extern const LfTrack *const lf_tracks[];        /* lf_tracks.c: the records the firmware carries (tracks/builtin.list) */
extern const uint8_t *const lf_fx[];            /* what moves on each one's cover (lf_rec.h, from "FX" on): 0, nothing */
extern const uint8_t *const lf_covers[];        /* and each one's cover, as a record's file keeps it (lf_rec.h): 0, none */
extern const int lf_ntracks;
#endif
