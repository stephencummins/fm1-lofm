/* SPDX-License-Identifier: GPL-3.0-only */
#include "lofm.h"
#include "lf_smp.h"
#include "fastmath.h"   /* fm1-base's (base/include): the device has no libm to spend on a sample */
#include <string.h>

#define TAU 6.28318530718f
static float SR, DT;
static uint32_t rng;
static inline uint32_t r32(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static inline float rnd(void) { return (float)(r32() >> 8) * (1.0f / 16777216.0f); }       /* 0..1 */
static inline float rnds(void) { return rnd() * 2.0f - 1.0f; }                              /* -1..1 */
static inline float hz_of(float midi) { return 440.0f * fm_exp2f((midi - 69.0f) * (1.0f / 12.0f)); }
static inline float pole(float hz) { float k = TAU * hz * DT; return k / (1.0f + k); }     /* a one-pole's step */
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
    int metal = is_hat || smp == LF_RIDE || smp == LF_RIDE_BRUSH || smp == LF_HAT_BRUSH;
    lf_voice_on(&drum[v], smp, SR, pitch * (1.0f + 0.004f * rnds()), (metal ? 1.5f * vel : vel * fm_sqrtf(vel)) * level, pan,
                pole(metal ? 7000.0f + 6000.0f * vel : 1500.0f + 11000.0f * vel * vel));
    if (is_hat) hat_voice = v; else if (hat_voice == v) hat_voice = -1;
}

/* ---- the bass: a plucked low string, after an upright ---- */
static struct { float ph, hz, aim, env, pluck, hold, gate; } bass;
static void bass_on(float midi, float secs, float vel)
{
    bass.aim = hz_of(midi); bass.hz = bass.aim * 1.05f; bass.gate = vel; bass.pluck = 1.0f; bass.hold = secs * SR;
}
static inline float bass_tick(void)
{
    if (bass.gate <= 0.0f && bass.env < 1e-4f) return 0.0f;
    bass.hz += (bass.aim - bass.hz) * pole(18.0f);
    bass.ph += bass.hz * DT; if (bass.ph >= 1.0f) bass.ph -= 1.0f;
    if (bass.hold > 0.0f) { bass.hold -= 1.0f; bass.env += (bass.gate - bass.env) * pole(90.0f); bass.gate *= 1.0f - DT / 1.4f; }
    else { bass.gate = 0.0f; bass.env *= 1.0f - DT / 0.07f; }
    bass.pluck *= 1.0f - DT / 0.09f;
    float p = bass.ph;
    float x = fm_sin_turns(p) + (0.45f + 0.6f * bass.pluck) * fm_sin_turns(2.0f * p) + (0.18f + 0.4f * bass.pluck) * fm_sin_turns(3.0f * p + 0.064f);
    return fm_tanhf(1.3f * x * bass.env);
}

/* ---- the keys: an electric piano from two FM pairs (the body, and the tine's ring) ---- */
#define NKEY 10
typedef struct { float pc, pm, pt, hz, env, bark, tine, vel, hold; int on; } Key;
static Key key[NKEY];
static int key_next;
static float trem_ph;
static void key_on(float midi, float secs, float vel)
{
    Key *k = &key[key_next]; key_next = (key_next + 1) % NKEY;
    for (int i = 0; i < NKEY; i++) if (!key[i].on) { k = &key[i]; break; }
    k->hz = hz_of(midi); k->vel = vel; k->env = 0.0f; k->bark = 1.0f; k->tine = 1.0f; k->hold = secs * SR; k->on = 1;
    k->pc = k->pm = k->pt = 0.0f;
}
static inline float keys_tick(void)
{
    float out = 0.0f;
    for (int i = 0; i < NKEY; i++) {
        Key *k = &key[i];
        if (!k->on) continue;
        if (k->hold > 0.0f) { k->hold -= 1.0f; k->env += (1.0f - k->env) * pole(250.0f); }
        else { k->env *= 1.0f - DT / 0.16f; if (k->env < 1e-4f) { k->on = 0; continue; } }
        k->bark *= 1.0f - DT / 0.55f; k->tine *= 1.0f - DT / 0.2f;
        float body = 1.0f - DT / (2.6f * (220.0f / (k->hz + 110.0f) + 0.45f));     /* low notes ring longer */
        k->vel *= body;
        k->pc += k->hz * DT; if (k->pc >= 1.0f) k->pc -= 1.0f;
        k->pm += k->hz * DT; if (k->pm >= 1.0f) k->pm -= 1.0f;
        k->pt += k->hz * 14.0f * DT; if (k->pt >= 1.0f) k->pt -= 1.0f;
        float a = k->pc;                                         /* phases in turns: the indexes are radians / 2 pi */
        float x = fm_sin_turns(a + (0.0875f + 0.3f * k->vel * k->bark) * fm_sin_turns(k->pm))
                + 0.35f * k->tine * fm_sin_turns(a + 0.095f * k->tine * fm_sin_turns(k->pt));
        out += x * k->env * k->vel;
    }
    trem_ph += 4.4f * DT; if (trem_ph >= 1.0f) trem_ph -= 1.0f;
    return out * (0.86f + 0.14f * fm_sin_turns(trem_ph));
}

