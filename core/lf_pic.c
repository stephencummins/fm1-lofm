/* SPDX-License-Identifier: GPL-3.0-only */
/* A smooth cover unpacked (lf_pic.h): a small baseline JPEG reader, then the picture brought up from 200 to 240. */
#include "lf_pic.h"

#define SRC LF_PIC_SRC
#define MCUS ((SRC + 15) / 16)

typedef struct { uint8_t count[17], sym[256]; uint8_t there; } Huff;
static struct {
    const uint8_t *p, *end;          /* what is left to read */
    uint32_t acc; int left;          /* the bits in hand */
    int bad;
    uint8_t q[4][64], q_there[4];    /* in the file's zigzag order */
    Huff h[2][2];                    /* [0 the averages, 1 the rest][which] */
    uint8_t cq[3], cd[3], ca[3];     /* each part's tables */
} J;
static uint8_t luma[16][MCUS * 16], chroma[2][8][MCUS * 8];
static uint8_t rgb[17][SRC][3];      /* the row before, then the sixteen just read */

static const uint8_t ZIG[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };
/* cos((2x + 1) u pi / 16) / 2, the first row over the root of two: times 4096. [u][x] */
static const int16_t COS[8][8] = {
    { 1448, 1448, 1448, 1448, 1448, 1448, 1448, 1448 },       { 2009, 1703, 1138, 400, -400, -1138, -1703, -2009 },
    { 1892, 784, -784, -1892, -1892, -784, 784, 1892 },       { 1703, -400, -2009, -1138, 1138, 2009, 400, -1703 },
    { 1448, -1448, -1448, 1448, 1448, -1448, -1448, 1448 },   { 1138, -2009, 400, 1703, -1703, -400, 2009, -1138 },
    { 784, -1892, 1892, -784, -784, 1892, -1892, 784 },       { 400, -1138, 1703, -2009, 2009, -1703, 1138, -400 } };

