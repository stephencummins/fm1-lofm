/* SPDX-License-Identifier: GPL-3.0-only */
/* LoFM-1's picture (lf_scene.h). Everything is drawn for the strip asked for, back to front: grounds, things,
   figures, snow, the bulbs; then the strip is passed through the television. */
#include "lf_scene.h"
#include "fastmath.h"

#define W 240
#define H 240
#define RGB(h) ((uint16_t)((((h) >> 19 & 31u) << 11) | (((h) >> 10 & 63u) << 5) | ((h) >> 3 & 31u)))
#define INK RGB(0x1c1626u)

static uint16_t *PX;
static int Y0, Y1;                        /* the strip's rows: Y0 .. Y1-1 */
static uint32_t BOIL;                     /* which of the drawings of a line this is: the ink is never still */

static inline uint32_t hash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static inline float hf(uint32_t x) { return (float)(hash(x) >> 8) * (1.0f / 16777216.0f); }      /* 0..1 */
static inline float sn(float turns) { return fm_sin_turns(turns - fm_floorf(turns)); }
static inline float cs(float turns) { return sn(turns + 0.25f); }
static inline uint16_t mix(uint16_t a, uint16_t b, int t)      /* t 0..16: a to b */
{
    uint32_t ar = a >> 11, ag = a >> 5 & 63u, ab = a & 31u, br = b >> 11, bg = b >> 5 & 63u, bb = b & 31u;
    return (uint16_t)(((ar * (16 - t) + br * t) >> 4) << 11 | ((ag * (16 - t) + bg * t) >> 4) << 5 | ((ab * (16 - t) + bb * t) >> 4));
}
static inline void span(int y, int xa, int xb, uint16_t c)     /* xa .. xb-1 */
{
    if (y < Y0 || y >= Y1) return;
    if (xa < 0) xa = 0;
    if (xb > W) xb = W;
    uint16_t *p = PX + (y - Y0) * W;
    for (int x = xa; x < xb; x++) p[x] = c;
}
static void ell(float cx, float cy, float rx, float ry, uint16_t c)
{
    int ya = (int)fm_floorf(cy - ry), yb = (int)fm_floorf(cy + ry) + 1;
    if (ya < Y0) ya = Y0;
    if (yb > Y1) yb = Y1;
    for (int y = ya; y < yb; y++) {
        float d = ((float)y + 0.5f - cy) / ry, q = 1.0f - d * d;
        if (q <= 0.0f) continue;
        float hw = rx * fm_sqrtf(q);
        span(y, (int)fm_floorf(cx - hw + 0.5f), (int)fm_floorf(cx + hw + 0.5f), c);
    }
}
static void dither(float cx, float cy, float r, uint16_t c)    /* a disc of every other pixel: a glow */
{
    int ya = (int)fm_floorf(cy - r), yb = (int)fm_floorf(cy + r) + 1;
    if (ya < Y0) ya = Y0;
    if (yb > Y1) yb = Y1;
    for (int y = ya; y < yb; y++) {
        float d = (float)y + 0.5f - cy, q = r * r - d * d;
        if (q <= 0.0f) continue;
        float hw = fm_sqrtf(q);
        int xa = (int)(cx - hw + 0.5f), xb = (int)(cx + hw + 0.5f);
        if (xa < 0) xa = 0;
        if (xb > W) xb = W;
        uint16_t *p = PX + (y - Y0) * W;
        for (int x = xa + ((xa ^ y) & 1); x < xb; x += 2) p[x] = c;
    }
}
static void cap(float x0, float y0, float x1, float y1, float r, uint16_t c)     /* a thick line with round ends */
{
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    int ya = (int)fm_floorf(fm_minf(y0, y1) - r), yb = (int)fm_floorf(fm_maxf(y0, y1) + r) + 2;
    int xa = (int)fm_floorf(fm_minf(x0, x1) - r), xb = (int)fm_floorf(fm_maxf(x0, x1) + r) + 2;
    if (ya < Y0) ya = Y0;
    if (yb > Y1) yb = Y1;
    if (xa < 0) xa = 0;
    if (xb > W) xb = W;
    for (int y = ya; y < yb; y++) {
        uint16_t *p = PX + (y - Y0) * W;
        for (int x = xa; x < xb; x++) {
            float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0;
            float t = l2 > 0.0f ? fm_clampf((px * dx + py * dy) / l2, 0.0f, 1.0f) : 0.0f;
            float ex = px - t * dx, ey = py - t * dy;
            if (ex * ex + ey * ey <= r * r) p[x] = c;
        }
    }
}
static void poly(const float *xy, int n, uint16_t c)           /* a shape with no dents, filled */
{
    float lo = xy[1], hi = xy[1];
    for (int i = 1; i < n; i++) { lo = fm_minf(lo, xy[2 * i + 1]); hi = fm_maxf(hi, xy[2 * i + 1]); }
    int ya = (int)fm_floorf(lo), yb = (int)fm_floorf(hi) + 1;
    if (ya < Y0) ya = Y0;
    if (yb > Y1) yb = Y1;
    for (int y = ya; y < yb; y++) {
        float yy = (float)y + 0.5f, xl = 1e9f, xr = -1e9f;
        for (int i = 0; i < n; i++) {
            float ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1];
            if ((ay <= yy) == (by <= yy)) continue;
            float x = ax + (bx - ax) * (yy - ay) / (by - ay);
            xl = fm_minf(xl, x);
            xr = fm_maxf(xr, x);
        }
        if (xl <= xr) span(y, (int)fm_floorf(xl + 0.5f), (int)fm_floorf(xr + 0.5f), c);
    }
}
static float ink_r(uint32_t id) { return 0.75f + 0.6f * hf(id * 2654435761u + BOIL * 97u); }   /* the pen: never one width */
static void ink(float x0, float y0, float x1, float y1, uint32_t id) { cap(x0, y0, x1, y1, ink_r(id), INK); }
static void outline(const float *xy, int n, uint32_t id)
{
    for (int i = 0; i < n; i++) ink(xy[2 * i], xy[2 * i + 1], xy[2 * ((i + 1) % n)], xy[2 * ((i + 1) % n) + 1], id + (uint32_t)i);
}
static void blob(float cx, float cy, float rx, float ry, uint16_t c, uint32_t id)     /* a round thing, inked round */
{
    float o = ink_r(id) + 0.5f;
    ell(cx, cy, rx + o, ry + o, INK);
    ell(cx, cy, rx, ry, c);
}

