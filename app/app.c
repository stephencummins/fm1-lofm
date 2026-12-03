/* SPDX-License-Identifier: MPL-2.0 */
/* LoFM-1 on the FM-1: a band on a worn record, with clean drums and bass over it (the core, ../core).
 * PLAY puts the needle down and lifts it; PRESET chooses the record; K1 is FILTER (left of the middle a low pass,
 * right a high pass), K2 WOBBLE, K3 DUST, K4 CHOP (the record cut up by itself, more and more); SELECT is the tempo; SAVE keeps the knobs.
 * The sixteen white keys are the last two bars in sixteen slices: one held plays its slice over, several held play in
 * turn. The black keys are the moves (MOVE[], left to right). The screen is the track's
 * picture (../core/lf_scene.c), as on an old television: WOBBLE bends it, DUST snows on it. A line of words comes
 * along the bottom for a moment when something is changed. ALGO turns the numbers on and off: the audio's share of
 * its time, the most it has been since PLAY, and the drop-outs since switch-on.
 * Part of the unity build, after the platform. Begun from fm1-base's template, Copyright (C) 2026 Charles Vestal.
 *
 * Two things run at once: the audio interrupt (app_render: the music) and the main loop (app_frame: the screen).
 * They meet only in single numbers: `want` and `needle` (what the main loop asks for; the interrupt moves to it)
 * and the knobs (lf_knob stores one float). */
#include "lofm.h"
#include "lf_scene.h"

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
static volatile uint32_t hands;          /* the keys held, as plat_keys gives them: the main loop writes, the interrupt reads */
static volatile uint32_t midi_hands;     /* and the keys held over MIDI (notes 53 .. 79 are the FM-1's own 27): the interrupt's */
static int32_t tempo;                    /* SELECT: -8 .. 8, a fortieth faster or slower a click; not kept */
#define CC0 20u                          /* the knobs over MIDI: CC 20 FILTER (64 the middle), 21 WOBBLE, 22 DUST, 23 CHOP */
#define CC_MOVE 30u                      /* the moves: CC 30 TAPE STOP .. 39 SPIN BACK (MOVE[]'s order), 64 and over is down */
/* MIDI in: a program change chooses the record; CC 20-23 turn the knobs; start, continue and stop are PLAY; notes
 * 53-79 are the keys, and CC 30-39 are the ten moves. Out, on channel 1: the same CCs when a knob is turned here, a program change with PRESET. */
static const uint8_t WHITE[16] = PLAT_WHITE_KEYS, BLACK[11] = PLAT_BLACK_KEYS;
static const char *const MOVE[LF_MOVES] = {"TAPE STOP", "HALF SPEED", "BACKWARDS", "STUTTER", "NO DRUMS", "NO BASS",
                                           "KEYS ALONE", "SLEIGH BELLS", "SKIP", "SPIN BACK"};

