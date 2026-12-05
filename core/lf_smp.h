/* SPDX-License-Identifier: GPL-3.0-only */
/* LoFM-1's sampled sounds: one-shots, and held notes that go round a loop, kept as 4-bit IMA ADPCM
   (tools/samples/pack.py), decoded as they play. */
#ifndef LF_SMP_H
#define LF_SMP_H
#include <stdint.h>
#include "lf_samples.h"

typedef struct { const uint8_t *data; uint32_t len; uint16_t rate; uint8_t idx0, root; uint32_t loop; } LfSmp;   /* len: in samples; root: its MIDI note, 0 none;
                                                                    loop: 0, or the sample it goes back to from its end, round and round */
extern const LfSmp lf_smp[LF_SMP_N];

typedef struct {
    const LfSmp *s;            /* NULL: not playing */
    uint32_t n;                /* samples decoded so far */
    int32_t pred; int idx;     /* the decoder */
    int32_t lpred; int lidx;   /* the decoder as it was where the loop begins */
    float a, b, ph, inc;       /* the two samples around the playing point, where between them, its step a frame */
    float gain, pan, lp, cut;  /* level, 0 left .. 1 right, a one-pole low pass's state and its step (1: open) */
    float fade, rel;           /* fade > 0: let go, the level left; rel: what it is multiplied by each frame */
} LfVoice;

void lf_voice_on(LfVoice *v, int smp, float sr, float pitch, float gain, float pan, float cut);
void lf_voice_on_smp(LfVoice *v, const LfSmp *s, float sr, float pitch, float gain, float pan, float cut);   /* one not in lf_smp[] */
float lf_voice(LfVoice *v);    /* the next frame, 0 once it has ended */
static inline void lf_voice_choke(LfVoice *v) { if (v->s && v->fade <= 0.0f) v->fade = 1.0f; }
static inline void lf_voice_off(LfVoice *v, float rel) { if (v->s && v->fade <= 0.0f) { v->fade = 1.0f; v->rel = rel; } }
#endif