/* a ground, painted: from one colour to another in bands, the brush's strokes ragged along each edge */
static void ground(int ya, int yb, uint16_t top, uint16_t bottom, int bands, uint32_t seed)
{
    int a = ya < Y0 ? Y0 : ya, b = yb > Y1 ? Y1 : yb;
    for (int y = a; y < b; y++) {
        uint16_t *p = PX + (y - Y0) * W;
        uint32_t row = hash(seed + (uint32_t)(y / 2) * 131u);
        int off = (int)(row & 15u), len = 9 + (int)(row >> 4 & 7u);
        float t = (float)(y - ya) / (float)(yb - ya) * (float)bands;
        for (int x = 0; x < W; x++) {
            float j = hf(seed ^ ((uint32_t)((x + off) / len) * 7919u + (uint32_t)(y / 2) * 104729u));
            int k = (int)(t + (j - 0.5f) * 0.9f);
            k = k < 0 ? 0 : k >= bands ? bands - 1 : k;
            p[x] = mix(top, bottom, k * 16 / (bands - 1));
        }
    }
}

/* ---- the cast: gnomes in winter coats ---- */
typedef struct { uint16_t hat, coat, scarf; } Togs;
static const Togs TOGS[] = {
    { RGB(0xc8343cu), RGB(0x3c5a8cu), RGB(0xf0c040u) }, { RGB(0x2c8c7cu), RGB(0xb04468u), RGB(0xf4f0e4u) },
    { RGB(0xe89030u), RGB(0x4c3c78u), RGB(0x58b8a8u) }, { RGB(0x5870c8u), RGB(0x8c5a34u), RGB(0xd84848u) },
    { RGB(0xb04ca0u), RGB(0x2c6c50u), RGB(0xf0a8b8u) },
};
/* x, y: where the feet are. s: how tall, hat and all. lean: -1..1, the body's tilt. up: 0..1, the arms raised.
   stride: -1..1, one foot forward and one back (a skater's push, a walker's step). */
