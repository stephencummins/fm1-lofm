/* SPDX-License-Identifier: GPL-3.0-only */
/* LoFM-1's picture: a shot for each track, drawn in code (flat painted grounds, uneven ink lines, big snow, small
   figures on loops of a few drawings), and shown as on an old television: scan lines, a picture that bends, static.
   Drawn a strip at a time, so the FM-1 needs no room for a whole picture. No hardware in here. */
#ifndef LF_SCENE_H
#define LF_SCENE_H
#include <stdint.h>

enum { LF_SHOT_TREE, LF_SHOT_POND, LF_SHOT_LOT, LF_SHOT_WALK, LF_SHOT_FLAKES, LF_SHOT_WINDOW, LF_SHOT_SNOWMAN, LF_SHOT_SLEIGH, LF_SHOT_NIGHT, LF_SHOT_BLEAK,
       LF_SHOT_COVER,          /* the record's own cover (LfView.cover), a still */
       LF_SHOTS };

typedef struct {
    int shot;                 /* LF_SHOT_* */
    float t;                  /* seconds: the snow, the picture's bend, the lines' boil */
    float beat;               /* beats since the track began: what the figures move to */
    float wobble, dust;       /* the knobs, 0..1: how far the picture bends; how much snow and static */
    int slot, slots;          /* the slice playing, of 16 (or 12): its bulb is lit */
    int section;              /* how far through the track: the shot builds with it */
    float kick;               /* 1 at a kick, falling: the picture dips with it */
    float filter;             /* the knob, -1..1: fog comes up (left of the middle), frost grows in from the edges (right) */
    uint32_t held;            /* the slices held (bit i): their bulbs stay lit */
    int out;                  /* parts left out: 1 the drums, 2 the bass: their figures sit it out */
    float stopped;            /* 0..1: the tape stopped: the picture loses its hold */
    const uint8_t *cover;     /* LF_SHOT_COVER: 16 colours (two bytes each, low first), then 80 rows of 80 pixels, two a byte (lf_rec.h); 0: none */
} LfView;

/* rows y0 .. y0+n-1 of the 240 x 240 picture, into px (240 * n, RGB565) */
void lf_scene_rows(const LfView *v, uint16_t *px, int y0, int n);
#endif
