/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo-FM's picture (lf_scene.h): the record's cover, a row of lamps for the slices, and the television over both.
   Drawn for the strip asked for. */
#include "lf_scene.h"
#include "fastmath.h"

#define W 240
#define H 240
#define RGB(h) ((uint16_t)((((h) >> 19 & 31u) << 11) | (((h) >> 10 & 63u) << 5) | ((h) >> 3 & 31u)))

static uint16_t *PX;
static int Y0, Y1;                        /* the strip's rows: Y0 .. Y1-1 */

static inline uint32_t hash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static inline float hf(uint32_t x) { return (float)(hash(x) >> 8) * (1.0f / 16777216.0f); }      /* 0..1 */
static inline float sn(float turns) { return fm_sin_turns(turns - fm_floorf(turns)); }
static inline uint16_t mix(uint16_t a, uint16_t b, int t)      /* t 0..16: a to b */
{
    int ar = a >> 11, ag = a >> 5 & 63, ab = a & 31, br = b >> 11, bg = b >> 5 & 63, bb = b & 31;
    return (uint16_t)((ar + (br - ar) * t / 16) << 11 | (ag + (bg - ag) * t / 16) << 5 | (ab + (bb - ab) * t / 16));
}

/* ---- the cover: 80 x 80 in 16 colours (lf_rec.h), each pixel three across and three down. It sways a little with
        the music, as a sleeve held up would. A record with none: a plain sleeve, the record showing through its
        round window ---- */
static inline uint16_t sleeve(int x, int y)                    /* the plain sleeve, and the record in its window */
{
    int dx = x - 120, dy = y - 120, d2 = dx * dx + dy * dy;
    return d2 < 5 * 5 ? RGB(0xb9a98au) : d2 < 30 * 30 ? RGB(0xb8232bu) : d2 < 74 * 74 ? (((d2 >> 7) & 3) ? RGB(0x0c0b10u) : RGB(0x26242eu))
         : d2 < 78 * 78 ? RGB(0x8a7c62u) : ((x + 2 * y) & 31) == 0 ? RGB(0xb0a082u) : RGB(0xb9a98au);
}
/* ---- the lights: some of the cover's colours change as it plays. PAL is the cover's 16 colours as they are now;
        TW marks the ones whose single dots twinkle, each in its own time ---- */
static uint16_t PAL[16];
static uint8_t TW[16];
static inline uint16_t lift(uint16_t c, float a)               /* a -1..1: towards black, towards white */
{
    int t = (int)(a * 16.0f);
    return t > 0 ? mix(c, 0xffffu, t > 16 ? 16 : t) : t < 0 ? mix(c, 0, t < -16 ? 16 : -t) : c;
}
static void lights(const LfView *v)
{
    const uint8_t *c = v->cover, *f = v->fx;
    for (int i = 0; i < 16; i++) { PAL[i] = c ? (uint16_t)(c[2 * i] | c[2 * i + 1] << 8) : 0; TW[i] = 0; }
    if (!c || !f) return;
    float into = v->beat - fm_floorf(v->beat), on = (1.0f - into) * (1.0f - into);     /* 1 on the beat, falling */
    for (int k = 0; k < f[3] && k < LF_LIGHTS; k++) {
        uint32_t i = f[4 + 2 * k] & 15u;
        switch (f[5 + 2 * k]) {
        case LF_LIGHT_FLICKER: {                               /* steady, with a dip now and then, as a bulb on a poor wire */
            float a = hf(i * 977u + (uint32_t)(v->t * 9.0f)), b = hf(i * 131u + (uint32_t)(v->t * 2.3f));
            PAL[i] = lift(PAL[i], a < 0.09f ? -0.14f - 0.2f * b : 0.07f * sn(v->t * 0.7f + (float)i * 0.3f));
            break; }
        case LF_LIGHT_PULSE:
            PAL[i] = lift(PAL[i], -0.14f + 0.55f * fm_maxf(v->kick, 0.7f * on));
            break;
        case LF_LIGHT_GLOW:
            PAL[i] = lift(PAL[i], 0.3f * sn(v->t * 0.16f + (float)i * 0.21f));
            break;
        case LF_LIGHT_TWINKLE: TW[i] = 1; break;
        default: break;
        }
    }
}
#define AT(cx, cy) ((cx) & 1 ? c[32 + (cy) * 40 + ((cx) >> 1)] & 15 : c[32 + (cy) * 40 + ((cx) >> 1)] >> 4)
static uint16_t twinkle(const LfView *v, int cx, int cy, int i)     /* a dot by itself blinks; a patch of the colour is left alone */
{
    const uint8_t *c = v->cover;
    if ((cx > 0 && AT(cx - 1, cy) == i) || (cx < 79 && AT(cx + 1, cy) == i) || (cy > 0 && AT(cx, cy - 1) == i) || (cy < 79 && AT(cx, cy + 1) == i))
        return PAL[i];
    uint32_t h = hash((uint32_t)(cx + cy * 80) * 2654435761u);
    float s = sn(v->t / (1.6f + 3.0f * (float)(h >> 24) * (1.0f / 256.0f)) + (float)(h & 255u) * (1.0f / 256.0f));
    return lift(PAL[i], s > 0.5f ? s - 0.5f : s < -0.2f ? 0.9f * (s + 0.2f) : 0.0f);
}

