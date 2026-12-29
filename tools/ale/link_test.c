/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE (#272) without a radio, the second of three: whole stations (src/ale_link.c) with their own modem, talking to
 *  each other through made up channels with noise on them. Time goes in steps of 20 ms and as fast as the PC allows.
 *
 *  Each has the delays of a radio: 100 ms from the key to the first tone, 80 ms from the antenna to the audio, and that
 *  comes in blocks of 100 ms, as PulseAudio gives them. Its operator does what the test says, and the test counts how
 *  often it keyed.
 */

#include "test.h"

#include "ale_ear.h"
#include "ale_link.h"

#include <stdarg.h>

#define RATE     ALE_RX_RATE
#define STEP_MS  20
#define STATIONS 5
#define CHANNELS 6
#define KEY_MS   100
#define LATE_N   (RATE * 80 / 1000)
#define BLOCK_N  (RATE * 100 / 1000)

static const int32_t chan[CHANNELS] = {3791000, 7185000, 7102000, 10145500, 14109000, 14346000};

typedef struct {
    ale_link_t  link;
    ale_lqa_t   lqa;
    ale_ear_t   ear;
    int32_t     dial;
    int         tunes;
    float       late[LATE_N];       /* the audio on its way from the antenna */
    int         late_at;
    float       block[BLOCK_N];
    int         block_n;
    /* The transmitter */
    ale_mod_t   mod;
    ale_tx_t    tx;
    bool        stop, refuse;
    int64_t     key_at;
    int         keyed;              /* frames sent, or begun */
    char        sent[1024];         /* the last one */
    /* The operator */
    bool        answers;            /* presses Answer as soon as it rings */
    int         answer_after;       /* ms after that */
    int64_t     press_at;
    int         news[32];
    char        who[ALE_ADDR_LEN];  /* of the last news with a name */
    ale_news_t  last;
    unsigned    dice;
} station_t;

static station_t st[STATIONS];
static int       stations;
static int64_t   now, samples;
static double    snr[STATIONS][STATIONS][CHANNELS];     /* from, to, on: in 3 kHz, dB; below -50 not heard */
static int32_t   carrier_hz;            /* somebody else on this channel */
static float     carrier_af;            /* where in the audio */
static bool      trace;

/* What went out, for the times */
static struct {
    int     who;
    int32_t hz;
    int64_t from, to;
} air[256];
static int airs;

static int chan_at(int32_t hz) {
    for (int i = 0; i < CHANNELS; i++)
        if (chan[i] == hz) return i;
    return -1;
}

/* ---- What a station asks of its radio ---- */

static void io_tune(void *ctx, int32_t hz) {
    station_t *s = ctx;

    CHECK(s->tx != ALE_TX_ON, "%s retuned while on the air", s->link.cfg.self.addr);
    s->dial = hz;
    s->tunes++;
}

static void io_fresh(void *ctx, int ms) {
    ale_ear_fresh(&((station_t *)ctx)->ear, ms, now);
}

static int io_busy(void *ctx, int ms) {
    return ale_ear_busy(&((station_t *)ctx)->ear, ms, now);
}

static bool io_send(void *ctx, const ale_frame_t *f) {
    station_t *s = ctx;

    CHECK(s->link.state != ALE_OFF && s->link.state != ALE_READY && s->link.state != ALE_SCAN &&
              s->link.state != ALE_RINGING && s->link.state != ALE_LINKED,
          "%s sends in the state %d", s->link.cfg.self.addr, s->link.state);
    CHECK(s->tx != ALE_TX_ON, "%s sends over itself", s->link.cfg.self.addr);
    if (s->refuse) return false;
    ale_mod_start(&s->mod, f, RATE);
    s->tx     = ALE_TX_ON;
    s->stop   = false;
    s->key_at = now;
    s->keyed++;
    snprintf(s->sent, sizeof(s->sent), "%s", frame_text(f));
    if (airs < 256) {
        air[airs].who  = (int)(s - st);
        air[airs].hz   = s->dial;
        air[airs].from = now;
        air[airs].to   = 0;
        airs++;
    }
    if (trace) printf("  %7.2f %-8s on %d sends %.90s\n", now / 1000.0, s->link.cfg.self.addr, (int)s->dial, s->sent);
    return true;
}

static void io_stop(void *ctx) {
    ((station_t *)ctx)->stop = true;
}

static ale_tx_t io_sending(void *ctx) {
    return ((station_t *)ctx)->tx;
}

static bool io_may_send(void *ctx, int32_t hz) {
    (void)ctx;
    return hz != 14109000;          /* out of band for all of them, to have one */
}

static unsigned io_dice(void *ctx) {
    return ((station_t *)ctx)->dice;
}

static int64_t io_clock(void *ctx) {
    (void)ctx;
    return 1800000000 + now / 1000;
}

static void io_tell(void *ctx, const ale_news_t *n) {
    static const char *const name[] = {
        "station", "ringing", "not us", "group", "lost", "called", "missed", "trying", "in use", "answered", "silence",
        "failed", "refused", "no ack", "not taken", "linked", "left", "idle", "ended", "not sent", "stopped",
        "no channels"};
    station_t *s = ctx;

    s->news[n->type]++;
    if (n->who[0]) snprintf(s->who, sizeof(s->who), "%s", n->who);
    s->last = *n;
    if (n->type == ALE_NEWS_RINGING && s->answers) s->press_at = now + s->answer_after;
    if (trace)
        printf("  %7.2f %-8s on %d: %s who '%s' to '%s' kind %d%s, %d dB\n", now / 1000.0, s->link.cfg.self.addr,
               (int)n->hz, name[n->type], n->who, n->to, n->kind, n->over ? " (over)" : "", n->sinad);
}

static const ale_io_t io = {io_tune, io_fresh, io_busy, io_send, io_stop, io_sending, io_may_send, io_dice, io_clock,
                            io_tell};

/* ---- The ether ---- */

static void step(void) {
    static float out[STATIONS][RATE / 40];
    int64_t      next = (now + STEP_MS) * RATE / 1000;
    int          n = (int)(next - samples);

    now += STEP_MS;
    for (int i = 0; i < stations; i++) {
        station_t *s = &st[i];
        int16_t    pcm[RATE / 40];
        size_t     got = 0;

        memset(out[i], 0, sizeof(out[i]));
        if (s->tx != ALE_TX_ON) continue;
        if (now - s->key_at > KEY_MS && !s->stop) got = ale_mod_fill(&s->mod, pcm, (size_t)n);
        for (size_t k = 0; k < got; k++) out[i][k] = pcm[k] / 32768.0f;
        if (s->stop || (now - s->key_at > KEY_MS && got < (size_t)n)) {
            s->tx = s->stop ? ALE_TX_CUT : ALE_TX_SENT;
            for (int a = airs - 1; a >= 0; a--)
                if (air[a].who == i) {
                    air[a].to = now;
                    break;
                }
        }
    }
    for (int i = 0; i < stations; i++) {
        station_t *s = &st[i];
        int        c = chan_at(s->dial);
        float      x[RATE / 40];

        for (int k = 0; k < n; k++) x[k] = 0.0f;
        for (int o = 0; o < stations; o++) {
            if (o == i || c < 0 || st[o].dial != s->dial || snr[o][i][c] < -50.0) continue;
            float g = (float)pow(10.0, snr[o][i][c] / 20.0);    /* the noise has power 1 in 3 kHz */

            for (int k = 0; k < n; k++) x[k] += out[o][k] / 0.5657f * g;
        }
        for (int k = 0; k < n; k++) {
            float now_in = x[k] + noise() * 1.3556f;            /* sqrt(5512.5 / 3000) */

            if (carrier_hz && s->dial == carrier_hz)
                now_in += 3.0f * sinf(2.0f * (float)M_PI * carrier_af * (float)((samples + k) % RATE) / RATE);
            if (s->tx == ALE_TX_ON) now_in = 0.0f;              /* on the air it hears nothing */
            s->block[s->block_n++] = 0.1f * s->late[s->late_at];
            s->late[s->late_at]    = now_in;
            s->late_at             = (s->late_at + 1) % LATE_N;
            if (s->block_n == BLOCK_N) {
                ale_ear_put(&s->ear, s->block, BLOCK_N, now);
                s->block_n = 0;
            }
        }
    }
    samples = next;
    for (int i = 0; i < stations; i++) {
        station_t  *s = &st[i];
        ale_heard_t h;
        int64_t     at;

        while (ale_ear_next(&s->ear, &h, &at)) ale_link_heard(&s->link, &h, at, now);
        if (now % 100 == 0) {
            int   c = chan_at(s->dial);
            float db = -110.0f;

            for (int o = 0; o < stations; o++)
                if (o != i && c >= 0 && st[o].dial == s->dial && st[o].tx == ALE_TX_ON && snr[o][i][c] > 0)
                    db = -110.0f + (float)snr[o][i][c];
            ale_link_meter(&s->link, db + (float)(rnd() % 3), now);
        }
        ale_link_tick(&s->link, now);
        if (s->press_at && now >= s->press_at) {
            s->press_at = 0;
            ale_link_answer(&s->link, now);
        }
    }
}

static void run(int ms) {
    for (int64_t end = now + ms; now < end;) step();
}

/* Until the station is in that state: false when it is not within ms */
static bool reaches(int i, ale_state_t s, int ms) {
    for (int64_t end = now + ms; now < end;) {
        if (st[i].link.state == s) return true;
        step();
    }
    return false;
}

static void switch_off(void) {
    for (int i = 0; i < STATIONS; i++) {
        ale_link_close(&st[i].link);
        ale_lqa_close(&st[i].lqa);
        ale_ear_close(&st[i].ear);
    }
    stations = 0;
}

/* n stations with these addresses, every one hearing every other well, their scans running, each somewhere else */
static void set_up(const char *what, int n, ...) {
    va_list a;

    switch_off();
    if (trace) printf("%s\n", what);
    now = samples = 0;
    airs       = 0;
    carrier_hz = 0;
    carrier_af = 1230.0f;
    va_start(a, n);
    for (int i = 0; i < n; i++) {
        ale_channel_t ch[CHANNELS] = {0};
        ale_cfg_t     cfg = {.call_ms = 15000, .tune_ms = 3000, .idle_ms = 360000, .listen = true};
        station_t    *s = &st[i];

        memset(s, 0, sizeof(*s));
        snprintf(cfg.self.addr, sizeof(cfg.self.addr), "%s", va_arg(a, const char *));
        strcpy(cfg.self.net[0].name, "HFL");
        cfg.self.net[0].slot  = (uint8_t)(i ? i : 1);
        cfg.self.net[0].slots = 3;
        cfg.self.nets         = 1;
        for (int c = 0; c < CHANNELS; c++) {
            ch[c].hz   = chan[c];
            ch[c].scan = true;
        }
        ale_ear_open(&s->ear, now);
        s->block_n = (int)(rnd() % BLOCK_N);
        s->dial = chan[i];
        s->dice = (unsigned)(3 * i + 1);
        ale_lqa_open(&s->lqa);
        ale_link_open(&s->link, &io, s, &cfg, &s->lqa, s->dial, now);
        ale_link_set_channels(&s->link, ch, CHANNELS);
        ale_link_scan(&s->link, true, now);
        for (int o = 0; o < STATIONS; o++)
            for (int c = 0; c < CHANNELS; c++) snr[i][o][c] = snr[o][i][c] = 12.0;
    }
    va_end(a);
    stations = n;
    run(5000);
}

static void cfg_change(int i, void (*change)(ale_cfg_t *)) {
    ale_cfg_t c = st[i].link.cfg;

    change(&c);
    ale_link_config(&st[i].link, &c);
}

/* A frame from outside, by a station that is no part of the test's stations but uses the last one's transmitter */
static void raw(int i, const ale_frame_t *f, int32_t hz) {
    station_t *s = &st[i];

    ale_link_close(&s->link);
    s->dial = hz;
    ale_mod_start(&s->mod, f, RATE);
    s->tx     = ALE_TX_ON;
    s->stop   = false;
    s->key_at = now;
}

#define A 0
#define B 1
#define C 2
#define D 3

/* ---- A call to one station, its answer, the acknowledgment, the link and its end ---- */

static void individual(void) {
    int64_t end;

    set_up("A calls B, B answers, A ends it", 2, "KQ6XA", "ON6URE");
    st[B].answers = true;
    CHECK(ale_link_call(&st[A].link, "ON6URE", 0, now) == ALE_CALL_STARTED, "the call starts");
    CHECK(ale_link_call(&st[A].link, "ON6URE", 0, now) == ALE_CALL_BUSY, "not a second one over it");
    CHECK(reaches(B, ALE_RINGING, 20000), "B rings");
    CHECK(!st[B].keyed, "and has sent nothing");
    CHECK(reaches(B, ALE_LINKED, 25000) && reaches(A, ALE_LINKED, 1000), "both are linked: %d %d", st[A].link.state,
          st[B].link.state);
    CHECK(st[A].dial == st[B].dial, "on the same channel");
    CHECK(st[A].link.peers == 1 && !strcmp(st[A].link.peer[0], "ON6URE") && st[B].link.peers == 1 &&
              !strcmp(st[B].link.peer[0], "KQ6XA"),
          "with each other");
    CHECK(st[A].keyed == 2 && st[B].keyed == 1, "a call and an acknowledgment, one answer: %d %d", st[A].keyed,
          st[B].keyed);
    CHECK(!strcmp(st[B].sent, "TO KQ6, DATA XA@, TO KQ6, DATA XA@, TIS ON6, DATA URE"), "B answered %s", st[B].sent);
    CHECK(!strcmp(st[A].sent, "TO ON6, DATA URE, TO ON6, DATA URE, TIS KQ6, DATA XA@"), "A acknowledged %s", st[A].sent);
    CHECK(airs == 3 && air[1].from - air[0].to >= 700 && air[1].from - air[0].to <= 1500,
          "B listened before it answered, and answered in time: %d ms", (int)(air[1].from - air[0].to));
    CHECK(airs == 3 && air[2].from - air[1].to >= 300 && air[2].from - air[1].to <= 900,
          "the acknowledgment came in time: %d ms", (int)(air[2].from - air[1].to));
    CHECK(air[0].to - air[0].from >= 15000 && air[0].to - air[0].from < 20000, "the call lasted %d ms",
          (int)(air[0].to - air[0].from));
    run(60000);
    CHECK(st[A].link.state == ALE_LINKED && st[A].keyed == 2 && st[B].keyed == 1, "nothing more is sent in the link");
    ale_link_end(&st[A].link, now);
    end = now;
    CHECK(reaches(B, ALE_SCAN, 6000) && reaches(A, ALE_SCAN, 6000), "both go on with their scan");
    CHECK(st[A].keyed == 3 && st[B].keyed == 1 && strstr(st[A].sent, "TWAS KQ6") && st[B].news[ALE_NEWS_LEFT] == 1,
          "after one TWAS, %d ms", (int)(now - end));
    CHECK(ale_lqa_get(&st[A].lqa, "ON6URE", air[0].hz) && ale_lqa_get(&st[B].lqa, "KQ6XA", air[0].hz),
          "each remembers how the other was heard");
}

/* ---- Nothing is answered by itself ---- */

static void unanswered(void) {
    int seen = 0;

    set_up("A calls B, B's operator is away", 2, "KQ6XA", "ON6URE");
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_SCAN, 180000), "A gives up");
    CHECK(st[A].news[ALE_NEWS_FAILED] == 1 && st[A].news[ALE_NEWS_SILENCE] == 5 && st[A].keyed == 5,
          "after its five channels where it may send: %d", st[A].keyed);
    for (int i = 0; i < airs; i++)
        for (int k = 0; k < i; k++) seen += air[i].hz == air[k].hz;
    CHECK(!seen, "each of them once");
    CHECK(!st[B].keyed && st[B].news[ALE_NEWS_RINGING] >= 3 && st[B].news[ALE_NEWS_MISSED] >= 3,
          "B rang %d times and sent nothing (%d)", st[B].news[ALE_NEWS_RINGING], st[B].keyed);
    CHECK(ale_lqa_cost(&st[A].lqa, "ON6URE", air[0].hz, io_clock(NULL)).to == ALE_COST_FAILED, "A remembers the failure");

    /* The operator is back, and calls back */
    st[A].answers = true;
    run(3000);
    CHECK(ale_link_can_answer(&st[B].link, now) && ale_link_answer(&st[B].link, now), "B can call back");
    CHECK(reaches(B, ALE_LINKED, 30000) && reaches(A, ALE_LINKED, 1000), "and gets its link");
    CHECK(!ale_link_can_answer(&st[B].link, now), "nothing is left to call back");
}