/* ---- the piano: the upright's recordings, the nearest one bent to the note ---- */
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
    lf_voice_on(&piano[v], ZONE[z], SR, fm_exp2f((midi - (float)lf_smp[ZONE[z]].root) * (1.0f / 12.0f) + 0.003f * rnds()),
                0.22f + 0.78f * vel, 0.5f, pole(650.0f + 5200.0f * vel));
    piano_hold[v] = (secs + 0.1f) * SR;
}
static inline float piano_tick(void)
{
    float out = 0.0f;
    for (int i = 0; i < NPIANO; i++) {
        if (!piano[i].s) continue;
        if (piano_hold[i] > 0.0f && (piano_hold[i] -= 1.0f) <= 0.0f) lf_voice_off(&piano[i], 1.0f - DT / 0.2f);
        out += lf_voice(&piano[i]);
    }
    return out;
}

/* ---- the bells: a glockenspiel, and sleigh bells ---- */
#define NBELL 4
static LfVoice bell[NBELL];
static int bell_next;
static void bell_on(int smp, float midi, float vel)
{
    LfVoice *v = &bell[bell_next]; bell_next = (bell_next + 1) % NBELL;
    lf_voice_on(v, smp, SR, lf_smp[smp].root ? fm_exp2f((midi - (float)lf_smp[smp].root) * (1.0f / 12.0f)) : 1.0f, vel, 0.5f, 1.0f);
}
static inline float bells_tick(void)
{
    float out = 0.0f;
    for (int i = 0; i < NBELL; i++) if (bell[i].s) out += lf_voice(&bell[i]);
    return out;
}

/* ---- the record: what the keys go onto ---- */
#define WOW_N 4096
static float wow_buf[WOW_N];
static int wow_w;
static float wow_ph, flut_ph, drift, drift_aim, turn_ph;     /* turn_ph: where the record is in its 1.8 s turn */
static float rec_hp, rec_lp1, rec_lp2, rec_acc, rec_hold, rec_smooth;
static int rec_n;
static float hiss_lp, rumble_lp, tick_y1, tick_y2, tick_a1, tick_a2, tick_in, tick_norm, thump, thump_ph;

