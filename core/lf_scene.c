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
static float INKW = 1.0f;                 /* the pen's width: wider for a figure drawn close up */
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
static void spanc(int y, int xa, int xb, int lo, int hi, uint16_t c)     /* a span kept inside lo .. hi-1 */
{
    if (xa < lo) xa = lo;
    if (xb > hi) xb = hi;
    if (xa < xb) span(y, xa, xb, c);
}
static void rect(float x0, float y0, float x1, float y1, uint16_t c)
{
    int ya = (int)fm_floorf(y0 + 0.5f), yb = (int)fm_floorf(y1 + 0.5f);
    if (ya < Y0) ya = Y0;
    if (yb > Y1) yb = Y1;
    for (int y = ya; y < yb; y++) span(y, (int)fm_floorf(x0 + 0.5f), (int)fm_floorf(x1 + 0.5f), c);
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
static float ink_r(uint32_t id) { return (0.75f + 0.6f * hf(id * 2654435761u + BOIL * 97u)) * INKW; }   /* the pen: never one width */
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
    cap(ax, ay, hx, hy, 2.0f * u + INKW, INK);
    cap(ax, ay, hx, hy, 2.0f * u, g->coat);
    blob(hx, hy, 2.2f * u, 2.2f * u, mitt, id + 2);
    /* the coat */
    float coat[8] = { headx - 5.5f * u, shy, headx + 5.5f * u, shy, x + 8.5f * u, hipy + 3.0f * u, x - 8.5f * u, hipy + 3.0f * u };
    poly(coat, 4, g->coat);
    outline(coat, 4, id + 4);
    cap(x - 8.0f * u, hipy + 1.5f * u, x + 8.0f * u, hipy + 1.5f * u, 1.0f * u, mix(g->coat, RGB(0xffffffu), 6));   /* its hem */
    /* the scarf, then the beard over it, the face under the hat, the nose */
    cap(headx - 5.5f * u, shy + 1.0f * u, headx + 5.5f * u, shy + 1.0f * u, 1.8f * u + 0.8f * INKW, INK);
    cap(headx - 5.5f * u, shy + 1.0f * u, headx + 5.5f * u, shy + 1.0f * u, 1.8f * u, g->scarf);
    cap(headx + 5.0f * u, shy + 1.5f * u, headx + 8.5f * u - lean * 5.0f * u, shy + 9.0f * u, 1.5f * u + 0.8f * INKW, INK);
    cap(headx + 5.0f * u, shy + 1.5f * u, headx + 8.5f * u - lean * 5.0f * u, shy + 9.0f * u, 1.5f * u, g->scarf);
    float bd[6] = { headx - 6.0f * u, heady + 0.5f * u, headx + 6.0f * u, heady + 0.5f * u, headx + lean * 2.5f * u, heady + 15.0f * u };
    poly(bd, 3, beard);
    outline(bd, 3, id + 10);
    ell(headx, heady, 5.2f * u, 3.6f * u, skin);
    blob(headx + lean * 1.5f * u, heady + 2.2f * u, 2.3f * u, 2.0f * u, RGB(0xe88870u), id + 15);
    /* the arm in front */
    ax = headx - 6.0f * u; hx = ax - (5.0f + 3.0f * up) * u; hy = ay + (7.0f - 15.0f * up) * u;
    cap(ax, ay, hx, hy, 2.0f * u + INKW, INK);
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
        } else if (v->held >> i & 1u)
            blob(x, y, 2.9f, 3.7f, mix(c, RGB(0xffffffu), 4), 400u + (uint32_t)i);                  /* held: lit, and waiting its turn */
        else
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
    if (v->out & 2) gnome(180.0f, 201.0f, 34.0f, 1, 0.0f, 0.0f, 0.0f);                 /* the bass, sitting it out */
    else gnome(180.0f, 201.0f, 48.0f, 1, 0.5f * sn(b * 0.5f + 0.5f), 0.1f, 0.0f);
    if (v->out & 1) gnome(206.0f, 214.0f, 27.0f, 2, 0.0f, 0.0f, 0.0f);                 /* the drums */
    else gnome(206.0f, 214.0f, 38.0f, 2, 0.35f * sn(b * 0.25f), v->kick > 0.5f ? 0.8f : 0.1f, 0.0f);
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
        if ((i == 3 && (v->out & 1)) || (i == 4 && (v->out & 2))) continue;                /* (off the ice: below) */
        float x = 120.0f + 80.0f * cs(a[i]), y = 166.0f + 37.0f * ys[i], s = 34.0f + 8.0f * ys[i];
        float push = sn(v->beat * 0.5f + (float)i * 0.31f);
        dither(x + 2.0f, y + 1.0f, 7.0f, RGB(0x88acc8u));
        gnome(x, y, s, i, -0.9f * ys[i] * 0.0f - 0.8f * sn(a[i] + 0.25f), 0.25f + 0.2f * push, 0.7f * push);
    }
    if (v->out & 1) gnome(26.0f, 234.0f, 40.0f, 3, 0.0f, 0.0f, 0.0f);                  /* the drums and the bass, watching from the bank */
    if (v->out & 2) gnome(214.0f, 236.0f, 42.0f, 4, 0.0f, 0.0f, 0.0f);
    snow(v, 9u, RGB(0xffffffu));
}