/* Pressed while it rings, just after the call, and too late for that */
static void answer_times(void) {
    static const int after[] = {0, 8000, 17500, 19500};

    for (size_t i = 0; i < sizeof(after) / sizeof(after[0]); i++) {
        set_up("the operator answers later", 2, "KQ6XA", "ON6URE");
        st[B].answers      = true;
        st[B].answer_after = after[i];
        st[A].answers      = i == 3;            /* then B calls, and A's operator has to answer */
        ale_link_scan(&st[A].link, false, now);
        ale_link_scan(&st[B].link, false, now);
        run(1000);
        ale_link_call(&st[A].link, "ON6URE", st[B].dial, now);
        CHECK(reaches(B, ALE_LINKED, 60000), "pressed %d ms after the first ring", after[i]);
        CHECK(st[A].link.state == ALE_LINKED || reaches(A, ALE_LINKED, 1000), "both ends");
        if (i < 3) CHECK(st[A].keyed == 2 && st[B].keyed == 1, "in the call's own handshake (%d)", after[i]);
        if (i == 3) CHECK(st[B].news[ALE_NEWS_MISSED] == 1 && st[B].keyed == 2, "called back (%d)", st[B].keyed);
    }
}

/* ---- A scan sends nothing, whatever comes ---- */

static void scan_is_silent(void) {
    static const char *const to[] = {"ON6URE", "HFL", "@?@", "ON6???", "@@?", "@E@", "ON6ABC", "OZ1XX", "?@?", "@@@"};
    static const char        group[3][ALE_ADDR_LEN] = {"BOB", "ON6URE", "SAM"};
    ale_report_t             ask = {.ask = true, .mp = 7, .sinad = 31, .ber = 31};
    ale_frame_t              f;
    int                      tunes;

    set_up("B scans, and everybody calls", 2, "KQ6XA", "ON6URE");
    for (int round = 0; round < 4; round++) {
        for (size_t i = 0; i < sizeof(to) / sizeof(to[0]); i++) {
            ale_frame(&f, to[i], round & 1 ? "JOE" : "VR2KQ6XA", 20, round > 1 ? &ask : NULL, round == 3);
            raw(A, &f, chan[(i + (size_t)round) % CHANNELS]);
            run(14000);
            ale_link_end(&st[B].link, now);     /* out of a link by a call to everybody */
        }
        ale_frame_group(&f, group, 3, "JOE", false);
        raw(A, &f, chan[round]);
        run(8000);
        f.n = 0;                                    /* a sound */
        for (int k = 0; k < 10; k++) f.n += ale_addr_words(round & 1 ? ALE_TIS : ALE_TWAS, "DL1ABC", f.w + f.n);
        raw(A, &f, chan[5 - round]);
        run(12000);
    }
    CHECK(!st[B].keyed, "it keyed %d times", st[B].keyed);
    /* Seven of the ten begin like a call for ON6URE and six are; two of those are to everybody, one time in four over */
    CHECK(st[B].news[ALE_NEWS_RINGING] == 28 && st[B].news[ALE_NEWS_CALLED] == 24 && st[B].news[ALE_NEWS_LINKED] == 6 &&
              st[B].news[ALE_NEWS_NOT_US] == 4,
          "though it rang %d times, was called %d times and listened to %d calls", st[B].news[ALE_NEWS_RINGING],
          st[B].news[ALE_NEWS_CALLED], st[B].news[ALE_NEWS_LINKED]);
    CHECK(ale_lqa_get(&st[B].lqa, "DL1ABC", chan[5]) || ale_lqa_get(&st[B].lqa, "DL1ABC", chan[4]) ||
              ale_lqa_get(&st[B].lqa, "DL1ABC", chan[3]) || ale_lqa_get(&st[B].lqa, "DL1ABC", chan[2]),
          "and it remembers who made a sound");
    tunes = st[B].tunes;
    run(600000);
    CHECK(!st[B].keyed && st[B].link.state == ALE_SCAN, "ten minutes of scanning sent nothing");
    CHECK(st[B].tunes - tunes > 1100 && st[B].tunes - tunes <= 1200, "at two channels a second: %d in 600 s",
          st[B].tunes - tunes);
}

