/* SPDX-License-Identifier: GPL-3.0-only */
/* Renders a LoFM-1 track to a WAV, for listening and measuring: from the needle's landing, through every section,
   `rounds` times round its loop, then the record alone for a moment.
   render OUT.wav [track] [rounds] [seed] [filter wobble dust] [parts]      render --list */
#include "../../core/lofm.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void le(FILE *f, uint32_t v, int n) { for (int i = 0; i < n; i++) fputc((int)(v >> (8 * i)) & 255, f); }

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--list")) {
        for (int i = 0; i < lf_ntracks; i++) printf("%d\t%s\t%s\n", i, lf_tracks[i]->name, lf_tracks[i]->credit);
        return 0;
    }
    if (argc < 2) { fprintf(stderr, "usage: render OUT.wav [track] [rounds] [seed] [filter wobble dust] [parts] [hands.txt]\n  hands.txt, a line a touch: SECONDS chop 0..1 | SECONDS key 0..15 1|0 | SECONDS move 0..9 1|0 | SECONDS knob 0..3 V\n"); return 2; }
    int ti = argc > 2 ? atoi(argv[2]) : 0, rounds = argc > 3 ? atoi(argv[3]) : 1;
    if (ti < 0 || ti >= lf_ntracks) { fprintf(stderr, "no track %d (0..%d)\n", ti, lf_ntracks - 1); return 2; }
    const LfTrack *t = lf_tracks[ti];
    const float sr = 44100.0f;
    lf_init(sr, argc > 4 ? (uint32_t)strtoul(argv[4], NULL, 0) : 0);
    if (argc > 5) lf_knob(LF_FILTER, (float)atof(argv[5]));
    if (argc > 6) lf_knob(LF_WOBBLE, (float)atof(argv[6]));
    if (argc > 7) lf_knob(LF_DUST, (float)atof(argv[7]));
    unsigned band = argc > 8 ? (unsigned)atoi(argv[8]) : LF_P_ALL;   /* 1 keys, 2 bass, 4 drums, 8 tune, 16 bells */
    lf_parts(band);
    lf_play(t);
    static struct { float at; char what; int a; float v; } hand[512];
    int n_hand = 0, next_hand = 0;
    if (argc > 9) {
        FILE *h = fopen(argv[9], "r");
        char line[128], w[16];
        if (!h) { perror(argv[9]); return 1; }
        while (n_hand < 512 && fgets(line, sizeof line, h)) {
            float at, v = 0, v2 = 0;
            int got = sscanf(line, "%f %15s %f %f", &at, w, &v, &v2);
            if (got < 3 || line[0] == '#') continue;
            hand[n_hand].at = at; hand[n_hand].what = w[0] == 'k' && w[1] == 'n' ? 'n' : w[0];
            hand[n_hand].a = (int)v; hand[n_hand].v = got > 3 ? v2 : v;
            n_hand++;
        }
        fclose(h);
    }
    FILE *f = fopen(argv[1], "wb");
    if (!f) { perror(argv[1]); return 1; }
    for (int i = 0; i < 44; i++) fputc(0, f);
    float lr[512]; uint32_t frames = 0; int tail = 0;
    double peak = 0, sum = 0; long clipped = 0;
    while (tail < (int)(sr * 2.5f) / 256 && frames < 44100u * 900u) {
        if (lf_loops() >= rounds) { lf_parts(0); tail++; }
        while (next_hand < n_hand && hand[next_hand].at * sr <= (float)frames) {
            switch (hand[next_hand].what) {
            case 'c': lf_knob(LF_CHOP, hand[next_hand].v); break;
            case 'k': lf_slice(hand[next_hand].a, hand[next_hand].v != 0); break;
            case 'm': lf_move(hand[next_hand].a, hand[next_hand].v != 0); break;
            case 'n': lf_knob(hand[next_hand].a, hand[next_hand].v); break;
            }
            next_hand++;
        }
        lf_render(lr, 256);
        for (int i = 0; i < 512; i++) {
            double x = lr[i]; if (x > 1) x = 1; if (x < -1) x = -1;
            if (x > 0.999 || x < -0.999) clipped++;
            if (x > peak) peak = x; if (-x > peak) peak = -x;
            sum += x * x;
            int v = (int)(x * 32767.0); le(f, (uint32_t)(v & 0xFFFF), 2);
        }
        frames += 256;
    }
    uint32_t bytes = frames * 4;
    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f); le(f, 36 + bytes, 4); fwrite("WAVEfmt ", 1, 8, f); le(f, 16, 4); le(f, 1, 2); le(f, 2, 2);
    le(f, 44100, 4); le(f, 44100 * 4, 4); le(f, 4, 2); le(f, 16, 2); fwrite("data", 1, 4, f); le(f, bytes, 4);
    fclose(f);
    printf("%s: %s, %.1f s, peak %.3f, rms %.3f, %ld clipped\n", argv[1], t->name, frames / sr, peak,
           sqrt(sum / (frames * 2.0)), clipped);
    return 0;
}
