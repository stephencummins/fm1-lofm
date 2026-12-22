/* SPDX-License-Identifier: GPL-3.0-only */
/* A record read from its file (lf_rec.h). No libm, no <string.h>. */
#include "lf_rec.h"
#include "lf_scene.h"
#include "lf_pic.h"

_Static_assert(sizeof(LfNote) == 6 && sizeof(LfChord) == 5, "a note and a chord in the file are as they are in memory");

uint32_t lf_crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static uint32_t u16at(const uint8_t *p, uint32_t o) { return (uint32_t)p[o] | (uint32_t)p[o + 1] << 8; }
static uint32_t u32at(const uint8_t *p, uint32_t o) { return u16at(p, o) | u16at(p, o + 2) << 16; }
static float f32at(const uint8_t *p, uint32_t o) { union { uint32_t u; float f; } v; v.u = u32at(p, o); return v.f; }

#define HEAD 44u

int lf_rec_check(const uint8_t *p, uint32_t room, uint32_t *len)
{
    if (!p || ((uintptr_t)p & 1u) || room < HEAD || u32at(p, 0) != LF_REC_MAGIC) return LF_REC_E_MAGIC;
    uint32_t n = u16at(p, 4);
    if ((u16at(p, 6) != 1u && u16at(p, 6) != 2u) || n < HEAD || n > room || n > LF_REC_MAX) return LF_REC_E_LEN;
    if (lf_crc32(p + 12, n - 12u) != u32at(p, 8)) return LF_REC_E_CRC;
    if (len) *len = n;
    return LF_REC_OK;
}

/* a string at o: 0 if it does not end inside the file, is shorter than lo or longer than hi, or holds what a screen
   cannot show */
static const char *text(const uint8_t *p, uint32_t n, uint32_t o, uint32_t lo, uint32_t hi)
{
    if (o < HEAD || o >= n) return 0;
    for (uint32_t i = 0; o + i < n; i++) {
        uint8_t c = p[o + i];
        if (!c) return i >= lo && i <= hi ? (const char *)(p + o) : 0;
        if (c < 0x20u || c > 0x7Eu || i >= hi) return 0;
    }
    return 0;
}

static int among(char c, const char *set) { for (; *set; set++) if (*set == c) return 1; return 0; }

/* a pattern: exactly `steps` characters, each a rest or one of `set` */
static const char *pattern(const uint8_t *p, uint32_t n, uint32_t o, uint32_t steps, const char *set)
{
    if (o < HEAD || o + steps >= n || p[o + steps]) return 0;
    for (uint32_t i = 0; i < steps; i++) if (p[o + i] != '.' && !among((char)p[o + i], set)) return 0;
    return (const char *)(p + o);
}

static int notes_ok(const uint8_t *p, uint32_t n, uint32_t o, uint32_t count, uint32_t steps_long)
{
    if (!count) return 1;
    if (o < HEAD || (o & 1u) || count > 2048u || o + count * 6u > n) return 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *q = p + o + i * 6u;
        if (u16at(q, 0) >= steps_long || q[2] < 24u || q[2] > 108u || !q[3] || q[4] < 1u || q[4] > 9u) return 0;
    }
    return 1;
}