/* ---- Off ---- */

static void off(void) {
    static const char *const to[] = {"ON6URE", "HFL", "@?@", "ON6???"};
    ale_heard_t              h = {.type = ALE_HEARD_WORD, .fresh = true, .tones = true, .word = ale_word(ALE_TO, "ON6")};
    int                      tunes, news = 0;

    set_up("B is off", 2, "KQ6XA", "ON6URE");
    ale_link_close(&st[B].link);
    tunes = st[B].tunes;
    for (size_t i = 0; i < sizeof(to) / sizeof(to[0]); i++) {
        ale_frame_t f;

        ale_frame(&f, to[i], "KQ6XA", 30, NULL, false);
        raw(A, &f, st[B].dial);
        for (int k = 0; k < 20; k++) {
            ale_link_answer(&st[B].link, now);
            ale_link_scan(&st[B].link, true, now);
            CHECK(ale_link_call(&st[B].link, to[i], 0, now) == ALE_CALL_BUSY, "a call to %s while off", to[i]);
            ale_link_end(&st[B].link, now);
            ale_link_heard(&st[B].link, &h, now, now);
            run(1000);
        }
    }
    for (int i = 0; i < 32; i++) news += st[B].news[i];
    CHECK(!st[B].keyed && st[B].tunes == tunes && st[B].link.state == ALE_OFF, "off: keyed %d times, tuned %d times",
          st[B].keyed, st[B].tunes - tunes);
    CHECK(!news, "and says nothing");

    /* Closed in the middle of a call: the transmission stops */
    set_up("A is closed while it calls", 2, "KQ6XA", "ON6URE");
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_CALL, 4000), "it is on the air");
    run(3000);
    ale_link_close(&st[A].link);
    run(40);
    CHECK(st[A].tx == ALE_TX_CUT, "the transmission is cut");
    run(60000);
    CHECK(st[A].keyed == 1, "and nothing follows");
}

