/* SPDX-License-Identifier: MPL-2.0 */
/* Lo-FM on the FM-1: a band on a worn record, with clean drums and bass over it (the core, ../core).
 * PLAY puts the needle down and lifts it; PRESET chooses the record (left alone, the records follow one another,
 * unless REC is on: then this record comes round for ever); K1 is FILTER (left of the middle a low pass,
 * right a high pass), K2 WOBBLE, K3 DUST, K4 CHOP (the record cut up by itself, more and more); SELECT is the tempo; SAVE keeps the knobs for this record.
 * The sixteen white keys are the last two bars in sixteen slices: one held plays its slice over, several held play in
 * turn. The black keys are the moves (MOVE[], left to right). The screen is the track's
 * picture (../core/lf_scene.c), as on an old television: WOBBLE bends it, DUST snows on it. A line of words comes
 * along the bottom for a moment when something is changed. ALGO turns through the tips (TIPS[]): a page of words
 * over the picture, the welcome at every switch-on; any other touch puts them away. The last page is the numbers:
 * the audio's share of its time, the most it has been since PLAY, and the drop-outs since switch-on.
 * Part of the unity build, after the platform. Begun from fm1-base's template, Copyright (C) 2026 Charles Vestal.
 *
 * Two things run at once: the audio interrupt (app_render: the music) and the main loop (app_frame: the screen).
 * They meet only in single numbers: `want` and `needle` (what the main loop asks for; the interrupt moves to it)
 * and the knobs (lf_knob stores one float). */
#include "lofm.h"
#include "lf_scene.h"
#include "lf_pic.h"

#define SET_MAGIC 0x4C4F4632u            /* "LOF2" */
#define K_MAX 20                         /* a knob's steps: FILTER -K_MAX .. K_MAX, the others 0 .. K_MAX */
#define NKEPT 24                         /* records that may have knobs kept: the pack is smaller (settings_load checks) */
typedef struct {
    uint32_t magic;
    struct {
        uint32_t id;                     /* the record, by its name (record_id): 0 none. Not its place in the pack, which may change */
        int8_t k[LF_KNOBS];              /* FILTER, WOBBLE, DUST, CHOP */
    } kept[NKEPT];
} settings_t;
static settings_t set;                   /* SAVE: the knobs kept, a record each */
static int8_t kn[LF_KNOBS];              /* the knobs as they stand */
static uint8_t set_dirty;                /* turned since they were kept or brought back */

#include "crate.c"                       /* the records the store put on this FM-1 */
#define TRACK (crate_n ? crate_list : lf_tracks)          /* with none in the crate, the firmware's own */
#define NTRACKS (crate_n ? crate_n : (int32_t)lf_ntracks)
static const char *const KNOB[LF_KNOBS] = {"FILTER", "WOBBLE", "DUST", "CHOP"};

static volatile int32_t want;            /* the record asked for (PRESET) */
static volatile uint8_t needle;          /* PLAY: 1 the needle down */
static volatile uint8_t silent;          /* app_panic */
static volatile uint32_t hands;          /* the keys held, as plat_keys gives them: the main loop writes, the interrupt reads */
static volatile uint32_t midi_hands;     /* and the keys held over MIDI (notes 53 .. 79 are the FM-1's own 27): the interrupt's */
static int32_t tempo;                    /* SELECT: -8 .. 8, a fortieth faster or slower a click; not kept */
/* The pack plays through by itself: a record left alone for ALONE_MS runs out at its end instead of coming round
 * (lf_once), turns in its run-out groove for RUNOUT frames, and the next goes on; after the last, the first, and
 * every play is seeded anew. Anything touched, here or over MIDI, and the record comes round as before. */
#define ALONE_MS 20000u
#define RUNOUT (int)(2.4f * 44100.0f)
static volatile uint8_t again;           /* REC: 1 a record comes round for ever, 0 the next goes on when it is left alone */
#define ID_AGAIN 0x53455121u             /* where `again` is kept: a place in set.kept with an id of its own, in k[0] */
static volatile uint32_t touched;        /* plat_ms at the last touch: the main loop's and the interrupt's (MIDI) */
static volatile uint8_t moved;           /* the interrupt went on to the next record: the main loop says so */
#define CC0 20u                          /* the knobs over MIDI: CC 20 FILTER (64 the middle), 21 WOBBLE, 22 DUST, 23 CHOP */
#define CC_MOVE 30u                      /* the moves: CC 30 TAPE STOP .. 40 MORE COWBELL (MOVE[]'s order), 64 and over is down */
/* MIDI in: a program change chooses the record; CC 20-23 turn the knobs; start, continue and stop are PLAY; notes
 * 53-79 are the keys, and CC 30-40 are the eleven moves. Out, on channel 1: the same CCs when a knob is turned here
 * or a record brings its own back, a program change with each record. And the music: its notes on a channel a
 * part (1 the keys, 2 the bass, 3 the bells, 10 the drums) and the clock with start and stop (lofm.h, lf_midi).
 * Those leave on time, not a block at a time: the render gives each the tenth of a millisecond it is due (OUT_LAG
 * after its frame, about when that frame is heard). The clock, start and stop leave from app_tick_fast, 10 kHz
 * (plat_midi_rt); the notes from app_tick, 1 kHz, by the platform's queue. */