static void gnome(float x, float y, float s, int who, float lean, float up, float stride)
{
    const Togs *g = &TOGS[who % 5];
    uint32_t id = 1000u + (uint32_t)who * 64u;
    uint16_t skin = RGB(0xf0c8a8u), beard = RGB(0xf4f0e8u), mitt = g->scarf;
    float u = s / 40.0f, lx = lean * 5.0f * u;                  /* u: a fortieth of the height */
    float hipy = y - 5.0f * u, shy = y - 20.0f * u, headx = x + lx, heady = y - 23.0f * u;
    /* the boots */
    blob(x - 3.5f * u + stride * 4.0f * u, y - 1.2f * u - fm_maxf(0.0f, stride) * 1.5f * u, 3.2f * u, 1.8f * u, INK, id);
    blob(x + 3.5f * u - stride * 4.0f * u, y - 1.2f * u - fm_maxf(0.0f, -stride) * 1.5f * u, 3.2f * u, 1.8f * u, INK, id + 1);
    /* the arm behind */
    float ax = headx + 6.0f * u, ay = shy + 2.0f * u, hx = ax + (5.0f + 3.0f * up) * u, hy = ay + (7.0f - 15.0f * up) * u;
    cap(ax, ay, hx, hy, 2.0f * u + 1.0f, INK);
    cap(ax, ay, hx, hy, 2.0f * u, g->coat);
    blob(hx, hy, 2.2f * u, 2.2f * u, mitt, id + 2);
    /* the coat */
    float coat[8] = { headx - 5.5f * u, shy, headx + 5.5f * u, shy, x + 8.5f * u, hipy + 3.0f * u, x - 8.5f * u, hipy + 3.0f * u };
    poly(coat, 4, g->coat);
    outline(coat, 4, id + 4);
    cap(x - 8.0f * u, hipy + 1.5f * u, x + 8.0f * u, hipy + 1.5f * u, 1.0f * u, mix(g->coat, RGB(0xffffffu), 6));   /* its hem */
    /* the scarf, then the beard over it, the face under the hat, the nose */
    cap(headx - 5.5f * u, shy + 1.0f * u, headx + 5.5f * u, shy + 1.0f * u, 1.8f * u + 0.8f, INK);
    cap(headx - 5.5f * u, shy + 1.0f * u, headx + 5.5f * u, shy + 1.0f * u, 1.8f * u, g->scarf);
    cap(headx + 5.0f * u, shy + 1.5f * u, headx + 8.5f * u - lean * 5.0f * u, shy + 9.0f * u, 1.5f * u + 0.8f, INK);
    cap(headx + 5.0f * u, shy + 1.5f * u, headx + 8.5f * u - lean * 5.0f * u, shy + 9.0f * u, 1.5f * u, g->scarf);
    float bd[6] = { headx - 6.0f * u, heady + 0.5f * u, headx + 6.0f * u, heady + 0.5f * u, headx + lean * 2.5f * u, heady + 15.0f * u };
    poly(bd, 3, beard);
    outline(bd, 3, id + 10);
    ell(headx, heady, 5.2f * u, 3.6f * u, skin);
    blob(headx + lean * 1.5f * u, heady + 2.2f * u, 2.3f * u, 2.0f * u, RGB(0xe88870u), id + 15);
    /* the arm in front */
    ax = headx - 6.0f * u; hx = ax - (5.0f + 3.0f * up) * u; hy = ay + (7.0f - 15.0f * up) * u;
    cap(ax, ay, hx, hy, 2.0f * u + 1.0f, INK);
    cap(ax, ay, hx, hy, 2.0f * u, g->coat);
    blob(hx, hy, 2.2f * u, 2.2f * u, mitt, id + 3);
    /* the hat: down over the eyes, its point never quite straight */
    float tipx = headx + lx * 1.4f + 2.0f * u * (hf(id + 20) - 0.5f) + (BOIL & 1u ? 0.6f : 0.0f), tipy = y - s;
    float hat[6] = { headx - 6.5f * u, heady - 0.5f * u, headx + 6.5f * u, heady - 0.5f * u, tipx, tipy };
    poly(hat, 3, g->hat);
    outline(hat, 3, id + 21);
    cap(headx - 6.0f * u, heady - 0.5f * u, headx + 6.0f * u, heady - 0.5f * u, 1.2f * u, mix(g->hat, RGB(0xffffffu), 5));   /* its brim */
}