/* ---- The operator's PTT comes first ---- */

static void ptt_first(void) {
    static const ale_state_t during[] = {ALE_LISTEN, ALE_CALL, ALE_WAIT_REPLY, ALE_ACK};

    for (size_t i = 0; i < sizeof(during) / sizeof(during[0]); i++) {
        int keyed, tunes;

        set_up("PTT while A calls", 2, "KQ6XA", "ON6URE");
        st[B].answers = during[i] == ALE_ACK;
        ale_link_call(&st[A].link, "ON6URE", 0, now);
        CHECK(reaches(A, during[i], 60000), "state %d", during[i]);
        if (during[i] == ALE_ACK)
            while (st[A].tx != ALE_TX_ON) step();
        ale_link_ptt(&st[A].link, now);
        step();
        CHECK(st[A].tx != ALE_TX_ON, "the transmission is over within a step (state %d)", during[i]);
        keyed = st[A].keyed;
        tunes = st[A].tunes;
        run(120000);
        CHECK(st[A].keyed == keyed && st[A].tunes == tunes && st[A].link.state == ALE_READY && !st[A].link.scanning,
              "and nothing keys or retunes the radio after it (state %d)", during[i]);
    }

    /* While it rings and the answer is ready to go */
    set_up("PTT while B rings", 2, "KQ6XA", "ON6URE");
    st[B].answers = true;
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(B, ALE_RINGING, 20000), "it rings");
    run(500);
    CHECK(st[B].link.armed, "Answer was pressed");
    ale_link_ptt(&st[B].link, now);
    st[B].answers = false;          /* it rings again, the call goes on; nobody presses this time */
    run(30000);
    CHECK(!st[B].keyed && st[B].link.state == ALE_READY, "no answer goes out after that");

    /* While it scans, and with a turn of the dial */
    set_up("PTT and dial while B scans", 2, "KQ6XA", "ON6URE");
    ale_link_ptt(&st[B].link, now);
    CHECK(st[B].link.state == ALE_READY && !st[B].link.scanning, "the PTT stops the scan");
    ale_link_scan(&st[B].link, true, now);
    run(2000);
    ale_link_moved(&st[B].link, st[B].dial + 100, now);
    CHECK(st[B].link.state == ALE_READY && !st[B].link.scanning && st[B].link.hz == st[B].dial + 100,
          "so does the dial, and it listens there");

    /* In the link the PTT is the talk */
    set_up("PTT in the link", 2, "KQ6XA", "ON6URE");
    st[B].answers = true;
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_LINKED, 60000), "linked");
    for (int i = 0; i < 20; i++) {
        ale_link_ptt(&st[A].link, now);
        run(20000);
    }
    CHECK(st[A].link.state == ALE_LINKED, "still linked after 400 s of talk");
    ale_link_moved(&st[A].link, st[A].dial + 80, now);
    CHECK(st[A].link.state == ALE_LINKED, "a voice brought into tune is no other channel");
    ale_link_moved(&st[A].link, st[A].dial + 5000, now);
    CHECK(st[A].link.state == ALE_READY && st[A].keyed == 2, "another channel is, and nothing is sent for it");
}

