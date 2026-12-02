/* SPDX-License-Identifier: MPL-2.0 */
/* LoFM-1 on the FM-1: a band on a worn record, with clean drums and bass over it (the core, ../core).
 * PLAY puts the needle down and lifts it; PRESET chooses the record; K1 is FILTER (left of the middle a low pass,
 * right a high pass), K2 WOBBLE, K3 DUST, K4 CHOP (nothing yet); SAVE keeps the knobs. The screen is plain for
 * now: the picture comes later.
 * Part of the unity build, after the platform. Begun from fm1-base's template, Copyright (C) 2026 Charles Vestal.
 *
 * Two things run at once: the audio interrupt (app_render: the music) and the main loop (app_frame: the screen).
 * They meet only in single numbers: `want` and `needle` (what the main loop asks for; the interrupt moves to it)
 * and the knobs (lf_knob stores one float). */
#include "lofm.h"

#define SET_MAGIC 0x4C4F4631u            /* "LOF1" */
#define K_MAX 20                         /* a knob's steps: FILTER -K_MAX .. K_MAX, the others 0 .. K_MAX */
typedef struct {
    uint32_t magic;
    int8_t k[LF_KNOBS];                  /* FILTER, WOBBLE, DUST, CHOP */
} settings_t;
static settings_t set;
static uint8_t set_dirty;

#define TRACK lf_tracks
#define NTRACKS ((int32_t)lf_ntracks)
static const char *const KNOB[LF_KNOBS] = {"FILTER", "WOBBLE", "DUST", "CHOP"};

static volatile int32_t want;            /* the record asked for (PRESET) */
static volatile uint8_t needle;          /* PLAY: 1 the needle down */
static volatile uint8_t silent;          /* app_panic */

/* ------------------------------------------------------------------ music --- */
static int32_t playing = -1;             /* the interrupt's: the record on the turntable, -1 none */
static uint8_t was_down;
static float mbuf[2u * APP_BLOCK], gain_now;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, pkt;
    int32_t w = want;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    while (plat_midi_in(&pkt, 0))        /* (nothing listens to MIDI yet: the queue is emptied) */
        ;
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    if (needle && (!was_down || w != playing)) {     /* the needle comes down, or another record: from its start */
        playing = w;
        lf_seed(((plat_ms() ^ master_q12 << 20) * 2654435761u) | 1u);
        lf_play(TRACK[w]);
    }
    was_down = needle;
    if (!needle || silent)
        gain = 0.0f;
    if (playing >= 0 && (needle || gain_now >= 64.0f) && !silent)   /* lifted and faded out: nothing to render */
        lf_render(mbuf, (int)n);
    else
        for (i = 0; i < 2u * n; i++)
            mbuf[i] = 0.0f;
    for (i = 0; i < 2u * n; i++) {
        float s;
        if (!(i & 1u))
            gain_now += (gain - gain_now) * 0.004f;      /* MASTER, and the needle's lift, without a click */
        s = mbuf[i] * gain_now;
        lr[i] = s > 8388607.0f ? 8388607 : s < -8388607.0f ? -8388607 : (int32_t)s;
    }
}

void app_panic(void) { silent = 1; }

/* --------------------------------------------------------------- settings --- */
static void knobs_set(void)
{
    int k;
    for (k = 0; k < LF_KNOBS; k++)
        lf_knob(k, (float)set.k[k] / (float)K_MAX);
}

static void settings_load(void)
{
    int k, bad = plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC;
    for (k = 0; k < LF_KNOBS && !bad; k++)
        bad = set.k[k] > K_MAX || set.k[k] < (k == LF_FILTER ? -K_MAX : 0);
    if (bad) {
        set.magic = SET_MAGIC;
        set.k[LF_FILTER] = 0;
        set.k[LF_WOBBLE] = 7;
        set.k[LF_DUST] = 7;
        set.k[LF_CHOP] = 0;
    }
    knobs_set();
}

void app_init(void)
{
    lf_init(44100.0f, 1);
    settings_load();
}

/* --------------------------------------------------------------------- UI --- */
static uint32_t was_btn, redraw, shown_bar;
static int32_t shown_track = -1;

static void text_cat(char *d, const char *s, uint32_t room)
{
    uint32_t n = 0;
    while (d[n])
        n++;
    while (*s && n + 1u < room)
        d[n++] = *s++;
    d[n] = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = v < 0 ? (uint32_t)-v : (uint32_t)v;
    if (v < 0)
        *b++ = '-';
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) != 0);
    while (n)
        *b++ = t[--n];
    *b = 0;
}