#define NOUT 128u
#define OUT_LAG 60u                      /* tenths of a millisecond from a frame's render to its sound: a block, about */
typedef struct { uint32_t due[NOUT], pkt[NOUT]; volatile uint32_t w, r; } outq_t;
static outq_t out_clk, out_note;         /* the render writes, a tick reads */
static volatile uint32_t fast_n;         /* app_tick_fast's count: the time of these queues */
void app_tick_fast(void)
{
    fast_n++;
    while (out_clk.r != out_clk.w && (int32_t)(fast_n - out_clk.due[out_clk.r % NOUT]) >= 0) {
        plat_midi_rt(out_clk.pkt[out_clk.r % NOUT]);
        out_clk.r++;
    }
}

void app_tick(void)
{
    while (out_note.r != out_note.w && (int32_t)(fast_n - out_note.due[out_note.r % NOUT]) >= 0) {
        plat_midi_out(out_note.pkt[out_note.r % NOUT]);
        out_note.r++;
    }
}

static void music_out(uint32_t t0)       /* what the music just played: into the queue, each at its time */
{
    LfMidi m;
    while (lf_midi(&m)) {
        outq_t *q = m.st >= 0xF0u ? &out_clk : &out_note;
        uint32_t w = q->w;
        if (w - q->r >= NOUT)
            continue;                    /* (nobody is taking them) */
        q->due[w % NOUT] = t0 + OUT_LAG + ((uint32_t)m.at * 929u >> 12);   /* a frame is 0.2268 tenths of a ms */
        q->pkt[w % NOUT] = (m.st >= 0xF0u ? 0x0Fu : (uint32_t)m.st >> 4) | (uint32_t)m.st << 8 | (uint32_t)m.d1 << 16 | (uint32_t)m.d2 << 24;
        q->w = w + 1u;
    }
}
static const uint8_t WHITE[16] = PLAT_WHITE_KEYS, BLACK[11] = PLAT_BLACK_KEYS;
static const char *const MOVE[LF_MOVES] = {"TAPE STOP", "HALF SPEED", "BACKWARDS", "STUTTER", "NO DRUMS", "NO BASS",
                                           "KEYS ALONE", "COWBELL", "SKIP", "PHASER", "MORE COWBELL"};

/* ------------------------------------------------------------------ music --- */
static int32_t playing = -1;             /* the interrupt's: the record on the turntable, -1 none */
static uint8_t was_down;
static uint32_t hands_was;               /* the interrupt's: the keys it has told the chopper of */
static float mbuf[2u * APP_BLOCK], gain_now;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, pkt, t0 = fast_n;
    int32_t w;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t whole = (pkt >> 8) & 0xFFu, st = whole & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        if (whole != 0xF8u && whole != 0xFEu)
            touched = plat_ms();         /* (somebody is playing it from there) */
        if (whole == 0xFAu || whole == 0xFBu)
            needle = 1;
        else if (whole == 0xFCu)
            needle = 0;
        else if (st == 0xC0u && d1 < (uint32_t)NTRACKS)
            want = (int32_t)d1;
        else if (st == 0xB0u && d1 >= CC0 && d1 < CC0 + LF_KNOBS) {
            int32_t k = (int32_t)(d1 - CC0), v = k == LF_FILTER ? ((int32_t)d2 - 64) * K_MAX / 63 : (int32_t)d2 * K_MAX / 127;
            kn[k] = (int8_t)(v < -K_MAX ? -K_MAX : v > K_MAX ? K_MAX : v);
            lf_knob((int)k, (float)kn[k] / (float)K_MAX);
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
    if (crate_open) {                    /* the store is open: the records are its to write, and nothing here reads one */
        if (playing >= 0)
            lf_quiet();
        playing = -1;
        was_down = 0;
        crate_seen = 1;
        for (i = 0; i < 2u * n; i++)
            lr[i] = 0;
        gain_now = 0.0f;
        music_out(t0);
        return;
    }
    lf_once(!again && !(hands | midi_hands) && plat_ms() - touched >= ALONE_MS);
    if (needle && was_down && w == playing && lf_ended() >= RUNOUT) {   /* run out: the next record, by itself */
        if (again)
            playing = -1;                /* (REC pressed as it ran out: this one, from its start) */
        else {
            w = (w + 1) % NTRACKS;
            want = w;
            moved = 1;
        }
    }
    if (!needle && was_down)
        lf_quiet();                      /* the needle lifts: its notes off, its clock stopped */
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
    if (!needle || silent || lf_ended() > RUNOUT - 2205)   /* (and down for a moment between two records) */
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
    music_out(t0);
}