/* ---- the tree lot: night; trees for sale in colours no tree is, each with its pattern; the hut and its sign ---- */
static void lot_tree(float x, float y, float h, float hw, uint16_t c, uint16_t pc, int kind, uint32_t id)
{
    float top = y - h, bot = y - h * 0.13f;
    int ya = (int)top, yb = (int)bot;
    cap(x, bot, x, y, 1.8f, INK);                               /* its trunk, and the stand it is nailed to */
    cap(x - hw * 0.4f, y, x + hw * 0.4f, y, 1.3f, INK);
    for (int yy = ya < Y0 ? Y0 : ya; yy < yb && yy < Y1; yy++) {
        int r = yy - ya;
        float wd = hw * ((float)r + 0.5f) / (bot - top);
        int xa = (int)fm_floorf(x - wd + 0.5f), xb = (int)fm_floorf(x + wd + 0.5f), x0 = (int)x - 66;
        span(yy, xa, xb, c);
        if (kind == 0) { if (r % 9 >= 6) span(yy, xa, xb, pc); }                                           /* stripes */
        else if (kind == 1) { if (r % 10 < 4) for (int q = x0 + (r / 10 & 1) * 5; q < xb; q += 10) spanc(yy, q, q + 4, xa, xb, pc); }   /* dots */
        else if (kind == 2) { int z = r % 12; z = z < 6 ? z : 12 - z; for (int q = x0 + z; q < xb; q += 8) spanc(yy, q, q + 2, xa, xb, pc); }   /* zigzags */
        else { for (int q = x0 + (r / 6 & 1) * 6; q < xb; q += 12) spanc(yy, q, q + 6, xa, xb, pc); }      /* checks */
    }
    float tri[6] = { x - hw, bot, x + hw, bot, x + (hf(id) - 0.5f) * 2.0f, top };
    outline(tri, 3, id);
}
/* words by hand: strokes on a grid 6 wide and 10 high, a letter ended by 255 */
static void lettered(const uint8_t *st, float x, float y, float u, uint32_t id)
{
    for (int n = 0; *st != 254; n++) {
        float jy = (hf(id + (uint32_t)n) - 0.5f) * 2.0f;
        for (; *st != 255; st += 4)
            cap(x + (float)st[0] * u, y + jy + (float)st[1] * u, x + (float)st[2] * u, y + jy + (float)st[3] * u, 0.9f, INK);
        st++;
        x += 8.6f * u;
    }
}
static void star5(float x, float y, uint16_t c)
{
    cap(x - 3.5f, y, x + 3.5f, y, 1.0f, c);
    cap(x, y - 3.5f, x, y + 3.5f, 1.0f, c);
    ell(x, y, 2.0f, 2.0f, RGB(0xfff8d0u));
}
static void shot_lot(const LfView *v)
{
    static const uint32_t TC[6][2] = { { 0xe870a0u, 0xf8f0f0u }, { 0x38b0a8u, 0xf0d040u }, { 0xf0c838u, 0xd84848u },
                                       { 0x5888e0u, 0xf4f0ffu }, { 0xf4f0f8u, 0xe84870u }, { 0x9868c8u, 0x70d8c8u } };
    static const uint8_t TREES[] = { 0,0,6,0, 3,0,3,10, 255,  0,0,0,10, 0,0,5,0, 5,0,5,5, 5,5,0,5, 2,5,6,10, 255,
                                     0,0,0,10, 0,0,6,0, 0,5,4,5, 0,10,6,10, 255,  0,0,0,10, 0,0,6,0, 0,5,4,5, 0,10,6,10, 255,
                                     6,0,1,0, 1,0,0,4, 0,4,6,6, 6,6,5,10, 5,10,0,10, 255, 254 };
    float b = v->beat;
    ground(0, 128, RGB(0x10183cu), RGB(0x3c3470u), 6, 61u);
    for (int i = 0; i < 18; i++) {
        uint32_t h = hash(170u + (uint32_t)i);
        if ((h >> 16 & 3u) == ((uint32_t)(v->t * 1.5f) + (uint32_t)i) % 3u) continue;
        ell((float)(h & 255u) * 0.94f, 34.0f + (float)(h >> 8 & 63u), 1.0f, 1.0f, RGB(0xfff0c8u));
    }
    if (Y1 > 128) ground(128, 240, RGB(0x8c88c0u), RGB(0xc8c4ecu), 5, 63u);
    /* the hut, its window lit, and the board over it */
    rect(170.5f, 97.5f, 229.5f, 137.0f, INK);
    rect(172.0f, 99.0f, 228.0f, 137.0f, RGB(0x744848u));
    { float roof[8] = { 164.0f, 100.0f, 236.0f, 100.0f, 228.0f, 88.0f, 172.0f, 88.0f };
      poly(roof, 4, RGB(0x402c44u)); outline(roof, 4, 800u);
      cap(172.0f, 87.0f, 228.0f, 87.0f, 2.4f, RGB(0xf2f2f8u)); }
    dither(190.0f, 116.0f, 15.0f, RGB(0xe8b060u));
    rect(180.5f, 107.5f, 199.5f, 125.5f, INK);
    rect(182.0f, 109.0f, 198.0f, 124.0f, RGB(0xffd868u));
    cap(190.0f, 109.0f, 190.0f, 124.0f, 0.6f, INK);
    rect(207.5f, 110.5f, 221.5f, 137.0f, INK);
    rect(209.0f, 112.0f, 220.0f, 137.0f, RGB(0x4c3040u));
    cap(168.0f, 84.0f, 168.0f, 62.0f, 1.3f, INK);
    cap(232.0f, 84.0f, 232.0f, 62.0f, 1.3f, INK);
    { float board[8] = { 162.0f, 56.0f, 238.0f, 58.0f, 237.0f, 77.0f, 163.0f, 76.0f };
      poly(board, 4, RGB(0xf0e4c8u)); outline(board, 4, 810u); }
    lettered(TREES, 170.0f, 60.5f, 1.45f, 820u);
    /* the fence along the back, and the back row */
    cap(-4.0f, 131.0f, 160.0f, 131.0f, 1.0f, INK);
    for (int i = 0; i < 8; i++) cap(6.0f + 22.0f * (float)i, 124.0f, 6.0f + 22.0f * (float)i, 138.0f, 1.3f, INK);
    for (int i = 0; i < 5; i++) {
        uint32_t h = hash(840u + (uint32_t)i);
        float x = 16.0f + 34.0f * (float)i + (float)(h & 3u), y = 156.0f + (float)(h >> 2 & 3u), ht = 46.0f + (float)(h >> 4 & 7u);
        lot_tree(x, y, ht, 13.0f, RGB(TC[(i * 2 + 1) % 6][0]), RGB(TC[(i * 2 + 1) % 6][1]), (i + 1) % 4, 850u + (uint32_t)i * 8u);
        if (i + 4 < 2 * v->section) star5(x, y - ht - 2.0f, RGB(0xffe060u));
    }
    /* someone come to choose, by the hut; someone walking the row, in step */
    if (v->out & 1) gnome(184.0f, 178.0f, 28.0f, 0, 0.0f, 0.0f, 0.0f);
    else gnome(184.0f, 178.0f, 40.0f, 0, 0.3f * sn(b * 0.25f), v->kick > 0.5f ? 0.75f : 0.2f, 0.0f);
    { float wx = b * 7.0f; wx -= 300.0f * fm_floorf(wx / 300.0f);
      if (v->out & 2) gnome(60.0f, 184.0f, 27.0f, 3, 0.0f, 0.0f, 0.0f);
      else gnome(wx - 30.0f, 184.0f, 38.0f, 3, 0.15f * sn(b * 0.5f), 0.1f, 0.8f * sn(b * 0.5f)); }
    /* the front row: a gold star on each as the track goes on */
    for (int i = 0; i < 4; i++) {
        uint32_t h = hash(880u + (uint32_t)i);
        float x = 28.0f + 62.0f * (float)i + (float)(h & 3u), y = 226.0f + (float)(h >> 2 & 3u), ht = 72.0f + (float)(h >> 4 & 15u);
        lot_tree(x, y, ht, 22.0f, RGB(TC[(i * 2) % 6][0]), RGB(TC[(i * 2) % 6][1]), i % 4, 890u + (uint32_t)i * 8u);
        if (i < 2 * v->section) star5(x, y - ht - 2.0f, RGB(0xffe060u));
    }
    gnome(122.0f, 236.0f - 3.0f * fm_fabsf(sn(b * 0.5f)), 30.0f, 4, 0.2f * sn(b * 0.5f), 0.5f + 0.4f * sn(b * 0.5f), 0.0f);   /* a small one, hopping */
    snow(v, 13u, RGB(0xf8f4ffu));
}

