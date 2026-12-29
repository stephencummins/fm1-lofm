/* SPDX-License-Identifier: GPL-3.0-only */
#include "lofm.h"
#include "lf_smp.h"
#include <stddef.h>
#include "fastmath.h"   /* fm1-base's (base/include): the device has no libm to spend on a sample */

#define TAU 6.28318530718f
/* (no <string.h>: the FM-1 has no C library to include) */
#define ZERO(x) zero(&(x), sizeof(x))
static void zero(void *p, uint32_t n) { volatile uint8_t *b = p; while (n--) *b++ = 0; }
static float SR, DT, SR3, DT3;      /* the rate, and a third of it: the record's, and all that goes onto it, and the bass */
static uint32_t rng;
static inline uint32_t r32(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static inline float rnd(void) { return (float)(r32() >> 8) * (1.0f / 16777216.0f); }       /* 0..1 */
static inline float rnds(void) { return rnd() * 2.0f - 1.0f; }                              /* -1..1 */
static inline float hz_of(float midi) { return 440.0f * fm_exp2f((midi - 69.0f) * (1.0f / 12.0f)); }
static inline float pole(float hz) { float k = TAU * hz * DT; return k / (1.0f + k); }     /* a one-pole's step */
static inline float pole3(float hz) { float k = TAU * hz * DT3; return k / (1.0f + k); }   /* and at the third rate */
/* what stays the same while a track plays, worked out once (lf_init), so no sample has a divide in it */
static struct { float bass_glide, bass_att, bass_gate, bass_rel, bass_pluck, key_att, key_rel, key_bark, key_tine, piano_rel,
                drift, rec_hp, smooth, hiss, rumble, thump, duck, drum_lp, turn, flut, trem, thump_inc, stop, hush, org_att, org_rel, org_trem,
                vib_rel, vib_trem, tpt_cut, tpt_rel, tpt_shake, tpt_age, str_rel, str_slow, str_fast, cel_rel, cel_ring, upr_cut, upr_rel; } K;
static inline float soft(float x) { x = x < -1.5f ? -1.5f : x > 1.5f ? 1.5f : x; return x - x * x * x * (4.0f / 27.0f); }

/* ---- the knobs and the parts ---- */
static float knob[LF_KNOBS], knob_now[LF_KNOBS];
static unsigned parts = LF_P_ALL;
void lf_knob(int k, float v) { if (k >= 0 && k < LF_KNOBS) knob[k] = v; }
void lf_parts(unsigned m) { parts = m; }

/* ---- the drums: sampled one-shots ---- */
#define NDRUM 8
static LfVoice drum[NDRUM];
static int drum_next, hat_voice = -1;
static float duck;                                  /* 1 at a kick, falling: the record dips by it */

static void drum_hit(int smp, float vel, float pitch, float pan, int is_hat)
{
    float level = smp == LF_KICK || smp == LF_KICK_SOFT ? 0.8f : smp == LF_STIR ? 1.6f : 1.25f;
    if (is_hat && hat_voice >= 0) lf_voice_choke(&drum[hat_voice]);
    int v = drum_next; drum_next = (drum_next + 1) % NDRUM;
    if (drum[v].s) for (int i = 0; i < NDRUM; i++) if (!drum[i].s) { v = i; break; }
    int metal = is_hat || smp == LF_RIDE || smp == LF_RIDE_BRUSH || smp == LF_HAT_BRUSH || smp == LF_SHAKER || smp == LF_SLEIGH;
    lf_voice_on(&drum[v], smp, SR, pitch * (1.0f + 0.004f * rnds()), (metal ? 1.2f * vel : vel * fm_sqrtf(vel)) * level, pan,
                pole(metal ? 7000.0f + 6000.0f * vel : 1500.0f + 11000.0f * vel * vel));
    if (is_hat) hat_voice = v; else if (hat_voice == v) hat_voice = -1;
}

/* ---- the bass: a plucked low string, after an upright. At the third rate: there is nothing high in it ---- */
static struct { float ph, hz, aim, env, pluck, hold, gate; } bass;
static void bass_on(float midi, float secs, float vel)
{
    bass.aim = hz_of(midi); bass.hz = bass.aim * 1.05f; bass.gate = vel; bass.pluck = 1.0f; bass.hold = secs * SR3;
}
static inline float bass_tick(void)
{
    if (bass.gate <= 0.0f && bass.env < 1e-4f) return 0.0f;
    bass.hz += (bass.aim - bass.hz) * K.bass_glide;
    bass.ph += bass.hz * DT3; if (bass.ph >= 1.0f) bass.ph -= 1.0f;
    if (bass.hold > 0.0f) { bass.hold -= 1.0f; bass.env += (bass.gate - bass.env) * K.bass_att; bass.gate *= K.bass_gate; }
    else { bass.gate = 0.0f; bass.env *= K.bass_rel; }
    bass.pluck *= K.bass_pluck;
    float p = bass.ph;
    float x = fm_sin_turns(p) + (0.45f + 0.6f * bass.pluck) * fm_sin_turns(2.0f * p) + (0.18f + 0.4f * bass.pluck) * fm_sin_turns(3.0f * p + 0.064f);
    return fm_tanhf(1.3f * x * bass.env);
}

/* ---- the keys: an electric piano from two FM pairs (the body, and the tine's ring). At the third rate ---- */
#define NKEY 10
typedef struct { float pc, pm, pt, hz, env, bark, tine, vel, hold, body; int on; } Key;
static Key key[NKEY];
static int key_next, keys_on;
static float trem_ph;
static void key_on(float midi, float secs, float vel)
{
    Key *k = &key[key_next]; key_next = (key_next + 1) % NKEY;
    for (int i = 0; i < NKEY; i++) if (!key[i].on) { k = &key[i]; break; }
    k->hz = hz_of(midi); k->vel = vel; k->env = 0.0f; k->bark = 1.0f; k->tine = 1.0f; k->hold = secs * SR3; k->on = 1;
    k->body = 1.0f - DT3 / (2.6f * (220.0f / (k->hz + 110.0f) + 0.45f));          /* low notes ring longer */
    k->pc = k->pm = k->pt = 0.0f;
    keys_on = 1;
}
static inline float keys_tick(void)
{
    if (!keys_on) return 0.0f;
    float out = 0.0f;
    int any = 0;
    for (int i = 0; i < NKEY; i++) {
        Key *k = &key[i];
        if (!k->on) continue;
        if (k->hold > 0.0f) { k->hold -= 1.0f; k->env += (1.0f - k->env) * K.key_att; }
        else { k->env *= K.key_rel; if (k->env < 1e-4f) { k->on = 0; continue; } }
        any = 1;
        k->bark *= K.key_bark; k->tine *= K.key_tine; k->vel *= k->body;
        k->pc += k->hz * DT3; if (k->pc >= 1.0f) k->pc -= 1.0f;
        k->pm += k->hz * DT3; if (k->pm >= 1.0f) k->pm -= 1.0f;
        k->pt += k->hz * 14.0f * DT3; if (k->pt >= 1.0f) k->pt -= 1.0f;
        float a = k->pc;                                         /* phases in turns: the indexes are radians / 2 pi */
        float x = fm_sin_turns(a + (0.0875f + 0.3f * k->vel * k->bark) * fm_sin_turns(k->pm))
                + 0.35f * k->tine * fm_sin_turns(a + 0.095f * k->tine * fm_sin_turns(k->pt));
        out += x * k->env * k->vel;
    }
    keys_on = any;
    trem_ph += K.trem; if (trem_ph >= 1.0f) trem_ph -= 1.0f;
    return out * (0.86f + 0.14f * fm_sin_turns(trem_ph));
}

/* ---- the organ: a small one, as in a chapel: four pipes to a note, a slow breath in and out. At the third rate ---- */
#define NORG 12
#define ORG_GAIN 0.09f
typedef struct { float ph, hz, env, vel, hold; int on; } Org;
static Org org[NORG];
static int org_next, org_on_any;
static float org_trem;
static int org_reed;                                /* (0.5) the harmonium: the organ's pipes as reeds, and a bellows */
static void organ_on(float midi, float secs, float vel)
{
    Org *o = &org[org_next]; org_next = (org_next + 1) % NORG;
    for (int i = 0; i < NORG; i++) if (!org[i].on) { o = &org[i]; break; }
    o->hz = hz_of(midi + 0.04f * rnds()); o->vel = 0.25f + 0.75f * vel; o->env = 0.0f; o->ph = rnd(); o->hold = secs * SR3; o->on = 1;
    org_on_any = 1;
}
static inline float organ_tick(void)
{
    if (!org_on_any) return 0.0f;
    float out = 0.0f;
    int any = 0;
    for (int i = 0; i < NORG; i++) {
        Org *o = &org[i];
        if (!o->on) continue;
        if (o->hold > 0.0f) { o->hold -= 1.0f; o->env += (1.0f - o->env) * K.org_att; }
        else { o->env *= K.org_rel; if (o->env < 1e-4f) { o->on = 0; continue; } }
        any = 1;
        o->ph += o->hz * DT3; if (o->ph >= 1.0f) o->ph -= 1.0f;
        float p = o->ph;
        float p2 = 2.0f * p; if (p2 >= 1.0f) p2 -= 1.0f;
        float p3 = 3.0f * p; p3 -= (float)(int)p3;
        float p4 = 2.0f * p2; if (p4 >= 1.0f) p4 -= 1.0f;
        if (org_reed) {                                     /* a reed: its odd harmonics strong and the upper ones not far behind */
            float p5 = 5.0f * p; p5 -= (float)(int)p5;
            out += (fm_sin_turns(p) + 0.6f * fm_sin_turns(p2) + 0.62f * fm_sin_turns(p3) + 0.34f * fm_sin_turns(p4) + 0.3f * fm_sin_turns(p5))
                   * o->env * o->vel * 0.8f;
        } else
        out += (fm_sin_turns(p) + 0.55f * fm_sin_turns(p2) + 0.22f * fm_sin_turns(p3) + 0.16f * fm_sin_turns(p4)) * o->env * o->vel;
    }
    org_on_any = any;
    org_trem += K.org_trem; if (org_trem >= 1.0f) org_trem -= 1.0f;
    if (org_reed) return out * (0.86f + 0.14f * fm_sin_turns(0.37f * org_trem));   /* (the bellows: slower and deeper than a tremulant) */
    return out * (0.93f + 0.07f * fm_sin_turns(org_trem));
}

/* ---- the guitar: nylon strings, plucked. A string is a loop of sound as long as its note, a little duller each
        time round (Karplus and Strong's string); the pluck is a burst of soft noise. At the third rate ---- */
#define NGTR 8
#define GTR_N 256
#define GTR_GAIN 0.95f
/* (0.6) the koto is the same eight strings, brighter: picked close to the bridge, a brighter loop (ls), a shallow box that
   carries little of the lowest partials, and a left hand. The hand pushes the ringing string down behind its bridge: the
   note rises to the next of the scale and comes back, or only wavers, always up from its pitch (as AISLING 1.12 has it,
   timed from a player's recording) */
#define KO_RING 5.5f                                             /* to 60 dB down at D3, seconds; a high string less */
#define KO_AT 0.28f                                              /* the pluck, then the push, seconds */
#define KO_HELD 0.62f                                            /* and how long it is held */
#define KO_TAU 0.055f                                            /* each of its two smoothings */
#define KO_YURI 5.0f                                             /* the waver, a second */
#define KO_THIN 0.6f
#define KO_CTL 16                                                /* the hand moves once in so many samples */
#define KO_GAIN 0.36f                                            /* as loud as the guitar on the same record */
typedef struct { float buf[GTR_N], len, last, fb, hold; int w, on, left; float ls, len0, push, yuri, now, mid, y, t, at, held, tau; int koto, midi, ctl; } Gtr;
static Gtr gtr[NGTR];
static int gtr_next, gtr_on_any;
static float ko_body, ko_lp;                                    /* the box: what it takes off, and its step */
static void guitar_on(float midi, float secs, float vel)
{
    Gtr *g = &gtr[gtr_next];
    float hz = hz_of(midi + 0.03f * rnds()), len = SR3 / hz - 0.5f, lp = 0.0f;   /* (the loop's own filter is half a sample long) */
    if (len < 2.0f || len > (float)(GTR_N - 4)) return;
    gtr_next = (gtr_next + 1) % NGTR;
    for (int i = 0; i < NGTR; i++) if (!gtr[i].on) { g = &gtr[i]; break; }
    int n = (int)len + 3;
    for (int i = 0; i < GTR_N; i++) g->buf[i] = 0.0f;
    for (int i = 0; i < n; i++) { lp += (rnds() - lp) * (0.3f + 0.4f * vel); g->buf[i] = lp * (0.1f + 0.9f * vel); }   /* a harder pluck is brighter */
    g->w = n; g->len = len; g->last = 0.0f; g->fb = 0.9985f - 0.25f / len; g->hold = (secs + 0.5f) * SR3;   /* (a string rings on after its note) */
    g->left = (int)(7.0f * SR3); g->on = 1; g->ls = 0.5f; g->koto = 0;
    gtr_on_any = 1;
}
/* sham: the shamisen, the same string on a skin: struck with a broad plectrum that hits the skin too, dry and soon gone, its
   push quick and small (the finger on the neck, not the hand behind a bridge) */
#define SH_RING 1.7f
#define SH_GAIN 0.42f                                           /* as loud in the mix as the tumbi it took over from */
#define SH_AT 0.10f
#define SH_HELD 0.16f
#define SH_TAU 0.028f
static void koto_on(int midi, float secs, float vel, float push, float yuri, int sham)
{
    /* what the note's own partial may lose a turn (e, nepers), two fifths of it in the loop's filter, whatever the pitch:
       so a high string rings as long as a player's does, and its bend is heard */
    float hz = hz_of((float)midi + 0.02f * rnds()), e = 6.9f / ((sham ? SH_RING : KO_RING) * fm_exp2f((50.0f - (float)midi) * (1.0f / 30.0f)) * hz),
          q = fm_minf(0.4f * e / (1.0f - fm_cosf(6.2831853f * hz * DT3)), 0.21f), ls = 0.5f - fm_sqrtf(0.25f - q);
    float len = SR3 / hz - ls, lp = 0.0f, mean = 0.0f;
    if (len < 6.0f || len > (float)(GTR_N - 4)) return;
    Gtr *g = &gtr[gtr_next];
    int same = 0;
    for (int i = 0; i < NGTR; i++) if (gtr[i].on && gtr[i].koto && gtr[i].midi == midi) { g = &gtr[i]; same = 1; break; }   /* the same string again */
    if (!same) {
        gtr_next = (gtr_next + 1) % NGTR;
        for (int i = 0; i < NGTR; i++) if (!gtr[i].on) { g = &gtr[i]; break; }
    }
    int n = (int)len + 3, d = (int)(len * (sham ? 0.06f : 0.12f)) + 1;
    for (int i = 0; i < GTR_N; i++) g->buf[i] = 0.0f;
    for (int i = 0; i < n; i++) {                               /* the plectrum: a sharp corner near the bridge, a little noise on it */
        float tri = i < d ? (float)i / (float)d : (float)(n - i) / (float)(n - d);
        lp += (1.5f * (tri - 0.5f) + (sham ? 1.0f : 0.45f) * rnds() - lp) * (0.45f + 0.5f * vel);
        g->buf[i] = lp; mean += lp;
    }
    mean /= (float)n;
    for (int i = 0; i < n; i++) g->buf[i] = (g->buf[i] - mean) * (0.1f + 0.9f * vel);
    g->w = n; g->len = g->len0 = len; g->last = 0.0f; g->fb = 1.0f - 0.6f * e; g->hold = (secs + (sham ? 0.15f : 1.2f)) * SR3;   /* (nobody damps a koto: it rings into the next notes) */
    g->left = (int)(7.0f * SR3); g->on = 1; g->ls = ls; g->koto = 1 + sham; g->midi = midi;
    g->at = sham ? SH_AT : KO_AT; g->held = sham ? SH_HELD : KO_HELD; g->tau = sham ? SH_TAU : KO_TAU;
    g->push = push; g->yuri = yuri; g->now = g->mid = g->y = g->t = 0.0f; g->ctl = KO_CTL;
    gtr_on_any = 1;
}
static void koto_hand(Gtr *g)
{
    const float dt = (float)KO_CTL * DT3, a = dt / g->tau;
    g->ctl = KO_CTL; g->t += dt;
    float to = g->t > g->at && g->t < g->at + g->held ? g->push : 0.0f;
    g->mid += a * (to - g->mid); g->now += a * (g->mid - g->now);
    g->y += dt * 4.0f * ((g->t > g->at ? g->yuri : 0.0f) - g->y);
    float ph = KO_YURI * g->t; ph -= (float)(int)ph;
    float up = g->now + g->y * (0.5f - 0.5f * fm_sin_turns(ph + 0.25f));
    g->len = (g->len0 + g->ls) * fm_exp2f(up * (-1.0f / 12.0f)) - g->ls;
}
static inline float guitar_tick(void)
{
    if (!gtr_on_any) return 0.0f;
    float out = 0.0f, ko = 0.0f, sh = 0.0f;
    int any = 0;
    for (int v = 0; v < NGTR; v++) {
        Gtr *g = &gtr[v];
        if (!g->on) continue;
        if (--g->left <= 0) { g->on = 0; continue; }
        if (g->hold > 0.0f) { g->hold -= 1.0f; if (g->hold <= 0.0f) { g->fb = 0.93f; if (g->left > 2000) g->left = 2000; } }   /* damped */
        any = 1;
        if (g->koto && (g->push > 0.0f || g->yuri > 0.0f) && --g->ctl <= 0) koto_hand(g);
        float at = (float)g->w - g->len;
        int i = (int)at;
        float fr = at - (float)i, a = g->buf[i & (GTR_N - 1)], b = g->buf[(i + 1) & (GTR_N - 1)], x = a + (b - a) * fr;
        if (g->koto) {                                          /* (read through four samples, not two: two would dull it, and more or less so as it bends) */
            float z = g->buf[(i - 1) & (GTR_N - 1)], c = g->buf[(i + 2) & (GTR_N - 1)];
            x += fr * (1.0f - fr) * (1.0f / 6.0f) * ((a - z) * (2.0f - fr) + (a - b) * (2.0f - fr) + (b - a) * (1.0f + fr) + (b - c) * (1.0f + fr)) ;
        }
        float y = ((1.0f - g->ls) * x + g->ls * g->last) * g->fb;
        g->last = x;
        g->buf[g->w & (GTR_N - 1)] = y; g->w++;
        if (g->w >= 2 * GTR_N) g->w -= GTR_N;
        if (g->koto == 1) ko += y; else if (g->koto) sh += y; else out += y;
    }
    gtr_on_any = any;
    ko_body += (ko - ko_body) * ko_lp;
    return out + KO_GAIN * (ko - KO_THIN * ko_body) + SH_GAIN * sh;
}

/* ---- (0.5) the tumbi: one steel string, high and bright, plucked hard and short; the guitar's string, with a brighter
        burst, a brighter loop and less ring. Its accented notes are picked three times (do_step). At the third rate ---- */
#define NTUM 4
#define TUM_N 128
#define TUM_GAIN 0.9f
typedef struct { float buf[TUM_N], len, last, fb, hold; int w, on, left; } Tum;
static Tum tum[NTUM];
static int tum_next, tum_any;
static void tumbi_on(float midi, float secs, float vel)
{
    Tum *g = &tum[tum_next];
    float hz = hz_of(midi + 0.04f * rnds()), len = SR3 / hz - 0.25f, lp = 0.0f;
    if (len < 2.0f || len > (float)(TUM_N - 4)) return;
    tum_next = (tum_next + 1) % NTUM;
    for (int i = 0; i < NTUM; i++) if (!tum[i].on) { g = &tum[i]; break; }
    int n = (int)len + 3;
    for (int i = 0; i < TUM_N; i++) g->buf[i] = 0.0f;
    for (int i = 0; i < n; i++) { lp += (rnds() - lp) * (0.7f + 0.25f * vel); g->buf[i] = lp * (0.2f + 0.8f * vel); }
    g->w = n; g->len = len; g->last = 0.0f; g->fb = 0.996f - 0.3f / len;
    g->hold = (secs < 0.6f ? secs : 0.6f) * SR3; g->left = (int)(2.5f * SR3); g->on = 1;   /* (a tumbi is struck, not held: it dies quickly) */
    tum_any = 1;
}
static inline float tumbi_tick(void)
{
    if (!tum_any) return 0.0f;
    float out = 0.0f;
    int any = 0;
    for (int v = 0; v < NTUM; v++) {
        Tum *g = &tum[v];
        if (!g->on) continue;
        if (--g->left <= 0) { g->on = 0; continue; }
        if (g->hold > 0.0f) { g->hold -= 1.0f; if (g->hold <= 0.0f) { g->fb = 0.95f; if (g->left > 1500) g->left = 1500; } }
        any = 1;
        float at = (float)g->w - g->len;
        int i = (int)at;
        float fr = at - (float)i, a = g->buf[i & (TUM_N - 1)], b = g->buf[(i + 1) & (TUM_N - 1)], x = a + (b - a) * fr;
        float y = (0.8f * x + 0.2f * g->last) * g->fb;     /* (a brighter loop than the guitar's: steel, not nylon) */
        g->last = x;
        g->buf[g->w & (TUM_N - 1)] = y; g->w++;
        if (g->w >= 2 * TUM_N) g->w -= TUM_N;
        out += y;
    }
    tum_any = any;
    return out;
}

/* ---- (0.5) the darbuka and the dhol: skins, made, as AISLING makes them. A stroke is the skin's tone, its pitch
        falling a little as the skin settles, the head's next mode over it (1.59 times: a head's overtones are not
        harmonics) and the shell's hollow under it (two thirds); the strike's noise through a band-pass; and on the
        darbuka the goblet's metal, two sines at its own pitches (694 and 1307 Hz, measured from a recorded one).
        At the full rate, with the drums ---- */
enum { SK_DUM, SK_TEK, SK_KA, SK_DAGGA, SK_TILLI, SK_TILLI_SOFT, SK_TUMBA, SK_CONGA, SK_SLAP, SK_HEEL, SK_N };
#define NSKIN 8
#define SKIN_GAIN 0.6f
typedef struct { float p1, p2, p3, f, fall, fe, fdec, a1, a2, a3, env, edec, nz, nzdec, bp_lo, bp_bd, bp_f, bp_q, sa, sb, q1, q2, sh, shdec, pan; int on; } Skin;
static Skin skin[NSKIN];
static int skin_next, skin_any;
static inline float dec_ms(float ms) { return fm_exp2f(-1442.695f / (ms * SR)); }   /* a sample's fall, to 1/e in ms */
static void skin_hit(int k, float vel, float pan)
{
    Skin *s = &skin[skin_next]; skin_next = (skin_next + 1) % NSKIN;
    for (int i = 0; i < NSKIN; i++) if (!skin[i].on) { s = &skin[i]; break; }
    ZERO(*s);
    float j = 1.0f + 0.015f * rnds(), bpf = 1000.0f, q = 1.0f;
    switch (k) {
    case SK_DUM:   s->f = 150.0f * j; s->fall = 0.15f; s->fdec = dec_ms(15.0f); s->a1 = 1.0f; s->a2 = 0.35f; s->a3 = 0.25f;
                   s->edec = dec_ms(140.0f); s->nz = 0.25f; s->nzdec = dec_ms(8.0f); bpf = 900.0f; s->sh = 0.15f; s->shdec = dec_ms(90.0f); break;
    case SK_TEK:   s->f = 520.0f * j; s->fall = 0.05f; s->fdec = dec_ms(8.0f); s->a1 = 0.35f; s->a2 = 0.2f;
                   s->edec = dec_ms(70.0f); s->nz = 0.9f; s->nzdec = dec_ms(22.0f); bpf = 2042.0f; q = 6.0f; s->sh = 0.8f; s->shdec = dec_ms(100.0f); break;
    case SK_KA:    s->f = 560.0f * j; s->fall = 0.04f; s->fdec = dec_ms(6.0f); s->a1 = 0.2f; s->a2 = 0.12f;
                   s->edec = dec_ms(45.0f); s->nz = 0.5f; s->nzdec = dec_ms(14.0f); bpf = 2600.0f; q = 4.0f; s->sh = 0.4f; s->shdec = dec_ms(60.0f); break;
    case SK_DAGGA: s->f = 68.0f * j; s->fall = 0.35f; s->fdec = dec_ms(30.0f); s->a1 = 1.0f; s->a2 = 0.25f;
                   s->edec = dec_ms(420.0f); s->nz = 0.2f; s->nzdec = dec_ms(10.0f); bpf = 500.0f; break;
    case SK_TILLI: case SK_TILLI_SOFT:
                   s->f = 430.0f * j; s->fall = 0.08f; s->fdec = dec_ms(8.0f); s->a1 = 0.4f; s->a2 = 0.25f;
                   s->edec = dec_ms(90.0f); s->nz = 1.0f; s->nzdec = dec_ms(12.0f); bpf = 3800.0f; q = 1.6f;
                   if (k == SK_TILLI_SOFT) { vel *= 0.55f; s->edec = dec_ms(60.0f); } break;
    /* (0.6) the congas: a thick, taut skin on a tall wooden barrel, by hand. No metal; a round tone whose pitch hardly falls */
    case SK_TUMBA: case SK_CONGA:
                   s->f = (k == SK_TUMBA ? 146.0f : 204.0f) * j; s->fall = 0.05f; s->fdec = dec_ms(12.0f); s->a1 = 0.85f; s->a2 = 0.16f; s->a3 = 0.1f;
                   s->edec = dec_ms(k == SK_TUMBA ? 190.0f : 150.0f); s->nz = 0.3f; s->nzdec = dec_ms(6.0f); bpf = 850.0f; break;
    case SK_SLAP:  s->f = 318.0f * j; s->fall = 0.06f; s->fdec = dec_ms(6.0f); s->a1 = 0.3f; s->a2 = 0.24f;
                   s->edec = dec_ms(42.0f); s->nz = 0.95f; s->nzdec = dec_ms(13.0f); bpf = 1750.0f; q = 2.0f; break;
    case SK_HEEL:  s->f = 186.0f * j; s->fall = 0.03f; s->fdec = dec_ms(6.0f); s->a1 = 0.3f; s->a2 = 0.08f;
                   s->edec = dec_ms(28.0f); s->nz = 0.22f; s->nzdec = dec_ms(9.0f); bpf = 620.0f; break;
    }
    float g = vel * fm_sqrtf(vel);                         /* (a harder stroke is louder by more than its velocity) */
    s->a1 *= g; s->a2 *= g; s->a3 *= g; s->nz *= vel; s->sh *= g;
    s->bp_f = 2.0f * fm_sinf(3.14159265f * bpf * DT); s->bp_q = 1.0f / q;
    s->sa = 694.0f * DT; s->sb = 1307.0f * DT; s->fe = 1.0f; s->env = 1.0f; s->pan = pan; s->on = 1;
    skin_any = 1;
}
static inline void skins_tick(float *l, float *r)
{
    if (!skin_any) return;
    int any = 0;
    for (int v = 0; v < NSKIN; v++) {
        Skin *s = &skin[v];
        if (!s->on) continue;
        if (s->env < 1e-4f) { s->on = 0; continue; }
        any = 1;
        float f = s->f * (1.0f + s->fall * s->fe) * DT;
        s->fe *= s->fdec;
        s->p1 += f; if (s->p1 >= 1.0f) s->p1 -= 1.0f;
        s->p2 += 1.59f * f; if (s->p2 >= 1.0f) s->p2 -= 1.0f;
        s->p3 += 0.667f * f; if (s->p3 >= 1.0f) s->p3 -= 1.0f;
        float x = (s->a1 * fm_sin_turns(s->p1) + s->a2 * fm_sin_turns(s->p2) + s->a3 * fm_sin_turns(s->p3)) * s->env;
        s->env *= s->edec;
        if (s->nz > 1e-4f) {                               /* the strike: noise through a band-pass */
            float w = rnds() * s->nz;
            s->nz *= s->nzdec;
            s->bp_lo += s->bp_f * s->bp_bd;
            float hh = w - s->bp_lo - s->bp_q * s->bp_bd;
            s->bp_bd += s->bp_f * hh;
            x += s->bp_bd;
        }
        if (s->sh > 1e-4f) {                               /* the darbuka's metal */
            s->q1 += s->sa; if (s->q1 >= 1.0f) s->q1 -= 1.0f;
            s->q2 += s->sb; if (s->q2 >= 1.0f) s->q2 -= 1.0f;
            x += s->sh * 0.5f * (fm_sin_turns(s->q1) + 0.7f * fm_sin_turns(s->q2));
            s->sh *= s->shdec;
        }
        *l += x * (1.0f - s->pan); *r += x * s->pan;
    }
    skin_any = any;
}

/* ---- the piano: the upright's recordings, the nearest one bent to the note. At the third rate ---- */
#define NPIANO 12
static LfVoice piano[NPIANO];
static float piano_hold[NPIANO];
static int piano_next;
static void piano_on(float midi, float secs, float vel)
{
    static const uint8_t ZONE[] = { LF_PIANO_45, LF_PIANO_51, LF_PIANO_57, LF_PIANO_63, LF_PIANO_69, LF_PIANO_75, LF_PIANO_81 };
    int z = 0, v = piano_next;
    for (int i = 1; i < (int)sizeof ZONE; i++)
        if (fm_fabsf(midi - (float)lf_smp[ZONE[i]].root) < fm_fabsf(midi - (float)lf_smp[ZONE[z]].root)) z = i;
    piano_next = (piano_next + 1) % NPIANO;
    if (piano[v].s) for (int i = 0; i < NPIANO; i++) if (!piano[i].s) { v = i; break; }
    /* an old upright: no note quite in tune, and the soft ones duller */
    lf_voice_on(&piano[v], ZONE[z], SR3, fm_exp2f((midi - (float)lf_smp[ZONE[z]].root) * (1.0f / 12.0f) + 0.003f * rnds()),
                0.22f + 0.78f * vel, 0.5f, pole3(650.0f + 5200.0f * vel));
    piano_hold[v] = (secs + 0.1f) * SR3;
}
static inline float piano_tick(void)
{
    float out = 0.0f;
    for (int i = 0; i < NPIANO; i++) {
        if (!piano[i].s) continue;
        if (piano_hold[i] > 0.0f && (piano_hold[i] -= 1.0f) <= 0.0f) lf_voice_off(&piano[i], K.piano_rel);
        out += lf_voice(&piano[i]);
    }
    return out;
}

/* ---- the bells: a glockenspiel, and sleigh bells. At the third rate ---- */
#define NBELL 4
static LfVoice bell[NBELL];
static int bell_next;
static void bell_on(int smp, float midi, float vel)
{
    LfVoice *v = &bell[bell_next]; bell_next = (bell_next + 1) % NBELL;
    lf_voice_on(v, smp, SR3, lf_smp[smp].root ? fm_exp2f((midi - (float)lf_smp[smp].root) * (1.0f / 12.0f)) : 1.0f, vel, 0.5f, 1.0f);
}
static inline float bells_tick(void)
{
    float out = 0.0f;
    for (int i = 0; i < NBELL; i++) if (bell[i].s) out += lf_voice(&bell[i]);
    return out;
}

/* ---- a row of recordings: the one nearest a note ---- */
static int zone_of(const uint8_t *zone, int n, float midi)
{
    int z = 0;
    for (int i = 1; i < n; i++)
        if (fm_fabsf(midi - (float)lf_smp[zone[i]].root) < fm_fabsf(midi - (float)lf_smp[zone[z]].root)) z = i;
    return zone[z];
}
static inline float bend(int smp, float midi) { return fm_exp2f((midi - (float)lf_smp[smp].root) * (1.0f / 12.0f)); }

/* ---- the vibraphone: soft mallets, the motor turning slowly, the bars left to ring a little. At the third rate ---- */
#define NVIB 10
#define VIB_GAIN 0.36f
static LfVoice vib[NVIB];
static float vib_hold[NVIB], vib_ph;
static int vib_next, vib_any;
static void vibes_on(float midi, float secs, float vel)
{
    static const uint8_t ZONE[] = { LF_VIBES_57, LF_VIBES_64, LF_VIBES_71, LF_VIBES_77, LF_VIBES_84 };
    int smp = zone_of(ZONE, (int)sizeof ZONE, midi), v = vib_next;
    vib_next = (vib_next + 1) % NVIB;
    if (vib[v].s) for (int i = 0; i < NVIB; i++) if (!vib[i].s) { v = i; break; }
    lf_voice_on(&vib[v], smp, SR3, bend(smp, midi), 0.25f + 0.75f * vel, 0.5f, pole3(900.0f + 5000.0f * vel));
    vib_hold[v] = (secs + 0.3f) * SR3;
    vib_any = 1;
}
static inline float vibes_tick(void)
{
    if (!vib_any) return 0.0f;
    float out = 0.0f;
    int any = 0;
    for (int i = 0; i < NVIB; i++) {
        if (!vib[i].s) continue;
        if (vib_hold[i] > 0.0f && (vib_hold[i] -= 1.0f) <= 0.0f) lf_voice_off(&vib[i], K.vib_rel);
        out += lf_voice(&vib[i]);
        any = 1;
    }
    vib_any = any;
    vib_ph += K.vib_trem; if (vib_ph >= 1.0f) vib_ph -= 1.0f;
    return out * (0.88f + 0.12f * fm_sin_turns(vib_ph));
}

/* ---- the trumpet: a Harmon mute in it, one note at a time, and a slow shake once a note is held. At the third rate ---- */
#define TPT_GAIN 0.85f
static LfVoice tpt[2];
static float tpt_hold[2], tpt_inc[2], tpt_age[2], tpt_ph;
static int tpt_i, tpt_any;
/* (the saxophone is the same player with another horn: a saxello, more of it let through, and a wider shake) */
static float tpt_wide;
/* (0.5) the kanun's bend, as AISLING 1.11 has it: on a darbuka record a long note on the horn sinks a quarter of a
   semitone and comes back, once, smoothly, from BD_AT seconds into the note for BD_LEN, then rings steady (a kanun
   player's finger pressing the string). turk: the record is on the darbuka */
#define BD_DEPTH 0.25f
#define BD_AT 0.3f
#define BD_LEN 1.0f
#define BD_MIN 1.0f                                              /* (a note shorter than this does not bend) */
static int turk;
static float tpt_t[2];
static int tpt_bend[2];
static void trumpet_on(float midi, float secs, float vel, int sax)
{
    static const uint8_t ZONE[] = { LF_TRUMPET_60, LF_TRUMPET_68, LF_TRUMPET_74, LF_TRUMPET_81 };
    static const uint8_t SAX[] = { LF_SAX_58, LF_SAX_66, LF_SAX_74, LF_SAX_82 };
    int smp = sax ? zone_of(SAX, (int)sizeof SAX, midi) : zone_of(ZONE, (int)sizeof ZONE, midi);
    tpt_wide = sax ? 0.009f : 0.005f;
    lf_voice_off(&tpt[tpt_i], K.tpt_cut);                        /* the note before it stops as this one speaks */
    tpt_i ^= 1;
    lf_voice_on(&tpt[tpt_i], smp, SR3, bend(smp, midi + 0.04f * rnds()), (0.3f + 0.7f * vel) * (sax ? 0.5f : 1.0f), 0.5f, pole3(sax ? 2600.0f + 5000.0f * vel : 1800.0f + 4500.0f * vel));
    tpt_hold[tpt_i] = (secs < 0.12f ? 0.12f : secs) * SR3; tpt_inc[tpt_i] = tpt[tpt_i].inc; tpt_age[tpt_i] = -1.0f;
    tpt_t[tpt_i] = 0.0f; tpt_bend[tpt_i] = turk && secs >= BD_MIN;
    tpt_any = 1;
}
static inline float trumpet_tick(void)
{
    if (!tpt_any) return 0.0f;
    float out = 0.0f;
    int any = 0;
    tpt_ph += K.tpt_shake; if (tpt_ph >= 1.0f) tpt_ph -= 1.0f;
    for (int i = 0; i < 2; i++) {
        if (!tpt[i].s) continue;
        if (tpt_hold[i] > 0.0f && (tpt_hold[i] -= 1.0f) <= 0.0f) lf_voice_off(&tpt[i], K.tpt_rel);
        tpt_age[i] += K.tpt_age; if (tpt_age[i] > 1.0f) tpt_age[i] = 1.0f;          /* 0 for the first third of a second, then up to 1 */
        float bd = 1.0f;
        if (tpt_bend[i]) {                                      /* (the kanun's bend) */
            float u = (tpt_t[i] - BD_AT) * (1.0f / BD_LEN);
            tpt_t[i] += 1.0f / SR3;
            if (u > 0.0f && u < 1.0f) bd = fm_exp2f(-BD_DEPTH * 0.5f * (1.0f - fm_sin_turns(u + 0.25f)) * (1.0f / 12.0f));
            else if (u >= 1.0f) tpt_bend[i] = 0;
        }
        tpt[i].inc = tpt_inc[i] * bd * (1.0f + tpt_wide * (tpt_age[i] > 0.0f ? tpt_age[i] : 0.0f) * fm_sin_turns(tpt_ph));
        out += lf_voice(&tpt[i]);
        any = 1;
    }
    tpt_any = any;
    return out;
}
/* (0.6) the kokyu: a small three-stringed fiddle with a skin for a front, bowed. One string at a time. The bow drags the
   string into a saw's shape, and where it stands near the bridge takes some harmonics off (a second saw against the
   first); the skin's three resonances make it nasal and papery; the hair is heard, most as the string slips. There are no
   frets, so a note touching the one before slides from it, and a note after a rest comes up from a little under; a long
   note swells to its middle, and shakes only once it has settled */
#define KY_CTL 8                                                 /* frames between looks at the hand */
#define KY_UNDER 0.7f                                            /* semitones under, after a rest */
#define KY_SHAKE 0.22f                                           /* semitones either way, when the shake is full */
#define KY_GAIN 0.3f
static struct { float ph, inc, mul, from, to, at, slide, amp, aim, vel, secs, t, shake, wander, lp, cut, dip; int on, ctl; } ky;
static struct { float b, a1, a2, x1, x2, y1, y2; } ky_skin[3];
static const float KY_F[3] = { 520.0f, 1150.0f, 2700.0f }, KY_Q[3] = { 2.2f, 3.5f, 3.0f }, KY_A[3] = { 0.35f, 1.6f, 1.9f };
static void kokyu_init(void)
{
    for (int i = 0; i < 3; i++) {
        float w = KY_F[i] * DT3, a = fm_sin_turns(w) / (2.0f * KY_Q[i]);
        ky_skin[i].b = a / (1.0f + a); ky_skin[i].a1 = -2.0f * fm_cosf(6.2831853f * w) / (1.0f + a); ky_skin[i].a2 = (1.0f - a) / (1.0f + a);
    }
}
static void kokyu_quiet(void)
{
    ZERO(ky);
    for (int i = 0; i < 3; i++) ky_skin[i].x1 = ky_skin[i].x2 = ky_skin[i].y1 = ky_skin[i].y2 = 0.0f;
}
static void kokyu_on(int midi, float secs, float vel)
{
    int tied = ky.on && ky.t < ky.secs + 0.06f;                  /* (the bow has not left the string) */
    float was = ky.at, gap;
    ky.to = (float)midi; ky.from = tied ? was : ky.to - KY_UNDER; ky.at = ky.from;
    gap = fm_fabsf(ky.to - ky.from);
    ky.slide = tied ? 0.07f + 0.012f * fm_minf(gap, 7.0f) : 0.11f;
    ky.dip = !tied ? 0.0f : gap < 0.5f ? 0.65f : 0.3f;           /* the bow turning round: plain on the same note again, nearly hidden in a slide */
    ky.vel = vel; ky.secs = secs < 0.12f ? 0.12f : secs; ky.t = 0.0f; ky.on = 1; ky.ctl = 0;
}
static inline float ky_saw(float p, float inc)                   /* a saw with its corner rounded off, so it does not fold */
{
    float s = 2.0f * p - 1.0f;
    if (p < inc) { p = p / inc; s -= p + p - p * p - 1.0f; }
    else if (p > 1.0f - inc) { p = (p - 1.0f) / inc; s -= p * p + p + p + 1.0f; }
    return s;
}
static inline float kokyu_tick(void)
{
    if (!ky.on) return 0.0f;
    if (--ky.ctl <= 0) {
        ky.ctl = KY_CTL;
        float u = ky.t / ky.slide, left = ky.secs - ky.t, sh = 0.0f;
        ky.at = u >= 1.0f ? ky.to : ky.from + (ky.to - ky.from) * u * u * (3.0f - 2.0f * u);
        ky.wander += (rnds() - ky.wander) * 0.02f;               /* (a hand, not a machine) */
        ky.shake += (5.1f + 2.0f * ky.wander) * (float)KY_CTL * DT3; if (ky.shake >= 1.0f) ky.shake -= 1.0f;
        if (ky.secs > 0.8f) sh = fm_clampf((ky.t - 0.45f) * 1.4f, 0.0f, 1.0f) * KY_SHAKE * fm_sin_turns(ky.shake);
        ky.inc = hz_of(ky.at + sh + 0.35f * ky.wander) * DT3;
        u = fm_clampf(ky.t / ky.secs, 0.0f, 1.0f);
        ky.aim = left <= 0.0f ? 0.0f : (0.3f + 0.7f * ky.vel) * (0.62f + 0.38f * fm_sin_turns(0.5f * u));
        if (ky.t < 0.05f) ky.aim *= 1.0f - ky.dip;
        ky.mul = (float)KY_CTL * DT3 / (left <= 0.0f ? 0.09f : ky.t < 0.05f ? 0.03f : 0.07f);
        ky.amp += (ky.aim - ky.amp) * ky.mul;
        ky.cut = pole3(2600.0f + 4200.0f * ky.amp);              /* a harder bow is a brighter one */
        ky.t += (float)KY_CTL * DT3;
        if (left < -0.7f) { kokyu_quiet(); return 0.0f; }
    }
    ky.ph += ky.inc; if (ky.ph >= 1.0f) ky.ph -= 1.0f;
    float q = ky.ph + 0.11f; if (q >= 1.0f) q -= 1.0f;
    float x = ky_saw(ky.ph, ky.inc) - 0.6f * ky_saw(q, ky.inc);
    float hair = ky.t < 0.09f ? 0.34f : 0.13f;                   /* the bite as the bow takes hold, then the hair */
    x = (x + hair * rnds() * (0.35f + ky.ph)) * ky.amp;
    ky.lp += (x - ky.lp) * ky.cut;
    x = ky.lp;
    float out = 0.22f * x;
    for (int i = 0; i < 3; i++) {
        float y = ky_skin[i].b * (x - ky_skin[i].x2) - ky_skin[i].a1 * ky_skin[i].y1 - ky_skin[i].a2 * ky_skin[i].y2;
        ky_skin[i].x2 = ky_skin[i].x1; ky_skin[i].x1 = x; ky_skin[i].y2 = ky_skin[i].y1; ky_skin[i].y1 = y;
        out += KY_A[i] * y;
    }
    return KY_GAIN * out;
}


/* ---- the strings on tape: a section of cellos and violas, each key its own length of tape, as the tape keyboards of the 1960s
        played them. A note starts at its tape's start every time, every key is a few cents out in its own way, all of
        them waver together as the one motor does, and how hard a key is struck makes little odds. At the third rate ---- */
#define NSTR 10
#define STR_GAIN 0.23f
static LfVoice str[NSTR];
static float str_hold[NSTR], str_inc[NSTR], str_slow, str_fast;
static int str_next, str_any;
static void strings_on(float midi, float secs, float vel)
{
    static const uint8_t ZONE[] = { LF_TAPE_47, LF_TAPE_53, LF_TAPE_60, LF_TAPE_67, LF_TAPE_72, LF_TAPE_79 };
    int smp = zone_of(ZONE, (int)sizeof ZONE, midi), v = str_next, key = (int)midi;
    str_next = (str_next + 1) % NSTR;
    if (str[v].s) for (int i = 0; i < NSTR; i++) if (!str[i].s) { v = i; break; }
    float out = (float)((key * 37) % 11 - 5) * 0.012f;         /* this key's tape: up to 6 cents sharp or flat, always the same */
    lf_voice_on(&str[v], smp, SR3, bend(smp, midi + out), 0.7f + 0.3f * vel, 0.5f, pole3(2000.0f));
    str_hold[v] = (secs < 0.15f ? 0.15f : secs) * SR3; str_inc[v] = str[v].inc;
    str_any = 1;
}
static inline float strings_tick(void)
{
    if (!str_any) return 0.0f;
    float out = 0.0f;
    int any = 0;
    str_slow += K.str_slow; if (str_slow >= 1.0f) str_slow -= 1.0f;
    str_fast += K.str_fast; if (str_fast >= 1.0f) str_fast -= 1.0f;
    float waver = 1.0f + 0.0030f * fm_sin_turns(str_slow) + 0.0009f * fm_sin_turns(str_fast);
    for (int i = 0; i < NSTR; i++) {
        if (!str[i].s) continue;
        if (str_hold[i] > 0.0f && (str_hold[i] -= 1.0f) <= 0.0f) lf_voice_off(&str[i], K.str_rel);
        str[i].inc = str_inc[i] * waver;
        out += lf_voice(&str[i]);
        any = 1;
    }
    str_any = any;
    return out;
}

/* ---- the celesta: steel bars over wooden boxes, struck by felt hammers. Made here, not recorded: a bar's own note,
        which its box holds, and for a moment the ring of the steel two octaves over it; let go, a damper stops it.
        At the third rate ---- */
#define NCEL 12
#define CEL_GAIN 0.15f
typedef struct { float y1, y2, c, z1, z2, d, amp, ring, dec, hold; int on; } Cel;
static Cel cel[NCEL];
static int cel_next, cel_any;
static void celesta_on(float midi, float secs, float vel)
{
    Cel *n = &cel[cel_next]; cel_next = (cel_next + 1) % NCEL;
    for (int i = 0; i < NCEL; i++) if (!cel[i].on) { n = &cel[i]; break; }
    float turns = hz_of(midi) * DT3, life = 1.7f * fm_exp2f((72.0f - midi) * (1.0f / 24.0f));   /* the high bars die sooner */
    if (life > 2.6f) life = 2.6f; else if (life < 0.45f) life = 0.45f;
    n->c = 2.0f * fm_sin_turns(turns + 0.25f); n->y1 = 0.0f; n->y2 = -fm_sin_turns(turns);    /* a sine, made by adding: it starts from nothing */
    n->amp = 0.2f + 0.8f * vel; n->dec = 1.0f - DT3 / life; n->hold = (secs + 0.25f) * SR3;
    n->ring = 0.0f;
    if (turns * 4.0f < 0.42f) {                                 /* the ring, where the third rate can carry it */
        n->d = 2.0f * fm_sin_turns(turns * 4.0f + 0.25f); n->z1 = 0.0f; n->z2 = -fm_sin_turns(turns * 4.0f);
        n->ring = n->amp * (0.10f + 0.22f * vel);
    }
    n->on = 1; cel_any = 1;
}
static inline float celesta_tick(void)
{
    if (!cel_any) return 0.0f;
    float out = 0.0f;
    int any = 0;
    for (int i = 0; i < NCEL; i++) {
        Cel *n = &cel[i];
        if (!n->on) continue;
        if (n->hold > 0.0f && (n->hold -= 1.0f) <= 0.0f) n->dec = K.cel_rel;
        float y = n->c * n->y1 - n->y2; n->y2 = n->y1; n->y1 = y;
        out += y * n->amp;
        n->amp *= n->dec;
        if (n->ring > 1e-4f) {
            float z = n->d * n->z1 - n->z2; n->z2 = n->z1; n->z1 = z;
            out += z * n->ring;
            n->ring *= K.cel_ring;
        }
        if (n->amp < 2e-4f) { n->on = 0; continue; }
        any = 1;
    }
    cel_any = any;
    return out;
}

/* ---- the upright bass: a double bass, plucked; a note stops the one before it. At the third rate ---- */
#define UPR_GAIN 0.47f
static LfVoice upr[2];
static float upr_hold[2];
static int upr_i, upr_any;
static void upright_on(float midi, float secs, float vel)
{
    static const uint8_t ZONE[] = { LF_UPRIGHT_27, LF_UPRIGHT_31, LF_UPRIGHT_34, LF_UPRIGHT_38, LF_UPRIGHT_41, LF_UPRIGHT_48 };
    int smp = zone_of(ZONE, (int)sizeof ZONE, midi);
    lf_voice_off(&upr[upr_i], K.upr_cut);
    upr_i ^= 1;
    lf_voice_on(&upr[upr_i], smp, SR3, bend(smp, midi), vel, 0.5f, pole3(500.0f + 2400.0f * vel));
    upr_hold[upr_i] = secs * SR3;
    upr_any = 1;
}
static inline float upright_tick(void)
{
    if (!upr_any) return 0.0f;
    float out = 0.0f;
    int any = 0;
    for (int i = 0; i < 2; i++) {
        if (!upr[i].s) continue;
        if (upr_hold[i] > 0.0f && (upr_hold[i] -= 1.0f) <= 0.0f) lf_voice_off(&upr[i], K.upr_rel);
        out += lf_voice(&upr[i]);
        any = 1;
    }
    upr_any = any;
    return out;
}

/* ---- a recording that is the record itself (LfTrack.rec): played whole, and started again as it comes round ---- */
#define REC_GAIN 0.6f
static LfVoice recv[2];
static int rec_i, rec_bar;
static void rec_on(const LfSmp *smp)
{
    lf_voice_off(&recv[rec_i], 1.0f - DT3 / 0.004f);
    rec_i ^= 1;
    lf_voice_on_smp(&recv[rec_i], smp, SR3, 1.0f, 1.0f, 0.5f, 1.0f);
}
static inline float rec_tick(void)
{
    float out = 0.0f;
    if (recv[0].s) out += lf_voice(&recv[0]);
    if (recv[1].s) out += lf_voice(&recv[1]);
    return out;
}

/* ---- the record: what the keys go onto. It is made at a third of the rate (record_slow), as an old sampler's
        8 bits were, and its surface is laid over it at the full rate (record_fast) ---- */
#define WOW_N 1024
#define REC_BASE 0.024f                                        /* the wow's delay at rest, seconds: more than it ever swings */
static float wow_buf[WOW_N];
static int wow_w;
static float flut_ph, drift, drift_aim, turn_ph;              /* turn_ph: where the record is in its 1.8 s turn */
static float rec_hp, rec_lp1, rec_lp2, rec_hold, rec_smooth, rec_cut, tick_p, hiss_g, surf_g;   /* the last four: set a block */
static float hiss_lp, rumble_lp, tick_y1, tick_y2, tick_a1, tick_a2, tick_in, tick_norm, thump, thump_ph;

/* through 8 bits, companded, as an old sampler's: the code kept (the chopper's ring), and what it plays back as */
static float mu_tab[128];
static inline int mu_enc(float x)
{
    float a = fm_fabsf(x); if (a > 1.0f) a = 1.0f;
    int c = (int)(fm_logf(1.0f + 255.0f * a) * (127.0f / 5.5452f) + 0.5f);
    return x < 0.0f ? -c : c;
}
static inline float mu_dec(int c) { return c < 0 ? -mu_tab[-c] : mu_tab[c]; }

/* ---- the chopper: the last of the record is kept, and can be played again from anywhere in it ----
   What is kept is the record's own 8 bits, about nine seconds of them. It is heard through a head that reads `lag`
   samples behind the writing: 0 is the record as it plays; a lag held still is a past slice in time; a lag growing by
   2 a sample is the record backwards, by a half is half speed. A slice is a pair of steps (an eighth): sixteen of
   them in two bars of four, twelve in two of three. Every jump is cross-faded. */
#define RING_N 131072u
#define XF 40
enum { M_FREE = 1u << LF_M_STOP | 1u << LF_M_HALF | 1u << LF_M_REVERSE | 1u << LF_M_STUTTER };   /* the head is in the hand */
static int8_t ring[RING_N];
static uint32_t ring_w, ring_at[32], chop_due;         /* written since lf_play; where each slice began; when the next begins */
static uint8_t ring_set[32];
static struct { float lag, dlag; } hd, hd_old;
static int xf, loop_len, loop_n, shot_n;               /* shot_n: a move that ends by itself, the samples it has left */
static int chop_slot = -1, show_slice = -1, slot_len, held_i;
static int chops, chop_at;                              /* how often CHOP has cut in, and at which slice's place last (lf_chops) */
static uint32_t held_keys, moves;
static volatile float beat_heard;
static float speed = 1.0f;                                      /* lf_speed */
static float stop_rate, hush = 1.0f, hush_aim = 1.0f;  /* hush: the drums and the bass, down for a tape stop */

static inline float ring_read(float lag)
{
    uint32_t il = (uint32_t)lag;
    float fr = lag - (float)il;
    if (il + 2u > ring_w) return 0.0f;                 /* before the record began */
    float a = mu_dec(ring[(ring_w - 1u - il) & (RING_N - 1u)]);
    return fr == 0.0f ? a : a + (mu_dec(ring[(ring_w - 2u - il) & (RING_N - 1u)]) - a) * fr;
}
static void head_to(float lag, float dlag) { hd_old = hd; hd.lag = lag; hd.dlag = dlag; xf = XF; }
static void live(void)
{
    shot_n = 0;
    if (!(moves & 1u << LF_M_STOP)) hush_aim = 1.0f;
    if (hd.lag != 0.0f || hd.dlag != 0.0f || loop_len) { loop_len = 0; head_to(0.0f, 0.0f); }
}
static void slice_play(int j)                          /* slice j as it last went by */
{
    float lag = (float)(ring_w - ring_at[j]);
    if (!ring_set[j] || lag > (float)(RING_N - 8192u)) { live(); return; }
    loop_len = 0; shot_n = 0;
    if (lag != hd.lag || hd.dlag != 0.0f) head_to(lag, 0.0f);
    show_slice = j;
}
static void slot_begin(int c, int ns, float chop)      /* a slice begins: what is played for it */
{
    int was = (c + ns - 1) % ns;
    slot_len = ring_set[was] ? (int)(ring_w - ring_at[was]) : 0;
    ring_at[c] = ring_w; ring_set[c] = 1;
    show_slice = c;
    if ((moves & M_FREE) || shot_n) return;
    if (held_keys) {                                   /* the keys held, in turn: the tune put in another order by hand */
        do held_i = (held_i + 1) & 15; while (!(held_keys >> held_i & 1u));
        slice_play(held_i % ns);
        return;
    }
    if (chop > 0.02f && slot_len > 0) {                /* CHOP: now and then, something other than what comes next */
        float p = chop * chop * 0.85f;
        if (c % (ns / 2) == 0) p *= 0.25f;             /* (the one of each bar mostly left alone) */
        if (rnd() < p) {
            float r = rnd();
            if (r < 0.32f) slice_play(was);                                             /* the last slice again */
            else if (r < 0.52f) slice_play((c + ns / 2) % ns);                          /* this place, a bar ago */
            else if (r < 0.70f) slice_play((c + 2 * ns - 2 - (int)(rnd() * 5.0f)) % ns);   /* one from further back */
            else if (r < 0.88f) {                                                       /* the last of it, stuttered */
                loop_len = slot_len / (rnd() < 0.5f ? 2 : 4); loop_n = 0;
                head_to((float)loop_len, 0.0f);
            } else { loop_len = 0; head_to(0.0f, 2.0f); }                               /* backwards from here */
            chops++; chop_at = c;
            return;
        }
    }
    live();
}
static inline float chop_tick(int code, int ns, float chop)       /* one sample onto the ring, and one back from the head */
{
    ring[ring_w & (RING_N - 1u)] = (int8_t)code; ring_w++;
    if (chop_slot >= 0 && (int32_t)(ring_w - chop_due) >= 0) { int c = chop_slot; chop_slot = -1; slot_begin(c, ns, chop); }
    if (hd.lag == 0.0f && hd.dlag == 0.0f && !xf && !shot_n) return mu_dec(code);
    if (moves & 1u << LF_M_STOP) { stop_rate *= K.stop; hd.dlag = 1.0f - stop_rate; }
    hd.lag += hd.dlag;
    if (loop_len && ++loop_n >= loop_len) { loop_n = 0; head_to(hd.lag + (float)loop_len, hd.dlag); }
    if (shot_n && --shot_n == 0) live();
    if (hd.lag > (float)(RING_N - 4096u) || (uint32_t)hd.lag + 2u > ring_w) { loop_len = 0; head_to(0.0f, hd.dlag); }   /* no further back */
    float y = ring_read(hd.lag);
    if (xf) {
        hd_old.lag += hd_old.dlag;
        y += (ring_read(hd_old.lag) - y) * ((float)xf * (1.0f / XF));
        xf--;
    }
    if ((moves & 1u << LF_M_STOP) && stop_rate < 0.25f) y *= stop_rate * 4.0f;   /* a stopped tape is silent, not one held note */
    return y;
}

static void tick_set(float hz, float q)                       /* the crackle's ring: a two-pole resonator */
{
    float r = 1.0f - TAU * hz * DT / (2.0f * q);
    tick_a1 = 2.0f * r * fm_cosf(TAU * hz * DT); tick_a2 = -r * r;
    tick_norm = fm_sinf(TAU * hz * DT);                       /* so a tick peaks at what was put in, whatever its pitch */
}
static inline void record_slow(float x, int ns)
{
    float wob = knob_now[LF_WOBBLE];
    /* wow (the turn of the record), flutter and a slow drift: a delay that moves */
    wow_buf[wow_w] = x;
    turn_ph += K.turn; if (turn_ph >= 1.0f) { turn_ph -= 1.0f; tick_in += surf_g * (0.03f + 0.1f * knob_now[LF_DUST]); tick_set(2600.0f, 3.0f); }
    flut_ph += K.flut; if (flut_ph >= 1.0f) flut_ph -= 1.0f;
    if ((wow_w & 255) == 0) drift_aim = rnds();
    drift += (drift_aim - drift) * K.drift;
    float deep = wob * (0.4f + 2.6f * wob);                     /* a little is a little; right up is a warped record */
    float d = SR3 * (REC_BASE + deep * (0.0045f * fm_sin_turns(turn_ph) + 0.00006f * fm_sin_turns(flut_ph) + 0.0015f * drift));
    float rp = (float)wow_w - d; if (rp < 0.0f) rp += WOW_N;
    int i0 = (int)rp; float fr = rp - (float)i0;
    float y = wow_buf[i0 & (WOW_N - 1)] * (1.0f - fr) + wow_buf[(i0 + 1) & (WOW_N - 1)] * fr;
    wow_w = (wow_w + 1) & (WOW_N - 1);
    /* a narrow band, a little overdriven, 8 bits */
    rec_hp += (y - rec_hp) * K.rec_hp; y -= rec_hp;
    rec_lp1 += (y - rec_lp1) * rec_cut; rec_lp2 += (rec_lp1 - rec_lp2) * rec_cut;
    rec_hold = chop_tick(mu_enc(fm_tanhf(1.5f * rec_lp2)), ns, knob_now[LF_CHOP]);
}
static inline float record_fast(void)
{
    rec_smooth += (rec_hold - rec_smooth) * K.smooth;
    float y = rec_smooth;
    /* the surface: hiss, rumble, crackle, and the needle's thump as it lands */
    float w = rnds();
    hiss_lp += (w - hiss_lp) * K.hiss;
    rumble_lp += (w - rumble_lp) * K.rumble;
    if (rnd() < tick_p) {
        float a = rnd(); tick_in += (rnd() < 0.5f ? -1.0f : 1.0f) * a * a * a * surf_g * (0.07f + 0.36f * knob_now[LF_DUST]);
        tick_set(1400.0f + 3200.0f * rnd(), 1.5f + 3.0f * rnd());
    }
    float t = tick_in + tick_a1 * tick_y1 + tick_a2 * tick_y2; tick_y2 = tick_y1; tick_y1 = t; tick_in = 0.0f;
    if (thump > 1e-4f) { thump_ph += K.thump_inc; thump *= K.thump; y += 0.35f * thump * fm_sin_turns(thump_ph); }
    return y + hiss_lp * hiss_g + rumble_lp * 0.12f * surf_g + t * tick_norm;
}

/* ---- the DJ filter over everything: one knob, a low pass to the left, a high pass to the right ---- */
static float svf_lo[2], svf_bd[2];
static inline float dj(float x, int ch, float f, int hp)      /* f: the filter's coefficient; a state-variable filter */
{
    svf_lo[ch] += f * svf_bd[ch];
    float h = x - svf_lo[ch] - 0.9f * svf_bd[ch];
    svf_bd[ch] += f * h;
    return hp ? h : svf_lo[ch];
}

/* ---- the clock and what is waiting to be played ---- */
enum { EV_DRUM, EV_HAT, EV_KEY, EV_BASS, EV_BELL, EV_ARP, EV_REC, EV_CLK, EV_TUNE, EV_SKIN };
typedef struct { int32_t at; uint8_t kind, a; float vel, secs, pitch, pan; } Ev;
#define NEV 64
static Ev ev[NEV];
static int n_ev;
static int32_t now, next_due;
static const LfTrack *trk;
static float to_step, lead_in;
static int step, bar, sec, sbar, loops;                        /* sec, sbar: the section, and the bar in it */
static LfVoice hand_v[2];                                        /* what the hand strikes: the cowbells */
static int hand_next;
static float hand_lp;
static float drum_lp[2], bass_a, bass_b;                         /* bass_a, bass_b: the bass's last two samples, to draw a line between */
static int slow_n;                                             /* which of the three frames of a slow one this is */
static int once, ended;                                        /* lf_once; ended: the frames since the record ran out, 0 while it plays */

/* ---- MIDI out: the notes as they sound, and the clock. They wait in mq for lf_midi ---- */
#define NMQ 96
#define NOFF 24
static LfMidi mq[NMQ];
static int mq_n, mq_r, mq_at, midi_live;                       /* mq_at: the frame of this render; midi_live: 0 once lf_quiet has said all is off */
static struct { int32_t at; uint8_t ch, note; } noff[NOFF];    /* the notes sounding, and when each ends */
static int n_noff;
static int32_t noff_due = INT32_MAX;
static float clk_ph, clk_inc;                                  /* the clock: ticks a frame, and how far the next is */
static int clk_n, clk_of, clk_run;                             /* ticks sent of this stretch's clk_of; clk_run: start has been sent */
static void mq_put(int st, int d1, int d2)
{
    if (mq_n >= NMQ) return;
    LfMidi *m = &mq[mq_n++];
    m->at = (uint16_t)mq_at; m->st = (uint8_t)st; m->d1 = (uint8_t)d1; m->d2 = (uint8_t)d2;
}
int lf_midi(LfMidi *m)
{
    if (mq_r >= mq_n) { mq_r = mq_n = 0; return 0; }
    *m = mq[mq_r++];
    return 1;
}
int lf_sounding(void) { return n_noff; }
static void note_out(int ch, int note, float vel, float secs)
{
    if (!midi_live || note <= 0 || note > 127) return;
    int v = (int)(vel * 127.0f), i;
    v = v < 1 ? 1 : v > 127 ? 127 : v;
    for (i = 0; i < n_noff; i++) if (noff[i].ch == ch && noff[i].note == note) break;   /* sounding already: it ends first */
    if (i == n_noff && n_noff == NOFF) { i = 0; for (int k = 1; k < NOFF; k++) if (noff[k].at < noff[i].at) i = k; }   /* no room: the one soonest over */
    if (i < n_noff) mq_put(0x80 | noff[i].ch, noff[i].note, 0); else n_noff++;
    noff[i].at = now + (int32_t)(secs * SR); noff[i].ch = (uint8_t)ch; noff[i].note = (uint8_t)note;
    if (noff[i].at < noff_due) noff_due = noff[i].at;
    mq_put(0x90 | ch, note, v);
}
static void notes_off(int all)                                 /* the notes that are over, or all of them */
{
    noff_due = INT32_MAX;
    for (int i = 0; i < n_noff; ) {
        if (!all && noff[i].at > now) { if (noff[i].at < noff_due) noff_due = noff[i].at; i++; continue; }
        mq_put(0x80 | noff[i].ch, noff[i].note, 0);
        noff[i] = noff[--n_noff];
    }
}
static int drum_note(int smp)                                  /* a drum's General MIDI note, 0: none */
{
    switch (smp) {
    case LF_KICK: case LF_KICK_SOFT: return 36;
    case LF_RIM: return 37;
    case LF_SNARE: case LF_SNARE_SOFT: case LF_BRUSH: case LF_BRUSH_SOFT: case LF_STIR: return 38;
    case LF_HAT: case LF_HAT_SOFT: case LF_HAT_BRUSH: return 42;
    case LF_HAT_FOOT: return 44;
    case LF_HAT_OPEN: return 46;
    case LF_RIDE: case LF_RIDE_BRUSH: return 51;
    case LF_SHAKER: return 70;
    case LF_SLEIGH: return 83;
    case LF_COWBELL: return 56;
    default: return 0;
    }
}
void lf_quiet(void)
{
    mq_at = 0;
    notes_off(1);
    if (clk_run) mq_put(0xFC, 0, 0);
    clk_run = 0; midi_live = 0;
}
void lf_once(int on) { once = on; }
int lf_ended(void) { return ended; }

#define TR_LEN 3                                                /* (the kanun's tremolo: a tune note this many steps or more) */
#define TR_RATE 13.0f
#define TR_FROM 0.45f
#define TR_FADE 0.82f
#define TR_N 12
static void post(float ms, int kind, int a, float vel, float secs, float pitch, float pan)
{
    if (n_ev >= NEV) return;
    Ev *e = &ev[n_ev++];
    if (kind == EV_DRUM || kind == EV_HAT || kind == EV_BASS || kind == EV_SKIN) ms += 12.0f;   /* (the record is 12 ms later than it was: these keep their place by it) */
    e->at = now + (int32_t)((14.0f + ms) * 0.001f * SR); e->kind = (uint8_t)kind; e->a = (uint8_t)a;
    e->vel = vel; e->secs = secs; e->pitch = pitch; e->pan = pan;
    if (n_ev == 1 || e->at < next_due) next_due = e->at;
}
static void fire(void)
{
    next_due = INT32_MAX;
    for (int i = 0; i < n_ev; ) {
        Ev *e = &ev[i];
        if (e->at > now) { if (e->at < next_due) next_due = e->at; i++; continue; }
        switch (e->kind) {
        case EV_DRUM: drum_hit(e->a, e->vel, e->pitch, e->pan, 0); if (e->a == LF_KICK || e->a == LF_KICK_SOFT) duck = e->vel;
            note_out(LF_CH_DRUMS, drum_note(e->a), e->vel, 0.06f); break;
        case EV_HAT: drum_hit(e->a, e->vel, e->pitch, e->pan, 1); note_out(LF_CH_DRUMS, drum_note(e->a), e->vel, 0.06f); break;
        case EV_SKIN: {                                         /* (0.5) the darbuka's and the dhol's strokes; as General MIDI: congas, a floor tom, a side stick */
            static const uint8_t GM[SK_N] = { 64, 63, 62, 41, 37, 37, 64, 63, 62, 62 };
            skin_hit(e->a, e->vel, e->pan);
            if (e->a == SK_DUM || e->a == SK_DAGGA) duck = e->vel;
            note_out(LF_CH_DRUMS, GM[e->a], e->vel, 0.06f); break;
        }
        case EV_TUNE:                                           /* the tune: on its own instrument if the record names one, else on the keys */
            if (trk->lead == LF_LEAD_KOTO || (trk->lead == LF_LEAD_KEYS && trk->keys == LF_KEYS_KOTO)) {   /* (0.6) pitch: how far the hand pushes; pan: how wide it wavers */
                note_out(LF_CH_KEYS, e->a, e->vel * 1.8f, e->secs); koto_on(e->a, e->secs, e->vel, e->pitch, e->pan, 0); break;
            }
            if (trk->lead == LF_LEAD_SHAMISEN) { note_out(LF_CH_KEYS, e->a, e->vel * 1.8f, e->secs); koto_on(e->a, e->secs, e->vel, e->pitch, 0.0f, 1); break; }
            if (trk->lead == LF_LEAD_KOKYU) { note_out(LF_CH_KEYS, e->a, e->vel * 1.8f, e->secs); kokyu_on(e->a, e->secs, e->vel); break; }
            if (trk->lead == LF_LEAD_TUMBI) { note_out(LF_CH_KEYS, e->a, e->vel * 1.8f, 0.2f); tumbi_on((float)e->a, e->secs, e->vel); break; }
            if (trk->lead == LF_LEAD_TRUMPET || trk->lead == LF_LEAD_SAX || trk->lead == LF_LEAD_VIBES || (trk->lead == LF_LEAD_KEYS && trk->keys == LF_KEYS_VIBES)) {
                note_out(LF_CH_KEYS, e->a, e->vel * 1.8f, e->secs);
                if (trk->lead == LF_LEAD_TRUMPET || trk->lead == LF_LEAD_SAX) trumpet_on((float)e->a, e->secs, e->vel, trk->lead == LF_LEAD_SAX);
                else vibes_on((float)e->a, e->secs, e->vel * 0.72f);   /* (the mallets a little lighter than on the chords: a tune is single notes, and louder for it) */
                break;
            }
            if (trk->keys == LF_KEYS_CELESTA && trk->lead == LF_LEAD_KEYS) {   /* a celesta's tune is struck well over its chords: so pure a note sits back otherwise */
                note_out(LF_CH_KEYS, e->a, e->vel * 1.8f, e->secs);
                celesta_on((float)e->a, e->secs, e->vel * 1.6f);
                break;
            }
            /* fall through */
        case EV_KEY:
            note_out(LF_CH_KEYS, e->a, e->vel * 1.8f, e->secs);
            if (trk->keys == LF_KEYS_EP) key_on((float)e->a, e->secs, e->vel);
            else if (trk->keys == LF_KEYS_ORGAN || trk->keys == LF_KEYS_HARMONIUM) organ_on((float)e->a, e->secs, e->vel);
            else if (trk->keys == LF_KEYS_GUITAR) guitar_on((float)e->a, e->secs, e->vel);
            else if (trk->keys == LF_KEYS_KOTO) koto_on(e->a, e->secs, e->vel, 0.0f, 0.0f, 0);
            else if (trk->keys == LF_KEYS_VIBES) vibes_on((float)e->a, e->secs, e->vel);
            else if (trk->keys == LF_KEYS_STRINGS) strings_on((float)e->a, e->secs, e->vel);
            else if (trk->keys == LF_KEYS_CELESTA) celesta_on((float)e->a, e->secs, e->vel);
            else piano_on((float)e->a, e->secs, e->vel);
            break;
        case EV_BASS:
            if (trk->bass == LF_BASS_UPRIGHT) upright_on((float)e->a, e->secs, e->vel); else bass_on((float)e->a, e->secs, e->vel);
            note_out(LF_CH_BASS, e->a, e->vel, e->secs); break;
        case EV_BELL: bell_on(LF_GLOCK, (float)e->a, e->vel); note_out(LF_CH_BELLS, e->a, e->vel, 0.5f); break;
        case EV_CLK:                                            /* a stretch of the clock begins: e->a ticks, evenly, in e->secs */
            if (!clk_run) break;
            while (clk_n < clk_of) { mq_put(0xF8, 0, 0); clk_n++; }   /* (none of the last stretch's is left out) */
            clk_n = 0; clk_of = e->a; clk_inc = (float)e->a / (e->secs * SR); clk_ph = 1.0f;
            break;
        case EV_ARP:                                            /* the other keyboard; a guitar plays its own */
            note_out(LF_CH_KEYS, e->a, e->vel * 1.8f, e->secs);
            if (trk->keys == LF_KEYS_GUITAR) guitar_on((float)e->a, e->secs, e->vel);
            else if (trk->keys == LF_KEYS_KOTO) koto_on(e->a, e->secs, e->vel, e->pitch, e->pan, 0);
            else if (trk->keys != LF_KEYS_PIANO) piano_on((float)e->a, e->secs, e->vel);
            else key_on((float)e->a, e->secs, e->vel);
            break;
        case EV_REC: rec_on(trk->rec); break;
        }
        ev[i] = ev[--n_ev];
    }
}
static float step_secs(int s)                                  /* a step's length: steps go in pairs, the first the longer */
{
    float base = 60.0f / (trk->bpm * speed) / (trk->steps == 12 ? 6.0f : 4.0f);
    if (trk->swing8 && trk->steps != 12)                       /* the eighths swing: a beat's first two steps the longer */
        return base * 2.0f * (s & 2 ? 1.0f - trk->swing : trk->swing);
    return base * 2.0f * (s & 1 ? 1.0f - trk->swing : trk->swing);
}
static float span(int from, int len)                           /* seconds in `len` steps from step `from` */
{
    float t = 0.0f;
    for (int k = 0; k < len; k++) t += step_secs((from + k) % trk->steps);
    return t;
}
static float until(const char *pat, int from)                  /* seconds from step `from` to the pattern's next hit */
{
    int n = 1;
    while (n < trk->steps && pat[(from + n) % trk->steps] == '.') n++;
    return span(from, n);
}
static const LfChord *chord_after(int slot)                    /* the chord after the section's `slot`: the next section's first, at its end */
{
    const LfSection *S = &trk->section[sec];
    if (slot + 1 < 2 * S->bars) return &S->chord[slot + 1];
    return &trk->section[sec + 1 < trk->n_sections ? sec + 1 : trk->loop_to].chord[0];
}
#define SLEIGH_VEL 0.65f
/* (0.6) the koto's scale is the notes its record's tunes use: a push goes to the next of them, one or two semitones up,
   and the sweep runs down them */
#define KO_LONG 0.8f                                            /* the left hand has time for a note this long, seconds */
#define KO_SWEEP 3                                              /* steps: the sweep, before the note it falls onto */
static unsigned ko_scale;
static int ko_in(int n) { return (int)(ko_scale >> (n % 12)) & 1; }
static void koto_scale(const LfTrack *t)
{
    ko_scale = 0;
    for (int k = 0; k < t->n_sections; k++)
        for (int i = 0; i < t->section[k].n_tune; i++) ko_scale |= 1u << (t->section[k].tune[i].note % 12);
}
static float koto_push(const LfNote *n, int s, float least)     /* how far an accented note this long is pushed; 0: not */
{
    return n->vel >= 6 && span(s, n->len) >= least ? ko_in(n->note + 1) ? 1.0f : ko_in(n->note + 2) ? 2.0f : 0.0f : 0.0f;
}
static float koto_semi(const LfNote *n, int s)                  /* the koto's own: only ever a semitone. A whole tone is a hard press near the
                                                                   bridge, and not in the tuning's usual pieces (a player's correction) */
{
    float p = koto_push(n, s, KO_LONG);
    return p == 1.0f ? p : 0.0f;
}
static void koto_sweep(const LfNote *n, int s)                  /* quick and light, down the strings onto the note */
{
    int up[8], k = 0;
    for (int m = n->note + 1; k < 8 && m < n->note + 25; m++) if (ko_in(m)) up[k++] = m;
    float gap = span(s, KO_SWEEP) * 1000.0f / (float)(k + 1);
    for (int i = 0; i < k; i++)
        post(18.0f + gap * (float)(i + 1), EV_TUNE, up[k - 1 - i], (float)n->vel / 9.0f * (0.34f + 0.02f * (float)i), 0.3f, 0.0f, 0.0f);
}
static void do_step(void)
{
    const LfTrack *t = trk;
    const LfSection *S = &t->section[sec];
    const LfBeat *B = &t->beat[S->beat];
    int s = step, brushes = t->kit == LF_KIT_BRUSHES, slot = 2 * sbar + (s >= (t->steps == 20 ? 12 : t->steps / 2)), at = sbar * t->steps + s;
    const LfChord *ch = &S->chord[slot], *was = slot ? &S->chord[slot - 1] : 0;
    int fresh = !was || was->root != ch->root || was->n[0] != ch->n[0] || was->n[1] != ch->n[1] || was->n[2] != ch->n[2] || was->n[3] != ch->n[3];
    unsigned on = parts & S->parts;
    if (moves & 1u << LF_M_NODRUMS) on &= ~(unsigned)LF_P_DRUMS;
    if (moves & 1u << LF_M_NOBASS) on &= ~(unsigned)LF_P_BASS;
    if (moves & 1u << LF_M_ALONE) on &= LF_P_KEYS | LF_P_TUNE | LF_P_ARP;
    if (!(s & 1)) {                                            /* a slice begins when this step is heard: the notes' lag, and the record's */
        chop_slot = ((bar & 1) * t->steps + s) / 2;
        chop_due = ring_w + (uint32_t)((0.014f + REC_BASE) * SR3);
    }
    if (s == 0 && t->rec && rec_bar++ % t->rec_bars == 0) post(0.0f, EV_REC, 0, 1.0f, 0, 1.0f, 0.5f);
    {                                                           /* the clock: six ticks a step, even through the swing, and where the drums are heard */
        int a = t->swing8 && t->steps != 12 ? 4 : 2;
        if (s % a == 0) post(12.0f, EV_CLK, 6 * a, 0.0f, span(s, a), 0.0f, 0.0f);
    }
    float v;
    char c;
    if ((on & LF_P_DRUMS) && t->kit == LF_KIT_CONGAS) {        /* (0.6) the congas: the kick the low drum, the snare the high one, r and s slaps, the hats heel and toe */
        if ((c = B->kick[s]) != '.') post(3.0f + 3.0f * rnds(), EV_SKIN, SK_TUMBA, (float)(c - '0') / 9.0f * (1.0f + 0.08f * rnds()), 0, 1.0f, 0.4f);
        c = B->snare[s];
        if (c == 'r' || c == 's') post(5.0f + 4.0f * rnds(), EV_SKIN, SK_SLAP, (c == 's' ? 0.42f : 0.62f) + 0.07f * rnds(), 0, 1.0f, 0.57f);
        else if (c != '.') post(5.0f + 4.0f * rnds(), EV_SKIN, SK_CONGA, (float)(c - '0') / 9.0f * (1.0f + 0.08f * rnds()), 0, 1.0f, 0.57f);
        else if ((c = B->hat[s]) != '.' && rnd() > 0.05f)
            post(5.0f + 5.0f * rnds(), EV_SKIN, SK_HEEL, (c >= '1' && c <= '9' ? (float)(c - '0') / 9.0f : 0.3f) * (1.0f + 0.15f * rnds()), 0, 1.0f, 0.54f);
        if ((c = B->shaker[s]) != '.')
            post(-3.0f + 6.0f * rnds(), EV_DRUM, LF_SHAKER, (float)(c - '0') / 9.0f * (1.0f + 0.15f * rnds()), 0, 1.0f, 0.3f);
        if ((c = B->sleigh[s]) != '.')
            post(-4.0f + 8.0f * rnds(), EV_DRUM, LF_SLEIGH, (float)(c - '0') / 9.0f * SLEIGH_VEL * (1.0f + 0.2f * rnds()), 0, 1.0f + 0.02f * rnds(), 0.72f);
    } else if ((on & LF_P_DRUMS) && t->kit >= LF_KIT_DARBUKA) {       /* (0.5) the darbuka or the dhol: the kick its dum, the snare its tek, the hats its light strokes */
        int dhol = t->kit == LF_KIT_DHOL;
        if ((c = B->kick[s]) != '.') { v = (float)(c - '0') / 9.0f * (1.0f + 0.07f * rnds());
            post(2.0f * rnds(), EV_SKIN, dhol ? SK_DAGGA : SK_DUM, v, 0, 1.0f, 0.5f); }
        c = B->snare[s];
        if (c == 'r' || c == 's') post(6.0f + 4.0f * rnds(), EV_SKIN, dhol ? SK_TILLI_SOFT : SK_KA, (c == 's' ? 0.45f : 0.62f) + 0.08f * rnds(), 0, 1.0f, 0.56f);
        else if (c != '.') { v = (float)(c - '0') / 9.0f * (1.0f + 0.08f * rnds());
            post(6.0f + 4.0f * rnds(), EV_SKIN, dhol ? SK_TILLI : SK_TEK, v, 0, 1.0f, 0.56f); }
        else if ((c = B->hat[s]) != '.' && rnd() > 0.06f) {     /* the other hand, between: a light stroke where the hats were */
            v = (c >= '1' && c <= '9' ? (float)(c - '0') / 9.0f : 0.3f) * (1.0f + 0.12f * rnds());
            post(4.0f + 5.0f * rnds(), EV_SKIN, dhol ? SK_TILLI_SOFT : SK_KA, (dhol ? 0.55f : 0.4f) + 0.5f * v, 0, 1.0f, 0.44f);
        }
        else if (s == t->steps - 1 && rnd() < 0.3f)            /* now and then a soft extra stroke into the next bar */
            post(6.0f + 6.0f * rnds(), EV_SKIN, dhol ? SK_TILLI_SOFT : SK_KA, 0.35f + 0.1f * rnd(), 0, 1.0f, 0.44f);
        if ((c = B->sleigh[s]) != '.')
            post(-4.0f + 8.0f * rnds(), EV_DRUM, LF_SLEIGH, (float)(c - '0') / 9.0f * SLEIGH_VEL * (1.0f + 0.2f * rnds()), 0, 1.0f + 0.02f * rnds(), 0.72f);
        if ((c = B->shaker[s]) != '.')
            post(-3.0f + 6.0f * rnds(), EV_DRUM, LF_SHAKER, (float)(c - '0') / 9.0f * (1.0f + 0.15f * rnds()), 0, 1.0f, 0.3f);
    } else if (on & LF_P_DRUMS) {
        if ((c = B->kick[s]) != '.') { v = (float)(c - '0') / 9.0f * (1.0f + 0.07f * rnds());
            post(2.0f * rnds(), EV_DRUM, brushes || v < 0.5f ? LF_KICK_SOFT : LF_KICK, v, 0, 0.92f, 0.5f); }
        c = B->snare[s];
        if (c == 'r') post(10.0f + 4.0f * rnds(), EV_DRUM, LF_RIM, 0.55f + 0.08f * rnds(), 0, 0.97f, 0.44f);
        else if (c == 's') post(-4.0f + 5.0f * rnds(), EV_DRUM, LF_STIR, 0.55f + 0.1f * rnds(), 0, 1.0f, 0.46f);
        else if (c != '.') { v = (float)(c - '0') / 9.0f * (1.0f + 0.08f * rnds());
            post(13.0f + 5.0f * rnds(), EV_DRUM, brushes ? (v < 0.55f ? LF_BRUSH_SOFT : LF_BRUSH) : (v < 0.55f ? LF_SNARE_SOFT : LF_SNARE),
                 v, 0, 0.94f, 0.46f); }
        else if (s == t->steps - 1 && rnd() < 0.3f)            /* now and then a soft extra stroke into the next bar */
            post(9.0f + 6.0f * rnds(), EV_DRUM, brushes ? LF_BRUSH_SOFT : LF_SNARE_SOFT, 0.28f + 0.1f * rnd(), 0, 0.94f, 0.46f);
        c = B->hat[s];
        if (c == 'R') post(-4.0f + 5.0f * rnds(), EV_DRUM, brushes ? LF_RIDE_BRUSH : LF_RIDE, 0.36f + 0.08f * rnds(), 0, 1.0f, 0.36f);
        else if (c == 'r') post(-4.0f + 5.0f * rnds(), EV_DRUM, brushes ? LF_RIDE_BRUSH : LF_RIDE, 0.19f + 0.05f * rnds(), 0, 1.0f, 0.36f);   /* the ride, touched */
        else if (c == 'o') post(-5.0f + 5.0f * rnds(), EV_HAT, LF_HAT_OPEN, 0.3f + 0.06f * rnds(), 0, 1.0f, 0.62f);
        else if (c != '.' && rnd() > 0.06f) { v = (float)(c - '0') / 9.0f * (1.0f + 0.12f * rnds());
            post(-6.0f + 6.0f * rnds(), EV_HAT, brushes ? LF_HAT_BRUSH : (v < 0.5f ? LF_HAT_SOFT : LF_HAT), v, 0, 1.0f, 0.62f); }
        if ((c = B->foot[s]) != '.')
            post(3.0f * rnds(), EV_HAT, LF_HAT_FOOT, (float)(c - '0') / 9.0f * (1.0f + 0.1f * rnds()), 0, 1.0f, 0.62f);
        if ((c = B->sleigh[s]) != '.')                          /* far off, to one side: a horse somewhere up the lane */
            post(-4.0f + 8.0f * rnds(), EV_DRUM, LF_SLEIGH, (float)(c - '0') / 9.0f * SLEIGH_VEL * (1.0f + 0.2f * rnds()), 0, 1.0f + 0.02f * rnds(), 0.72f);
        if ((c = B->shaker[s]) != '.')
            post(-3.0f + 6.0f * rnds(), EV_DRUM, LF_SHAKER, (float)(c - '0') / 9.0f * (1.0f + 0.15f * rnds()), 0, 1.0f, 0.3f);
    }
    if ((on & LF_P_BASS) && (c = B->bass[s]) != '.' && (c != 'n' || fresh)) {
        int n = c == '5' ? ch->root + 7 : c == 'o' ? ch->root + 12 : c == 'a' ? chord_after(slot)->root - 1 : ch->root;
        post(4.0f + 3.0f * rnds(), EV_BASS, n, 0.8f + 0.1f * rnds(), until(B->bass, s) * 0.92f, 1.0f, 0.5f);
    }
    if ((on & LF_P_KEYS) && (c = B->comp[s]) != '.' && (c != 'n' || fresh)) {
        float secs = until(B->comp, s) * 0.96f, lag = 6.0f + 8.0f * rnd(), strum = 9.0f + 14.0f * rnd() + (t->keys == LF_KEYS_KOTO ? 30.0f : 0.0f);   /* (a koto's chord is rolled) */
        v = c == 'n' ? 0.55f : (float)(c - '0') / 9.0f;
        for (int i = 0; i < 4 && ch->n[i]; i++)
            post(lag + strum * (float)i, EV_KEY, ch->n[i], v * (0.4f + 0.1f * rnds()), secs, 1.0f, 0.5f);
    }
    int koto = t->lead == LF_LEAD_KOTO || (t->lead == LF_LEAD_KEYS && t->keys == LF_KEYS_KOTO);
    if (on & LF_P_TUNE)
        for (int i = 0; i < S->n_tune; i++) {
            const LfNote *n = &S->tune[i];
            if (koto && n->vel >= 8 && n->at == at + KO_SWEEP) koto_sweep(n, s);
            if (n->at == at) {                                  /* the tune sits a little behind the beat */
                float lag = 8.0f + 22.0f * rnd(), vv = (float)n->vel / 9.0f * (0.9f + 0.1f * rnds());
                float push = 1.0f, yuri = 0.5f;
                if (koto) {                                     /* a long note: pushed if it is accented, or else wavering */
                    push = koto_semi(n, s);
                    yuri = span(s, n->len) >= KO_LONG && push == 0.0f ? 0.35f : 0.0f;
                } else if (t->lead == LF_LEAD_SHAMISEN) push = 0.5f * koto_push(n, s, 0.4f);   /* (half as far) */
                post(lag, EV_TUNE, n->note, vv, span(s, n->len), push, yuri);
                if (t->lead == LF_LEAD_TUMBI && n->vel >= 7 && n->len >= 2) {   /* (0.5) the tumbi's triple: an accented note picked three times,
                                                                                   TU-tu-tu, in the time of two steps */
                    float third = span(s, 2) * (1000.0f / 3.0f);
                    post(lag + third, EV_TUNE, n->note, vv * 0.55f, span(s, 1), 1.0f, 0.5f);
                    post(lag + 2.0f * third, EV_TUNE, n->note, vv * 0.45f, span(s, 1), 1.0f, 0.5f);
                }
                if (turk && t->lead == LF_LEAD_KEYS && n->len >= TR_LEN && (t->keys == LF_KEYS_PIANO || t->keys == LF_KEYS_GUITAR ||
                    t->keys == LF_KEYS_EP || t->keys == LF_KEYS_VIBES)) {   /* (0.5) the kanun's tremolo, as AISLING 1.11 has it: on a
                        darbuka record a long note of the tune on the keys is picked again, fast and softer, each pick quieter, as a
                        kanun player's fingers do on a long note; it starts a step in and stops before the note's end */
                    float all = span(s, n->len), tt = span(s, 1) * 1.1f, pv = vv * TR_FROM;
                    for (int k = 0; k < TR_N && tt < all - 0.08f; k++, tt += 1.0f / TR_RATE, pv *= TR_FADE)
                        post(lag + tt * 1000.0f, EV_TUNE, n->note, pv, all - tt, 1.0f, 0.5f);
                }
            }
        }
    if (on & LF_P_ARP)
        for (int i = 0; i < S->n_arp; i++) {
            const LfNote *n = &S->arp[i];
            if (n->at == at) {
                float push = t->keys == LF_KEYS_KOTO ? koto_semi(n, s) : 1.0f;   /* (a koto's answers bend as its tune does) */
                post(5.0f + 10.0f * rnd(), EV_ARP, n->note, (float)n->vel / 9.0f * (0.45f + 0.08f * rnds()), span(s, n->len), push, t->keys == LF_KEYS_KOTO ? 0.0f : 0.5f);
            }
        }
    if (on & LF_P_BELLS)
        for (int i = 0; i < S->n_bell; i++) {
            const LfNote *n = &S->bell[i];
            if (n->at == at) post(12.0f + 14.0f * rnd(), EV_BELL, n->note, (float)n->vel / 9.0f * (0.8f + 0.1f * rnds()), 0, 1.0f, 0.5f);
        }
}

void lf_init(float sr, uint32_t seed)
{
    SR = sr; DT = 1.0f / sr; SR3 = sr / 3.0f; DT3 = 3.0f / sr;
    mq_n = mq_r = mq_at = n_noff = clk_run = midi_live = once = ended = 0; noff_due = INT32_MAX;
    ko_lp = pole3(350.0f); kokyu_init(); K.bass_glide = pole3(18.0f); K.bass_att = pole3(90.0f); K.bass_gate = 1.0f - DT3 / 1.4f; K.bass_rel = 1.0f - DT3 / 0.07f;
    K.bass_pluck = 1.0f - DT3 / 0.09f; K.key_att = pole3(250.0f); K.key_rel = 1.0f - DT3 / 0.16f; K.key_bark = 1.0f - DT3 / 0.55f;
    K.key_tine = 1.0f - DT3 / 0.2f; K.piano_rel = 1.0f - DT3 / 0.2f; K.drift = pole3(0.35f); K.rec_hp = pole3(110.0f);
    K.turn = DT3 / 1.8f; K.flut = 7.3f * DT3; K.trem = 4.4f * DT3;
    K.smooth = pole(6500.0f); K.hiss = pole(5000.0f); K.rumble = pole(28.0f); K.thump = 1.0f - DT / 0.05f; K.thump_inc = 58.0f * DT;
    K.org_att = pole3(14.0f); K.org_rel = 1.0f - DT3 / 0.09f; K.org_trem = 5.3f * DT3;
    K.stop = 1.0f - DT3 / 0.16f; K.hush = pole(40.0f);
    K.vib_rel = 1.0f - DT3 / 0.22f; K.vib_trem = 4.8f * DT3;
    K.tpt_cut = 1.0f - DT3 / 0.012f; K.tpt_rel = 1.0f - DT3 / 0.05f; K.tpt_shake = 5.2f * DT3; K.tpt_age = DT3 / 0.35f;
    K.str_rel = 1.0f - DT3 / 0.07f; K.str_slow = 0.63f * DT3; K.str_fast = 5.9f * DT3;
    K.cel_rel = 1.0f - DT3 / 0.09f; K.cel_ring = 1.0f - DT3 / 0.14f;
    K.upr_cut = 1.0f - DT3 / 0.02f; K.upr_rel = 1.0f - DT3 / 0.08f;
    for (int c = 0; c < 128; c++) mu_tab[c] = (fm_expf((float)c * (5.5452f / 127.0f)) - 1.0f) * (1.0f / 255.0f);
    K.duck = 1.0f - DT / 0.2f; K.drum_lp = pole(5200.0f);        /* the drums sit behind the record: duller, and lower */
    rng = seed ? seed * 2654435761u + 1u : 0x1F0F1u; if (!rng) rng = 1;
    knob[LF_FILTER] = 0.0f; knob[LF_WOBBLE] = 0.35f; knob[LF_DUST] = 0.35f; knob[LF_CHOP] = 0.0f;
    for (int k = 0; k < LF_KNOBS; k++) knob_now[k] = knob[k];
    parts = LF_P_ALL; trk = NULL;
}
void lf_play(const LfTrack *t)
{
    ZERO(drum); ZERO(key); ZERO(bass); ZERO(hand_v);
    ZERO(piano); ZERO(piano_hold); ZERO(bell); ZERO(recv); rec_i = rec_bar = 0; ZERO(org); org_next = org_on_any = 0; org_trem = 0.0f; ZERO(gtr); gtr_next = gtr_on_any = 0;
    ZERO(vib); ZERO(vib_hold); vib_next = vib_any = 0; vib_ph = 0.0f; ZERO(tpt); ZERO(tpt_hold); tpt_i = tpt_any = 0; tpt_ph = 0.0f;
    ZERO(str); ZERO(str_hold); ZERO(str_inc); str_next = str_any = 0; str_slow = str_fast = 0.0f; ZERO(cel); cel_next = cel_any = 0;
    ZERO(upr); ZERO(upr_hold); upr_i = upr_any = 0;
    ZERO(skin); skin_next = skin_any = 0; ZERO(tum); tum_next = tum_any = 0; org_reed = t->keys == LF_KEYS_HARMONIUM; turk = t->kit == LF_KIT_DARBUKA; ZERO(tpt_bend); ko_body = 0.0f; koto_scale(t); kokyu_quiet();
    ring_w = 0; ZERO(ring_set); hd.lag = hd.dlag = 0.0f; hd_old = hd; xf = loop_len = loop_n = shot_n = slot_len = 0;
    chops = chop_at = 0;
    chop_slot = show_slice = -1; hush = hush_aim = 1.0f; held_keys = moves = 0; held_i = 0; stop_rate = 1.0f; beat_heard = 0.0f;
    ZERO(wow_buf); ZERO(svf_lo); ZERO(svf_bd);
    n_ev = 0; now = 0; next_due = INT32_MAX; step = 0; bar = -1; to_step = 0.0f; hat_voice = -1; duck = 0.0f;
    sec = 0; sbar = -1; loops = 0;
    rec_hp = rec_lp1 = rec_lp2 = rec_hold = rec_smooth = 0.0f; slow_n = 0; bass_a = bass_b = 0.0f; keys_on = 0; turn_ph = 0.35f;
    tick_y1 = tick_y2 = tick_in = 0.0f; tick_set(2000.0f, 2.0f);
    drift = drift_aim = flut_ph = hiss_lp = rumble_lp = trem_ph = thump_ph = 0.0f; wow_w = 0;
    drum_next = key_next = piano_next = bell_next = 0; drum_lp[0] = drum_lp[1] = 0.0f; hand_next = 0; hand_lp = 0.0f;
    if (trk) lf_quiet();                                       /* (the notes of the record before: off) */
    n_noff = 0; noff_due = INT32_MAX; clk_ph = clk_inc = 0.0f; clk_n = clk_of = clk_run = 0; midi_live = 1; ended = 0;
    lead_in = 0.9f * SR; thump = 0.0f; trk = t;
}
int lf_bar(void) { return bar; }
int lf_section(void) { return sec; }
int lf_loops(void) { return loops; }
int lf_slot(void) { return !trk || bar < 0 ? -1 : show_slice; }
int lf_chops(int *at) { if (at) *at = chop_at; return chops; }
void lf_slice(int k, int down)
{
    if (k < 0 || k > 15 || !trk) return;
    if (down) { held_keys |= 1u << k; held_i = k; if (!(moves & M_FREE) && !shot_n) slice_play(k % trk->steps); }
    else { held_keys &= ~(1u << k); if (!held_keys && !(moves & M_FREE) && !shot_n) live(); }
}
/* The cowbell is the hand's, not the record's drummer's: it has voices of its own, past the drums' level, so it is as
   loud on a record whose drums are turned down, and it rings on over a stopped tape. The second one is a good deal
   louder and brighter, into its saturation: more cowbell */
static void cowbell(float gain, float cut)
{
    hand_next ^= 1;
    lf_voice_on(&hand_v[hand_next], LF_COWBELL, SR, 1.0f + 0.004f * rnds(), gain, 0.5f, pole(cut));
}

/* The phaser: the record through four all-pass stages whose turning point sweeps slowly up and down (230 Hz to
   2.1 kHz, once in three seconds), a little of what comes out fed back in, and that mixed half and half with the
   record as it was: notches that drift through the sound. The record alone: the drums and the bass stay as they are. */
static struct { float x1[4], y1[4], fb, ph, a, mix; int n; } phz;
static inline float phaser(float x)
{
    if (++phz.n >= 16) {                                        /* the sweep moves every 16 frames: nobody hears the steps */
        phz.n = 0;
        phz.ph += 16.0f * 0.33f * DT; if (phz.ph >= 1.0f) phz.ph -= 1.0f;
        float w = 3.14159265f * 700.0f * fm_exp2f(1.6f * fm_sin_turns(phz.ph)) * DT;
        phz.a = (1.0f - w) / (1.0f + w);
    }
    float s = x + 0.5f * phz.fb;
    for (int k = 0; k < 4; k++) {
        float y = phz.x1[k] - phz.a * s + phz.a * phz.y1[k];
        phz.x1[k] = s; phz.y1[k] = y; s = y;
    }
    phz.fb = s;
    return x + 0.5f * phz.mix * (s - x);
}

void lf_move(int m, int down)
{
    if (m < 0 || m >= LF_MOVES || !trk) return;
    uint32_t bit = 1u << m;
    if (down) moves |= bit; else moves &= ~bit;
    switch (m) {
    case LF_M_STOP: if (down) { stop_rate = 1.0f; loop_len = 0; head_to(hd.lag, 0.0f); hush_aim = 0.0f; } break;
    case LF_M_HALF: if (down) { loop_len = 0; head_to(hd.lag, 0.5f); } break;
    case LF_M_REVERSE: if (down) { loop_len = 0; head_to(hd.lag, 2.0f); } break;
    case LF_M_STUTTER: if (down) { loop_len = (int)(step_secs(step) * SR3); loop_n = 0; head_to((float)loop_len, 0.0f); } break;
    case LF_M_COWBELL: if (down) cowbell(0.55f, 5000.0f); break;
    case LF_M_MORE: if (down) cowbell(1.6f, 11000.0f); break;
    case LF_M_SKIP: if (down && slot_len > 0 && !(moves & M_FREE)) { tick_in += 0.4f; loop_len = 0; head_to((float)slot_len, 0.0f); shot_n = slot_len; } break;
    case LF_M_PHASER: break;                                    /* (lf_render reads the bit: the phaser fades in and out by itself) */
    default: break;
    }
    if (!down && (bit & M_FREE) && !(moves & M_FREE)) {          /* the head let go: back to the record, or to a key still held */
        if (m == LF_M_STOP) hush_aim = 1.0f;
        if (held_keys) slice_play(held_i % trk->steps); else live();
    }
}
float lf_kick(void) { return duck; }
float lf_beat(void) { return beat_heard; }
void lf_speed(float m) { speed = m < 0.75f ? 0.75f : m > 1.3f ? 1.3f : m; }
void lf_seed(uint32_t seed) { rng = seed ? seed : 1u; }

void lf_render(float *lr, int n)
{
    if (!trk) { for (int i = 0; i < 2 * n; i++) lr[i] = 0.0f; return; }
    for (int k = 0; k < LF_KNOBS; k++) knob_now[k] += (knob[k] - knob_now[k]) * 0.2f;
    float f = knob_now[LF_FILTER], af = fm_fabsf(f);
    int hp = f > 0.0f;
    float fhz = hp ? 20.0f * fm_exp2f(7.6f * af) : 9000.0f * fm_exp2f(-5.6f * af);
    float fc = 2.0f * fm_sinf(3.14159265f * fhz * DT), wet = af * 25.0f > 1.0f ? 1.0f : af * 25.0f;   /* off in the middle */
    float dust = knob_now[LF_DUST];
    rec_cut = pole3(5200.0f - 2700.0f * dust); tick_p = (1.5f + 26.0f * dust * dust) * DT;
    surf_g = dust < 0.5f ? 2.0f * dust : 1.0f;                  /* DUST right down: a clean record, no hiss, rumble or crackle */
    hiss_g = surf_g * (0.006f + 0.02f * dust);
    for (int i = 0; i < n; i++) {
        if (lead_in > 0.0f) {                                   /* the needle lands, then the music starts */
            lead_in -= 1.0f;
            if (lead_in == (float)(int)(0.75f * SR)) { thump = 1.0f; thump_ph = 0.0f; tick_in += 0.25f; }
        } else if (!ended) {
            to_step -= 1.0f;
            if (to_step <= 0.0f) {
                if (step == 0) {                                /* a new bar: the next section when this one is done */
                    if (once && bar >= 0 && sbar + 1 >= trk->section[sec].bars && sec + 1 >= trk->n_sections) {
                        ended = 1;                              /* left alone: the record runs out here, and does not come round */
                        lf_voice_off(&recv[0], 1.0f - DT3 / 0.5f); lf_voice_off(&recv[1], 1.0f - DT3 / 0.5f);
                    } else {
                        bar++;
                        if (++sbar >= trk->section[sec].bars) {
                            sbar = 0;
                            if (bar > 0 && ++sec >= trk->n_sections) { sec = trk->loop_to; loops++; }
                        }
                    }
                }
                if (!ended) {
                    if (midi_live && !clk_run) { mq_at = i; mq_put(0xFA, 0, 0); clk_run = 1; }   /* start: before the first note, and the first tick is the first beat */
                    do_step();
                    to_step += step_secs(step) * SR;
                    step = (step + 1) % trk->steps;
                }
            }
        } else if (ended < INT32_MAX) ended++;
        mq_at = i;
        if (now >= next_due) fire();
        if (now >= noff_due) notes_off(0);
        if (clk_run) {
            if (clk_ph >= 1.0f && clk_n < clk_of) { clk_ph -= 1.0f; clk_n++; mq_put(0xF8, 0, 0); }
            clk_ph += clk_inc;
            if (ended > (int)(0.1f * SR) && clk_n >= clk_of) { mq_put(0xFC, 0, 0); clk_run = 0; }   /* run out: the clock stops at the bar line */
        }
        now++;
        if (++slow_n >= 3) {                                    /* every third frame: the band, onto the record; and the bass */
            slow_n = 0;
            record_slow(keys_tick() * 0.3f + piano_tick() * 0.34f + bells_tick() * 0.28f + organ_tick() * ORG_GAIN + guitar_tick() * GTR_GAIN + rec_tick() * REC_GAIN
                        + vibes_tick() * VIB_GAIN + strings_tick() * STR_GAIN + celesta_tick() * CEL_GAIN + trumpet_tick() * TPT_GAIN + tumbi_tick() * TUM_GAIN + kokyu_tick(), trk->steps);
            bass_a = bass_b; bass_b = bass_tick() * 0.16f + upright_tick() * UPR_GAIN;
        }
        float rec = record_fast();
        if (moves & 1u << LF_M_PHASER) phz.mix += (1.0f - phz.mix) * K.hush;
        else if (phz.mix > 0.0f && (phz.mix -= phz.mix * K.hush + 1e-5f) <= 0.0f) ZERO(phz);   /* let go: it fades, then is not run */
        if (phz.mix > 0.0f) rec = phaser(rec);
        duck *= K.duck;
        float l = 0.0f, r = 0.0f;
        for (int v = 0; v < NDRUM; v++) {
            if (!drum[v].s) continue;
            float pan = drum[v].pan, x = lf_voice(&drum[v]);
            l += x * (1.0f - pan); r += x * pan;
        }
        if (skin_any) { float sl = 0.0f, sr = 0.0f; skins_tick(&sl, &sr); l += SKIN_GAIN * sl; r += SKIN_GAIN * sr; }
        drum_lp[0] += (soft(1.5f * l) - drum_lp[0]) * K.drum_lp; drum_lp[1] += (soft(1.5f * r) - drum_lp[1]) * K.drum_lp;
        float b = (bass_a + (bass_b - bass_a) * (float)(slow_n + 1) * (1.0f / 3.0f)) * (1.0f - 0.25f * duck);
        float g = 1.0f - 0.3f * duck;
        hush += (hush_aim - hush) * K.hush;
        float hx = 0.0f;
        if (hand_v[0].s) hx += lf_voice(&hand_v[0]);
        if (hand_v[1].s) hx += lf_voice(&hand_v[1]);
        hand_lp += (soft(0.75f * hx) - hand_lp) * K.drum_lp;
        l = rec * g * 1.15f + (drum_lp[0] * 0.88f * trk->drums + b) * hush + hand_lp * 0.88f;
        r = rec * g * 1.15f + (drum_lp[1] * 0.88f * trk->drums + b) * hush + hand_lp * 0.88f;
        if (wet > 0.0f) { l += wet * (dj(l, 0, fc, hp) - l); r += wet * (dj(r, 1, fc, hp) - r); }   /* (FILTER in the middle: not run) */
        lr[2 * i] = soft(l);
        lr[2 * i + 1] = soft(r);
    }
    if (bar >= 0) {                                             /* where the music heard is, in beats: the head's lag taken off */
        int cs = (step + trk->steps - 1) % trk->steps;
        float spb = trk->steps == 12 ? 6.0f : 4.0f, fr = 1.0f - to_step / (step_secs(cs) * SR);
        beat_heard = (float)bar * ((float)trk->steps / spb) + ((float)cs + fm_clampf(fr, 0.0f, 1.0f)) / spb - hd.lag * DT3 * trk->bpm * speed * (1.0f / 60.0f);
    }
}
