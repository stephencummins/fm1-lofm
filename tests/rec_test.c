/* SPDX-License-Identifier: GPL-3.0-only */
/* A record's file (core/lf_rec.h) against the track it was made from, and against files that are wrong:
     rec_test FILE.lfr ...     the files in the order of lf_tracks
   1. every file opens, and plays sample for sample what its track does;
   2. a file cut short, at an odd address, or with a wrong sum is refused;
   3. thousands of files with a few bytes changed (their sums made right again, so the reader has to judge them):
      each is refused or plays without a fault. Built with the sanitizers, a read outside the file stops the test. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lf_rec.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static uint32_t seed = 12345u;
static uint32_t rnd(void) { seed = seed * 1664525u + 1013904223u; return seed >> 8; }

static void play(const LfTrack *t, float *out, int frames)
{
    lf_init(44100.0f, 0);
    lf_knob(LF_WOBBLE, 0.4f); lf_knob(LF_DUST, 0.3f); lf_knob(LF_CHOP, 0.5f);
    lf_play(t);
    for (int done = 0; done < frames; done += 256) lf_render(out + 2 * done, frames - done < 256 ? frames - done : 256);
}

int main(int argc, char **argv)
{
    enum { SECS = 25, FRAMES = SECS * 44100 };
    float *a = malloc(sizeof(float) * 2 * FRAMES), *b = malloc(sizeof(float) * 2 * FRAMES);
    static LfRec rec;
    int opened = 0, refused = 0, played = 0;
    CHECK(argc - 1 == lf_ntracks, "%d files for %d tracks", argc - 1, lf_ntracks);
    for (int i = 1; i < argc && i - 1 < lf_ntracks; i++) {
        FILE *f = fopen(argv[i], "rb");
        if (!f) { CHECK(0, "no file %s", argv[i]); continue; }
        uint8_t *file = malloc(LF_REC_MAX + 16);
        uint32_t n = (uint32_t)fread(file, 1, LF_REC_MAX + 16, f);
        fclose(f);
        const LfTrack *T = lf_tracks[i - 1];
        int e = lf_rec_open(file, n, &rec);
        CHECK(e == 0, "%s: not opened (%d)", argv[i], e);
        if (e) { free(file); continue; }
        opened++;
        CHECK(!strcmp(rec.track.name, T->name) && !strcmp(rec.track.credit, T->credit), "%s: its name or credit", argv[i]);
        CHECK(rec.len == n, "%s: %u bytes, says %u", argv[i], n, rec.len);
        play(T, a, FRAMES); play(&rec.track, b, FRAMES);
        CHECK(!memcmp(a, b, sizeof(float) * 2 * FRAMES), "%s: does not play as its track does", T->name);
        /* 2. cut short, moved to an odd address, a wrong sum */
        for (uint32_t cut = 0; cut < n; cut += 1 + n / 97) CHECK(lf_rec_open(file, cut, &rec) != 0, "%s: opened with %u of %u bytes", T->name, cut, n);
        { uint8_t *odd = malloc(n + 2); memcpy(odd + 1, file, n); CHECK(lf_rec_open(odd + 1, n, &rec) == LF_REC_E_MAGIC, "odd address taken"); free(odd); }
        { uint8_t *w = malloc(n); memcpy(w, file, n); w[n / 2] ^= 0x10; CHECK(lf_rec_open(w, n, &rec) == LF_REC_E_CRC, "%s: a changed byte not noticed", T->name); free(w); }
        /* 3. changed files with right sums */
        for (int round = 0; round < 4000; round++) {
            uint8_t *w = malloc(n);                         /* exactly n: a read past it is a fault the sanitizer sees */
            memcpy(w, file, n);
            int changes = 1 + (int)(rnd() % 4u);
            for (int c = 0; c < changes; c++) {
                uint32_t at = 12u + rnd() % (n - 12u);
                if (round & 1) at = 12u + rnd() % 60u;       /* half of them in the header and the first tables */
                if (at >= n) at = n - 1;
                switch (rnd() % 4u) { case 0: w[at] = (uint8_t)rnd(); break; case 1: w[at] ^= (uint8_t)(1u << rnd() % 8u); break;
                                      case 2: w[at] = 0xFF; break; default: w[at] = 0; }
            }
            if (round % 7 == 0) { uint32_t nl = 44u + rnd() % (n - 43u); w[4] = (uint8_t)nl; w[5] = (uint8_t)(nl >> 8); }
            uint32_t len = (uint32_t)w[4] | (uint32_t)w[5] << 8;
            if (len >= 12 && len <= n) { uint32_t c = lf_crc32(w + 12, len - 12); w[8] = (uint8_t)c; w[9] = (uint8_t)(c >> 8); w[10] = (uint8_t)(c >> 16); w[11] = (uint8_t)(c >> 24); }
            if (lf_rec_open(w, n, &rec)) refused++;
            else {
                played++;
                lf_init(44100.0f, 0); lf_knob(LF_CHOP, 0.6f); lf_play(&rec.track);
                for (int k = 0; k < 60; k++) { lf_render(a, 256); for (int j = 0; j < 512; j++) if (!(a[j] >= -4.0f && a[j] <= 4.0f)) { CHECK(0, "%s: a changed file plays %g", T->name, (double)a[j]); k = 60; break; } }
                lf_play(lf_tracks[0]);                       /* nothing of w is used after it is freed */
            }
            free(w);
        }
        free(file);
    }
    printf("records: %d of %d play as their tracks; changed files: %d refused, %d played without a fault\n", opened, lf_ntracks, refused, played);
    return bad ? 1 : 0;
}