/* ---- the walk: dusk; carol singers walk the street at the tempo, the houses going by, their windows lighting up ---- */
static void house(float x, float y, float w, float h, uint16_t wall, uint32_t lit, uint32_t id)
{
    float rh = w * 0.4f;
    if (x > 252.0f || x + w < -12.0f) return;
    rect(x + w * 0.68f - 1.5f, y - h - rh * 0.95f - 1.5f, x + w * 0.84f + 1.5f, y - h, INK);        /* the chimney */
    rect(x + w * 0.68f, y - h - rh * 0.95f, x + w * 0.84f, y - h, RGB(0x8c4c4cu));
    cap(x + w * 0.68f, y - h - rh * 0.95f - 1.0f, x + w * 0.84f, y - h - rh * 0.95f - 1.0f, 1.8f, RGB(0xf2f2f8u));
    rect(x - 1.5f, y - h - 1.5f, x + w + 1.5f, y, INK);
    rect(x, y - h, x + w, y, wall);
    { float roof[6] = { x - 6.0f, y - h, x + w + 6.0f, y - h, x + w * 0.5f, y - h - rh };
      poly(roof, 3, RGB(0x4c3450u)); outline(roof, 3, id);
      cap(x + w * 0.5f, y - h - rh + 1.0f, x - 4.0f, y - h - 1.5f, 2.2f, RGB(0xf2f2f8u));          /* snow down both slopes */
      cap(x + w * 0.5f, y - h - rh + 1.0f, x + w + 4.0f, y - h - 1.5f, 2.2f, RGB(0xf2f2f8u)); }
    rect(x + w * 0.42f - 1.5f, y - 18.5f, x + w * 0.6f + 1.5f, y, INK);                               /* the door */
    rect(x + w * 0.42f, y - 17.0f, x + w * 0.6f, y, RGB(0x3c2838u));
    for (int k = 0; k < 2; k++) {
        float wx = x + w * (k ? 0.7f : 0.1f), wy = y - h * 0.78f, ww = w * 0.2f, wh = h * 0.36f;
        int on = (int)(lit >> k & 1u);
        if (on) dither(wx + ww * 0.5f, wy + wh * 0.5f, ww * 0.9f, RGB(0xe8b060u));
        rect(wx - 1.5f, wy - 1.5f, wx + ww + 1.5f, wy + wh + 1.5f, INK);
        rect(wx, wy, wx + ww, wy + wh, on ? RGB(0xffd868u) : RGB(0x283050u));
        cap(wx + ww * 0.5f, wy, wx + ww * 0.5f, wy + wh, 0.6f, INK);
        cap(wx, wy + wh * 0.5f, wx + ww, wy + wh * 0.5f, 0.6f, INK);
    }
}
static void shot_walk(const LfView *v)
{
    static const uint32_t WC[4] = { 0xb86c6cu, 0x6c88b0u, 0xc8a868u, 0x7c9c84u };
    float b = v->beat, s = b * 5.0f, k0 = fm_floorf(s / 120.0f), off = s - 120.0f * k0;
    ground(0, 150, RGB(0x1c2450u), RGB(0x6c5c98u), 6, 51u);
    for (int i = 0; i < 14; i++) {
        uint32_t h = hash(210u + (uint32_t)i);
        if ((h >> 16 & 3u) == ((uint32_t)(v->t * 1.5f) + (uint32_t)i) % 3u) continue;
        ell((float)(h & 255u) * 0.94f, 32.0f + (float)(h >> 8 & 63u), 1.0f, 1.0f, RGB(0xfff0c8u));
    }
    dither(192.0f, 52.0f, 21.0f, RGB(0xa8a8d8u));
    blob(192.0f, 52.0f, 11.0f, 11.0f, RGB(0xf4f0d8u), 930u);
    ell(110.0f, 215.0f, 230.0f, 84.0f, RGB(0x8c88c0u));        /* the hill behind the street */
    if (Y1 > 150) ground(150, 240, RGB(0xa8a8d8u), RGB(0xdcd8f0u), 4, 53u);
    for (int k = 0; k < 4; k++) {
        uint32_t idx = (uint32_t)((int)k0 + k) & 1023u, h = hash(940u + idx);
        uint32_t lit = ((h & 3u) < 1u + (uint32_t)v->section ? 1u : 0u) | ((h >> 2 & 3u) < (uint32_t)v->section ? 2u : 0u);
        house((float)k * 120.0f - off - 34.0f, 160.0f, 76.0f, 42.0f + (float)(h >> 4 & 7u), RGB(WC[idx % 4u]), lit, 950u + (idx % 8u) * 16u);
    }
    if (Y1 > 194) ground(194, 216, RGB(0x9090c4u), RGB(0x9c9cccu), 2, 55u);   /* the road, trodden */
    /* the singers, in step; the first carries the lantern */
    cap(70.0f, 196.0f, 64.0f + 2.0f * sn(b * 0.5f), 150.0f, 1.3f, INK);
    dither(64.0f + 2.0f * sn(b * 0.5f), 146.0f, 12.0f, RGB(0xffe080u));
    blob(64.0f + 2.0f * sn(b * 0.5f), 146.0f, 3.6f, 4.4f, RGB(0xffe890u), 990u);
    for (int i = 0; i < 3; i++) {
        float x = 84.0f + 37.0f * (float)i, y = 211.0f + (i == 1 ? 3.0f : 0.0f);
        if ((i == 2 && (v->out & 1)) || (i == 1 && (v->out & 2))) gnome(x, y, 31.0f, i, 0.0f, 0.0f, 0.0f);
        else gnome(x, y, 44.0f - 3.0f * (float)i, i, 0.2f * sn(b * 0.5f + (float)i * 0.33f), i == 0 ? 0.55f : 0.15f, 0.8f * sn(b * 0.5f + (float)i * 0.5f));
    }
    /* the fence in front, going by faster */
    { float s2 = b * 9.0f, o2 = s2 - 40.0f * fm_floorf(s2 / 40.0f);
      cap(-6.0f, 231.0f, 246.0f, 231.0f, 1.2f, INK);
      for (int k = 0; k < 8; k++) {
          float x = (float)k * 40.0f - o2;
          cap(x, 224.0f, x, 241.0f, 2.2f, INK);
          ell(x, 222.5f, 3.2f, 1.8f, RGB(0xf2f2f8u));
      } }
    snow(v, 17u, RGB(0xf8f4ffu));
}

/* ---- catching snowflakes: a grey-blue day, one of them close up, face to the sky; a flake lands in a mitten every
        other beat, one hand and then the other ---- */
static void flake6(float x, float y, float r, float w, uint16_t c)
{
    cap(x - r, y, x + r, y, w, c);
    cap(x - r * 0.5f, y - r * 0.87f, x + r * 0.5f, y + r * 0.87f, w, c);
    cap(x + r * 0.5f, y - r * 0.87f, x - r * 0.5f, y + r * 0.87f, w, c);
}
static void shot_flakes(const LfView *v)
{
    float b = v->beat, half = b * 0.5f, p = half - fm_floorf(half);
    int side = (int)fm_floorf(half) & 1;
    float lean = 0.1f * sn(b * 0.125f), hx = 120.0f + lean * 25.0f, reach = p > 0.6f ? (p - 0.6f) * 2.5f : 0.0f;
    ground(0, 150, RGB(0x7c98b4u), RGB(0xc8d8e4u), 6, 71u);
    if (Y1 > 150) ground(150, 240, RGB(0xe4ecf4u), RGB(0xf4f6fau), 3, 73u);
    ell(36.0f, 202.0f, 150.0f, 72.0f, INK);                     /* a hill, and two more of them on the next one, small */
    ell(36.0f, 203.5f, 149.0f, 72.0f, RGB(0xe4ecf4u));
    pine(20.0f, 140.0f, 42.0f, 1100u, RGB(0x2c5c5cu));
    pine(50.0f, 138.0f, 30.0f, 1140u, RGB(0x244c58u));
    ell(214.0f, 216.0f, 124.0f, 72.0f, INK);
    ell(214.0f, 217.5f, 123.0f, 72.0f, RGB(0xdce6f0u));
    gnome(186.0f, 153.0f, 25.0f, 3, 0.25f * sn(b * 0.25f), 0.9f, 0.0f);
    gnome(212.0f, 156.0f, 21.0f, 1, 0.25f * sn(b * 0.25f + 0.4f), 0.75f, 0.0f);
    for (int i = 0; i < 5; i++) {                               /* big flakes, slow, turning over */
        uint32_t h = hash(1160u + (uint32_t)i);
        float y = (float)(h & 255u) + v->t * (9.0f + (float)(h >> 8 & 7u));
        y -= 190.0f * fm_floorf(y / 190.0f);
        flake6((float)(h >> 12 & 255u) * 0.94f + 6.0f * sn(v->t * 0.07f + (float)i * 0.2f), y + 24.0f, 4.0f + (float)(h >> 20 & 3u), 0.7f, RGB(0xffffffu));
    }
    INKW = 2.2f;                                                /* the one close up */
    gnome(120.0f, 316.0f, 200.0f, 0, lean, 0.78f + 0.22f * reach, 0.0f);
    INKW = 1.0f;
    if (v->section >= 1) cap(hx - 27.0f, 194.0f, hx + 27.0f, 194.0f, 3.0f + (v->section >= 2 ? 1.5f : 0.0f), RGB(0xffffffu));   /* snow settles on the brim */
    {   /* the flake coming down, and the last one, landed */
        float tx = hx + (side ? 70.0f : -70.0f), ty = 180.0f, ox = hx + (side ? -70.0f : 70.0f);
        flake6(tx + (1.0f - p) * 22.0f * sn(p * 1.3f), 34.0f + (ty - 34.0f) * p, 7.0f, 1.3f, RGB(0xffffffu));
        if (p < 0.2f) dither(ox, ty + 6.0f, 15.0f * (1.0f - p * 5.0f) + 2.0f, RGB(0xffffffu));
        if (p < 0.5f) flake6(ox, ty + 4.0f, 5.0f, 1.0f, RGB(0xffffffu));
    }
    snow(v, 21u, RGB(0xffffffu));
}