void app_panic(void) { silent = 1; }

static void say_on_screen(const char *a, int32_t knob);
static void crate_close(void)            /* the store closes: the records counted again, the first on the turntable */
{
    crate_scan();
    needle = 0;
    want = 0;
    crate_slot = -1;
    crate_seen = 0;
    crate_open = 0;
}
int app_sysex(const uint8_t *p, uint32_t n) { return crate_sysex(p, n); }

/* --------------------------------------------------------------- settings --- */
static void knobs_set(void)
{
    int k;
    for (k = 0; k < LF_KNOBS; k++)
        lf_knob(k, (float)kn[k] / (float)K_MAX);
}

static uint32_t record_id(int32_t t)     /* a record's name as a number (FNV-1a), never 0 */
{
    const char *c = TRACK[t]->name;
    uint32_t h = 2166136261u;
    for (; *c; c++)
        h = (h ^ (uint8_t)*c) * 16777619u;
    return h ? h : 1u;
}

static int32_t kept_at(int32_t t)        /* where record t's knobs are kept, or -1 */
{
    uint32_t id = record_id(t);
    int32_t i;
    for (i = 0; i < NKEPT; i++)
        if (set.kept[i].id == id)
            return i;
    return -1;
}

/* Record t is on: the knobs kept for it come back (and go out as CCs, for a box whose faders follow). One with
 * none kept leaves the knobs where they are. 1: they came back. */
static int knobs_for(int32_t t)
{
    int32_t i = kept_at(t), k;
    if (i < 0)
        return 0;
    for (k = 0; k < LF_KNOBS; k++) {
        kn[k] = set.kept[i].k[k];
        plat_midi_out(0x0Bu | 0xB0u << 8 | (CC0 + (uint32_t)k) << 16 | (uint32_t)(k == LF_FILTER ? 64 + kn[k] * 63 / K_MAX : kn[k] * 127 / K_MAX) << 24);
    }
    set_dirty = 0;
    knobs_set();
    return 1;
}

static int knobs_keep(int32_t t)         /* SAVE: 1 kept, 0 they were kept already, -1 the flash would not */
{
    int32_t i = kept_at(t), k, same = i >= 0;
    settings_t was = set;
    for (k = 0; k < LF_KNOBS && same; k++)
        same = set.kept[i].k[k] == kn[k];
    if (same)
        return 0;
    for (k = 0; i < 0 && k < NKEPT; k++)
        if (!set.kept[k].id)
            i = k;
    if (i < 0)
        return -1;                       /* (never: settings_load leaves room for every record of the pack) */
    set.kept[i].id = record_id(t);
    for (k = 0; k < LF_KNOBS; k++)
        set.kept[i].k[k] = kn[k];
    if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) != 0) {
        set = was;
        return -1;
    }
    return 1;
}

static int again_keep(void)              /* REC: kept at once. 1 kept, -1 no place for it, or the flash would not */
{
    settings_t was = set;
    int32_t i, at = -1;
    for (i = 0; i < NKEPT; i++)
        if (set.kept[i].id == ID_AGAIN || (at < 0 && !set.kept[i].id))
            at = i;
    if (at < 0)
        return -1;
    for (i = 0; i < LF_KNOBS; i++)
        set.kept[at].k[i] = 0;
    set.kept[at].id = ID_AGAIN;
    set.kept[at].k[0] = (int8_t)again;
    if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) != 0) {
        set = was;
        return -1;
    }
    return 1;
}