/* ---- the weather, over the cover and under the television: every drop, flake and speck is where the time puts it,
        so a strip can be drawn by itself. DUST brings more ---- */
static inline void dab(int x, int y, uint16_t col, int t)      /* a pixel towards col, if it is in the strip */
{
    if (y >= Y0 && y < Y1 && x >= 0 && x < W) { uint16_t *p = PX + (y - Y0) * W + x; *p = mix(*p, col, t); }
}
static void weather(const LfView *v)
{
    int kind = v->fx && (v->cover || v->photo) ? v->fx[2] : LF_WX_NONE;
    float much = 0.45f + 1.6f * v->dust;
    if (kind == LF_WX_RAIN) {
        int n = (int)(26.0f * much);
        for (int k = 0; k < n; k++) {
            uint32_t h = hash((uint32_t)k * 2654435761u + 17u);
            float at = v->t * (150.0f + (float)(h >> 9 & 127u)) + (float)(h >> 20 & 255u) * 1.2f;
            int len = 9 + (int)(h >> 17 & 7u), turn = (int)(at / 285.0f), head = (int)(at - 285.0f * (float)turn) - 15;
            int x0 = (int)(hash((uint32_t)k * 7919u + (uint32_t)turn) % 290u) - 10;
            if (head < Y0 || head - len >= Y1) continue;
            for (int y = head - len; y <= head; y++) dab(x0 - (y >> 3), y, RGB(0xa8c4e0u), y > head - 3 ? 9 : 5);
        }
    } else if (kind == LF_WX_SNOW) {
        int n = (int)(22.0f * much);
        for (int k = 0; k < n; k++) {
            uint32_t h = hash((uint32_t)k * 2654435761u + 29u);
            float at = v->t * (14.0f + (float)(h >> 9 & 31u) * 0.8f) + (float)(h >> 20 & 255u);
            int turn = (int)(at / 250.0f), y = (int)(at - 250.0f * (float)turn) - 5, big = (h >> 5 & 3u) == 0;
            if (y + 3 < Y0 || y >= Y1) continue;
            int x = (int)(hash((uint32_t)k * 7919u + (uint32_t)turn) % 240u) + (int)(6.0f * sn(v->t * 0.13f + (float)k * 0.37f));
            for (int q = 0; q < (big ? 9 : 4); q++) dab(x + q % (big ? 3 : 2), y + q / (big ? 3 : 2), 0xffffu, big ? 13 : 10);
        }
    } else if (kind == LF_WX_BUBBLES) {
        int n = (int)(12.0f * much);
        for (int k = 0; k < n; k++) {
            uint32_t h = hash((uint32_t)k * 2654435761u + 43u);
            float at = v->t * (18.0f + (float)(h >> 9 & 31u) * 0.9f) + (float)(h >> 20 & 255u);
            int turn = (int)(at / 256.0f), y = 248 - (int)(at - 256.0f * (float)turn), r = 2 + (int)(h >> 5 & 1u);
            if (y + r < Y0 || y - r >= Y1) continue;
            int x = (int)(hash((uint32_t)k * 7919u + (uint32_t)turn) % 240u) + (int)(3.0f * sn(v->t * 0.4f + (float)k * 0.61f));
            for (int dy = -r; dy <= r; dy++) {
                int w = (int)(fm_sqrtf((float)(r * r - dy * dy)) + 0.5f);
                if (dy == -r || dy == r) for (int dx = -w; dx <= w; dx++) dab(x + dx, y + dy, RGB(0xf2e8c8u), 8);
                else { dab(x - w, y + dy, RGB(0xf2e8c8u), 8); dab(x + w, y + dy, RGB(0xf2e8c8u), 8); }
            }
            dab(x - 1, y - 1, 0xffffu, 12);
        }
    } else if (kind == LF_WX_SMOKE) {
        int n = 4 + (int)(3.0f * much);
        for (int k = 0; k < n; k++) {
            uint32_t h = hash((uint32_t)k * 2654435761u + 59u);
            float at = v->t * (7.0f + (float)(h >> 9 & 7u)) + (float)(h >> 20 & 255u) * 1.3f;
            int turn = (int)(at / 300.0f);
            float up = at - 300.0f * (float)turn, r = 12.0f + up * 0.06f, a = up < 40.0f ? up / 40.0f : up > 200.0f ? (300.0f - up) / 100.0f : 1.0f;
            int y = 262 - (int)up, ri = (int)r;
            if (y + ri < Y0 || y - ri >= Y1) continue;
            int x = (int)(hash((uint32_t)k * 7919u + (uint32_t)turn) % 240u) + (int)(14.0f * sn(v->t * 0.05f + (float)k * 0.41f));
            for (int yy = (y - ri < Y0 ? Y0 : y - ri); yy <= y + ri && yy < Y1; yy++)
                for (int dx = -ri; dx <= ri; dx++) {
                    float d = (float)(dx * dx + (yy - y) * (yy - y)) / (r * r);
                    if (d < 1.0f) dab(x + dx, yy, RGB(0xa49cb4u), (int)(5.0f * a * (1.0f - d) * (1.0f - d)));
                }
        }
    } else if (kind == LF_WX_MOTES) {
        int n = (int)(9.0f * much);
        for (int k = 0; k < n; k++) {
            uint32_t h = hash((uint32_t)k * 2654435761u + 71u);
            float lit = sn(v->t * (0.11f + (float)(h >> 9 & 15u) * 0.01f) + (float)(h >> 14 & 255u) * (1.0f / 256.0f));
            if (lit <= 0.0f) continue;
            int x = (int)(h % 200u) + 20 + (int)(26.0f * sn(v->t * 0.031f + (float)(h >> 22 & 255u) * (1.0f / 256.0f)));
            int y = (int)(h >> 8) % 170 + 30 + (int)(18.0f * sn(v->t * 0.043f + (float)k * 0.29f));
            int t = (int)(13.0f * lit);
            dab(x, y, RGB(0xfff0c0u), t); dab(x + 1, y, RGB(0xfff0c0u), t); dab(x, y + 1, RGB(0xfff0c0u), t); dab(x + 1, y + 1, RGB(0xfff0c0u), t);
            dab(x - 1, y, RGB(0xfff0c0u), t / 3); dab(x + 2, y + 1, RGB(0xfff0c0u), t / 3); dab(x, y - 1, RGB(0xfff0c0u), t / 3); dab(x + 1, y + 2, RGB(0xfff0c0u), t / 3);
        }
    }
}