/* ---- the window: indoors, warm. The record player on the table, a mince pie going bite by bite as the track
        goes on, a candle, and the snow outside ---- */
static void boxed(float x0, float y0, float x1, float y1, uint16_t c)       /* a rectangle, inked round */
{
    rect(x0 - 1.5f, y0 - 1.5f, x1 + 1.5f, y1 + 1.5f, INK);
    rect(x0, y0, x1, y1, c);
}
static void shot_window(const LfView *v)
{
    float b = v->beat;
    uint16_t wall = RGB(0x5c3038u), wall2 = RGB(0x6c3c44u), wood = RGB(0xe8dcc8u), plate = RGB(0xf0ece0u);
    ground(0, 160, RGB(0x141c40u), RGB(0x34407cu), 5, 81u);     /* outside: night, a hill, a tree, the moon */
    dither(170.0f, 66.0f, 17.0f, RGB(0x8c8cc8u));
    blob(170.0f, 66.0f, 9.0f, 9.0f, RGB(0xf4f0d8u), 1200u);
    ell(120.0f, 196.0f, 160.0f, 62.0f, RGB(0xa8a8d8u));
    pine(92.0f, 146.0f, 46.0f, 1210u, RGB(0x244c58u));
    snow(v, 25u, RGB(0xf8f4ffu));
    rect(0.0f, 0.0f, 240.0f, 36.0f, wall);                      /* the wall round it, papered in stripes */
    rect(0.0f, 36.0f, 56.0f, 176.0f, wall);
    rect(196.0f, 36.0f, 240.0f, 176.0f, wall);
    rect(56.0f, 150.0f, 196.0f, 176.0f, wall);
    for (int x = 6; x < 240; x += 16) rect((float)x, 0.0f, (float)x + 3.0f, x >= 56 && x < 196 ? 36.0f : 176.0f, wall2);
    rect(50.0f, 30.0f, 202.0f, 36.0f, wood);                    /* the frame, its bars, the sill */
    rect(50.0f, 36.0f, 56.0f, 150.0f, wood);
    rect(196.0f, 36.0f, 202.0f, 150.0f, wood);
    rect(124.0f, 36.0f, 128.0f, 150.0f, wood);
    rect(56.0f, 90.0f, 196.0f, 94.0f, wood);
    { float fr[8] = { 50.0f, 30.0f, 202.0f, 30.0f, 202.0f, 150.0f, 50.0f, 150.0f }; outline(fr, 4, 1220u); }
    { float in[8] = { 56.0f, 36.0f, 196.0f, 36.0f, 196.0f, 150.0f, 56.0f, 150.0f }; outline(in, 4, 1230u); }
    boxed(44.0f, 150.0f, 208.0f, 157.0f, wood);
    if (Y1 > 176) ground(176, 240, RGB(0x8c5c3cu), RGB(0x5c3c2cu), 3, 83u);    /* the table */
    cap(-4.0f, 176.0f, 244.0f, 176.0f, 1.1f, INK);
    /* the record player: the record goes round with the beat, the arm rides it */
    { float top[8] = { 140.0f, 168.0f, 216.0f, 168.0f, 226.0f, 190.0f, 130.0f, 190.0f }, a = b * 0.5f;
      boxed(130.0f, 190.0f, 226.0f, 214.0f, RGB(0x8c3c3cu));
      poly(top, 4, RGB(0xa85050u)); outline(top, 4, 1240u);
      ell(174.0f, 179.0f, 32.0f, 8.6f, INK);
      ell(174.0f, 179.0f, 30.0f, 7.6f, RGB(0x20202cu));
      ell(174.0f, 179.0f, 22.0f, 5.5f, RGB(0x34343eu));
      ell(174.0f, 179.0f, 20.5f, 5.0f, RGB(0x20202cu));
      cap(174.0f + 11.0f * cs(a), 179.0f + 2.8f * sn(a), 174.0f + 28.0f * cs(a), 179.0f + 7.0f * sn(a), 0.8f, RGB(0x7c7c90u));   /* the light on it */
      ell(174.0f, 179.0f, 8.5f, 2.4f, RGB(0xf0c040u));
      ell(174.0f + 5.0f * cs(a), 179.0f + 1.4f * sn(a), 1.6f, 0.9f, RGB(0xc8343cu));
      blob(214.0f, 172.0f, 3.0f, 3.0f, RGB(0xd8d8e0u), 1250u);
      cap(214.0f, 172.0f, 194.0f + 2.5f * v->wobble * sn(v->t * 0.7f), 177.0f, 2.2f, INK);
      cap(214.0f, 172.0f, 194.0f + 2.5f * v->wobble * sn(v->t * 0.7f), 177.0f, 1.2f, RGB(0xd8d8e0u)); }
    /* the candle */
    dither(116.0f, 186.0f, 12.0f + 2.0f * hf(BOIL * 31u), RGB(0xe8b060u));
    boxed(113.0f, 194.0f, 119.0f, 216.0f, plate);
    blob(116.0f + 0.7f * sn(v->t * 2.3f), 187.0f, 2.4f, 4.2f, RGB(0xffd868u), 1260u);
    /* the pie on its plate: a bite gone for each part of the track that has come round, the steam while it is warm */
    ell(80.0f, 212.0f, 35.0f, 9.5f, INK);
    ell(80.0f, 212.0f, 33.5f, 8.5f, plate);
    ell(80.0f, 207.0f, 25.0f, 7.5f, INK);
    ell(80.0f, 206.5f, 23.8f, 6.6f, RGB(0xd09848u));
    ell(80.0f, 205.0f, 19.0f, 4.8f, RGB(0xe8bc70u));
    cap(75.0f, 205.0f, 85.0f, 205.0f, 0.9f, RGB(0x8c5a30u));
    cap(80.0f, 202.5f, 80.0f, 207.5f, 0.9f, RGB(0x8c5a30u));
    for (int k = 0; k < v->section && k < 4; k++) {
        float a = 0.06f + 0.27f * (float)k;
        ell(80.0f + 22.0f * cs(a), 206.5f + 6.0f * sn(a), 9.0f, 4.6f, plate);
        ell(80.0f + 30.0f * cs(a + 0.05f), 213.0f + 4.0f * sn(a), 1.2f, 0.8f, RGB(0xd09848u));   /* a crumb */
    }
    if (v->section < 3)
        for (int k = 0; k < 3; k++) {
            float q = v->t * 0.22f + (float)k * 0.33f; q -= fm_floorf(q);
            dither(80.0f + 7.0f * sn(v->t * 0.19f + (float)k * 0.3f), 196.0f - 34.0f * q, 3.0f + 4.0f * q, RGB(0xc8b8b0u));
        }
    INKW = 1.5f;                                                /* and someone listening, nodding */
    gnome(30.0f, 246.0f, 88.0f, 2, 0.22f * sn(b * 0.5f), 0.05f, 0.0f);
    INKW = 1.0f;
}

/* ---- the snowman: a grey-blue day. A ball for each part of the track that has come round, then his hat, scarf and
        arms; one pats him on the kick, one rolls the next ball up ---- */