/* ---- A net ---- */

static void net(void) {
    set_up("A calls the net HFL, three answer", 4, "KQ6XA", "ON6URE", "OZ1XX", "DL1ABC");
    for (int i = B; i <= D; i++) st[i].answers = true;
    ale_link_call(&st[A].link, "HFL", 0, now);
    CHECK(st[A].link.kind == ALE_CALL_NET, "a net call");
    CHECK(reaches(A, ALE_WAIT_REPLY, 30000), "it goes out");
    CHECK(reaches(A, ALE_LINKED, 30000), "it is answered");
    run(1000);
    CHECK(st[A].link.peers == 3, "by %d", st[A].link.peers);
    for (int i = B; i <= D; i++) {
        CHECK(st[i].link.state == ALE_LINKED && st[i].keyed == 1 && st[i].link.kind == ALE_CALL_NET,
              "member %d is linked after one answer (state %d, %d sent)", i, st[i].link.state, st[i].keyed);
        CHECK(!strcmp(st[i].link.peer[0], "KQ6XA"), "with the caller");
    }
    CHECK(airs == 5, "%d transmissions", airs);
    for (int i = 1; i < airs; i++) CHECK(air[i].from >= air[i - 1].to, "number %d goes over the one before", i);
    for (int i = 1; i <= 3 && airs == 5; i++) {
        /* A caller of two words: the slots begin 23, 46 and 69 Tw after the call */
        int due = (23 * i) * 392 / 3;

        CHECK(air[i].who == i && abs((int)(air[i].from - air[0].to) - due) < 150, "slot %d at %d ms, due at %d", i,
              (int)(air[i].from - air[0].to), due);
    }
    CHECK(!strcmp(st[A].sent, "TO HFL, TO HFL, TIS KQ6, DATA XA@"), "the net is acknowledged: %s", st[A].sent);
    ale_link_end(&st[A].link, now);
    CHECK(reaches(B, ALE_SCAN, 5000) && reaches(C, ALE_SCAN, 1000) && reaches(D, ALE_SCAN, 1000), "all are let go");

    set_up("a member without a slot", 2, "KQ6XA", "ON6URE");
    st[B].link.cfg.self.net[0].slot = 0;
    st[B].answers                   = true;
    ale_link_call(&st[A].link, "HFL", 0, now);
    CHECK(reaches(B, ALE_LINKED, 40000) && !st[B].keyed, "listens and does not answer");
}

/* The published times (A.5.5.4.1.4), for addresses of one word */
static void slots(void) {
    CHECK(ale_slot_ms(1, 1, 1, false) == ALE_TW_MS(14) && ale_slot_ms(2, 1, 1, false) == ALE_TW_MS(28) &&
              ale_slot_ms(3, 1, 1, false) == ALE_TW_MS(42),
          "14, 28 and 42 Tw");
    CHECK(ale_slot_ms(1, 1, 1, true) == ALE_TW_MS(17) && ale_slot_ms(5, 1, 1, true) == ALE_TW_MS(85), "17 Tw with reports");
    CHECK(ale_wild_slot_ms(17, false) == ALE_TW_MS(340) && ale_wild_slot_ms(1, true) == ALE_TW_MS(23), "20 and 23 Tw");
}

/* ---- A wildcard ---- */

static void wildcard(void) {
    set_up("A calls ON6???, two of three answer", 4, "KQ6XA", "ON6URE", "ON6ABC", "ON66URE");
    for (int i = B; i <= D; i++) st[i].answers = true;
    ale_link_call(&st[A].link, "ON6???", 0, now);
    CHECK(st[A].link.kind == ALE_CALL_WILD, "a wildcard call");
    CHECK(reaches(A, ALE_WAIT_REPLY, 30000) && reaches(A, ALE_LINKED, 60000), "it is answered (state %d)",
          st[A].link.state);
    run(1000);
    CHECK(st[A].link.peers == 2, "by %d", st[A].link.peers);
    CHECK(st[B].link.state == ALE_LINKED && st[C].link.state == ALE_LINKED, "both are linked: %d %d", st[B].link.state,
          st[C].link.state);
    CHECK(st[B].keyed == 1 && st[C].keyed == 1 && !st[D].keyed && st[D].link.state != ALE_LINKED,
          "the one it does not mean sent nothing");
    CHECK(strstr(st[A].sent, "DATA URE") && strstr(st[A].sent, "DATA ABC"), "both are named: %s", st[A].sent);
    ale_link_end(&st[A].link, now);
    CHECK(reaches(B, ALE_SCAN, 8000) && reaches(C, ALE_SCAN, 1000), "both are let go");

    set_up("a call to any station", 2, "KQ6XA", "ON6URE");
    st[B].answers = true;
    ale_link_call(&st[A].link, "@@?", 0, now);
    CHECK(st[A].link.kind == ALE_CALL_ANY && reaches(A, ALE_LINKED, 90000) && reaches(B, ALE_LINKED, 2000) &&
              !strcmp(st[A].link.peer[0], "ON6URE"),
          "is answered and linked the same way");
}