/* ------------------------------------------------------------------ music --- */
static int32_t playing = -1;             /* the interrupt's: the record on the turntable, -1 none */
static uint8_t was_down;
static uint32_t hands_was;               /* the interrupt's: the keys it has told the chopper of */
static float mbuf[2u * APP_BLOCK], gain_now;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, pkt;
    int32_t w;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t whole = (pkt >> 8) & 0xFFu, st = whole & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        if (whole == 0xFAu || whole == 0xFBu)
            needle = 1;
        else if (whole == 0xFCu)
            needle = 0;
        else if (st == 0xC0u && d1 < (uint32_t)NTRACKS)
            want = (int32_t)d1;
        else if (st == 0xB0u && d1 >= CC0 && d1 < CC0 + LF_KNOBS) {
            int32_t k = (int32_t)(d1 - CC0), v = k == LF_FILTER ? ((int32_t)d2 - 64) * K_MAX / 63 : (int32_t)d2 * K_MAX / 127;
            set.k[k] = (int8_t)(v < -K_MAX ? -K_MAX : v > K_MAX ? K_MAX : v);
            lf_knob((int)k, (float)set.k[k] / (float)K_MAX);
        } else if (st == 0xB0u && d1 >= CC_MOVE && d1 < CC_MOVE + LF_MOVES) {      /* a move, as its black key */
            if (d2 >= 64u)
                midi_hands |= 1u << BLACK[d1 - CC_MOVE];
            else
                midi_hands &= ~(1u << BLACK[d1 - CC_MOVE]);
        } else if ((st == 0x90u || st == 0x80u) && d1 >= 53u && d1 < 53u + 27u) {
            if (st == 0x90u && d2)
                midi_hands |= 1u << (d1 - 53u);
            else
                midi_hands &= ~(1u << (d1 - 53u));
        }
    }
    w = want;
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    if (needle && (!was_down || w != playing)) {     /* the needle comes down, or another record: from its start */
        playing = w;
        lf_seed(((plat_ms() ^ master_q12 << 20) * 2654435761u) | 1u);
        lf_play(TRACK[w]);
        hands_was = 0;                   /* (a key held through it is a key pressed again) */
    }
    if (playing >= 0) {                  /* the keys: only what has changed */
        uint32_t h = hands | midi_hands, ch = h ^ hands_was, k;
        hands_was = h;
        for (k = 0; ch && k < 16u; k++)
            if (ch >> WHITE[k] & 1u)
                lf_slice((int)k, (int)(h >> WHITE[k] & 1u));
        for (k = 0; ch && k < LF_MOVES; k++)
            if (ch >> BLACK[k] & 1u)
                lf_move((int)k, (int)(h >> BLACK[k] & 1u));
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
static uint32_t was_btn;
static uint32_t load_now, load_peak, load_at;   /* the audio's share of its time, in percent: now, and the most seen */
#define STRIP 24u                        /* the picture goes to the screen in strips of this many lines */
/* Two strips, used in turn: lcd_blit only STARTS sending one (the FM-1 sends it in the background, and waits for
 * it at the next blit), so the strip just sent must be left alone while the next is drawn. */
static uint16_t strips[2][240u * STRIP] PLAT_POOL;
static uint16_t *strip = strips[0];
static LfView view;
static uint32_t view_ms, said_until;     /* said_until: the words stay till then (plat_ms) */
static int32_t said_knob = -1;
static char said[28];
static uint8_t numbers = 1;              /* the load along the bottom (ALGO): on while it is being measured */

static void say_on_screen(const char *a, int32_t knob)
{
    uint32_t n = 0;
    for (; a[n] && n + 1u < sizeof said; n++)
        said[n] = a[n];
    said[n] = 0;
    said_knob = knob;
    said_until = plat_ms() + 2500u;
}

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
    uint32_t btn = plat_buttons(), down = btn & ~was_btn, keys = plat_keys(), struck = keys & ~hands;
    int32_t e, k;
    was_btn = btn;
    hands = keys;
    for (k = 0; struck && k < LF_MOVES; k++)
        if (struck >> BLACK[k] & 1u) {
            app_say(MOVE[k], 0);
            say_on_screen(MOVE[k], -1);
        }
    if (down & 1u << B_PLAY) {
        needle = !needle;
        app_say(needle ? "PLAYING" : "STOPPED", 0);
        say_on_screen(TRACK[want]->name, -1);
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        int32_t w = (want + e) % NTRACKS;
        want = w < 0 ? w + NTRACKS : w;
        plat_midi_out(0x0Cu | 0xC0u << 8 | (uint32_t)want << 16);
        app_say(TRACK[want]->name, 0);
        say_on_screen(TRACK[want]->name, -1);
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
        plat_midi_out(0x0Bu | 0xB0u << 8 | (CC0 + (uint32_t)k) << 16 | (uint32_t)(k == LF_FILTER ? 64 + v * 63 / K_MAX : v * 127 / K_MAX) << 24);
        int_text(v, t);
        app_say(KNOB[k], t);
        say_on_screen(KNOB[k], k);
    }
    if ((down & 1u << B_SAVE) && set_dirty && plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
        set_dirty = 0;
        app_say("SAVED", 0);
        say_on_screen("SAVED", -1);
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {    /* SELECT: the tempo, a fortieth a click */
        int32_t v = tempo + e;
        char t[8], line[20];
        v = v < -8 ? -8 : v > 8 ? 8 : v;
        if (v != tempo) {
            tempo = v;
            lf_speed(1.0f + 0.025f * (float)v);
            int_text((int32_t)(TRACK[want]->bpm * (1.0f + 0.025f * (float)v) + 0.5f), t);
            line[0] = 0;
            text_cat(line, "TEMPO ", sizeof line);
            text_cat(line, t, sizeof line);
            app_say("TEMPO", t);
            say_on_screen(line, -1);
        }
    }
    if (plat_enc(EN_ALGO) != 0)
        numbers = !numbers;
    plat_leds((needle ? 1u << B_PLAY : 0u) | (set_dirty ? 1u << B_SAVE : 0u), 0);
}

void app_input_only(void) { input(); }

/* what the picture is shown: the time, the beat, the slice playing, the knobs */
static void look(void)
{
    const LfTrack *t = TRACK[want];
    uint32_t now = plat_ms();
    float dt = (float)(now - view_ms) * 0.001f;
    uint32_t h = hands | midi_hands, k;
    int32_t bar = lf_bar();
    view_ms = now;
    if (dt > 0.25f)
        dt = 0.25f;
    view.shot = t->shot;
    view.t += dt;
    if (view.t > 4096.0f)
        view.t -= 4096.0f;
    view.slots = t->steps;
    view.wobble = (float)set.k[LF_WOBBLE] / (float)K_MAX;
    view.dust = (float)set.k[LF_DUST] / (float)K_MAX;
    view.filter = (float)set.k[LF_FILTER] / (float)K_MAX;
    view.held = 0;
    for (k = 0; k < 16u; k++)                /* the keys held: their bulbs */
        if (h >> WHITE[k] & 1u)
            view.held |= 1u << k % t->steps;
    view.out = ((h >> BLACK[LF_M_NODRUMS] | h >> BLACK[LF_M_ALONE]) & 1u ? 1 : 0) | ((h >> BLACK[LF_M_NOBASS] | h >> BLACK[LF_M_ALONE]) & 1u ? 2 : 0);
    view.stopped += ((h >> BLACK[LF_M_STOP] & 1u ? 1.0f : 0.0f) - view.stopped) * (dt * 6.0f > 1.0f ? 1.0f : dt * 6.0f);
    if (needle && playing == want && bar >= 0) {
        view.beat = lf_beat();               /* the music as it is heard: a slice again, backwards, stopped */
        view.slot = lf_slot();
        view.kick = lf_kick();
        view.section = lf_section() + lf_loops();
    } else {
        view.slot = -1;
        view.kick = 0.0f;
        if (!needle)
            view.section = 0;
    }
}

/* the last strip, with words on it: the track's name or the knob just turned; or the numbers */
static void words_strip(void)
{
    uint32_t i;
    int32_t k;
    char s[40];
    int talking = !needle || (int32_t)(said_until - plat_ms()) > 0;
    cv_begin(240, STRIP, 0);
    for (i = 0; i < 240u * STRIP; i++)       /* the picture behind the words, darker */
        cv_px[i] = swap16((uint16_t)((strip[i] & 0xF7DEu) >> 1));   /* (the screen's pixels are high byte first) */
    if (talking) {
        cv_text(16, 5, &FONT_XS, said[0] ? said : TRACK[want]->name, C_WHITE);
        if (said_knob >= 0 && said[0]) {     /* a knob: a track, and where it stands */
            int32_t v = set.k[said_knob], x0 = 110, w = 110;
            cv_rect(x0, 11, w, 2, C_LINE);
            if (said_knob == LF_FILTER) {
                int32_t m = x0 + w / 2, d = v * (w / 2) / K_MAX;
                cv_rect(d < 0 ? m + d : m, 8, d < 0 ? -d : d, 8, C_HI);
                cv_rect(m, 6, 1, 12, C_WHITE);
            } else
                cv_rect(x0, 8, v * w / K_MAX, 8, C_HI);
        }
    } else {
        s[0] = 0;
        text_cat(s, "LOAD ", sizeof s);
        for (k = 0; s[k]; k++)
            ;
        int_text((int32_t)load_now, s + k);
        text_cat(s, "%  MOST ", sizeof s);
        for (k = 0; s[k]; k++)
            ;
        int_text((int32_t)load_peak, s + k);
        text_cat(s, "%  DROPS ", sizeof s);
        for (k = 0; s[k]; k++)
            ;
        int_text((int32_t)plat_xruns(), s + k);
        cv_text(16, 5, &FONT_XS, s, plat_xruns() ? C_HI : C_WHITE);
    }
    lcd_blit(0, 240u - STRIP, 240, STRIP, cv_px);
}

#ifdef PLAT_HOST
/* The simulator's screen takes a strip at once, so it cannot show a strip spoiled while the FM-1 would still be
 * sending it. Here each strip is summed when it is sent and again when the FM-1 would have done with it. */
static const uint16_t *sent;
static uint32_t sent_sum, torn;
static uint32_t strip_sum(const uint16_t *p)
{
    uint32_t i, h = 0;
    for (i = 0; i < 240u * STRIP; i++)
        h = h * 31u + p[i];
    return h;
}
static void sent_done(void)
{
    if (sent && strip_sum(sent) != sent_sum)
        torn++;
    sent = 0;
}
#define SENT(p) (sent = (p), sent_sum = strip_sum(p))
#else
#define sent_done()
#define SENT(p)
#endif

static void draw(void)
{
    uint32_t y, i;
    int words = !needle || numbers || (int32_t)(said_until - plat_ms()) > 0;
    look();
    for (y = 0; y < 240u; y += STRIP) {
        strip = strips[y / STRIP & 1u];      /* (ten strips: the first of a picture is never the last one's) */
        lf_scene_rows(&view, strip, (int)y, (int)STRIP);
        sent_done();                         /* (the FM-1 waits here for the strip before) */
        if (words && y == 240u - STRIP)
            words_strip();
        else {
            for (i = 0; i < 240u * STRIP; i++)   /* the screen's pixels are high byte first */
                strip[i] = swap16(strip[i]);
            lcd_blit(0, y, 240, STRIP, strip);
            SENT(strip);
        }
    }
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    view_ms = plat_ms();
    said[0] = 0;
}

void app_frame(void)
{
    uint32_t now = plat_ms();
    input();
    if (now - load_at >= 500u) {             /* twice a second: the load, and the most it has been since PLAY */
        uint32_t l = plat_cpu_pct();
        load_at = now;
        if (!needle)
            load_peak = 0;
        else if (l > load_peak)
            load_peak = l;
        load_now = l;
    }
    speak();
    if (!needle && (int32_t)(said_until - now) <= 0)
        said[0] = 0;                         /* at rest the words are the record's name */
    draw();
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
    else if (!strcmp(what, "load"))
        *got = (int)load_peak;
    else if (!strcmp(what, "lasttrack"))
        *got = want == NTRACKS - 1;
    else if (!strcmp(what, "shot"))
        *got = view.shot;
    else if (!strcmp(what, "slot"))
        *got = lf_slot();
    else if (!strcmp(what, "hands"))
        *got = (int)hands_was;
    else if (!strcmp(what, "tempo"))
        *got = (int)tempo;
#ifdef PLAT_HOST
    else if (!strcmp(what, "torn"))
        *got = (int)torn;
#endif
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else
        return 0;
    return 1;
}
#endif