static void shot_snowman(const LfView *v)
{
    float b = v->beat, sx = 148.0f, q = b * (1.0f / 16.0f), f = q - fm_floorf(q);
    int built = v->section, balls = (int)(b * (1.0f / 16.0f));
    uint16_t white = RGB(0xf8fafcu);
    if (v->slot >= 0 && balls > built) built = balls;           /* a part for every ball rolled up: one every four bars */
    ground(0, 120, RGB(0x8ca4bcu), RGB(0xc4d4e0u), 5, 91u);
    if (Y1 > 120) ground(120, 240, RGB(0xdce6f0u), RGB(0xf4f6fau), 4, 93u);
    ell(190.0f, 196.0f, 170.0f, 84.0f, INK);
    ell(190.0f, 197.5f, 169.0f, 84.0f, RGB(0xe8eef6u));
    pine(204.0f, 126.0f, 50.0f, 1300u, RGB(0x2c5c5cu));
    pine(228.0f, 132.0f, 36.0f, 1340u, RGB(0x244c58u));
    pine(96.0f, 130.0f, 34.0f, 1380u, RGB(0x244c58u));
    cap(-4.0f, 134.0f, 70.0f, 134.0f, 1.0f, INK);                /* a fence */
    for (int i = 0; i < 4; i++) cap(6.0f + 20.0f * (float)i, 127.0f, 6.0f + 20.0f * (float)i, 141.0f, 1.3f, INK);
    dither(sx + 5.0f, 214.0f, 30.0f, RGB(0xb8c8dcu));
    blob(sx, 190.0f, 30.0f, 27.0f, white, 1400u);
    if (built >= 1) {
        blob(sx, 150.0f, 22.0f, 20.0f, white, 1401u);
        for (int i = 0; i < 3; i++) ell(sx, 141.0f + 8.0f * (float)i, 1.8f, 1.8f, INK);
    }
    if (built >= 2) {
        float nose[6] = { sx + 3.0f, 118.0f, sx + 3.0f, 123.0f, sx + 19.0f, 122.0f };
        blob(sx, 119.0f, 15.0f, 14.0f, white, 1402u);
        ell(sx - 5.0f, 115.0f, 1.7f, 1.9f, INK);
        ell(sx + 6.0f, 115.0f, 1.7f, 1.9f, INK);
        poly(nose, 3, RGB(0xf08030u)); outline(nose, 3, 1410u);
        for (int i = 0; i < 4; i++) ell(sx - 5.0f + 3.6f * (float)i, 126.0f + (i == 0 || i == 3 ? -1.0f : 0.5f), 0.9f, 0.9f, INK);
    }
    if (built >= 3) {
        float hat[6] = { sx - 13.0f, 108.0f, sx + 13.0f, 108.0f, sx + 4.0f, 76.0f };
        poly(hat, 3, RGB(0xc8343cu)); outline(hat, 3, 1420u);
        cap(sx - 12.0f, 108.0f, sx + 12.0f, 108.0f, 2.0f, RGB(0xe8a0a0u));
        cap(sx - 13.0f, 133.0f, sx + 13.0f, 133.0f, 3.6f, INK);
        cap(sx - 13.0f, 133.0f, sx + 13.0f, 133.0f, 2.6f, RGB(0x2c8c7cu));
        cap(sx + 11.0f, 134.0f, sx + 16.0f, 150.0f, 3.2f, INK);
        cap(sx + 11.0f, 134.0f, sx + 16.0f, 150.0f, 2.2f, RGB(0x2c8c7cu));
        ink(sx - 20.0f, 148.0f, sx - 44.0f, 134.0f, 1430u); ink(sx - 38.0f, 137.0f, sx - 42.0f, 128.0f, 1431u);
        ink(sx + 20.0f, 148.0f, sx + 44.0f, 136.0f, 1432u); ink(sx + 38.0f, 139.0f, sx + 46.0f, 130.0f, 1433u);
    }
    if (v->out & 1) gnome(208.0f, 220.0f, 31.0f, 1, 0.0f, 0.0f, 0.0f);
    else gnome(204.0f, 218.0f, 46.0f, 1, -0.45f - 0.15f * v->kick, v->kick > 0.4f ? 0.85f : 0.35f, 0.0f);
    {   /* the next ball, growing as it comes */
        float r = 7.0f + 11.0f * f, bx = 16.0f + 74.0f * f, a = bx / (6.2832f * r);
        if (v->out & 2) gnome(30.0f, 226.0f, 30.0f, 4, 0.0f, 0.0f, 0.0f);
        else gnome(bx - r - 9.0f, 228.0f, 42.0f, 4, 0.55f, 0.35f, 0.8f * sn(b * 0.5f));
        dither(bx + 3.0f, 229.0f, r, RGB(0xb8c8dcu));
        blob(bx, 228.0f - r, r, r, white, 1440u);
        ell(bx + r * 0.6f * cs(a), 228.0f - r + r * 0.6f * sn(a), 1.4f, 1.4f, RGB(0xb8c8dcu));
        ell(bx + r * 0.5f * cs(a + 0.4f), 228.0f - r + r * 0.5f * sn(a + 0.4f), 1.1f, 1.1f, RGB(0xb8c8dcu));
    }
    snow(v, 29u, RGB(0xffffffu));
}

/* ---- the sleigh: dusk, rose and purple. A reindeer trots on the spot while the land goes by; the bells on its
        harness flash on every eighth ---- */