/* ---- Everybody ---- */

static void all_call(void) {
    set_up("A calls everybody", 3, "KQ6XA", "ON6URE", "OZ1XX");
    st[B].answers = st[C].answers = true;
    ale_link_call(&st[A].link, ALE_ALLCALL, 0, now);
    CHECK(reaches(A, ALE_LINKED, 30000), "it goes out, and A may speak");
    run(1000);
    CHECK(st[B].link.state == ALE_LINKED && st[C].link.state == ALE_LINKED, "both listen: %d %d", st[B].link.state,
          st[C].link.state);
    CHECK(!st[B].keyed && !st[C].keyed, "and nobody answers, though the operators would");
    CHECK(st[A].link.kind == ALE_CALL_ALL && st[B].link.kind == ALE_CALL_ALL && !strcmp(st[B].link.peer[0], "KQ6XA"),
          "they know who it is");

    /* One of them wants to talk: an individual call on the spot, which A's operator takes */
    ale_link_scan(&st[A].link, false, now);
    ale_link_end(&st[A].link, now);
    CHECK(reaches(C, ALE_SCAN, 5000) && st[C].news[ALE_NEWS_LEFT] == 1, "A's end lets them go");

    set_up("a listener calls the caller", 2, "KQ6XA", "ON6URE");
    ale_link_call(&st[A].link, ALE_ALLCALL, 0, now);
    CHECK(reaches(B, ALE_LINKED, 40000), "B listens");
    ale_link_scan(&st[A].link, false, now);
    run(1000);
    ale_link_ptt(&st[A].link, now);
    ale_link_close(&st[A].link);        /* A's own link of the all call is over: it waits on the channel */
    ale_link_open(&st[A].link, &io, &st[A], &st[B].link.cfg, &st[A].lqa, st[A].dial, now);
    strcpy(st[A].link.cfg.self.addr, "KQ6XA");
    st[A].answers = true;
    CHECK(ale_link_can_answer(&st[B].link, now) && ale_link_answer(&st[B].link, now), "B can call A");
    CHECK(reaches(B, ALE_LINKED, 15000) && reaches(A, ALE_LINKED, 1000), "and gets a link");
    CHECK(!strncmp(st[B].sent, "TO KQ6, DATA XA@, TO KQ6, DATA XA@, TIS ON6", 43), "A is on the channel: %s",
          st[B].sent);
}

/* ---- The best channel, if it is free ---- */

static void best_channel(void) {
    ale_frame_t f;

    set_up("A has heard B on two channels", 2, "KQ6XA", "ON6URE");
    ale_lqa_heard(&st[A].lqa, "ON6URE", chan[1], 9, 3, io_clock(NULL));
    ale_lqa_heard(&st[A].lqa, "ON6URE", chan[5], 21, 0, io_clock(NULL));
    st[B].answers = true;
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(st[A].link.try_hz[0] == chan[5] && st[A].link.try_hz[1] == chan[1], "the stronger one first: %d, then %d",
          st[A].link.try_hz[0], st[A].link.try_hz[1]);
    CHECK(reaches(A, ALE_LINKED, 60000) && air[0].hz == chan[5] && airs == 3, "the link is on it");

    set_up("nothing measured", 2, "KQ6XA", "ON6URE");
    ale_link_scan(&st[A].link, false, now);
    st[A].dial = chan[3];
    ale_link_moved(&st[A].link, chan[3], now);
    ale_link_call(&st[A].link, ALE_ALLCALL, 0, now);
    CHECK(st[A].link.tries == CHANNELS - 1 && st[A].link.try_hz[0] == chan[3] && st[A].link.try_hz[1] == chan[1] &&
              st[A].link.try_hz[2] == chan[2] && st[A].link.try_hz[3] == chan[5] && st[A].link.try_hz[4] == chan[0],
          "where the radio is, then the nearest: %d, %d, %d", st[A].link.try_hz[0], st[A].link.try_hz[1],
          st[A].link.try_hz[2]);
    ale_link_end(&st[A].link, now);
    ale_lqa_heard(&st[A].lqa, "ON6URE", chan[0], 5, 10, io_clock(NULL));
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(st[A].link.try_hz[0] == chan[0] && st[A].link.try_hz[1] == chan[3], "one that was measured before them all: %d, %d",
          st[A].link.try_hz[0], st[A].link.try_hz[1]);

    set_up("the best one is in use", 2, "KQ6XA", "ON6URE");
    carrier_hz = chan[5];
    ale_lqa_heard(&st[A].lqa, "ON6URE", chan[1], 9, 3, io_clock(NULL));
    ale_lqa_heard(&st[A].lqa, "ON6URE", chan[5], 21, 0, io_clock(NULL));
    st[B].answers = true;
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_LINKED, 60000) && air[0].hz == chan[1] && airs == 3 && st[A].news[ALE_NEWS_IN_USE] == 1,
          "the next best one, and not a tone on the first");

    set_up("the only one is in use", 2, "KQ6XA", "ON6URE");
    carrier_hz = chan[5];
    ale_link_call(&st[A].link, "ON6URE", chan[5], now);
    CHECK(reaches(A, ALE_SCAN, 20000) && !st[A].keyed && st[A].news[ALE_NEWS_FAILED] == 0 &&
              st[A].news[ALE_NEWS_IN_USE] == 3,
          "tried twice, and nothing sent: %d", st[A].keyed);

    set_up("in use at first", 2, "KQ6XA", "ON6URE");
    carrier_hz = chan[5];
    ale_lqa_heard(&st[A].lqa, "ON6URE", chan[5], 21, 0, io_clock(NULL));
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_CALL, 10000), "it goes elsewhere first");
    carrier_hz = 0;
    CHECK(reaches(A, ALE_SCAN, 200000) && air[airs - 1].hz == chan[5] && airs == 5, "and comes back to it at the end");

    set_up("the operator does without listening", 2, "KQ6XA", "ON6URE");
    carrier_hz               = chan[5];
    st[A].link.cfg.listen = false;
    ale_link_call(&st[A].link, "ON6URE", chan[5], now);
    CHECK(reaches(A, ALE_CALL, 1100) && st[A].keyed == 1, "it is sent as soon as the radio has settled there");
    CHECK(now - st[A].link.tuned_at >= 1000, "and no sooner: %d ms", (int)(now - st[A].link.tuned_at));

    /* Two ALE stations: the call waits for the other's */
    set_up("another ALE call on the channel", 3, "KQ6XA", "ON6URE", "OZ1XX");
    ale_frame(&f, "SAM", "JOE", 60, NULL, false);
    raw(C, &f, chan[1]);
    run(500);
    ale_link_call(&st[A].link, "ON6URE", chan[1], now);
    CHECK(reaches(A, ALE_SCAN, 20000) && !st[A].keyed, "nothing is sent over it");
}