static inline float mulaw8(float x)                           /* through 8 bits, companded, as an old sampler's */
{
    float s = x < 0.0f ? -1.0f : 1.0f, a = fm_fabsf(x); if (a > 1.0f) a = 1.0f;
    float c = fm_floorf(fm_logf(1.0f + 255.0f * a) * (127.0f / 5.5452f) + 0.5f);
    return s * (fm_expf(c * (5.5452f / 127.0f)) - 1.0f) * (1.0f / 255.0f);
}
static void tick_set(float hz, float q)                       /* the crackle's ring: a two-pole resonator */
{
    float r = 1.0f - TAU * hz * DT / (2.0f * q);
    tick_a1 = 2.0f * r * fm_cosf(TAU * hz * DT); tick_a2 = -r * r;
    tick_norm = fm_sinf(TAU * hz * DT);                       /* so a tick peaks at what was put in, whatever its pitch */
}
static inline float record_tick(float x)
{
    float wob = knob_now[LF_WOBBLE], dust = knob_now[LF_DUST];
    /* wow (the turn of the record), flutter and a slow drift: a delay that moves */
    wow_buf[wow_w] = x;
    turn_ph += DT / 1.8f; if (turn_ph >= 1.0f) { turn_ph -= 1.0f; tick_in += 0.03f + 0.1f * dust; tick_set(2600.0f, 3.0f); }
    wow_ph = turn_ph; flut_ph += 7.3f * DT; if (flut_ph >= 1.0f) flut_ph -= 1.0f;
    if ((wow_w & 1023) == 0) drift_aim = rnds();
    drift += (drift_aim - drift) * pole(0.35f);
    float d = SR * (0.012f + wob * (0.0022f * fm_sin_turns(wow_ph) + 0.00003f * fm_sin_turns(flut_ph) + 0.0012f * drift));
    float rp = (float)wow_w - d; while (rp < 0.0f) rp += WOW_N;
    int i0 = (int)rp; float fr = rp - (float)i0;
    float y = wow_buf[i0 & (WOW_N - 1)] * (1.0f - fr) + wow_buf[(i0 + 1) & (WOW_N - 1)] * fr;
    wow_w = (wow_w + 1) & (WOW_N - 1);
    /* a narrow band */
    rec_hp += (y - rec_hp) * pole(110.0f); y -= rec_hp;
    float cut = pole(5200.0f - 2700.0f * dust);
    rec_lp1 += (y - rec_lp1) * cut; rec_lp2 += (rec_lp1 - rec_lp2) * cut; y = rec_lp2;
    /* a third of the rate, 8 bits */
    rec_acc += y;
    if (++rec_n == 3) { rec_hold = mulaw8(fm_tanhf(1.5f * rec_acc * (1.0f / 3.0f))); rec_acc = 0.0f; rec_n = 0; }
    rec_smooth += (rec_hold - rec_smooth) * pole(6500.0f);
    y = rec_smooth;
    /* the surface: hiss, rumble, crackle, and the needle's thump as it lands */
    float w = rnds();
    hiss_lp += (w - hiss_lp) * pole(5000.0f);
    rumble_lp += (w - rumble_lp) * pole(28.0f);
    if (rnd() < (1.5f + 26.0f * dust * dust) * DT) {
        float a = rnd(); tick_in += (rnd() < 0.5f ? -1.0f : 1.0f) * a * a * a * (0.07f + 0.36f * dust);
        tick_set(1400.0f + 3200.0f * rnd(), 1.5f + 3.0f * rnd());
    }
    float t = tick_in + tick_a1 * tick_y1 + tick_a2 * tick_y2; tick_y2 = tick_y1; tick_y1 = t; tick_in = 0.0f;
    if (thump > 1e-4f) { thump_ph += 58.0f * DT; thump *= 1.0f - DT / 0.05f; y += 0.35f * thump * fm_sin_turns(thump_ph); }
    return y + hiss_lp * (0.006f + 0.02f * dust) + rumble_lp * 0.12f + t * tick_norm;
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
enum { EV_DRUM, EV_HAT, EV_KEY, EV_BASS, EV_BELL };
typedef struct { int32_t at; uint8_t kind, a; float vel, secs, pitch, pan; } Ev;
#define NEV 64
static Ev ev[NEV];
static int n_ev;
static int32_t now, next_due;
static const LfTrack *trk;
static float to_step, lead_in;
static int step, bar, sec, sbar, loops;                        /* sec, sbar: the section, and the bar in it */
static float drum_lp[2];

static void post(float ms, int kind, int a, float vel, float secs, float pitch, float pan)
{
    if (n_ev >= NEV) return;
    Ev *e = &ev[n_ev++];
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
        case EV_DRUM: drum_hit(e->a, e->vel, e->pitch, e->pan, 0); if (e->a == LF_KICK || e->a == LF_KICK_SOFT) duck = e->vel; break;
        case EV_HAT: drum_hit(e->a, e->vel, e->pitch, e->pan, 1); break;
        case EV_KEY: if (trk->keys == LF_KEYS_EP) key_on((float)e->a, e->secs, e->vel); else piano_on((float)e->a, e->secs, e->vel); break;
        case EV_BASS: bass_on((float)e->a, e->secs, e->vel); break;
        case EV_BELL: bell_on(LF_GLOCK, (float)e->a, e->vel); break;
        }
        ev[i] = ev[--n_ev];
    }
}
static float step_secs(int s)                                  /* a step's length: steps go in pairs, the first the longer */
{
    float base = 60.0f / trk->bpm / (trk->steps == 12 ? 6.0f : 4.0f);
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
static void do_step(void)
{
    const LfTrack *t = trk;
    const LfSection *S = &t->section[sec];
    const LfBeat *B = &t->beat[S->beat];
    int s = step, brushes = t->kit == LF_KIT_BRUSHES, slot = 2 * sbar + (s >= t->steps / 2), at = sbar * t->steps + s;
    const LfChord *ch = &S->chord[slot];
    unsigned on = parts & S->parts;
    float v;
    char c;
    if (on & LF_P_DRUMS) {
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
        else if (c == 'o') post(-5.0f + 5.0f * rnds(), EV_HAT, LF_HAT_OPEN, 0.5f + 0.1f * rnds(), 0, 1.0f, 0.62f);
        else if (c != '.' && rnd() > 0.06f) { v = (float)(c - '0') / 9.0f * (1.0f + 0.12f * rnds());
            post(-6.0f + 6.0f * rnds(), EV_HAT, brushes ? LF_HAT_BRUSH : (v < 0.5f ? LF_HAT_SOFT : LF_HAT), v, 0, 1.0f, 0.62f); }
        if ((c = B->foot[s]) != '.')
            post(3.0f * rnds(), EV_HAT, LF_HAT_FOOT, (float)(c - '0') / 9.0f * (1.0f + 0.1f * rnds()), 0, 1.0f, 0.62f);
    }
    if ((on & LF_P_BASS) && (c = B->bass[s]) != '.') {
        int n = c == '5' ? ch->root + 7 : c == 'o' ? ch->root + 12 : c == 'a' ? chord_after(slot)->root - 1 : ch->root;
        post(4.0f + 3.0f * rnds(), EV_BASS, n, 0.8f + 0.1f * rnds(), until(B->bass, s) * 0.92f, 1.0f, 0.5f);
    }
    if ((on & LF_P_KEYS) && (c = B->comp[s]) != '.') {
        float secs = until(B->comp, s) * 0.96f, lag = 6.0f + 8.0f * rnd(), strum = 9.0f + 14.0f * rnd();
        v = (float)(c - '0') / 9.0f;
        for (int i = 0; i < 4 && ch->n[i]; i++)
            post(lag + strum * (float)i, EV_KEY, ch->n[i], v * (0.4f + 0.1f * rnds()), secs, 1.0f, 0.5f);
    }
    if (on & LF_P_TUNE)
        for (int i = 0; i < S->n_tune; i++) {
            const LfNote *n = &S->tune[i];
            if (n->at == at)                                    /* the tune sits a little behind the beat */
                post(8.0f + 22.0f * rnd(), EV_KEY, n->note, (float)n->vel / 9.0f * (0.9f + 0.1f * rnds()), span(s, n->len), 1.0f, 0.5f);
        }
    if (on & LF_P_BELLS)
        for (int i = 0; i < S->n_bell; i++) {
            const LfNote *n = &S->bell[i];
            if (n->at == at) post(12.0f + 14.0f * rnd(), EV_BELL, n->note, (float)n->vel / 9.0f * (0.8f + 0.1f * rnds()), 0, 1.0f, 0.5f);
        }
}

void lf_init(float sr, uint32_t seed)
{
    SR = sr; DT = 1.0f / sr; rng = seed ? seed * 2654435761u + 1u : 0x1F0F1u; if (!rng) rng = 1;
    knob[LF_FILTER] = 0.0f; knob[LF_WOBBLE] = 0.35f; knob[LF_DUST] = 0.35f; knob[LF_CHOP] = 0.0f;
    memcpy(knob_now, knob, sizeof knob);
    parts = LF_P_ALL; trk = NULL;
}
void lf_play(const LfTrack *t)
{
    memset(drum, 0, sizeof drum); memset(key, 0, sizeof key); memset(&bass, 0, sizeof bass);
    memset(piano, 0, sizeof piano); memset(piano_hold, 0, sizeof piano_hold); memset(bell, 0, sizeof bell);
    memset(wow_buf, 0, sizeof wow_buf); memset(svf_lo, 0, sizeof svf_lo); memset(svf_bd, 0, sizeof svf_bd);
    n_ev = 0; now = 0; next_due = INT32_MAX; step = 0; bar = -1; to_step = 0.0f; hat_voice = -1; duck = 0.0f;
    sec = 0; sbar = -1; loops = 0;
    rec_hp = rec_lp1 = rec_lp2 = rec_acc = rec_hold = rec_smooth = 0.0f; rec_n = 0; turn_ph = 0.35f;
    tick_y1 = tick_y2 = tick_in = 0.0f; tick_set(2000.0f, 2.0f);
    drift = drift_aim = flut_ph = hiss_lp = rumble_lp = trem_ph = thump_ph = 0.0f; wow_w = 0;
    drum_next = key_next = piano_next = bell_next = 0; drum_lp[0] = drum_lp[1] = 0.0f;
    lead_in = 0.9f * SR; thump = 0.0f; trk = t;
}
int lf_bar(void) { return bar; }
int lf_section(void) { return sec; }
int lf_loops(void) { return loops; }
void lf_seed(uint32_t seed) { rng = seed ? seed : 1u; }

void lf_render(float *lr, int n)
{
    if (!trk) { memset(lr, 0, (size_t)n * 2 * sizeof *lr); return; }
    for (int k = 0; k < LF_KNOBS; k++) knob_now[k] += (knob[k] - knob_now[k]) * 0.2f;
    float f = knob_now[LF_FILTER], af = fm_fabsf(f);
    int hp = f > 0.0f;
    float fhz = hp ? 20.0f * fm_exp2f(7.6f * af) : 9000.0f * fm_exp2f(-5.6f * af);
    float fc = 2.0f * fm_sinf(3.14159265f * fhz * DT), wet = af * 25.0f > 1.0f ? 1.0f : af * 25.0f;   /* off in the middle */
    float dk = 1.0f - DT / 0.2f, dlp = pole(5200.0f);            /* the drums sit behind the record: duller, and lower */
    for (int i = 0; i < n; i++) {
        if (lead_in > 0.0f) {                                   /* the needle lands, then the music starts */
            lead_in -= 1.0f;
            if (lead_in == (float)(int)(0.75f * SR)) { thump = 1.0f; thump_ph = 0.0f; tick_in += 0.25f; }
        } else {
            to_step -= 1.0f;
            if (to_step <= 0.0f) {
                if (step == 0) {                                /* a new bar: the next section when this one is done */
                    bar++;
                    if (++sbar >= trk->section[sec].bars) {
                        sbar = 0;
                        if (bar > 0 && ++sec >= trk->n_sections) { sec = trk->loop_to; loops++; }
                    }
                }
                do_step();
                to_step += step_secs(step) * SR;
                step = (step + 1) % trk->steps;
            }
        }
        if (now >= next_due) fire();
        now++;
        float rec = record_tick(keys_tick() * 0.3f + piano_tick() * 0.34f + bells_tick() * 0.22f);
        duck *= dk;
        float l = 0.0f, r = 0.0f;
        for (int v = 0; v < NDRUM; v++) {
            if (!drum[v].s) continue;
            float pan = drum[v].pan, x = lf_voice(&drum[v]);
            l += x * (1.0f - pan); r += x * pan;
        }
        drum_lp[0] += (fm_tanhf(1.5f * l) - drum_lp[0]) * dlp; drum_lp[1] += (fm_tanhf(1.5f * r) - drum_lp[1]) * dlp;
        float b = bass_tick() * 0.16f * (1.0f - 0.25f * duck);
        float g = 1.0f - 0.3f * duck;
        l = rec * g * 1.15f + drum_lp[0] * 0.88f + b;
        r = rec * g * 1.15f + drum_lp[1] * 0.88f + b;
        lr[2 * i] = soft((l + wet * (dj(l, 0, fc, hp) - l)));
        lr[2 * i + 1] = soft((r + wet * (dj(r, 1, fc, hp) - r)));
    }
}