static void shot_sleigh(const LfView *v)
{
    float b = v->beat, s = b * 9.0f, trot = sn(b * 0.5f), bob = 1.6f * fm_fabsf(trot), e = b * 2.0f - fm_floorf(b * 2.0f);
    uint16_t hide = RGB(0x9c6c44u), bell = e < 0.3f ? RGB(0xfff8c8u) : RGB(0xf0c040u);
    ground(0, 150, RGB(0x1c1840u), RGB(0x8c4878u), 7, 101u);
    for (int i = 0; i < 16; i++) {
        uint32_t h = hash(1500u + (uint32_t)i);
        if ((h >> 16 & 3u) == ((uint32_t)(v->t * 1.5f) + (uint32_t)i) % 3u) continue;
        ell((float)(h & 255u) * 0.94f, 32.0f + (float)(h >> 8 & 63u), 1.0f, 1.0f, RGB(0xfff0c8u));
    }
    dither(184.0f, 74.0f, 31.0f, RGB(0xb878a8u));
    blob(184.0f, 74.0f, 20.0f, 20.0f, RGB(0xf8ecd8u), 1510u);
    if (Y1 > 150) ground(150, 240, RGB(0xb8a8d8u), RGB(0xf0ecf8u), 5, 103u);
    ell(50.0f, 236.0f, 210.0f, 96.0f, RGB(0x7c6ca8u));          /* the far hills */
    ell(210.0f, 246.0f, 190.0f, 86.0f, RGB(0x9c8cc4u));
    { float o = s * 0.35f, k0 = fm_floorf(o / 76.0f);           /* far trees, going by slowly */
      for (int k = 0; k < 5; k++) {
          uint32_t h = hash(1520u + ((uint32_t)((int)k0 + k) & 255u));
          pine((float)k * 76.0f - (o - 76.0f * k0) + (float)(h & 15u), 166.0f + (float)(h >> 4 & 7u), 30.0f + (float)(h >> 8 & 15u), 1530u + (uint32_t)k * 40u, RGB(0x2c3c5cu));
      } }
    if (Y1 > 182) ground(182, 240, RGB(0xd8d0ecu), RGB(0xf0ecf8u), 3, 105u);
    /* the reindeer */
    dither(76.0f, 208.0f, 20.0f, RGB(0xb8a8d8u));
    for (int i = 0; i < 4; i++) {
        float hx = i < 2 ? 62.0f + 5.0f * (float)i : 82.0f + 5.0f * (float)(i - 2), sw = (i & 1 ? -1.0f : 1.0f) * trot * 7.0f;
        cap(hx, 188.0f - bob, hx + sw, 207.0f - (sw > 3.0f ? 2.0f : 0.0f), 2.2f, INK);
        cap(hx, 188.0f - bob, hx + sw, 205.0f - (sw > 3.0f ? 2.0f : 0.0f), 1.1f, hide);
    }
    blob(75.0f, 184.0f - bob, 17.0f, 8.0f, hide, 1600u);
    ell(92.5f, 181.0f - bob, 2.6f, 2.4f, RGB(0xf4f0e8u));        /* its tail */
    cap(61.0f, 181.0f - bob, 52.0f, 169.0f - bob, 5.0f, INK);
    cap(61.0f, 181.0f - bob, 52.0f, 169.0f - bob, 4.0f, hide);
    blob(48.0f, 166.0f - bob, 6.5f, 4.6f, hide, 1601u);
    blob(41.5f, 167.0f - bob, 2.0f, 2.0f, RGB(0xe84040u), 1602u);
    ell(49.0f, 164.5f - bob, 1.0f, 1.1f, INK);
    ink(51.0f, 162.0f - bob, 53.0f, 151.0f - bob, 1610u); ink(52.5f, 156.0f - bob, 58.0f, 151.0f - bob, 1611u);
    ink(50.0f, 162.0f - bob, 46.0f, 152.0f - bob, 1612u); ink(47.5f, 157.0f - bob, 42.5f, 153.0f - bob, 1613u);
    cap(57.0f, 173.0f - bob, 62.0f, 186.0f - bob, 1.6f, RGB(0xc8343cu));        /* the collar and its bells */
    for (int i = 0; i < 3; i++) {
        if (e < 0.3f) dither(57.5f + 2.2f * (float)i, 175.0f + 4.6f * (float)i - bob, 4.5f, RGB(0xfff0a0u));
        ell(57.5f + 2.2f * (float)i, 175.0f + 4.6f * (float)i - bob, 1.7f, 1.7f, bell);
    }
    ink(88.0f, 182.0f - bob, 126.0f, 189.0f, 1620u);
    /* the sleigh: the driver, the sack, a lantern on a pole */
    cap(178.0f, 184.0f, 182.0f, 150.0f, 1.2f, INK);
    dither(182.0f, 147.0f, 11.0f, RGB(0xffe080u));
    blob(182.0f, 147.0f, 3.4f, 4.2f, RGB(0xffe890u), 1630u);
    blob(170.0f, 180.0f, 10.0f, 11.0f, RGB(0x8c5a34u), 1631u);
    gnome(148.0f, 190.0f - bob * 0.4f, 42.0f, 2, 0.12f * trot, 0.3f, 0.0f);
    { float body[8] = { 122.0f, 185.0f, 190.0f, 180.0f, 187.0f, 201.0f, 128.0f, 201.0f };
      poly(body, 4, RGB(0xc8343cu)); outline(body, 4, 1640u);
      cap(124.0f, 186.5f, 188.0f, 181.5f, 1.3f, RGB(0xf0c040u)); }
    cap(116.0f, 208.0f, 192.0f, 208.0f, 1.5f, INK);
    cap(116.0f, 208.0f, 110.0f, 200.0f, 1.5f, INK);
    cap(110.0f, 200.0f, 114.0f, 193.0f, 1.5f, INK);
    cap(136.0f, 208.0f, 136.0f, 201.0f, 1.2f, INK);
    cap(176.0f, 208.0f, 176.0f, 201.0f, 1.2f, INK);
    { float o = s - 64.0f * fm_floorf(s / 64.0f);                /* drifts in front, going by fast */
      for (int k = 0; k < 6; k++) ell((float)k * 64.0f - o, 238.0f, 20.0f, 8.0f, RGB(0xf8f8fcu)); }
    snow(v, 33u, RGB(0xf8f4ffu));
}

/* ---- the holy night: still and dark. A sky that fills with stars as the track goes on, one great star over a
        chapel on the hill, and three come out to look; when the band comes in they are on their knees ---- */
static void shot_night(const LfView *v)
{
    float b = v->beat, sx = 152.0f, sy = 64.0f, pulse = 0.5f + 0.5f * sn(b * 0.25f);
    int nstars = 26 + 16 * v->section, kneel = v->section >= 2;
    ground(0, 176, RGB(0x060a24u), RGB(0x243070u), 8, 111u);
    for (int i = 0; i < nstars && i < 74; i++) {
        uint32_t h = hash(1700u + (uint32_t)i * 13u);
        float x = (float)(h & 255u) * 0.94f, y = 30.0f + (float)(h >> 8 & 127u) * 0.95f;
        if ((h >> 16 & 3u) == ((uint32_t)(v->t * 1.2f) + (uint32_t)i) % 4u) continue;          /* each goes out a moment in its turn */
        ell(x, y, h >> 20 & 1u ? 1.3f : 0.9f, h >> 20 & 1u ? 1.3f : 0.9f, h >> 21 & 1u ? RGB(0xfff0c8u) : RGB(0xd8e0ffu));
        if ((h >> 22 & 7u) == 0u) { cap(x - 2.5f, y, x + 2.5f, y, 0.5f, RGB(0xfff0c8u)); cap(x, y - 2.5f, x, y + 2.5f, 0.5f, RGB(0xfff0c8u)); }
    }
    {   /* a falling star, once every eight beats */
        float q = b * 0.125f, p = (q - fm_floorf(q)) * 8.0f;
        if (p < 1.0f) { float fx = 60.0f - 46.0f * p, fy = 40.0f + 26.0f * p; cap(fx, fy, fx + 14.0f * (1.0f - p) + 2.0f, fy - 8.0f * (1.0f - p) - 1.0f, 0.7f, RGB(0xfff8e0u)); }
    }
    /* the great star: its light breathes with the music, and its rays grow when the band comes in */
    dither(sx, sy, 15.0f + 4.0f * pulse + 5.0f * v->kick, RGB(0x6c78c8u));
    dither(sx, sy, 8.0f + 2.0f * pulse, RGB(0xfff0a8u));
    { float r = (kneel ? 15.0f : 10.0f) + 3.0f * pulse;
      cap(sx - r, sy, sx + r, sy, 0.8f, RGB(0xfff8d0u));
      cap(sx, sy - r, sx, sy + r * 2.4f, 0.8f, RGB(0xfff8d0u));           /* the long ray, down to the hill */
      cap(sx - r * 0.45f, sy - r * 0.45f, sx + r * 0.45f, sy + r * 0.45f, 0.6f, RGB(0xfff8d0u));
      cap(sx + r * 0.45f, sy - r * 0.45f, sx - r * 0.45f, sy + r * 0.45f, 0.6f, RGB(0xfff8d0u)); }
    ell(sx, sy, 3.4f, 3.4f, RGB(0xffffffu));
    /* the far hill and its chapel, a window lit; the near hill, pale under the star */
    ell(70.0f, 236.0f, 210.0f, 92.0f, RGB(0x3c4a94u));
    pine(26.0f, 158.0f, 34.0f, 1800u, RGB(0x14243cu));
    pine(48.0f, 154.0f, 26.0f, 1840u, RGB(0x14243cu));
    pine(196.0f, 172.0f, 30.0f, 1880u, RGB(0x14243cu));
    { float roof[6] = { 86.0f, 132.0f, 126.0f, 132.0f, 106.0f, 116.0f }, spire[6] = { 111.0f, 112.0f, 123.0f, 112.0f, 117.0f, 88.0f };
      boxed(112.0f, 112.0f, 122.0f, 150.0f, RGB(0x4c5890u));              /* the tower and its spire */
      poly(spire, 3, RGB(0x1c2448u)); outline(spire, 3, 1900u);
      cap(117.0f, 90.0f, 113.0f, 100.0f, 1.2f, RGB(0xe8ecf8u));           /* snow down one side of it */
      boxed(90.0f, 132.0f, 122.0f, 150.0f, RGB(0x4c5890u));
      poly(roof, 3, RGB(0x1c2448u)); outline(roof, 3, 1910u);
      cap(106.0f, 117.0f, 88.0f, 131.0f, 1.6f, RGB(0xe8ecf8u));
      cap(106.0f, 117.0f, 110.0f, 121.0f, 1.6f, RGB(0xe8ecf8u));
      dither(100.0f, 141.0f, 9.0f + 1.5f * pulse, RGB(0xe8b060u));
      rect(96.5f, 137.0f, 103.5f, 148.0f, INK);
      ell(100.0f, 137.5f, 3.5f, 3.5f, INK);
      rect(98.0f, 138.0f, 102.0f, 147.0f, RGB(0xffd868u));
      ell(100.0f, 138.5f, 2.0f, 2.2f, RGB(0xffd868u));
      rect(115.0f, 120.0f, 119.0f, 127.0f, RGB(0xffd868u)); }
    ell(150.0f, 262.0f, 230.0f, 90.0f, INK);
    ell(150.0f, 263.5f, 229.0f, 90.0f, RGB(0x8c98d0u));
    if (Y1 > 200) ground(200, 240, RGB(0x8c98d0u), RGB(0xb0bce8u), 3, 113u);
    /* the three: still, faces up to the star; one has brought a lantern */
    cap(196.0f, 200.0f, 201.0f, 164.0f, 1.2f, INK);
    dither(201.0f, 161.0f, 10.0f, RGB(0xffe080u));
    blob(201.0f, 161.0f, 3.2f, 4.0f, RGB(0xffe890u), 1920u);
    for (int i = 0; i < 3; i++) {
        float x = 150.0f + 26.0f * (float)i, y = 214.0f + (i == 1 ? 6.0f : 0.0f), s = (kneel ? 30.0f : 42.0f) - 3.0f * (float)i;
        dither(x + 3.0f, y + 1.0f, 8.0f, RGB(0x6c78b8u));
        gnome(x, y, s, i + 2, -0.25f + 0.04f * sn(b * 0.125f + (float)i * 0.3f), kneel ? 0.0f : 0.12f, 0.0f);
    }
    snow(v, 37u, RGB(0xe8ecffu));
}