static void pine(float x, float y, float h, uint32_t id, uint16_t green)
{
    for (int k = 0; k < 3; k++) {
        float top = y - h + (float)k * h * 0.22f, bot = y - h * 0.62f + (float)k * h * 0.3f, hw = h * (0.16f + 0.08f * (float)k);
        float tri[6] = { x - hw, bot, x + hw, bot, x + (hf(id + (uint32_t)k) - 0.5f) * 2.0f, top };
        poly(tri, 3, green);
        outline(tri, 3, id + 8u * (uint32_t)k);
        float cap3[6] = { x - hw * 0.26f, top + (bot - top) * 0.3f, x + hw * 0.26f, top + (bot - top) * 0.3f, tri[4], top + 1.5f };
        poly(cap3, 3, RGB(0xf2f2f8u));                          /* snow on each tier */
    }
    cap(x, y - h * 0.05f, x, y, 1.6f, INK);
}

/* the string of bulbs along the top of every shot: the slices, and the one that is playing lit */
static void bulbs(const LfView *v)
{
    static const uint32_t COL[5] = { 0xe84040u, 0xf0c838u, 0x48b868u, 0x4890e0u, 0xe870b0u };
    int n = v->slots > 0 ? v->slots : 16;
    float px = -6.0f, py = 9.0f;
    if (Y0 > 44) return;
    for (int i = 0; i <= 24; i++) {                             /* the wire, hanging */
        float x = -6.0f + 252.0f * (float)i / 24.0f, q = (x - 120.0f) / 126.0f, y = 9.0f + 13.0f * (1.0f - q * q);
        if (i) cap(px, py, x, y, 0.7f, INK);
        px = x; py = y;
    }
    for (int i = 0; i < n; i++) {
        float x = 120.0f + ((float)i - (float)(n - 1) * 0.5f) * (222.0f / (float)(n - 1)), q = (x - 120.0f) / 126.0f;
        float y = 9.0f + 13.0f * (1.0f - q * q) + 4.5f;
        uint16_t c = RGB(COL[i % 5]);
        if (i == v->slot) {
            dither(x, y, 9.0f, mix(c, RGB(0xffffffu), 8));
            blob(x, y, 3.4f, 4.2f, mix(c, RGB(0xffffffu), 9), 400u + (uint32_t)i);
        } else
            blob(x, y, 2.3f, 3.0f, mix(c, INK, 6), 400u + (uint32_t)i);
    }
}