static void cover(const LfView *v)
{
    const uint8_t *c = v->cover;
    const uint16_t *ph = v->photo;
    lights(v);
    int sway = (int)(1.5f * sn(v->beat * 0.25f) + 1.5f) - 1, n = v->slashes < 0 ? 0 : v->slashes > 4 ? 4 : v->slashes;
    for (int y = Y0; y < Y1; y++) {
        uint16_t *row = PX + (y - Y0) * W;
        if (n) {                                                /* CHOP has cut it: what lies past each slash has slid along it */
            int32_t s0[4];
            for (int k = 0; k < n; k++) s0[k] = (int32_t)v->slash[k].ay * y - v->slash[k].c;
            for (int x = 0; x < W; x++) {
                int sx = x, sy = y + sway, open = 0;
                for (int k = 0; k < n; k++) {
                    int32_t s = s0[k] + (int32_t)v->slash[k].ax * x;
                    if (s > v->slash[k].gap) { sx -= v->slash[k].sx; sy -= v->slash[k].sy; }
                    else if (s > 0) open = 1;
                }
                if (open || sx < 0 || sx >= W || sy < 0 || sy >= H) { row[x] = RGB(0x0a0810u); continue; }    /* the cut itself, and past the picture's edge */
                if (ph) row[x] = ph[sy * W + sx];
                else if (c) {
                    int cx = sx / 3, i = AT(cx, sy / 3);
                    row[x] = PAL[i];
                } else row[x] = sleeve(sx, sy);
            }
            continue;
        }
        int sy = y + sway, cy = sy / 3;
        if (ph) {
            const uint16_t *from = ph + (sy < 0 ? 0 : sy >= H ? H - 1 : sy) * W;
            for (int x = 0; x < W; x++) row[x] = from[x];
            continue;
        }
        if (cy < 0) cy = 0;
        if (cy > 79) cy = 79;
        if (!c) {
            for (int x = 0; x < W; x++) row[x] = sleeve(x, sy);
            continue;
        }
        const uint8_t *line = c + 32 + cy * 40;
        for (int x = 0; x < W; x++) {
            int cx = x / 3, i = cx & 1 ? line[cx >> 1] & 15 : line[cx >> 1] >> 4;
            row[x] = TW[i] ? twinkle(v, cx, cy, i) : PAL[i];
        }
    }
}