void app_say(const char *a, const char *b)
{
    char t[48];
    if (!ann_on())
        return;
    t[0] = 0;
    text_cat(t, a ? a : "", sizeof t);
    if (b && b[0]) {
        text_cat(t, " ", sizeof t);
        text_cat(t, b, sizeof t);
    }
    ann_say(t, 0, ANN_NOW);
}

static void speak(void)                  /* a screen reader that has just started listening hears where it is */
{
    if (ann_on() && ann_where())
        app_say(APP_NAME ".", TRACK[want]->name);
    ann_tick(plat_ms());
}

static void input(void)
{
    static const uint8_t ENC[LF_KNOBS] = {EN_K1, EN_K2, EN_K3, EN_K4};
    uint32_t btn = plat_buttons(), down = btn & ~was_btn;
    int32_t e, k;
    was_btn = btn;
    if (down & 1u << B_PLAY) {
        needle = !needle;
        app_say(needle ? "PLAYING" : "STOPPED", 0);
        redraw = 1;
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        int32_t w = (want + e) % NTRACKS;
        want = w < 0 ? w + NTRACKS : w;
        app_say(TRACK[want]->name, 0);
        redraw = 1;
    }
    for (k = 0; k < LF_KNOBS; k++) {
        int32_t v, lo = k == LF_FILTER ? -K_MAX : 0;
        char t[8];
        if ((e = plat_enc(ENC[k])) == 0)
            continue;
        v = set.k[k] + e;
        v = v < lo ? lo : v > K_MAX ? K_MAX : v;
        if (v == set.k[k])
            continue;
        set.k[k] = (int8_t)v;
        set_dirty = 1;
        knobs_set();
        int_text(v, t);
        app_say(KNOB[k], t);
        redraw = 1;
    }
    if ((down & 1u << B_SAVE) && set_dirty && plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
        set_dirty = 0;
        app_say("SAVED", 0);
        redraw = 1;
    }
    (void)plat_enc(EN_SELECT);           /* (not used yet: their turns are not kept for later) */
    (void)plat_enc(EN_ALGO);
    plat_leds((needle ? 1u << B_PLAY : 0u) | (set_dirty ? 1u << B_SAVE : 0u), 0);
}

void app_input_only(void) { input(); }

static void draw(void)
{
    const LfTrack *t = TRACK[want];
    char s[24];
    int32_t k, bar = lf_bar();
    cv_begin(240, 64, C_BLACK);
    cv_text(10, 6, &FONT_B, APP_NAME, C_WHITE);
    cv_text(10, 30, &FONT_XS, t->name, C_HI);
    cv_text(10, 46, &FONT_XS, needle ? "PLAYING" : "PLAY: THE NEEDLE DOWN", needle ? C_WHITE : C_GRAY);
    if (needle && bar >= 0) {
        s[0] = 0;
        text_cat(s, "BAR ", sizeof s);
        int_text(bar + 1, s + 4);
        cv_text(230 - text_w(&FONT_XS, s), 46, &FONT_XS, s, C_GRAY);
    }
    cv_blit(0, 0);
    cv_begin(240, 120, C_BLACK);
    for (k = 0; k < LF_KNOBS; k++) {     /* each knob: its name, a track, and where it stands */
        int32_t y = 4 + k * 28, v = set.k[k], x0 = 80, w = 140;
        cv_text(10, y, &FONT_XS, KNOB[k], C_GRAY);
        cv_rect(x0, y + 5, w, 2, C_LINE);
        if (k == LF_FILTER) {
            int32_t m = x0 + w / 2, d = v * (w / 2) / K_MAX;
            cv_rect(d < 0 ? m + d : m, y + 2, d < 0 ? -d : d, 8, C_HI);
            cv_rect(m, y, 1, 12, C_WHITE);
        } else
            cv_rect(x0, y + 2, v * w / K_MAX, 8, C_HI);
    }
    cv_blit(0, 80);
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    redraw = 1;
}

void app_frame(void)
{
    uint32_t bar = (uint32_t)lf_bar();
    input();
    speak();
    if (bar != shown_bar || want != shown_track)
        redraw = 1;
    if (redraw) {
        redraw = 0;
        shown_bar = bar;
        shown_track = want;
        draw();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    static const char *const K[LF_KNOBS] = {"filter", "wobble", "dust", "chop"};
    int k;
    for (k = 0; k < LF_KNOBS; k++)
        if (!strcmp(what, K[k])) {
            *got = set.k[k];
            return 1;
        }
    if (!strcmp(what, "track"))
        *got = want;
    else if (!strcmp(what, "playing"))
        *got = needle;
    else if (!strcmp(what, "bar"))
        *got = lf_bar();
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else
        return 0;
    return 1;
}
#endif
