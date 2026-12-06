/* SPDX-License-Identifier: GPL-3.0-only */
#include "lf_smp.h"
#include <stddef.h>

static const int16_t STEP[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55,
    60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
    4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
    20350, 22385, 24623, 27086, 29794, 32767 };
static const int8_t INDEX[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

static float next(LfVoice *v)
{
    const LfSmp *s = v->s;
    if (v->n >= s->len) {
        if (!s->loop) return 0.0f;
        v->n = s->loop; v->pred = v->lpred; v->idx = v->lidx;      /* round again, the decoder as it first came by */
    }
    if (s->loop && v->n == s->loop) { v->lpred = v->pred; v->lidx = v->idx; }
    int code = (s->data[v->n >> 1] >> (4 * (v->n & 1))) & 15, step = STEP[v->idx];
    int32_t q = step >> 3;
    if (code & 4) q += step;
    if (code & 2) q += step >> 1;
    if (code & 1) q += step >> 2;
    v->pred += code & 8 ? -q : q;
    if (v->pred > 32767) v->pred = 32767; else if (v->pred < -32768) v->pred = -32768;
    v->idx += INDEX[code & 7];
    if (v->idx < 0) v->idx = 0; else if (v->idx > 88) v->idx = 88;
    v->n++;
    return (float)v->pred * (1.0f / 32768.0f);
}

void lf_voice_on(LfVoice *v, int smp, float sr, float pitch, float gain, float pan, float cut)
{
    lf_voice_on_smp(v, &lf_smp[smp], sr, pitch, gain, pan, cut);
}
void lf_voice_on_smp(LfVoice *v, const LfSmp *s, float sr, float pitch, float gain, float pan, float cut)
{
    v->s = s; v->n = 0; v->pred = 0; v->idx = v->s->idx0;
    v->inc = (float)v->s->rate * pitch / sr; v->ph = 0.0f;
    v->gain = gain; v->pan = pan; v->lp = 0.0f; v->cut = cut; v->fade = 0.0f; v->rel = 0.997f;
    v->a = next(v); v->b = next(v);
}

float lf_voice(LfVoice *v)
{
    if (!v->s) return 0.0f;
    float x = v->a + (v->b - v->a) * v->ph;
    v->ph += v->inc;
    while (v->ph >= 1.0f) { v->ph -= 1.0f; v->a = v->b; v->b = next(v); }
    if (v->n >= v->s->len && v->a == 0.0f && v->b == 0.0f) v->s = NULL;
    v->lp += v->cut * (x - v->lp);
    x = v->lp * v->gain;
    if (v->fade > 0.0f) { x *= v->fade; v->fade *= v->rel; if (v->fade < 0.003f) v->s = NULL; }
    return x;
}
