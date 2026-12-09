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
    /* every sample plays to its end and stops, at any pitch; one that goes round a loop keeps on, as loud the tenth
       time round as the first, with no step where it goes back, until it is let go */
    for (int s = 0; s < LF_SMP_N; s++)
        for (int p = 0; p < 3; p++) {
            LfVoice v; float peak = 0.0f, pitch = p == 0 ? 0.5f : p == 1 ? 1.0f : 1.7f;
            int n = 0, most = (int)(lf_smp[s].len * 44100.0f / (lf_smp[s].rate * pitch)) + 64;
            lf_voice_on(&v, s, 44100.0f, pitch, 1.0f, 0.5f, 1.0f);
            if (lf_smp[s].loop) {
                CHECK(lf_smp[s].loop < lf_smp[s].len, "sample %d: its loop begins past its end", s);
                int round = (int)((lf_smp[s].len - lf_smp[s].loop) * 44100.0f / (lf_smp[s].rate * pitch));
                double first = 0.0, tenth = 0.0; float was = 0.0f, step = 0.0f;
                for (; n < most + 10 * round && v.s; n++) {
                    float x = lf_voice(&v), d = x > was ? x - was : was - x;
                    if (d > step) step = d;
                    was = x;
                    if (n >= most - round && n < most) first += (double)x * x;
                    if (n >= most + 9 * round) tenth += (double)x * x;
                    if (x > peak) peak = x; if (-x > peak) peak = -x;
                }
                CHECK(v.s, "sample %d at pitch %.1f stopped while held", s, (double)pitch);
                CHECK(tenth > first * 0.7 && tenth < first * 1.4, "sample %d at pitch %.1f: round ten is not as loud as round one", s, (double)pitch);
                CHECK(step < 0.5f, "sample %d at pitch %.1f steps by %.2f", s, (double)pitch, (double)step);
                CHECK(peak > 0.3f && peak <= 1.0f, "sample %d peaks at %.3f", s, (double)peak);
                lf_voice_off(&v, 0.99f);
                for (n = 0; v.s && n < 44100; n++) lf_voice(&v);
                CHECK(!v.s, "sample %d at pitch %.1f, let go, never stopped", s, (double)pitch);
                continue;
            }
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
        /* the bars go by at the track's tempo: a bar is four beats, two in 6/8 or five in 5/4, after a 0.9 s lead-in */
        float bar = 60.0f / T->bpm * (T->steps == 12 ? 2.0f : T->steps == 20 ? 5.0f : 4.0f);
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
        /* MIDI out: start first, then the clock, six ticks a step and evenly; every note sent on is sent off, and
           the needle lifting (lf_quiet) leaves none on and stops the clock */
        {
            LfMidi m; long at = 0, last_clk = -1, gmin = 1 << 30, gmax = 0; int ons = 0, offs = 0, clks = 0, first = -1, lastst = -1, order = 1, chans = 0;
            lf_init(44100.0f, 0); lf_play(T);
            for (int i = 0; i < 30 * 44100 / 256; i++, at += 256) {
                lf_render(buf[1], 256);
                int was = -1;
                while (lf_midi(&m)) {
                    if (first < 0) first = m.st;
                    order &= m.at < 256 && (int)m.at >= was; was = m.at;
                    if (m.st == 0xF8) {
                        if (last_clk >= 0) { long g = at + m.at - last_clk; if (g < gmin) gmin = g; if (g > gmax) gmax = g; }
                        last_clk = at + m.at; clks++;
                    } else if ((m.st & 0xF0) == 0x90) { ons++; chans |= 1 << (m.st & 15); CHECK(m.d2 >= 1 && m.d2 <= 127 && m.d1 <= 127, "%s: note %d velocity %d", T->name, m.d1, m.d2); }
                    else if ((m.st & 0xF0) == 0x80) offs++;
                }
            }
            float gap = 60.0f / T->bpm / (T->steps == 12 ? 6.0f : 4.0f) / 6.0f * 44100.0f;
            CHECK(first == 0xFA, "%s: the first MIDI out is %02X, not start", T->name, first);
            CHECK(order, "%s: MIDI out of order within a render", T->name);
            CHECK(clks > 100 && (float)gmin > gap - 2.5f && (float)gmax < gap + 2.5f, "%s: %d clocks, %ld..%ld frames apart, expected %.1f", T->name, clks, gmin, gmax, (double)gap);
            CHECK(ons > 20 && chans && !(chans & ~(1 << LF_CH_KEYS | 1 << LF_CH_BASS | 1 << LF_CH_BELLS | 1 << LF_CH_DRUMS)), "%s: %d notes out, channels %x", T->name, ons, chans);
            CHECK(ons - offs == lf_sounding(), "%s: %d on, %d off, %d sounding", T->name, ons, offs, lf_sounding());
            lf_quiet();
            while (lf_midi(&m)) { if ((m.st & 0xF0) == 0x80) offs++; lastst = m.st; }
            CHECK(ons == offs && lf_sounding() == 0 && lastst == 0xFC, "%s: after the needle lifts %d on, %d off, last %02X", T->name, ons, offs, lastst);
            lf_render(buf[1], 256);
            CHECK(!lf_midi(&m), "%s: MIDI out after the needle lifted", T->name);
        }
        /* left alone (lf_once) it runs out at the end of its last section and does not come round: the clock stops,
           the notes end, and it is quiet soon after */
        {
            LfMidi m; int stop = 0, end_bar = -1, late = 0; double sum = 0.0;
            lf_init(44100.0f, 0); lf_play(T); lf_once(1);
            for (int i = 0; i < 400 * 44100 / 256 && lf_ended() < 6 * 44100; i++) {
                lf_render(buf[1], 256);
                if (!lf_ended()) end_bar = lf_bar();
                while (lf_midi(&m)) { if (m.st == 0xFC) stop++; else if (stop && m.st >= 0xF0) late++; }
                if (lf_ended() > 5 * 44100) for (int j = 0; j < 512; j++) sum += (double)buf[1][j] * buf[1][j];
            }
            CHECK(lf_ended() >= 6 * 44100 && end_bar == total - 1 && lf_loops() == 0, "%s: ran out at bar %d (loops %d), expected %d", T->name, end_bar, lf_loops(), total - 1);
            CHECK(stop == 1 && !late && lf_sounding() == 0, "%s: run out with %d stops, %d clocks after, %d notes on", T->name, stop, late, lf_sounding());
            CHECK(sum / (44100 * 2) < 1e-3, "%s: not quiet in the run-out groove (%.5f)", T->name, sum / (44100 * 2));
            lf_once(0);
        }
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
    /* CHOP's cuts are counted (lf_chops), for the picture: none while it is down, many with it right up, each at a
       slice's place */
    {
        const LfTrack *T = lf_tracks[0];
        int at = -1, n;
        lf_init(44100.0f, 0); lf_play(T);
        for (int i = 0; i < 12 * 44100 / 256; i++) lf_render(buf[1], 256);
        CHECK(lf_chops(&at) == 0, "nothing chopped, and %d cuts counted", lf_chops(0));
        lf_knob(LF_CHOP, 1.0f);
        for (int i = 0; i < 30 * 44100 / 256; i++) {
            lf_render(buf[1], 256);
            lf_chops(&at);
            CHECK(at >= 0 && at < T->steps, "a cut at place %d of %d", at, T->steps);
        }
        n = lf_chops(0);
        CHECK(n >= 20, "CHOP right up for 30 s, and only %d cuts", n);
        lf_knob(LF_CHOP, 0.0f);
        for (int i = 0; i < 2 * 44100 / 256; i++) lf_render(buf[1], 256);
        n = lf_chops(0);
        for (int i = 0; i < 10 * 44100 / 256; i++) lf_render(buf[1], 256);
        CHECK(lf_chops(0) == n, "CHOP down again, and %d more cuts", lf_chops(0) - n);
    }
    printf(fails ? "core: %d FAILED\n" : "core: as expected\n", fails);
    return fails != 0;
}
