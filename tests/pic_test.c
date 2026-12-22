/* SPDX-License-Identifier: GPL-3.0-only */
/* The smooth covers' reader (core/lf_pic.h):  pic_test FILE.jpg FILE.rgb ...
   FILE.rgb is the same picture as Pillow has it, 240 x 240: ours must be close to it. Then thousands of spoiled files, each
   in a block of exactly its size, with the sanitizers on: refused or drawn, but never a read or a write outside. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lf_pic.h"
#define PX (LF_PIC_W * LF_PIC_W)
static uint32_t seed = 4711u;
static uint32_t rnd(void) { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
static uint32_t load(const char *name, uint8_t *b, uint32_t most)
{
    FILE *f = fopen(name, "rb");
    if (!f) { printf("FAIL: no file %s\n", name); exit(1); }
    uint32_t n = (uint32_t)fread(b, 1, most, f);
    fclose(f);
    return n;
}
int main(int argc, char **argv)
{
    static uint8_t file[65536], want[3 * PX];
    uint16_t *out = malloc(2 * PX);
    int bad = 0, no = 0, yes = 0;
    if (argc < 3) return 1;
    for (int i = 1; i + 1 < argc; i += 2) {
        uint32_t n = load(argv[i], file, sizeof file);
        double sum = 0; int worst = 0;
        if (load(argv[i + 1], want, sizeof want) != sizeof want || lf_pic_check(file, n) || lf_pic_draw(file, n, out)) { printf("FAIL: %s is not drawn\n", argv[i]); return 1; }
        for (int p = 0; p < PX; p++) {
            int c[3] = { (out[p] >> 11) * 255 / 31, (out[p] >> 5 & 63) * 255 / 63, (out[p] & 31) * 255 / 31 };
            for (int k = 0; k < 3; k++) { int d = abs(c[k] - want[3 * p + k]); sum += d; if (d > worst) worst = d; }
        }
        sum /= 3.0 * PX;
        printf("pic: %s: %.2f of 255 from Pillow's on average, %d at most\n", strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i], sum, worst);
        if (sum > 4.0) { printf("FAIL: too far from it\n"); bad = 1; }
        for (int round = 0; round < 3000; round++) {
            uint32_t m = round % 5 ? n : rnd() % (n + 1u);
            uint8_t *w = malloc(m ? m : 1);
            memcpy(w, file, m);
            for (int c = 1 + (int)(rnd() % 4u); c && m; c--) {
                uint32_t at = rnd() % (round & 1 && m > 640u ? 640u : m);      /* half of them in the tables */
                w[at] = rnd() & 1u ? (uint8_t)rnd() : (uint8_t)(w[at] ^ 1u << rnd() % 8u);
            }
            if (lf_pic_draw(w, m, out)) no++; else yes++;
            free(w);
        }
    }
    printf("pic: spoiled files: %d refused, %d drawn, none read past its end\n", no, yes);
    free(out);
    return bad;
}
