/* SPDX-License-Identifier: GPL-3.0-only */
/* The core's checks, with no hardware and no simulator: tests/run_tests.sh builds and runs it. */
#include "../core/lofm.h"
#include "../core/lf_smp.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static float buf[2][44100 * 2 * 12];

static int render(const LfTrack *t, uint32_t seed, float *out, int secs)   /* -> the bar it reached */
{
    lf_init(44100.0f, seed);
    lf_play(t);
    for (int i = 0; i < secs * 44100 / 256; i++) lf_render(out + i * 512, 256);
    return lf_bar();
}

int main(void)
{
    /* every sample plays to its end and stops, at any pitch */
    for (int s = 0; s < LF_SMP_N; s++)
        for (int p = 0; p < 3; p++) {
            LfVoice v; float peak = 0.0f, pitch = p == 0 ? 0.5f : p == 1 ? 1.0f : 1.7f;
            int n = 0, most = (int)(lf_smp[s].len * 44100.0f / (lf_smp[s].rate * pitch)) + 64;
            lf_voice_on(&v, s, 44100.0f, pitch, 1.0f, 0.5f, 1.0f);
            while (v.s && n < most * 2) { float x = lf_voice(&v); if (x > peak) peak = x; if (-x > peak) peak = -x; n++; }
            CHECK(!v.s, "sample %d at pitch %.1f never ended", s, (double)pitch);
            CHECK(n <= most, "sample %d at pitch %.1f ran %d frames, expected at most %d", s, (double)pitch, n, most);
            CHECK(peak > 0.3f && peak <= 1.0f, "sample %d peaks at %.3f", s, (double)peak);
        }
    /* a note let go fades and stops */
    { LfVoice v; int n = 0; lf_voice_on(&v, LF_PIANO_57, 44100.0f, 1.0f, 1.0f, 0.5f, 1.0f);
      for (int i = 0; i < 4410; i++) lf_voice(&v);
      lf_voice_off(&v, 1.0f - 1.0f / (0.2f * 44100.0f));
      while (v.s && n < 88200) { lf_voice(&v); n++; }
      CHECK(!v.s && n > 4410 && n < 66150, "a piano note let go rang for %d frames", n); }
    CHECK(lf_ntracks >= 3, "only %d tracks", lf_ntracks);
    for (int ti = 0; ti < lf_ntracks; ti++) {
        const LfTrack *T = lf_tracks[ti];
        const int secs = 12, n = secs * 44100 / 256 * 512;
        /* seed 0 is the same playing every time; another seed is another playing */
        int b0 = render(T, 0, buf[0], secs), b1 = render(T, 0, buf[1], secs);
        CHECK(b0 == b1 && !memcmp(buf[0], buf[1], (size_t)n * sizeof(float)), "%s: seed 0 gave two different playings", T->name);
        render(T, 7, buf[1], secs);
        CHECK(memcmp(buf[0], buf[1], (size_t)n * sizeof(float)), "%s: seed 7 gave the same playing as seed 0", T->name);
        /* the bars go by at the track's tempo: a bar is four beats, or two in 6/8, after a 0.9 s lead-in */
        float bar = 60.0f / T->bpm * (T->steps == 12 ? 2.0f : 4.0f);
        int want = (int)(((float)(secs * 44100 / 256 * 256) / 44100.0f - 0.9f) / bar);
        CHECK(b0 == want, "%s: at bar %d after %d s, expected %d", T->name, b0, secs, want);
        /* it goes through its sections in order and comes round to its loop, at the bar the sections add up to */
        int total = 0, seen = 0, last = -1, ok = 1, round_bar = -1;
        for (int i = 0; i < T->n_sections; i++) total += T->section[i].bars;
        lf_init(44100.0f, 0); lf_play(T);
        for (int i = 0; i < 400 * 44100 / 256 && lf_loops() < 1; i++) {
            lf_render(buf[1], 256);
            if (lf_bar() >= 0 && lf_loops() < 1 && lf_section() != last) { ok &= lf_section() == seen; seen++; last = lf_section(); }
            round_bar = lf_bar();
        }
        CHECK(lf_loops() == 1 && round_bar == total, "%s: came round at bar %d, expected %d", T->name, round_bar, total);
        CHECK(ok && seen == T->n_sections && lf_section() == T->loop_to, "%s: sections out of order (%d seen, at %d)", T->name, seen, lf_section());
        /* it never leaves -1..1, whatever the knobs, and it is never silent */
        for (int k = 0; k < 4; k++) {
            lf_init(44100.0f, 0);
            lf_knob(LF_FILTER, k == 1 ? -1.0f : k == 2 ? 1.0f : 0.0f);
            lf_knob(LF_WOBBLE, k == 3 ? 1.0f : 0.35f); lf_knob(LF_DUST, k == 3 ? 1.0f : 0.35f);
            lf_play(T);
            float peak = 0.0f; double sum = 0.0;
            for (int i = 0; i < 40 * 44100 / 256; i++) {
                lf_render(buf[1], 256);
                for (int j = 0; j < 512; j++) {
                    float x = buf[1][j];
                    CHECK(x == x, "%s: not a number", T->name);
                    if (x > peak) peak = x; if (-x > peak) peak = -x;
                    sum += (double)x * x;
                }
            }
            CHECK(peak <= 1.0f, "%s, knobs %d: peak %.3f", T->name, k, (double)peak);
            CHECK(sum / (40 * 44100 * 2) > 1e-6, "%s, knobs %d: silent", T->name, k);
        }
    }
    printf(fails ? "core: %d FAILED\n" : "core: as expected\n", fails);
    return fails != 0;
}
