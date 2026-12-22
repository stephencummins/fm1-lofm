/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo-FM's picture: the record's cover, shown as on an old television (scan lines, a picture that bends, static), with
   a row of lamps for the slices. Drawn a strip at a time, so the FM-1 needs no room for a whole picture. No
   hardware in here. */
#ifndef LF_SCENE_H
#define LF_SCENE_H
#include <stdint.h>

/* A record's file names a shot (lf_rec.h). Numbers 0-9 were the scenes the Christmas edition (LoFM-1 0.1.0) drew
   in code; this firmware draws none of them, and shows every record's cover. */
enum { LF_SHOT_COVER = 10, LF_SHOTS = 32 };
/* What moves on a cover. A light is one of the cover's 16 colours and how it changes; the weather is drawn over the
   picture, more of it as DUST goes up */
enum { LF_LIGHT_FLICKER = 1, LF_LIGHT_TWINKLE, LF_LIGHT_PULSE, LF_LIGHT_GLOW, LF_LIGHT_N,   /* a lamp that dips now and then; single dots that blink, each in its own time; brighter on the beat; a slow breath */
       LF_LIGHTS = 4 };                                                                        /* the most a cover has */
enum { LF_WX_NONE, LF_WX_RAIN, LF_WX_SNOW, LF_WX_BUBBLES, LF_WX_SMOKE, LF_WX_MOTES, LF_WX_N };   /* motes: specks of light adrift */

typedef struct {
    float t;                  /* seconds: the picture's bend, the static */
    float beat;               /* beats since the track began: the cover sways to it */
    float wobble, dust;       /* the knobs, 0..1: how far the picture bends; how much static */
    int slot, slots;          /* the slice playing, of 16 (or 12): its lamp is lit */
    float kick;               /* 1 at a kick, falling: the picture dips with it */
    float filter;             /* the knob, -1..1: the picture goes soft and dim (left of the middle), or thin, only its edges left (right) */
    uint32_t held;            /* the slices held (bit i): their lamps glow */
    float stopped;            /* 0..1: the tape stopped: the picture loses its hold */
    const uint8_t *fx;        /* the cover's lights and weather (lf_rec.h: "FX", the weather, how many lights, then a colour and a kind each); 0: none */
    const uint8_t *cover;     /* 16 colours (two bytes each, low first), then 80 rows of 80 pixels, two a byte (lf_rec.h); 0: a plain sleeve */
    const uint16_t *photo;    /* a smooth cover (lf_pic.h), 240 x 240 in the screen's colours: shown instead; 0: none */
    /* CHOP's cuts: slashes across the picture, each a line (ax * x + ay * y = c, the pair a unit vector times 256) with
       what lies past it slid along the cut and a little away, by sx, sy pixels; gap: how wide the cut shows, in
       256ths of a pixel. The app starts one at each chop and lets it close again */
    struct { int16_t ax, ay, sx, sy; int32_t c, gap; } slash[4];
    int slashes;
} LfView;

/* rows y0 .. y0+n-1 of the 240 x 240 picture, into px (240 * n, RGB565) */
void lf_scene_rows(const LfView *v, uint16_t *px, int y0, int n);
#endif