static void settings_load(void)
{
    int32_t i, k, t, bad = plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC;
    again = 0;
    for (i = 0; i < NKEPT && !bad; i++) {
        if (set.kept[i].id == ID_AGAIN) {
            again = set.kept[i].k[0] == 1;
            continue;
        }
        for (k = 0; k < LF_KNOBS && set.kept[i].id; k++)
            if (set.kept[i].k[k] > K_MAX || set.kept[i].k[k] < (k == LF_FILTER ? -K_MAX : 0))
                set.kept[i].id = 0;
        for (t = 0; t < NTRACKS && record_id(t) != set.kept[i].id; t++)
            ;
        if (t == NTRACKS || t >= NKEPT)
            set.kept[i].id = 0;          /* a record no longer in the pack: its place is free */
    }
    if (bad) {
        for (i = 0; i < (int32_t)sizeof set; i++)
            ((uint8_t *)&set)[i] = 0;
        set.magic = SET_MAGIC;
    }
    kn[LF_FILTER] = 0;                   /* as the engine starts: until a record brings its own */
    kn[LF_WOBBLE] = 7;
    kn[LF_DUST] = 7;
    kn[LF_CHOP] = 0;
    set_dirty = 0;
    if (!knobs_for(want))
        knobs_set();
}

void app_init(void)
{
    lf_init(44100.0f, 1);
    crate_scan();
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

/* CHOP on the picture: each time the chopper cuts in (lf_chops), a slash across the cover, diagonal, the far side slid
   along it; it stays open a third of a second and closes in the next half. Four at once at most: with CHOP right up the picture is never whole */
static struct { float a; uint8_t dir; int8_t sign; int16_t px, py; } cuts[4];
static int chops_seen;
static void cuts_step(float dt, int on, int slots)
{
    static const int16_t DIR[6][2] = {{210, 147}, {181, 181}, {147, 210}, {-210, 147}, {-181, 181}, {-147, 210}};   /* along the cut, a unit times 256: 35, 45 and 55 degrees, and their mirror images */
    int at = 0, n = lf_chops(&at), k, w = 0;
    if (!on)
        for (k = 0; k < 4; k++) cuts[k].a = 0.0f;
    else if (n > chops_seen) {
        uint32_t h = (uint32_t)n * 2654435761u;
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
        for (k = 1; k < 4; k++) if (cuts[k].a < cuts[w].a) w = k;      /* the one most nearly closed makes way */
        cuts[w].a = 1.0f; cuts[w].dir = (uint8_t)(h % 6u); cuts[w].sign = h >> 8 & 1u ? 1 : -1;
        cuts[w].px = (int16_t)(30 + at * 180 / (slots > 0 ? slots : 16));   /* across the picture as the slice is across the two bars */
        cuts[w].py = (int16_t)(60 + (h >> 12) % 120u);
    }
    chops_seen = n;
    view.slashes = 0;
    for (k = 0; k < 4; k++) {
        float a = cuts[k].a > 0.6f ? 1.0f : cuts[k].a * (1.0f / 0.6f), vx, vy;    /* open for a third of a second, then closing */
        int d = cuts[k].dir, ax = -DIR[d][1], ay = DIR[d][0];           /* across the cut */
        if (cuts[k].a <= 0.0f) { cuts[k].a = 0.0f; continue; }
        a = a * a * (3.0f - 2.0f * a);
        vx = ((float)(DIR[d][0] * 13 * cuts[k].sign + ax * 2)) * a * (1.0f / 256.0f);
        vy = ((float)(DIR[d][1] * 13 * cuts[k].sign + ay * 2)) * a * (1.0f / 256.0f);
        view.slash[view.slashes].ax = (int16_t)ax; view.slash[view.slashes].ay = (int16_t)ay;
        view.slash[view.slashes].c = (int32_t)ax * cuts[k].px + (int32_t)ay * cuts[k].py;
        view.slash[view.slashes].sx = (int16_t)(vx + (vx < 0.0f ? -0.5f : 0.5f)); view.slash[view.slashes].sy = (int16_t)(vy + (vy < 0.0f ? -0.5f : 0.5f));
        view.slash[view.slashes].gap = (int32_t)(2.0f * 256.0f * a);
        view.slashes++;
        cuts[k].a -= dt * (1.0f / 0.9f);
    }
}
static int32_t said_knob = -1;
static char said[28];

/* the tips: a welcome at every switch-on, and ALGO's pages. Each is a heading and up to six lines over the picture,
 * with a word for a screen reader (words.tsv), and goes after TIP_MS or at any touch. The last is the numbers. */
#define TIP_LINES 6
typedef struct { const char *say, *head, *line[TIP_LINES]; uint8_t at[TIP_LINES + 1]; } Tip;   /* at: for the heading and each line, the control it means (AT_*), or 0 */
enum { AT_SELECT = 1, AT_PRESET, AT_KNOBS, AT_BUTTONS, AT_KEYS };    /* where a control is, seen from the screen: an arrow points at it */
static const Tip TIPS[] = {
    {"WELCOME", "WELCOME TO LO-FM", {"PLAY starts", "and stops.", "MASTER is", "the volume.", "Turn ALGORITHM", "for more tips."}, {0, AT_BUTTONS, 0, AT_SELECT, 0, AT_PRESET}},
    {"TIP RECORDS", "THE RECORDS", {"Turn PRESETS for", "the next record.", "Each has a tune", "and a cover", "of its own."}, {0, AT_PRESET}},
    {"TIP STORE", "THE RECORD STORE", {"More records at", "lofm.stephen8n", ".com: this FM-1", "holds 32 of", "them."}, {0}},
    {"TIP KNOBS", "THE FOUR KNOBS", {"K1 filter", "K2 wobble", "K3 dust", "K4 chop"}, {AT_KNOBS}},
    {"TIP FILTER", "K1 FILTER", {"Left of the middle", "sound and picture", "go soft. Right of", "it, thin: only", "the edges left."}, {AT_KNOBS}},
    {"TIP WORN", "WOBBLE AND DUST", {"K2 bends the", "record. K3 snows", "on it. All the", "way down, the", "record is new."}, {AT_KNOBS}},
    {"TIP CHOP", "K4 CHOP", {"Turn it up and", "the record cuts", "itself up, more", "and more."}, {AT_KNOBS}},
    {"TIP WHITE", "THE WHITE KEYS", {"Each is a slice", "of the last two", "bars. Hold one:", "it plays over.", "Hold several:", "they take turns."}, {AT_KEYS}},
    {"TIP BLACK", "THE BLACK KEYS", {"Each is a move", "for as long as", "you hold it:", "half speed,", "backwards,", "no drums."}, {AT_KEYS}},
    {"TIP TRY", "TRY THIS", {"Hold the first", "black key. The", "record slows", "to a stop.", "Let go and it", "comes back."}, {0, AT_KEYS}},
    {"TIP TEMPO", "TEMPO", {"Turn SELECT:", "slower or faster."}, {0, AT_SELECT}},
    {"TIP SAVE", "SAVE", {"SAVE keeps the", "four knobs for", "this record.", "They come back", "with it."}, {0, AT_BUTTONS}},
    {"TIP LEAVE", "LEAVE IT PLAYING", {"Left alone, the", "records play one", "after another.", "Press REC and", "this one comes", "round for good."}, {0, 0, 0, 0, AT_BUTTONS}},
    {"NUMBERS", "THE NUMBERS", {0}, {0}},            /* (its lines are written as it is shown: numbers_page) */
};
#define NTIPS ((int32_t)(sizeof TIPS / sizeof TIPS[0]))
#define TIP_NUMBERS (NTIPS - 1)          /* this one stays till it is put away: it is for measuring */
#define TIP_MS 12000u
static int32_t tip = -1;                 /* the one showing, or -1 */
static uint32_t tip_until;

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

static void tip_show(int32_t k)
{
    tip = k;
    tip_until = plat_ms() + TIP_MS;
    said_until = plat_ms();              /* (the line along the bottom is not kept for after) */
    app_say(TIPS[k].say, 0);
}

static void speak(void)                  /* a screen reader that has just started listening hears where it is */
{
    if (ann_on() && ann_where())
        app_say(APP_NAME ".", TRACK[want]->name);
    ann_tick(plat_ms());
}

static int32_t seen;                     /* the record the main loop has dealt with (want: the interrupt may change it) */
static void input(void)
{
    static const uint8_t ENC[LF_KNOBS] = {EN_K1, EN_K2, EN_K3, EN_K4};
    uint32_t btn = plat_buttons(), down = btn & ~was_btn, keys = plat_keys(), struck = keys & ~hands;
    int32_t e, k;
    was_btn = btn;
    hands = keys;
    if (want != seen) {                      /* another record, from MIDI or by itself: its knobs, its name */
        seen = want;
        knobs_for(seen);
        if (moved) {
            moved = 0;
            plat_midi_out(0x0Cu | 0xC0u << 8 | (uint32_t)seen << 16);
        }
        app_say(TRACK[seen]->name, 0);
        say_on_screen(TRACK[seen]->name, -1);
    }
    if (down || struck) {                    /* any touch but ALGO's puts the tips away */
        tip = -1;
        touched = plat_ms();
    }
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
    if (down & 1u << B_REC) {                /* REC: the next record goes on by itself, or this one comes round */
        again = !again;
        again_keep();
        app_say(again ? "REPEAT" : "AUTO NEXT", 0);
        say_on_screen(again ? "REPEAT" : "AUTO NEXT", -1);
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        int32_t w = (want + e) % NTRACKS;
        tip = -1;
        touched = plat_ms();
        want = seen = w < 0 ? w + NTRACKS : w;
        plat_midi_out(0x0Cu | 0xC0u << 8 | (uint32_t)seen << 16);
        knobs_for(seen);
        app_say(TRACK[seen]->name, 0);
        say_on_screen(TRACK[seen]->name, -1);
    }
    for (k = 0; k < LF_KNOBS; k++) {
        int32_t v, lo = k == LF_FILTER ? -K_MAX : 0;
        char t[8];
        if ((e = plat_enc(ENC[k])) == 0)
            continue;
        tip = -1;
        touched = plat_ms();
        v = kn[k] + e;
        v = v < lo ? lo : v > K_MAX ? K_MAX : v;
        if (v == kn[k])
            continue;
        kn[k] = (int8_t)v;
        set_dirty = 1;
        knobs_set();
        plat_midi_out(0x0Bu | 0xB0u << 8 | (CC0 + (uint32_t)k) << 16 | (uint32_t)(k == LF_FILTER ? 64 + v * 63 / K_MAX : v * 127 / K_MAX) << 24);
        int_text(v, t);
        app_say(KNOB[k], t);
        say_on_screen(KNOB[k], k);
    }
    if ((down & 1u << B_SAVE) && knobs_keep(seen) >= 0) {   /* SAVE: the knobs, for this record */
        set_dirty = 0;
        app_say("SAVED", 0);
        say_on_screen("SAVED", -1);
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {    /* SELECT: the tempo, a fortieth a click */
        int32_t v = tempo + e;
        char t[8], line[20];
        v = v < -8 ? -8 : v > 8 ? 8 : v;
        tip = -1;
        touched = plat_ms();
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
    if ((e = plat_enc(EN_ALGO)) != 0) {      /* ALGO: the tips, one a click */
        k = tip < 0 ? (e > 0 ? 1 : NTIPS - 1) : (tip + e) % NTIPS;
        tip_show(k < 0 ? k + NTIPS : k);
    }
    plat_leds((needle ? 1u << B_PLAY : 0u) | (set_dirty ? 1u << B_SAVE : 0u) | (again ? 1u << B_REC : 0u), 0);
}

void app_input_only(void) { input(); }

/* a record's smooth cover, unpacked when the record is chosen and kept until another with one is. While the store is open
 * its records may be half written, so nothing is unpacked then. 0: it has none, or it is spoiled (the plain sleeve) */
static const uint16_t *photo_of(const LfRec *r)
{
    static uint16_t px[LF_PIC_W * LF_PIC_W];
    static uint32_t crc;
    static uint8_t is;                       /* 0 nothing yet, 1 crc's picture, 2 crc's is spoiled */
    if (!r)
        return 0;
    if ((!is || crc != r->crc) && !crate_open) {
        crc = r->crc;
        is = lf_pic_draw(r->pic, r->pic_len, px) ? 2 : 1;
    }
    return is == 1 && crc == r->crc ? px : 0;
}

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
    view.cover = crate_n ? crate_cov[want] : lf_covers[want];        /* the picture is the record's cover */
    view.photo = photo_of(crate_n ? crate_pic[want] : 0);
    view.fx = crate_n ? crate_fx[want] : lf_fx[want];                /* and what moves on it */
    view.t += dt;
    if (view.t > 4096.0f)
        view.t -= 4096.0f;
    view.slots = t->steps;
    view.wobble = (float)kn[LF_WOBBLE] / (float)K_MAX;
    view.dust = (float)kn[LF_DUST] / (float)K_MAX;
    view.filter = (float)kn[LF_FILTER] / (float)K_MAX;
    view.held = 0;
    for (k = 0; k < 16u; k++)                /* the keys held: their bulbs */
        if (h >> WHITE[k] & 1u)
            view.held |= 1u << k % t->steps;
    view.stopped += ((h >> BLACK[LF_M_STOP] & 1u ? 1.0f : 0.0f) - view.stopped) * (dt * 6.0f > 1.0f ? 1.0f : dt * 6.0f);
    if (needle && playing == want && bar >= 0) {
        view.beat = lf_beat();               /* the music as it is heard: a slice again, backwards, stopped */
        view.slot = lf_slot();
        view.kick = lf_kick();
        cuts_step(dt, 1, t->steps);
    } else {
        view.slot = -1;
        view.kick = 0.0f;
        cuts_step(dt, 0, t->steps);
    }
}

/* the last strip, with words on it: the track's name or the knob just turned */
static void words_strip(void)
{
    uint32_t i;
    cv_begin(240, STRIP, 0);
    for (i = 0; i < 240u * STRIP; i++)       /* the picture behind the words, darker */
        cv_px[i] = swap16((uint16_t)((strip[i] & 0xF7DEu) >> 1));   /* (the screen's pixels are high byte first) */
    cv_text(16, 5, &FONT_XS, said[0] ? said : TRACK[want]->name, C_WHITE);
    if (said_knob >= 0 && said[0]) {         /* a knob: a track, and where it stands */
        int32_t v = kn[said_knob], x0 = 110, w = 110;
        cv_rect(x0, 11, w, 2, C_LINE);
        if (said_knob == LF_FILTER) {
            int32_t m = x0 + w / 2, d = v * (w / 2) / K_MAX;
            cv_rect(d < 0 ? m + d : m, 8, d < 0 ? -d : d, 8, C_HI);
            cv_rect(m, 6, 1, 12, C_WHITE);
        } else
            cv_rect(x0, 8, v * w / K_MAX, 8, C_HI);
    }
    lcd_blit(0, 240u - STRIP, 240, STRIP, cv_px);
}

/* the numbers' page: its lines written afresh */
static const Tip *numbers_page(void)
{
    static Tip page;
    static char line[3][20];
    static const char *const NAME[3] = {"LOAD ", "MOST ", "DROPS "};
    int32_t k, n, v[3];
    v[0] = (int32_t)load_now; v[1] = (int32_t)load_peak; v[2] = (int32_t)plat_xruns();
    page = TIPS[TIP_NUMBERS];
    for (k = 0; k < 3; k++) {
        line[k][0] = 0;
        text_cat(line[k], NAME[k], sizeof line[k]);
        for (n = 0; line[k][n]; n++)
            ;
        int_text(v[k], line[k] + n);
        if (k < 2)
            text_cat(line[k], "%", sizeof line[k]);
        page.line[k] = line[k];
    }
    return &page;
}

/* a tip's part of the strip that starts at row y0: the picture behind it much darker, the words, and an arrow at
 * the screen's edge for each control a line means, nodding toward it */
static void tip_strip(const Tip *t, int32_t y0)
{
    static const struct { int8_t dx, dy; uint8_t x, y; } ARROW[5] = {
        {-1, 0, 5, 57}, {-1, 0, 5, 164},     /* SELECT and MASTER: left of the screen; PRESETS and ALGORITHM: left, lower */
        {1, 0, 235, 57}, {1, 0, 235, 185},   /* the four knobs: right; PLAY and SAVE: right, lower */
        {0, 1, 120, 236},                    /* the keys: below */
    };
    uint32_t i;
    int32_t n = 0, k, y, j, nod = (int32_t)(plat_ms() / 110u % 6u);
    nod = nod > 3 ? 6 - nod : nod;
    while (n < TIP_LINES && t->line[n])
        n++;
    y = 120 - (34 + 27 * n) / 2;
    cv_begin(240, STRIP, 0);
    for (i = 0; i < 240u * STRIP; i++)
        cv_px[i] = swap16((uint16_t)((strip[i] & 0xE79Cu) >> 2));
    for (k = 0; k <= n; k++) {
        const char *txt = k ? t->line[k - 1] : t->head;
        int32_t ly = k ? y + 34 + 27 * (k - 1) : y, w = text_w(&FONT_M, txt);
        if (ly < y0 + (int32_t)STRIP && ly + 28 > y0)
            cv_text((240 - w) / 2, ly - y0, &FONT_M, txt, k ? RGB(236, 232, 220) : RGB(255, 190, 110));
        if (t->at[k]) {
            int32_t dx = ARROW[t->at[k] - 1].dx, dy = ARROW[t->at[k] - 1].dy, x = ARROW[t->at[k] - 1].x, ay = ARROW[t->at[k] - 1].y;
            if (!dy) {                       /* to one side: the arrow stands at the end of its own line */
                ay = ly + 13;
                x = 120 + dx * (w / 2 + 22);
                x = x < 5 ? 5 : x > 235 ? 235 : x;
            }
            x += dx * nod;
            ay += dy * nod - y0;
            if (ay < -16 || ay > (int32_t)STRIP + 16)
                continue;
            for (j = 0; j < 2; j++) {        /* two lines thick */
                int32_t ox = j * (dy ? 1 : 0), oy = j * (dx ? 1 : 0);
                cv_line(x - 15 * dx + ox, ay - 15 * dy + oy, x + ox, ay + oy, RGB(255, 190, 110));
                cv_line(x - 7 * dx - 6 * dy + ox, ay - 7 * dy + 6 * dx + oy, x + ox, ay + oy, RGB(255, 190, 110));
                cv_line(x - 7 * dx + 6 * dy + ox, ay - 7 * dy - 6 * dx + oy, x + ox, ay + oy, RGB(255, 190, 110));
            }
        }
    }
    lcd_blit(0, (uint32_t)y0, 240, STRIP, cv_px);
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
    int words = !needle || (int32_t)(said_until - plat_ms()) > 0;
    const Tip *page = tip < 0 ? 0 : tip == TIP_NUMBERS ? numbers_page() : &TIPS[tip];
    look();
    for (y = 0; y < 240u; y += STRIP) {
        strip = strips[y / STRIP & 1u];      /* (ten strips: the first of a picture is never the last one's) */
        lf_scene_rows(&view, strip, (int)y, (int)STRIP);
        sent_done();                         /* (the FM-1 waits here for the strip before) */
        if (page)
            tip_strip(page, (int32_t)y);
        else if (words && y == 240u - STRIP)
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
    tip = 0;                                 /* every switch-on: the welcome */
    tip_until = view_ms + TIP_MS;
}

void app_frame(void)
{
    uint32_t now = plat_ms();
    if (crate_open && now - crate_at >= CRATE_QUIET_MS)      /* a store that went away */
        crate_close();
    if (crate_open) {
        needle = 0;
        say_on_screen("RECORD STORE", -1);
    }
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
    if (tip >= 0 && tip != TIP_NUMBERS && (int32_t)(tip_until - now) <= 0)
        tip = -1;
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
            *got = kn[k];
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
    else if (!strcmp(what, "records"))
        *got = crate_n;
    else if (!strcmp(what, "store"))
        *got = crate_open;
    else if (!strcmp(what, "tracks"))
        *got = NTRACKS;
    else if (!strcmp(what, "name")) {     /* the record chosen, as its name's number */
        const char *c = TRACK[want]->name;
        uint32_t h = 2166136261u;
        for (; *c; c++)
            h = (h ^ (uint8_t)*c) * 16777619u;
        *got = (int)(h & 0x7FFFFFFFu);
    }
    else if (!strcmp(what, "lasttrack"))
        *got = want == NTRACKS - 1;
    else if (!strcmp(what, "cover"))      /* the picture: 1 a record's cover, 0 the plain sleeve */
        *got = view.cover != 0 || view.photo != 0;
    else if (!strcmp(what, "photo"))      /* a smooth one */
        *got = view.photo != 0;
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
    else if (!strcmp(what, "again"))         /* REC: 1 repeat, 0 the next by itself */
        *got = again;
    else if (!strcmp(what, "kept"))          /* this record has knobs kept */
        *got = kept_at(want) >= 0;
    else if (!strcmp(what, "loops"))
        *got = lf_loops();
    else if (!strcmp(what, "ended"))         /* the record has run out and the next is not on yet */
        *got = lf_ended() > 0;
    else if (!strcmp(what, "sounding"))      /* notes sent on and not yet off */
        *got = lf_sounding();
    else if (!strcmp(what, "queued"))        /* MIDI waiting for its time */
        *got = (int)(out_clk.w - out_clk.r + out_note.w - out_note.r);
    else if (!strcmp(what, "tip"))           /* the tip showing, or -1 */
        *got = tip;
    else if (!strcmp(what, "tipfits")) {     /* the widest line of them all fits the screen, with room for an arrow */
        int32_t j, w, m = 0;
        for (k = 0; k < NTIPS; k++) {
            if ((w = text_w(&FONT_M, TIPS[k].head)) > m)
                m = w;
            for (j = 0; j < TIP_LINES && TIPS[k].line[j]; j++)
                if ((w = text_w(&FONT_M, TIPS[k].line[j])) > m)
                    m = w;
        }
        printf("tips: widest line %d px\n", (int)m);
        *got = m <= 228;
    }
    else
        return 0;
    return 1;
}
#endif