/* ---- the lamps: a row along the top, one a slice. The one playing is lit; the ones held glow, waiting their turn ---- */
static void lamps(const LfView *v)
{
    int n = v->slots > 0 ? v->slots : 16;
    if (Y0 > 15 || Y1 <= 9) return;
    for (int i = 0; i < n; i++) {
        int x0 = 120 + (2 * i - n) * 6 + 1, lit = i == v->slot, held = (int)(v->held >> i & 1u);     /* twelve across a lamp and its gap */
        for (int y = 9; y < 15; y++) {
            if (y < Y0 || y >= Y1) continue;
            uint16_t *row = PX + (y - Y0) * W;
            for (int x = x0; x < x0 + 10; x++) {
                int rim = y == 9 || y == 14 || x == x0 || x == x0 + 9;
                row[x] = rim ? mix(row[x], RGB(0x100c1cu), 11) : lit ? RGB(0xfff6d8u) : held ? RGB(0xf0c040u) : mix(row[x], RGB(0x100c1cu), 7);
            }
        }
    }
}

/* ---- the television: the picture bends, tears, hums and is scanned in lines ---- */
static void television(const LfView *v, int y)
{
    uint16_t *p = PX + (y - Y0) * W, row[W];
    float w = 0.3f + v->wobble * (1.5f + 5.5f * v->wobble) + v->stopped * 2.5f;
    int late = 1 + (int)(v->wobble * 3.5f);                     /* how far the red trails */
    float bend = w * (1.6f * sn((float)y * 0.006f + v->t * 0.31f) + 0.7f * sn((float)y * 0.031f - v->t * 0.83f));
    float tear = v->t * 31.0f - 290.0f * fm_floorf(v->t * 31.0f / 290.0f) - 25.0f;          /* a band that rolls down the picture */
    int in_tear = (float)y > tear && (float)y < tear + 9.0f + 10.0f * v->wobble;
    if (in_tear) bend += (1.0f + 6.0f * v->wobble) * (hf((uint32_t)y * 31u + (uint32_t)(v->t * 30.0f)) - 0.3f);
    if (v->stopped > 0.0f) bend += v->stopped * 9.0f * (hf((uint32_t)(y / 3) * 131u + (uint32_t)(v->t * 20.0f)) - 0.5f);   /* no hold */
    int dx = (int)fm_floorf(bend + 0.5f), dip = (int)(v->kick * 2.0f) || v->stopped > 0.6f;
    float soft = v->filter < -0.04f ? -v->filter : 0.0f, thin = v->filter > 0.04f ? v->filter : 0.0f;
    for (int x = 0; x < W; x++) { int sx = x - dx; row[x] = sx < 0 || sx >= W ? 0 : p[sx]; }
    if (soft > 0.0f || thin > 0.0f) {
        /* FILTER does to the picture what it does to the sound, as a television's signal would take it. Low pass
           (left): the line smears sideways and dims, a soft picture. High pass (right): what is flat goes to a
           pale grey and only the edges are left. Both from one running mean along the line; p holds the result
           till it is copied back */
        int r = soft > 0.0f ? 1 + (int)(soft * 9.0f) : 10, n = 2 * r + 1, inv = 65536 / n;
        int t = (int)((soft > 0.0f ? soft * 48.0f : thin * 16.0f) + 0.5f), dim = 32 - (int)(soft * 10.0f);
        int sr = 0, sg = 0, sb = 0;
        if (t > 16) t = 16;
        for (int k = -r; k <= r; k++) { uint16_t c = row[k < 0 ? 0 : k]; sr += c >> 11; sg += c >> 5 & 63; sb += c & 31; }
        for (int x = 0; x < W; x++) {
            uint16_t c = row[x];
            int cr = c >> 11, cg = c >> 5 & 63, cb = c & 31, ar = sr * inv >> 16, ag = sg * inv >> 16, ab = sb * inv >> 16;
            if (soft > 0.0f) {
                cr = (cr + (ar - cr) * t / 16) * dim >> 5; cg = (cg + (ag - cg) * t / 16) * dim >> 5; cb = (cb + (ab - cb) * t / 16) * dim >> 5;
            } else {
                cr += (21 - ar) * t / 16; cg += (42 - ag) * t / 16; cb += (23 - ab) * t / 16;
                cr = cr < 0 ? 0 : cr > 31 ? 31 : cr; cg = cg < 0 ? 0 : cg > 63 ? 63 : cg; cb = cb < 0 ? 0 : cb > 31 ? 31 : cb;
            }
            p[x] = (uint16_t)(cr << 11 | cg << 5 | cb);
            uint16_t in = row[x + r + 1 < W ? x + r + 1 : W - 1], out = row[x - r > 0 ? x - r : 0];
            sr += (in >> 11) - (out >> 11); sg += (in >> 5 & 63) - (out >> 5 & 63); sb += (in & 31) - (out & 31);
        }
        for (int x = 0; x < W; x++) row[x] = p[x];
    }
    /* the tube's corners, and its dark edges */
    float cy = (float)(y < 26 ? 26 - y : y > H - 27 ? y - (H - 27) : 0), inset = 0.0f;
    if (cy > 0.0f) inset = 26.0f - fm_sqrtf(fm_maxf(0.0f, 26.0f * 26.0f - cy * cy));
    uint32_t noise = hash((uint32_t)y * 2246822519u + (uint32_t)(v->t * 24.0f) * 3266489917u);
    int flecks = (int)(v->dust * 5.0f + 0.6f), fleck = 5 + (int)(v->dust * 4.0f);      /* how many a row; how bright (of 16): faint */
    for (int x = 0; x < W; x++) {
        uint16_t c = row[x];
        if (x >= late && (y & 1)) c = (uint16_t)((c & 0x07ffu) | (row[x - late] & 0xf800u));                 /* the red, a little late */
        if ((y & 1) || in_tear) c = (uint16_t)(((c & 0xf7deu) >> 1) + ((c & 0xe79cu) >> 2));  /* scan lines */
        if (dip) c = (uint16_t)(((c & 0xf7deu) >> 1) + ((c & 0xe79cu) >> 2) + ((c & 0xc718u) >> 3));
        int edge = x < 7 || x >= W - 7 || y < 6 || y >= H - 6;
        if (edge) c = (uint16_t)((c & 0xf7deu) >> 1);
        if ((float)x < inset || (float)x >= (float)W - inset) c = 0;
        p[x] = c;
    }
    for (int k = 0; k < flecks; k++) {                          /* static */
        noise = hash(noise + (uint32_t)k);
        int x = (int)(noise % 240u), n = 1 + (int)(noise >> 9 & 3u);
        if ((noise >> 12 & 7u) > 2u) continue;
        for (int q = 0; q < n && x + q < W; q++) {              /* pale on what is dark, dark on what is light: it shows on any cover */
            uint16_t c = p[x + q];
            if (c) p[x + q] = (c >> 11) + (c >> 5 & 63) + (c & 31) > 56 ? mix(c, RGB(0x16121eu), fleck + 2) : mix(c, RGB(0xd8d4e0u), fleck);
        }
    }
}

void lf_scene_rows(const LfView *v, uint16_t *px, int y0, int n)
{
    PX = px; Y0 = y0; Y1 = y0 + n;
    cover(v);
    weather(v);
    lamps(v);
    for (int y = Y0; y < Y1; y++) television(v, y);
}