static uint8_t byte(int32_t v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* the tables, up to where the picture itself begins */
static int head(const uint8_t *p, uint32_t n)
{
    uint32_t o = 2;
    int frame = 0;
    uint8_t id[3] = {0, 0, 0};
    for (int i = 0; i < 4; i++) J.q_there[i] = 0;
    for (int i = 0; i < 4; i++) J.h[i >> 1][i & 1].there = 0;
    if (!p || n < 4u || p[0] != 0xFFu || p[1] != 0xD8u) return 1;
    for (;;) {
        if (o + 4u > n || p[o] != 0xFFu) return 1;
        uint32_t what = p[o + 1], len = (uint32_t)p[o + 2] << 8 | p[o + 3], m;
        if (len < 2u || o + 2u + len > n) return 1;
        const uint8_t *s = p + o + 4;
        m = len - 2u;
        o += 2u + len;
        if (what == 0xDBu) {                                    /* how coarse */
            while (m) {
                if (m < 65u || s[0] > 3u) return 1;
                for (int i = 0; i < 64; i++) J.q[s[0]][i] = s[1 + i];
                J.q_there[s[0]] = 1;
                s += 65; m -= 65u;
            }
        } else if (what == 0xC4u) {                             /* the codes */
            while (m) {
                uint32_t all = 0, room = 1;
                if (m < 17u || (s[0] & 0xEEu)) return 1;
                Huff *h = &J.h[s[0] >> 4][s[0] & 1];
                for (int i = 1; i <= 16; i++) {
                    h->count[i] = s[i];
                    all += s[i];
                    room <<= 1;
                    if (s[i] > room) return 1;                  /* more codes than there are */
                    room -= s[i];
                }
                if (all > 256u || m < 17u + all) return 1;
                for (uint32_t i = 0; i < all; i++) h->sym[i] = s[17 + i];
                h->there = 1;
                s += 17u + all; m -= 17u + all;
            }
        } else if (what == 0xC0u) {                             /* its size and its parts */
            if (frame || m != 15u || s[0] != 8u || ((uint32_t)s[1] << 8 | s[2]) != SRC || ((uint32_t)s[3] << 8 | s[4]) != SRC || s[5] != 3u) return 1;
            for (int c = 0; c < 3; c++) {
                id[c] = s[6 + 3 * c];
                if (s[7 + 3 * c] != (c ? 0x11u : 0x22u) || s[8 + 3 * c] > 3u) return 1;
                J.cq[c] = s[8 + 3 * c];
            }
            frame = 1;
        } else if (what == 0xDAu) {                             /* and here it begins */
            if (!frame || m != 10u || s[0] != 3u || s[7] != 0u || s[8] != 63u || s[9] != 0u) return 1;
            for (int c = 0; c < 3; c++) {
                if (s[1 + 2 * c] != id[c] || (s[2 + 2 * c] & 0xEEu)) return 1;
                J.cd[c] = s[2 + 2 * c] >> 4; J.ca[c] = s[2 + 2 * c] & 1u;
                if (!J.q_there[J.cq[c]] || !J.h[0][J.cd[c]].there || !J.h[1][J.ca[c]].there) return 1;
            }
            J.p = p + o; J.end = p + n; J.acc = 0; J.left = 0; J.bad = 0;
            return 0;
        } else if (what < 0xE0u || (what > 0xEFu && what != 0xFEu)) return 1;   /* (a note about the file is passed over) */
    }
}

int lf_pic_check(const uint8_t *p, uint32_t n) { return head(p, n); }

static uint32_t bit(void)
{
    if (!J.left) {
        uint8_t b = 0;
        if (J.p >= J.end) J.bad = 1;
        else {
            b = *J.p++;
            if (b == 0xFFu) {                                   /* an FF is followed by a 0; anything else is the end, come early */
                if (J.p < J.end && *J.p == 0) J.p++;
                else { J.bad = 1; J.p = J.end; }
            }
        }
        J.acc = b; J.left = 8;
    }
    return J.acc >> --J.left & 1u;
}

static uint32_t code(const Huff *h)
{
    int32_t c = 0, first = 0, at = 0;
    for (int i = 1; i <= 16; i++) {
        c |= (int32_t)bit();
        int32_t k = h->count[i];
        if (c - first < k) return h->sym[at + c - first];
        at += k;
        first = (first + k) << 1;
        c <<= 1;
    }
    J.bad = 1;
    return 0;
}

static int32_t number(uint32_t bits)
{
    int32_t v = 0;
    if (!bits) return 0;
    for (uint32_t i = 0; i < bits; i++) v = v << 1 | (int32_t)bit();
    return v < (int32_t)1 << (bits - 1u) ? v - ((int32_t)1 << bits) + 1 : v;
}

/* one block of 8 x 8, its average carried on from the one before */
static void block(int c, int32_t *dc, uint8_t *out, int stride)
{
    int32_t f[64], g[64];
    const uint8_t *q = J.q[J.cq[c]];
    uint32_t n = code(&J.h[0][J.cd[c]]), cols = 1;
    for (int i = 0; i < 64; i++) f[i] = 0;
    if (n > 11u) { J.bad = 1; n = 0; }
    *dc += number(n);
    if (*dc < -2048 || *dc > 2047) { J.bad = 1; *dc = 0; }
    f[0] = *dc * q[0];
    for (int k = 1; k < 64 && !J.bad; k++) {
        uint32_t s = code(&J.h[1][J.ca[c]]), run = s >> 4;
        s &= 15u;
        if (!s) {
            if (run != 15u) break;
            k += 15;
            continue;
        }
        k += (int)run;
        if (k > 63 || s > 10u) { J.bad = 1; break; }
        int32_t v = number(s) * q[k];
        f[ZIG[k]] = v < -16384 ? -16384 : v > 16383 ? 16383 : v;
        cols |= 1u << (ZIG[k] & 7);
    }
    if (f[0] < -16384) f[0] = -16384;
    if (f[0] > 16383) f[0] = 16383;
    for (int u = 0; u < 8; u++)                                 /* down the columns that have anything, then across */
        for (int y = 0; y < 8; y++) {
            int32_t a = 0;
            if (cols >> u & 1u) for (int v = 0; v < 8; v++) a += f[v * 8 + u] * COS[v][y];
            a = (a + 256) >> 9;                                 /* (eight times what it is; held in, so that a made-up file cannot overflow it) */
            g[y * 8 + u] = a < -65535 ? -65535 : a > 65535 ? 65535 : a;
        }
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            int32_t a = 0;
            for (int u = 0; u < 8; u++) if (cols >> u & 1u) a += g[y * 8 + u] * COS[u][x];
            out[y * stride + x] = byte(((a + (1 << 14)) >> 15) + 128);
        }
}