/* ---- The other ends a call may come to ---- */

static void no_link(void) {
    ale_frame_t f;
    int         keyed;

    set_up("B refuses", 2, "KQ6XA", "ON6URE");
    ale_link_call(&st[A].link, "ON6URE", chan[1], now);
    CHECK(reaches(A, ALE_WAIT_REPLY, 30000), "the call is out");
    ale_frame(&f, "KQ6XA", "ON6URE", 0, NULL, true);
    raw(B, &f, chan[1]);
    CHECK(reaches(A, ALE_SCAN, 6000) && st[A].news[ALE_NEWS_REFUSED] == 1 && st[A].keyed == 1, "and the operator is told");

    set_up("B answers three seconds late, as HFLink allows", 2, "KQ6XA", "ON6URE");
    ale_link_call(&st[A].link, "ON6URE", chan[1], now);
    CHECK(reaches(A, ALE_WAIT_REPLY, 30000), "the call is out");
    run(3000);
    ale_frame(&f, "KQ6XA", "ON6URE", 0, NULL, false);
    raw(B, &f, chan[1]);
    CHECK(reaches(A, ALE_LINKED, 8000), "it is waited for");

    set_up("somebody else answers", 2, "KQ6XA", "ON6URE");
    ale_link_call(&st[A].link, "ON6URE", chan[1], now);
    CHECK(reaches(A, ALE_WAIT_REPLY, 30000), "the call is out");
    ale_frame(&f, "KQ6XA", "OZ1XX", 0, NULL, false);
    raw(B, &f, chan[1]);
    CHECK(reaches(A, ALE_SCAN, 20000) && !st[A].news[ALE_NEWS_ANSWERED] && !st[A].news[ALE_NEWS_LINKED] &&
              st[A].keyed == 1,
          "that is no answer");

    set_up("the acknowledgment does not come", 2, "KQ6XA", "ON6URE");
    st[B].answers = true;
    ale_link_scan(&st[B].link, false, now);
    run(600);
    ale_frame(&f, "ON6URE", "KQ6XA", 20, NULL, false);
    raw(A, &f, st[B].dial);
    CHECK(reaches(B, ALE_WAIT_ACK, 20000) && reaches(B, ALE_READY, 6000) && st[B].news[ALE_NEWS_NO_ACK] == 1 &&
              st[B].keyed == 1,
          "the operator is told, and B goes back");

    set_up("the acknowledgment says TWAS", 2, "KQ6XA", "ON6URE");
    st[B].answers = true;
    ale_link_scan(&st[B].link, false, now);
    run(600);
    ale_frame(&f, "ON6URE", "KQ6XA", 20, NULL, false);
    raw(A, &f, st[B].dial);
    CHECK(reaches(B, ALE_WAIT_ACK, 20000), "answered");
    ale_frame(&f, "ON6URE", "KQ6XA", 0, NULL, true);
    raw(A, &f, st[B].dial);
    CHECK(reaches(B, ALE_READY, 6000) && st[B].news[ALE_NEWS_LEFT] == 1 && !st[B].news[ALE_NEWS_LINKED], "no link");

    set_up("a call for ON6ABC", 2, "KQ6XA", "ON6URE");
    st[B].answers = true;
    ale_link_scan(&st[B].link, false, now);
    run(600);
    ale_frame(&f, "ON6ABC", "KQ6XA", 20, NULL, false);
    raw(A, &f, st[B].dial);
    CHECK(reaches(B, ALE_RINGING, 5000), "begins like one for ON6URE");
    run(15000);
    CHECK(!st[B].keyed && st[B].news[ALE_NEWS_NOT_US] == 1 && st[B].link.state == ALE_READY,
          "and is not answered, though the operator pressed Answer");

    for (int i = 0; i < 3; i++) {
        set_up("on the channel after the call: a tone as ALE's, one between them, nobody", 2, "KQ6XA", "ON6URE");
        st[B].answers = true;
        ale_link_scan(&st[B].link, false, now);
        run(600);
        ale_frame(&f, "ON6URE", "KQ6XA", 20, NULL, false);
        raw(A, &f, st[B].dial);
        CHECK(reaches(B, ALE_ANSWER, 20000), "about to answer");
        carrier_hz = i < 2 ? st[B].dial : 0;
        carrier_af = i ? 1125.0f : 1230.0f;
        run(3000);
        if (i < 2)
            CHECK(!st[B].keyed && st[B].news[ALE_NEWS_IN_USE] == 1 && st[B].news[ALE_NEWS_MISSED] == 1,
                  "nothing is sent over it (%d)", i);
        else CHECK(st[B].keyed == 1, "answered");
    }
    carrier_hz = 0;

    set_up("the radio refuses to transmit", 2, "KQ6XA", "ON6URE");
    st[A].refuse = true;
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_CALL, 4000) || st[A].news[ALE_NEWS_NOT_SENT], "it tries");
    run(30000);
    CHECK(st[A].news[ALE_NEWS_NOT_SENT] == 1 && st[A].link.state == ALE_SCAN && !st[A].keyed, "once, and says so");

    set_up("the transmission is cut", 2, "KQ6XA", "ON6URE");
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_CALL, 4000), "it is on the air");
    run(2000);
    st[A].stop = true;          /* the SWR protection */
    run(60000);
    CHECK(st[A].news[ALE_NEWS_NOT_SENT] == 1 && st[A].keyed == 1, "no other channel is tried after that");

    set_up("the operator stops the call", 2, "KQ6XA", "ON6URE");
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_CALL, 4000), "it is on the air");
    run(2000);
    ale_link_end(&st[A].link, now);
    keyed = st[A].keyed;
    run(60000);
    CHECK(st[A].tx == ALE_TX_CUT && st[A].keyed == keyed && st[A].link.state == ALE_SCAN && st[A].link.scanning,
          "it is cut, and the scan goes on");
}