/* snow, in three sizes, always falling: the near flakes big and quick, the far ones small and slow */
static void snow(const LfView *v, uint32_t seed, uint16_t c)
{
    int n = 26 + (int)(90.0f * v->dust);
    for (int i = 0; i < n; i++) {
        uint32_t h = hash(seed + (uint32_t)i * 7919u);
        int size = i % 6 == 0 ? 2 : i % 3 == 0 ? 1 : 0;
        float speed = size == 2 ? 46.0f : size == 1 ? 30.0f : 19.0f, r = size == 2 ? 2.9f : size == 1 ? 1.8f : 1.0f;
        float y = (float)(h & 1023u) * 0.26f + v->t * speed * (0.8f + 0.4f * (float)(h >> 10 & 255u) / 255.0f);
        y -= 266.0f * fm_floorf(y / 266.0f);
        y -= 12.0f;
        if (y + r < (float)Y0 || y - r > (float)Y1) continue;
        float x = (float)(h >> 18 & 255u) * (252.0f / 255.0f) - 6.0f + (5.0f + 3.0f * (float)size) * sn(v->t * (0.11f + 0.05f * (float)(h >> 26 & 7u)) + (float)(h & 63u) / 64.0f);
        ell(x, y, r, r, c);
    }
}

/* ---- the shots ---- */
/* The little tree: night. Bare at first; it gains a bauble as each part of the tune comes round, and its star last. */
static void shot_tree(const LfView *v)
{
    static const float BR[8][5] = {         /* the branches: where on the trunk (0 foot .. 1 top), side, length, droop, - */
        { 0.30f, -1, 22, 7, 0 }, { 0.36f, 1, 24, 8, 0 }, { 0.50f, -1, 17, 6, 0 }, { 0.56f, 1, 18, 5, 0 },
        { 0.70f, -1, 12, 4, 0 }, { 0.74f, 1, 12, 5, 0 }, { 0.86f, -1, 7, 2, 0 }, { 0.88f, 1, 7, 3, 0 } };
    ground(0, 182, RGB(0x241848u), RGB(0xc85078u), 8, 11u);     /* (down to where the near hill begins at the right-hand edge) */
    for (int i = 0; i < 26; i++) {                              /* stars, two of every three out at a time */
        uint32_t h = hash(77u + (uint32_t)i);
        float x = (float)(h & 255u) * 0.94f, y = 30.0f + (float)(h >> 8 & 127u) * 0.75f;
        if ((h >> 16 & 3u) == ((uint32_t)(v->t * 1.5f) + (uint32_t)i) % 3u) continue;
        ell(x, y, 1.0f, 1.0f, RGB(0xfff0c8u));
        if (h >> 20 & 1u) { span((int)y, (int)x - 2, (int)x + 3, RGB(0xfff0c8u)); cap(x, y - 2.0f, x, y + 2.0f, 0.5f, RGB(0xfff0c8u)); }
    }
    ell(60.0f, 232.0f, 190.0f, 92.0f, INK);                     /* the far hill, the near one */
    ell(60.0f, 234.0f, 189.0f, 92.0f, RGB(0xb8a8d8u));
    ell(170.0f, 268.0f, 210.0f, 96.0f, INK);
    ell(170.0f, 270.0f, 209.0f, 96.0f, RGB(0xe8e0f4u));
    if (Y1 > 196) ground(196, 240, RGB(0xe8e0f4u), RGB(0xc8bce4u), 4, 23u);
    /* the tree: a thin trunk, never quite upright, and its few branches */
    float fx = 132.0f, fy = 186.0f, tx = 128.0f + 1.5f * sn(v->t * 0.13f), ty = 96.0f;
    dither(fx + 2.0f, fy + 2.0f, 15.0f, RGB(0xb8a8d8u));        /* its shadow on the snow */
    cap(fx, fy, tx, ty, 2.2f, INK);
    cap(fx, fy, tx, ty, 1.0f, RGB(0x6c4830u));
    int hung = 0;
    for (int i = 0; i < 8; i++) {
        float k = BR[i][0], bx = fx + (tx - fx) * k, by = fy + (ty - fy) * k;
        float ex = bx + BR[i][1] * BR[i][2], ey = by - BR[i][2] * 0.25f + BR[i][3] + 1.2f * sn(v->t * 0.17f + (float)i * 0.3f);
        float mx = (bx + ex) * 0.5f, my = (by + ey) * 0.5f - 3.0f;
        ink(bx, by, mx, my, 50u + (uint32_t)i);
        ink(mx, my, ex, ey, 60u + (uint32_t)i);
        for (int q = 0; q < 3; q++) {                           /* a few needles */
            float nx = bx + (ex - bx) * (0.4f + 0.25f * (float)q), ny = by + (ey - by) * (0.4f + 0.25f * (float)q) - 2.0f;
            cap(nx, ny, nx + BR[i][1] * 2.5f, ny + 4.0f, 0.8f, RGB(0x2c7c5cu));
        }
        if (i < 2 + 2 * v->section && i < 7) {                  /* a bauble for each part of the tune that has come round */
            static const uint32_t BC[4] = { 0xe84040u, 0xf0c838u, 0x4890e0u, 0xe870b0u };
            blob(ex, ey + 4.0f, 2.8f, 2.8f, RGB(BC[i % 4]), 70u + (uint32_t)i);
            hung++;
        }
    }
    if (v->section >= 2) {                                      /* and its star */
        dither(tx, ty - 4.0f, 10.0f, RGB(0xfff0a0u));
        cap(tx - 4.5f, ty - 4.0f, tx + 4.5f, ty - 4.0f, 1.3f, RGB(0xffe060u));
        cap(tx, ty - 9.0f, tx, ty + 0.5f, 1.3f, RGB(0xffe060u));
        ell(tx, ty - 4.0f, 2.6f, 2.6f, RGB(0xfff8d0u));
    }
    /* the band, come to look: each sways to the beat in its own time */
    float b = v->beat;
    gnome(74.0f, 196.0f, 44.0f, 0, 0.5f * sn(b * 0.5f), 0.15f + 0.1f * sn(b * 0.5f), 0.0f);
    gnome(180.0f, 201.0f, 48.0f, 1, 0.5f * sn(b * 0.5f + 0.5f), 0.1f, 0.0f);
    gnome(206.0f, 214.0f, 38.0f, 2, 0.35f * sn(b * 0.25f), v->kick > 0.5f ? 0.8f : 0.1f, 0.0f);
    (void)hung;
    snow(v, 5u, RGB(0xf8f4ffu));
}