/* the colour between its dots: three parts the nearest, one the next, across */
static int32_t tint(int c, int x, int y)
{
    int i = x >> 1, j = x & 1 ? i + 1 : i - 1;
    if (j < 0) j = 0;
    if (j > SRC / 2 - 1) j = SRC / 2 - 1;
    return ((3 * chroma[c][y >> 1][i] + chroma[c][y >> 1][j] + 2) >> 2) - 128;
}

int lf_pic_draw(const uint8_t *p, uint32_t n, uint16_t *out)
{
    static const uint8_t GRAIN[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int32_t dc[3] = {0, 0, 0};
    int oy = 0;
    if (head(p, n)) return 1;
    for (int my = 0; my < MCUS; my++) {
        for (int mx = 0; mx < MCUS; mx++) {
            for (int b = 0; b < 4; b++) block(0, &dc[0], &luma[(b >> 1) * 8][mx * 16 + (b & 1) * 8], MCUS * 16);
            block(1, &dc[1], &chroma[0][0][mx * 8], MCUS * 8);
            block(2, &dc[2], &chroma[1][0][mx * 8], MCUS * 8);
            if (J.bad) return 1;
        }
        int rows = SRC - my * 16 < 16 ? SRC - my * 16 : 16, last = my * 16 + rows - 1;
        if (my) for (int x = 0; x < SRC; x++) for (int k = 0; k < 3; k++) rgb[0][x][k] = rgb[16][x][k];
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < SRC; x++) {
                int32_t Y = luma[y][x], u = tint(0, x, y), v = tint(1, x, y);
                rgb[1 + y][x][0] = byte(Y + ((359 * v + 128) >> 8));
                rgb[1 + y][x][1] = byte(Y - ((88 * u + 183 * v + 128) >> 8));
                rgb[1 + y][x][2] = byte(Y + ((454 * u + 128) >> 8));
            }
        for (; oy < LF_PIC_W; oy++) {                           /* the screen's rows that lie between the rows read so far: five to six */
            int32_t a = 10 * oy - 1, y0, fy;
            if (a < 0) a = 0;
            y0 = a / 12; fy = a % 12;
            if (y0 >= SRC - 1) { y0 = SRC - 1; fy = 0; }
            if (y0 + (fy ? 1 : 0) > last) break;
            const uint8_t (*r0)[3] = (const uint8_t (*)[3])rgb[y0 - my * 16 + 1], (*r1)[3] = (const uint8_t (*)[3])rgb[y0 - my * 16 + 1 + (fy ? 1 : 0)];
            for (int ox = 0; ox < LF_PIC_W; ox++) {
                int32_t b = 10 * ox - 1, x0, fx, c[3], g = GRAIN[oy & 3][ox & 3];
                if (b < 0) b = 0;
                x0 = b / 12; fx = b % 12;
                int x1 = x0 + 1 < SRC ? x0 + 1 : x0;
                for (int k = 0; k < 3; k++)
                    c[k] = ((r0[x0][k] * (12 - fx) + r0[x1][k] * fx) * (12 - fy) + (r1[x0][k] * (12 - fx) + r1[x1][k] * fx) * fy) / 9;   /* times 16 */
                /* to the screen's 32, 64 and 32 steps, with a fine grain so that a sky does not show them */
                int32_t R = (c[0] + g * 8) >> 7, G = (c[1] + g * 4) >> 6, B = (c[2] + g * 8) >> 7;
                out[oy * LF_PIC_W + ox] = (uint16_t)((R > 31 ? 31 : R) << 11 | (G > 63 ? 63 : G) << 5 | (B > 31 ? 31 : B));
            }
        }
    }
    return 0;
}