int lf_rec_open(const uint8_t *p, uint32_t room, LfRec *r)
{
    static const char *const SET[8] = { "123456789", "123456789rs", "123456789oRr", "123456789", "123456789", "123456789",
                                        "123456789n", "R5oan" };
    uint32_t n = 0;
    int e = lf_rec_check(p, room, &n);
    if (e) return e;
    LfTrack *t = &r->track;
    uint32_t steps = p[12], nsec = p[15], nbeat = p[18], o;
    t->steps = (uint8_t)steps; t->kit = p[13]; t->keys = p[14]; t->n_sections = (uint8_t)nsec;
    t->loop_to = p[16]; t->swing8 = p[17]; t->shot = p[19];
    t->bpm = f32at(p, 20); t->swing = f32at(p, 24); t->drums = f32at(p, 28);
    t->rec = 0; t->rec_bars = 1; t->bass = p[42]; t->lead = p[43];
    if ((steps != 12u && steps != 16u && steps != 20u) || t->kit >= LF_KIT_N || t->keys >= LF_KEYS_N || !nsec || nsec > LF_REC_SECS ||
        t->loop_to >= nsec || t->swing8 > 1u || !nbeat || nbeat > LF_REC_BEATS || t->shot >= LF_SHOTS ||
        !(t->bpm >= 30.0f && t->bpm <= 300.0f) || !(t->swing >= 0.5f && t->swing <= 0.75f) ||
        !(t->drums >= 0.0f && t->drums <= 2.0f) || t->bass >= LF_BASS_N || t->lead >= LF_LEAD_N)
        return LF_REC_E_HEAD;
    if (!(t->name = text(p, n, u16at(p, 32), 1, LF_REC_NAME)) || !(t->credit = text(p, n, u16at(p, 34), 0, 2 * LF_REC_NAME)))
        return LF_REC_E_NAME;
    o = u16at(p, 36);
    if (o < HEAD || o + nbeat * 16u > n) return LF_REC_E_BEAT;
    for (uint32_t b = 0; b < nbeat; b++) {
        const char **pat = &r->beat[b].kick;                   /* the eight, in the order they are in LfBeat */
        for (uint32_t k = 0; k < 8u; k++)
            if (!(pat[k] = pattern(p, n, u16at(p, o + b * 16u + k * 2u), steps, SET[k]))) return LF_REC_E_BEAT;
    }
    o = u16at(p, 38);
    if (o < HEAD || o + nsec * 20u > n) return LF_REC_E_SEC;
    for (uint32_t s = 0; s < nsec; s++) {
        const uint8_t *q = p + o + s * 20u;
        LfSection *S = &r->sec[s];
        uint32_t bars = q[0], ch = u16at(q, 4), tu = u16at(q, 6), be = u16at(q, 10), ar = u16at(q, 14), all = bars * steps;
        S->bars = q[0]; S->beat = q[1]; S->parts = q[2];
        S->n_tune = (uint16_t)u16at(q, 8); S->n_bell = (uint16_t)u16at(q, 12); S->n_arp = (uint16_t)u16at(q, 16);
        if (!bars || bars > 64u || S->beat >= nbeat || S->parts > LF_P_ALL || q[3] || u16at(q, 18)) return LF_REC_E_SEC;
        if (ch < HEAD || ch + bars * 10u > n) return LF_REC_E_CHORD;
        for (uint32_t i = 0; i < bars * 2u; i++) {             /* the bass plays a step under a root, and an octave over */
            const uint8_t *c = p + ch + i * 5u;
            if (c[0] < 13u || c[0] > 84u) return LF_REC_E_CHORD;
            for (int k = 1; k < 5; k++) if (c[k] && (c[k] < 24u || c[k] > 108u)) return LF_REC_E_CHORD;
        }
        if (!notes_ok(p, n, tu, S->n_tune, all) || !notes_ok(p, n, be, S->n_bell, all) || !notes_ok(p, n, ar, S->n_arp, all))
            return LF_REC_E_NOTE;
        S->chord = (const LfChord *)(p + ch);
        S->tune = S->n_tune ? (const LfNote *)(const void *)(p + tu) : 0;
        S->bell = S->n_bell ? (const LfNote *)(const void *)(p + be) : 0;
        S->arp = S->n_arp ? (const LfNote *)(const void *)(p + ar) : 0;
    }
    o = u16at(p, 40);
    uint32_t smooth = u16at(p, 6) == 2u, after = o + LF_COVER_BYTES;
    r->cover = r->pic = r->fx = 0;
    r->pic_len = 0;
    if (smooth) {
        if (o < HEAD || o + 4u > n || p[o] != 'J' || p[o + 1u] != 'P') return LF_REC_E_COVER;
        r->pic = p + o + 4u;
        r->pic_len = (uint16_t)u16at(p, o + 2u);
        after = o + 4u + r->pic_len;
        if (after > n || lf_pic_check(r->pic, r->pic_len)) return LF_REC_E_COVER;
        after += after & 1u;
    } else {
        if (o && (o < HEAD || after > n)) return LF_REC_E_COVER;
        r->cover = o ? p + o : 0;
    }
    if (o && after + 4u <= n && p[after] == 'F' && p[after + 1u] == 'X') {
        const uint8_t *f = p + after;                          /* what moves on the cover */
        if (f[2] >= LF_WX_N || f[3] > (smooth ? 0u : (uint32_t)LF_LIGHTS) || after + 4u + 2u * f[3] > n) return LF_REC_E_COVER;
        for (uint32_t k = 0; k < f[3]; k++)
            if (f[4u + 2u * k] > 15u || !f[5u + 2u * k] || f[5u + 2u * k] >= LF_LIGHT_N) return LF_REC_E_COVER;
        r->fx = f;
    }
    if (t->shot == LF_SHOT_COVER && !o) return LF_REC_E_COVER;      /* a record that shows its cover has one */
    t->beat = r->beat; t->section = r->sec;
    r->crc = u32at(p, 8); r->len = (uint16_t)n;
    return LF_REC_OK;
}