/* The pond: a grey-blue day, seen from up the bank. The skaters go round and round: the pond is the record. */
static void shot_pond(const LfView *v)
{
    ground(0, 70, RGB(0x8ca4bcu), RGB(0xc4d4e0u), 5, 31u);
    for (int i = 0; i < 7; i++) {                               /* the trees on the far bank */
        uint32_t h = hash(300u + (uint32_t)i);
        pine(14.0f + (float)i * 36.0f + (float)(h & 7u), 92.0f + (float)(h >> 3 & 7u), 46.0f + (float)(h >> 6 & 15u), 500u + (uint32_t)i * 40u,
             i & 1 ? RGB(0x2c5c5cu) : RGB(0x244c58u));
    }
    if (Y1 > 70) ground(70, 240, RGB(0xdce6f0u), RGB(0xf2f4f8u), 4, 37u);
    ell(120.0f, 162.0f, 108.0f, 54.0f, INK);                    /* the ice, and the grooves the skates have cut */
    ell(120.0f, 163.0f, 106.5f, 52.5f, RGB(0xa4c4dcu));
    ell(120.0f, 163.0f, 88.0f, 42.0f, RGB(0x88acc8u));
    ell(120.0f, 163.0f, 86.5f, 40.8f, RGB(0xa4c4dcu));
    ell(120.0f, 163.0f, 64.0f, 30.0f, RGB(0x88acc8u));
    ell(120.0f, 163.0f, 62.5f, 28.8f, RGB(0xb0cce0u));
    blob(120.0f, 160.0f, 20.0f, 8.0f, RGB(0xf2f4f8u), 600u);    /* an island in the middle, and its lamp: the spindle */
    cap(120.0f, 158.0f, 120.0f, 132.0f, 1.6f, INK);
    dither(120.0f, 129.0f, 9.0f, RGB(0xfff0a0u));
    blob(120.0f, 129.0f, 3.2f, 3.6f, RGB(0xffe890u), 601u);
    /* five skaters, the far ones drawn first */
    int order[5] = { 0, 1, 2, 3, 4 };
    float a[5], ys[5];
    for (int i = 0; i < 5; i++) { a[i] = v->beat * (1.0f / 16.0f) + (float)i * 0.2f + 0.03f * sn(v->beat * 0.25f + (float)i * 0.37f); ys[i] = sn(a[i]); }
    for (int i = 1; i < 5; i++) for (int j = i; j > 0 && ys[order[j]] < ys[order[j - 1]]; j--) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
    for (int k = 0; k < 5; k++) {
        int i = order[k];
        float x = 120.0f + 80.0f * cs(a[i]), y = 166.0f + 37.0f * ys[i], s = 34.0f + 8.0f * ys[i];
        float push = sn(v->beat * 0.5f + (float)i * 0.31f);
        dither(x + 2.0f, y + 1.0f, 7.0f, RGB(0x88acc8u));
        gnome(x, y, s, i, -0.9f * ys[i] * 0.0f - 0.8f * sn(a[i] + 0.25f), 0.25f + 0.2f * push, 0.7f * push);
    }
    snow(v, 9u, RGB(0xffffffu));
}