/* Bleak midwinter: a cold dusk over open fields, the wind from the left. A stone cottage far off, its smoke blown
   flat; a bare tree the wind has bent; the stream frozen like a stone. The band walk home into the wind, one with a
   lantern. A window is lit for each part of the tune that has come round, and the posts gather snow on snow. */
static void shot_bleak(const LfView *v)
{
    static const float BR[7][4] = {         /* the tree's branches: where on the trunk, length, rise, how far it is swept on */
        { 0.42f, 26, 4, 10 }, { 0.52f, -9, 9, 14 }, { 0.62f, 30, 9, 12 }, { 0.72f, -6, 10, 12 },
        { 0.80f, 24, 10, 10 }, { 0.90f, 16, 9, 9 }, { 1.00f, 12, 8, 8 } };
    static const float ICE[5][2] = { { 252, 190 }, { 196, 196 }, { 146, 208 }, { 104, 224 }, { 78, 250 } };
    float b = v->beat, gust = 0.5f + 0.5f * sn(v->t * 0.09f);
    int sec = v->section > 3 ? 3 : v->section;
    ground(0, 156, RGB(0x3c4864u), RGB(0xd8ccc0u), 8, 211u);    /* a slate sky, pale and cold where it meets the land */
    dither(64.0f, 118.0f, 20.0f, RGB(0xf0e4d0u));               /* the sun, low, with no warmth in it */
    ell(64.0f, 118.0f, 9.0f, 9.0f, RGB(0xf8f0e0u));
    ell(190.0f, 250.0f, 230.0f, 112.0f, RGB(0x8c98b4u));        /* the far fields */
    ell(30.0f, 262.0f, 200.0f, 112.0f, INK);
    ell(30.0f, 263.5f, 199.0f, 112.0f, RGB(0xb4bcd4u));
    /* the cottage, and its smoke blown flat */
    for (int i = 0; i < 6; i++) {
        float p = (float)i / 5.0f, x = 69.0f + 8.0f * p + 44.0f * p * p * (0.7f + 0.3f * gust);
        float y = 109.0f - 9.0f * p + 2.0f * sn(v->t * 0.21f + p * 0.8f);
        ell(x, y, 3.0f + 5.0f * p, 2.4f + 2.6f * p, mix(RGB(0xc8c4ccu), RGB(0x8c98b4u), (int)(p * 9.0f)));
    }
    house(34.0f, 152.0f, 46.0f, 24.0f, RGB(0x787084u), sec >= 2 ? 3u : sec >= 1 ? 1u : 0u, 2100u);
    cap(26.0f, 153.0f, 90.0f, 153.0f, 2.5f, RGB(0xdcdff0u));    /* the drift against its wall */
    /* the bent tree, on its rise */
    ell(196.0f, 196.0f, 62.0f, 26.0f, INK);
    ell(196.0f, 197.5f, 61.0f, 26.0f, RGB(0xc8cee4u));
    { float fx = 186.0f, fy = 176.0f, tx = 204.0f + 2.0f * gust, ty = 96.0f;
      cap(fx, fy, (fx + tx) * 0.5f - 5.0f, (fy + ty) * 0.5f, 3.0f, INK);
      cap((fx + tx) * 0.5f - 5.0f, (fy + ty) * 0.5f, tx, ty, 2.0f, INK);
      for (int i = 0; i < 7; i++) {
          float k = BR[i][0], bx = fx + (tx - fx) * k - 5.0f * (k < 0.5f ? k * 2.0f : 2.0f - 2.0f * k), by = fy + (ty - fy) * k;
          float mx = bx + BR[i][1] * 0.5f, my = by - BR[i][2];
          float ex = mx + BR[i][3] + fm_maxf(0.0f, BR[i][1]) * 0.5f + 3.0f * gust, ey = my + 3.0f + 1.5f * sn(v->t * 0.3f + (float)i * 0.2f);
          ink(bx, by, mx, my, 2140u + (uint32_t)i);
          ink(mx, my, ex, ey, 2150u + (uint32_t)i);
          ink(ex, ey, ex + 7.0f + 2.0f * gust, ey + 3.0f, 2160u + (uint32_t)i);
      }
      cap(fx - 12.0f, fy + 2.0f, fx + 10.0f, fy + 2.0f, 2.2f, RGB(0xe6e9f6u)); }
    /* the near field, and the stream across it: ice, with the light on it */
    ell(110.0f, 300.0f, 250.0f, 112.0f, INK);
    ell(110.0f, 301.5f, 249.0f, 112.0f, RGB(0xe6e9f6u));
    if (Y1 > 206) ground(206, 240, RGB(0xe6e9f6u), RGB(0xc4cce8u), 4, 213u);
    for (int i = 0; i < 4; i++)
        cap(ICE[i][0], ICE[i][1], ICE[i + 1][0], ICE[i + 1][1], 8.5f, INK);
    for (int i = 0; i < 4; i++)
        cap(ICE[i][0], ICE[i][1], ICE[i + 1][0], ICE[i + 1][1], 7.0f, RGB(0x8cb4d0u));
    for (int i = 0; i < 4; i++) {
        float mx = (ICE[i][0] + ICE[i + 1][0]) * 0.5f, my = (ICE[i][1] + ICE[i + 1][1]) * 0.5f;
        cap(mx - 9.0f, my - 2.0f, mx + 5.0f, my - 4.0f, 0.8f, RGB(0xe8f4fcu));
        cap(mx - 2.0f, my + 2.0f, mx + 8.0f, my + 0.5f, 0.6f, RGB(0xc4dcecu));
    }
    /* the posts along the lane: snow on snow, deeper each time the tune comes round */
    for (int i = 0; i < 5; i++) {
        float x = 14.0f + 27.0f * (float)i, y = 190.0f + 4.5f * (float)i, h = 15.0f + 2.0f * hf(2200u + (uint32_t)i);
        if (i) ink(x - 27.0f, y - 4.5f - h * 0.6f, x, y - h * 0.6f, 2210u + (uint32_t)i);
        cap(x, y, x + 1.0f, y - h, 2.4f, INK);
        cap(x, y, x + 1.0f, y - h, 1.2f, RGB(0x6c5444u));
        ell(x + 1.0f, y - h - 1.0f - (float)sec, 3.6f, 2.0f + 1.2f * (float)sec, RGB(0xf4f4fcu));
        ell(x + 3.0f, y + 1.0f, 6.0f + (float)sec, 2.0f + 0.5f * (float)sec, RGB(0xf4f4fcu));
    }
    /* the band, going home into the wind: heads down, a step to each beat */
    { float st = sn(b * 0.5f), lx = 108.0f, ly = 214.0f;
      cap(lx - 13.0f, ly - 22.0f, lx - 22.0f, ly - 34.0f, 1.2f, INK);                 /* the lantern, held out ahead */
      dither(lx - 22.0f, ly - 28.0f, 12.0f + 2.0f * v->kick, RGB(0xffe080u));
      blob(lx - 22.0f, ly - 28.0f, 3.2f, 4.0f, RGB(0xffe890u), 2240u);
      dither(lx + 3.0f, ly + 1.0f, 9.0f, RGB(0xc4cce8u));
      gnome(lx, ly, 46.0f, 0, -0.55f + 0.08f * st, 0.35f, 0.7f * st);
      dither(151.0f, 221.0f, 8.0f, RGB(0xc4cce8u));
      if (v->out & 2) gnome(148.0f, 220.0f, 32.0f, 1, 0.0f, 0.0f, 0.0f);              /* the bass, sitting it out */
      else gnome(148.0f, 220.0f, 42.0f, 1, -0.5f + 0.08f * sn(b * 0.5f + 0.3f), 0.05f, 0.7f * sn(b * 0.5f + 0.25f));
      dither(185.0f, 229.0f, 7.0f, RGB(0xc4cce8u));
      if (v->out & 1) gnome(182.0f, 228.0f, 26.0f, 2, 0.0f, 0.0f, 0.0f);              /* the drums */
      else gnome(182.0f, 228.0f, 36.0f, 2, -0.45f + 0.08f * sn(b * 0.5f + 0.6f), v->kick > 0.5f ? 0.5f : 0.05f, 0.7f * sn(b * 0.5f + 0.5f)); }
    /* the wind: streaks of blown snow going by */
    for (int i = 0; i < 7; i++) {
        uint32_t h = hash(2300u + (uint32_t)i * 31u);
        float sp = 90.0f + (float)(h & 63u), x = (float)(h >> 8 & 255u) + v->t * sp, y = 44.0f + (float)(h >> 16 & 127u) * 1.4f;
        float len = 14.0f + (float)(h >> 24 & 15u) + 10.0f * gust;
        x -= 300.0f * fm_floorf(x / 300.0f);
        x -= 30.0f;
        cap(x, y, x + len, y + 1.5f * sn(v->t * 0.4f + (float)i * 0.17f), 0.6f, RGB(0xf4f4fcu));
    }
    snow(v, 41u, RGB(0xf4f6ffu));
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
    float fog = v->filter < -0.04f ? -v->filter : 0.0f, frost = v->filter > 0.04f ? v->filter * 80.0f : 0.0f, fog_row = fog * (0.2f + 0.8f * (float)y * (1.0f / H));
    int fog_t = 0;
    for (int x = 0; x < W; x++) { int sx = x - dx; row[x] = sx < 0 || sx >= W ? 0 : p[sx]; }
    /* the tube's corners, and its dark edges */
    float cy = (float)(y < 26 ? 26 - y : y > H - 27 ? y - (H - 27) : 0), inset = 0.0f;
    if (cy > 0.0f) inset = 26.0f - fm_sqrtf(fm_maxf(0.0f, 26.0f * 26.0f - cy * cy));
    uint32_t noise = hash((uint32_t)y * 2246822519u + (uint32_t)(v->t * 24.0f) * 3266489917u);
    int flecks = (int)(v->dust * 5.0f + 0.6f);
    for (int x = 0; x < W; x++) {
        uint16_t c = row[x];
        if (fog > 0.0f) {                                       /* fog, thickest low down, drifting */
            if (!(x & 7)) fog_t = (int)((fog_row + 0.14f * fog * sn((float)x * 0.011f + (float)y * 0.017f + v->t * 0.045f)) * 30.0f);
            int t = (fog_t + ((x ^ y) & 1)) >> 1;
            c = mix(c, RGB(0xc8c4d0u), t < 0 ? 0 : t > 15 ? 15 : t);
        } else if (frost > 0.0f) {                              /* frost, grown in from the edges in crystals */
            int d = x < W - 1 - x ? x : W - 1 - x, dy = y < H - 1 - y ? y : H - 1 - y;
            if (dy < d) d = dy;
            if ((float)d < frost) {
                uint32_t cell = hash((uint32_t)((x + (y >> 1)) / 5) * 73856093u ^ (uint32_t)(y / 4) * 19349663u);
                if ((float)d < frost * (0.3f + 0.7f * (float)(cell & 255u) * (1.0f / 255.0f))) {
                    uint32_t g = hash((uint32_t)x * 374761393u + (uint32_t)y * 668265263u);
                    c = (g >> 8 & 31u) == 0u ? RGB(0xffffffu) : mix(c, RGB(0xd8ecf8u), 8 + (int)(cell >> 8 & 3u) + (int)(g & 1u));
                }
            }
        }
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
        for (int q = 0; q < n && x + q < W; q++) if (p[x + q]) p[x + q] = mix(p[x + q], RGB(0xffffffu), 10);
    }
}