/* Links made on weak signals, both ends scanning: table A-II wants 95 of 100 at 0 dB, 85 at -0.5 */
static void weak(void) {
    static const struct {
        double db;
        int    least;
    } level[] = {{0.0, 38}, {-0.5, 34}, {-2.5, 10}};

    for (size_t k = 0; k < sizeof(level) / sizeof(level[0]); k++) {
        int links = 0;

        for (int i = 0; i < 40; i++) {
            set_up("weak signals", 2, "SAM", "JOE");
            for (int c = 0; c < CHANNELS; c++) snr[A][B][c] = snr[B][A][c] = level[k].db;
            st[B].answers = true;
            run((int)(rnd() % 3000));
            ale_link_call(&st[A].link, "JOE", chan[i % 4], now);
            links += reaches(A, ALE_LINKED, 40000) && reaches(B, ALE_LINKED, 1000);
        }
        printf("  linked at %+.1f dB in 3 kHz: %d of 40 (at least %d)\n", level[k].db, links, level[k].least);
        CHECK(links >= level[k].least, "at %.1f dB: %d of 40", level[k].db, links);
    }
}

static void no_channels(void) {
    ale_channel_t one = {.hz = 7185000, .scan = false};

    set_up("nothing to scan", 2, "KQ6XA", "ON6URE");
    ale_link_set_channels(&st[A].link, &one, 1);
    run(2000);
    CHECK(st[A].link.state == ALE_READY && !st[A].link.scanning && st[A].news[ALE_NEWS_NO_CHANNELS] == 1, "it says so");
    CHECK(ale_link_call(&st[A].link, "ON6URE", 0, now) == ALE_CALL_NO_CHANNEL, "nor to call on");
    CHECK(ale_link_call(&st[A].link, "ON6URE", 14109000, now) == ALE_CALL_NO_CHANNEL, "nor where it may not transmit");
    CHECK(ale_link_call(&st[A].link, "KQ6XA", 7185000, now) == ALE_CALL_SELF, "no call to itself");
    CHECK(ale_link_call(&st[A].link, "ON6URE/P", 7185000, now) == ALE_CALL_BAD_ADDRESS &&
              ale_link_call(&st[A].link, "?@?", 7185000, now) == ALE_CALL_BAD_ADDRESS &&
              ale_link_call(&st[A].link, "@@@", 7185000, now) == ALE_CALL_BAD_ADDRESS,
          "nor to what is no address to call");
    st[A].link.cfg.self.addr[0] = '\0';
    CHECK(ale_link_call(&st[A].link, "ON6URE", 7185000, now) == ALE_CALL_NO_ADDRESS, "nor without an own one");
    run(5000);
    CHECK(!st[A].keyed, "and nothing was sent");
}

static void short_idle(ale_cfg_t *c) {
    c->idle_ms = 30000;
}

static void no_idle(ale_cfg_t *c) {
    c->idle_ms = 0;
}

static void idle(void) {
    set_up("nobody uses the link", 2, "KQ6XA", "ON6URE");
    st[B].answers = true;
    cfg_change(A, short_idle);
    cfg_change(B, no_idle);
    ale_link_call(&st[A].link, "ON6URE", 0, now);
    CHECK(reaches(A, ALE_LINKED, 60000), "linked");
    run(20000);
    ale_link_voice(&st[A].link, now);
    run(20000);
    CHECK(st[A].link.state == ALE_LINKED, "a voice heard keeps it");
    run(15000);
    CHECK(st[A].link.state == ALE_SCAN && st[A].news[ALE_NEWS_IDLE] == 1 && st[A].keyed == 2,
          "it is over after 30 s, and nothing is sent for it");
    run(600000);
    CHECK(st[B].link.state == ALE_LINKED, "with the time switched off it stays");
}

static void want_reports(ale_cfg_t *c) {
    c->reports = true;
}

static void reports(void) {
    const ale_lqa_entry_t *a, *b;
    int                    c;

    set_up("both ask how they are heard", 2, "KQ6XA", "ON6URE");
    for (c = 0; c < CHANNELS; c++) snr[B][A][c] = 20.0;     /* B is heard better than A */
    st[B].answers = true;
    cfg_change(A, want_reports);
    cfg_change(B, want_reports);
    ale_link_call(&st[A].link, "ON6URE", chan[1], now);
    CHECK(reaches(B, ALE_LINKED, 60000), "linked");
    a = ale_lqa_get(&st[A].lqa, "ON6URE", chan[1]);
    b = ale_lqa_get(&st[B].lqa, "KQ6XA", chan[1]);
    CHECK(a && b && a->tx_at && b->tx_at, "both were told");
    if (!a || !b) return;
    CHECK(a->tx_sinad == b->rx_sinad || abs(a->tx_sinad - b->rx_sinad) <= 2, "A was heard at %d dB, and knows %d",
          b->rx_sinad, a->tx_sinad);
    CHECK(a->rx_sinad > a->tx_sinad + 4, "B is heard better (%d dB) than A (%d dB)", a->rx_sinad, a->tx_sinad);
    CHECK(strstr(st[A].sent, "CMD a"), "the acknowledgment carried the report B asked for: %s", st[A].sent);
}

int main(int argc, char **argv) {
    (void)argv;
    trace = argc > 1;
    slots();
    individual();
    unanswered();
    answer_times();
    scan_is_silent();
    off();
    ptt_first();
    net();
    wildcard();
    all_call();
    best_channel();
    no_link();
    no_channels();
    weak();
    idle();
    reports();
    switch_off();
    return result("link_test");
}