/* ---- the television: the picture bends, tears, hums and is scanned in lines ---- */
static void television(const LfView *v, int y)
{
    uint16_t *p = PX + (y - Y0) * W, row[W];
    float w = 0.25f + v->wobble * 2.2f;
    float bend = w * (1.6f * sn((float)y * 0.006f + v->t * 0.31f) + 0.7f * sn((float)y * 0.031f - v->t * 0.83f));
    float tear = v->t * 31.0f - 290.0f * fm_floorf(v->t * 31.0f / 290.0f) - 25.0f;          /* a band that rolls down the picture */
    int in_tear = (float)y > tear && (float)y < tear + 9.0f + 10.0f * v->wobble;
    if (in_tear) bend += (1.0f + 6.0f * v->wobble) * (hf((uint32_t)y * 31u + (uint32_t)(v->t * 30.0f)) - 0.3f);
    int dx = (int)fm_floorf(bend + 0.5f), dip = (int)(v->kick * 2.0f);
    for (int x = 0; x < W; x++) { int sx = x - dx; row[x] = sx < 0 || sx >= W ? 0 : p[sx]; }
    /* the tube's corners, and its dark edges */
    float cy = (float)(y < 26 ? 26 - y : y > H - 27 ? y - (H - 27) : 0), inset = 0.0f;
    if (cy > 0.0f) inset = 26.0f - fm_sqrtf(fm_maxf(0.0f, 26.0f * 26.0f - cy * cy));
    uint32_t noise = hash((uint32_t)y * 2246822519u + (uint32_t)(v->t * 24.0f) * 3266489917u);
    int flecks = (int)(v->dust * 5.0f + 0.6f);
    for (int x = 0; x < W; x++) {
        uint16_t c = row[x];
        if (x > 0 && (y & 1)) c = (uint16_t)((c & 0x07ffu) | (row[x - 1] & 0xf800u));                 /* the red, a little late */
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
        for (int q = 0; q < n && x + q < W; q++) if (p[x + q]) p[x + q] = mix(p[x + q], RGB(0xffffffu), 10);
    }
}

void lf_scene_rows(const LfView *v, uint16_t *px, int y0, int n)
{
    PX = px; Y0 = y0; Y1 = y0 + n;
    BOIL = (uint32_t)(v->t * 5.0f);
    if (v->shot == LF_SHOT_POND) shot_pond(v); else shot_tree(v);
    bulbs(v);
    for (int y = Y0; y < Y1; y++) television(v, y);
}