/* ---- a record's own cover: 80 x 80 in 16 colours, each pixel three across and three down. It sways a little with
        the music, as a sleeve held up would; with no cover, a plain sleeve ---- */
static void shot_cover(const LfView *v)
{
    const uint8_t *c = v->cover;
    int sway = (int)(1.5f * sn(v->beat * 0.25f) + 1.5f) - 1;
    for (int y = Y0; y < Y1; y++) {
        uint16_t *row = PX + (y - Y0) * 240;
        int cy = (y + sway) / 3;
        if (cy < 0) cy = 0;
        if (cy > 79) cy = 79;
        if (!c) { for (int x = 0; x < 240; x++) row[x] = (x / 3 + cy) & 8 ? RGB(0x2a2038u) : RGB(0x241a3du); continue; }
        const uint8_t *line = c + 32 + cy * 40;
        for (int x = 0; x < 240; x++) {
            int cx = x / 3, i = cx & 1 ? line[cx >> 1] & 15 : line[cx >> 1] >> 4;
            row[x] = (uint16_t)(c[2 * i] | c[2 * i + 1] << 8);
        }
    }
}

void lf_scene_rows(const LfView *v, uint16_t *px, int y0, int n)
{
    PX = px; Y0 = y0; Y1 = y0 + n;
    BOIL = (uint32_t)(v->t * 5.0f);
    if (v->shot == LF_SHOT_POND) shot_pond(v);
    else if (v->shot == LF_SHOT_LOT) shot_lot(v);
    else if (v->shot == LF_SHOT_WALK) shot_walk(v);
    else if (v->shot == LF_SHOT_FLAKES) shot_flakes(v);
    else if (v->shot == LF_SHOT_WINDOW) shot_window(v);
    else if (v->shot == LF_SHOT_SNOWMAN) shot_snowman(v);
    else if (v->shot == LF_SHOT_SLEIGH) shot_sleigh(v);
    else if (v->shot == LF_SHOT_NIGHT) shot_night(v);
    else if (v->shot == LF_SHOT_BLEAK) shot_bleak(v);
    else if (v->shot == LF_SHOT_COVER) shot_cover(v);
    else shot_tree(v);
    bulbs(v);
    for (int y = Y0; y < Y1; y++) television(v, y);
}
