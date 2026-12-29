/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE (#272) without a radio, the first of three: words, tones, addresses and frames (src/ale.c), the modem and the
 *  busy detector (src/ale_modem.c), the memory of the channels (src/ale_lqa.c).
 *
 *  What must come out was worked out by hand or by another program from the rules of MIL-STD-188-141D, Appendix A, and
 *  is written here as such: never taken from the code under test. README.md tells which is which.
 */

#include "test.h"

#include "ale_lqa.h"
#include "ale_modem.h"
#include "ale_setup.h"

#include <unistd.h>

#define SENT_RATE 44100     /* what tx_player.c plays: AUDIO_PLAY_RATE */

/* ---- The code ---- */

static void golay(void) {
    uint32_t back;
    int      lost = 0, wrong = 0;

    /* The published example: 110100010101 is followed by 010101100110 */
    CHECK(ale_golay(0xD15) == 0xD15566, "the published code word is %06X", ale_golay(0xD15));
    CHECK(ale_golay(0x800) == 0x800AE3 && ale_golay(0x001) == 0x0015C7, "the first and the last row: %06X %06X",
          ale_golay(0x800), ale_golay(0x001));

    for (uint32_t d = 5; d < 4096; d += 151)
        for (int i = 0; i < 24; i++)
            for (int j = i; j < 24; j++)
                for (int k = j; k < 24; k++) {      /* one, two and three bits wrong */
                    uint32_t bad = (1u << i) | (1u << j) | (1u << k);

                    if (ale_golay_read(ale_golay(d) ^ bad, &back) != __builtin_popcount(bad) || back != d) lost++;
                }
    CHECK(!lost, "%d of the words with up to three bits wrong were not put right", lost);
    for (int i = 0; i < 2000; i++) {                /* four are seen, and not turned into something else */
        uint32_t bad = 0;

        while (__builtin_popcount(bad) < 4) bad |= 1u << (rnd() % 24);
        if (ale_golay_read(ale_golay((uint32_t)i) ^ bad, &back) >= 0) wrong++;
    }
    CHECK(!wrong, "%d words with four bits wrong were taken", wrong);
}

/* ---- The tones of a word ----
 *
 * The digits (0 is 750 Hz, 7 is 2500 Hz) come from a program of twenty lines written from the rules alone: long division
 * by the generator, the check bits of the second half inverted, one bit of each half in turn, a 0, all of it three
 * times, and the table of tones and their three bits */
static void tone_order(void) {
    static const struct {
        ale_pre_t   pre;
        const char *ch, *tones;
    } want[] = {
        {ALE_TO, "SAM", "1075025176454157073271574352505403114054212657250"},
        {ALE_DATA, "UEL", "0175115046306007004277572360370300214324163713010"},
        {ALE_REP, "PI@", "6475001041650571353270072045724062614003172241503"},
        {ALE_TIS, "JOE", "7546732124176531325341176504356061562074357212473"},
        {ALE_TWAS, "JOE", "1546732134640532055341176235026172562074366271474"},
        {ALE_TO, "@?@", "2646000313314025145370010610501575263000737727054"},
    };
    static const int hz_of[8] = {750, 1000, 1500, 1250, 2500, 2250, 1750, 2000};     /* by the three bits */
    ale_word_t       back;
    int              bad = 0;

    for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
        uint8_t tones[ALE_WORD_TONES];
        char    got[ALE_WORD_TONES + 1] = {0};

        ale_word_tones(ale_word(want[i].pre, want[i].ch), tones);
        for (int k = 0; k < ALE_WORD_TONES; k++) got[k] = (char)('0' + tones[k]);
        CHECK(!strcmp(got, want[i].tones), "%s %s\n    sends %s\n    not   %s", pre_name[want[i].pre], want[i].ch, got,
              want[i].tones);
    }
    for (unsigned t = 0; t < 8; t++)
        CHECK(hz_of[ale_tone_bits(t)] == ALE_TONE_HZ((int)t), "the bits of the tone of %d Hz", ALE_TONE_HZ((int)t));
    for (int i = 0; i < 5000; i++) {
        ale_word_t w = (ale_word_t)(rnd() & 0xFFFFFF);

        if (ale_bits_word(ale_word_bits(w), &back) != 0 || back != w) bad++;
    }
    CHECK(!bad, "%d words did not come back from their own bits", bad);
}

/* ---- Addresses ---- */

static void addresses(void) {
    static const struct {
        const char *addr, *words;
    } split[] = {       /* the standard's own examples of addresses, and the shortest */
        {"JOE", "TO JOE"},
        {"MIAMI", "TO MIA, DATA MI@"},
        {"EDWARD", "TO EDW, DATA ARD"},
        {"MISSISSIPPI", "TO MIS, DATA SIS, REP SIP, DATA PI@"},
        {"ABCDEFGHIJKLMNO", "TO ABC, DATA DEF, REP GHI, DATA JKL, REP MNO"},
        {"AB", "TO AB@"},
        {"A", "TO A@@"},
    };
    static const struct {
        const char *addr;
        ale_addr_t  type;
    } type[] = {
        {"ON6URE", ALE_ADDR_PLAIN}, {"A", ALE_ADDR_PLAIN}, {"ABCDEFGHIJKLMNO", ALE_ADDR_PLAIN},
        {"ON6???", ALE_ADDR_WILD}, {"???", ALE_ADDR_WILD}, {"?", ALE_ADDR_WILD},
        {"@?@", ALE_ADDR_ALL}, {"@A@", ALE_ADDR_ALL}, {"@9@", ALE_ADDR_ALL},
        {"@@?", ALE_ADDR_ANY}, {"@@A", ALE_ADDR_ANY}, {"@AB", ALE_ADDR_ANY}, {"@A?", ALE_ADDR_ANY},
        {"?@?", ALE_ADDR_LINK}, {"@@@", ALE_ADDR_NULL},
        /* reserved, or no address at all */
        {"@?B", ALE_ADDR_BAD}, {"@??", ALE_ADDR_BAD}, {"", ALE_ADDR_BAD}, {"ON6URE/P", ALE_ADDR_BAD},
        {"on6ure", ALE_ADDR_BAD}, {"ABCDEFGHIJKLMNOP", ALE_ADDR_BAD}, {"A@B", ALE_ADDR_BAD}, {"ABC@", ALE_ADDR_BAD},
    };
    static const char *const call[][2] = {      /* HFLink's rules for callsigns */
        {"ON6URE", "ON6URE"}, {"on6ure", "ON6URE"}, {"VR2/KQ6XA", "VR2KQ6XA"}, {"KQ6XA/M", "KQ6XA1"},
        {"KQ6XA/P", "KQ6XA2"}, {"KQ6XA/4", "KQ6XA4"}, {"KQ6XA/MM", "KQ6XA1MM"}, {"F/ON6URE/P", "FON6URE2"},
        {"", ""}, {"AAAAAAAA/BBBBBBBBB/M", "AAAAAAAABBBBBBB"},
    };

    for (size_t i = 0; i < sizeof(split) / sizeof(split[0]); i++) {
        ale_frame_t f;

        f.n = ale_addr_words(ALE_TO, split[i].addr, f.w);
        CHECK(!strcmp(frame_text(&f), split[i].words), "%s is sent as %s", split[i].addr, frame_text(&f));
    }
    for (size_t i = 0; i < sizeof(type) / sizeof(type[0]); i++)
        CHECK(ale_addr_type(type[i].addr) == type[i].type, "the type of \"%s\" is %d", type[i].addr,
              ale_addr_type(type[i].addr));
    for (size_t i = 0; i < sizeof(call) / sizeof(call[0]); i++) {
        char a[ALE_ADDR_LEN];

        ale_addr_from_call(call[i][0], a);
        CHECK(!strcmp(a, call[i][1]), "%s becomes %s", call[i][0], a);
    }
}

/* ---- Frames, word by word as the standard shows them ---- */

static void frames(void) {
    static const char trio[3][ALE_ADDR_LEN] = {"BOB", "EDGAR", "SAMUEL"};
    static const char pair[2][ALE_ADDR_LEN] = {"BOB", "SAM"};
    static char       many[9][ALE_ADDR_LEN];
    ale_report_t      all = {.ask = true, .mp = 7, .sinad = 31, .ber = 31}, some = {.mp = 1, .sinad = 18, .ber = 5}, r;
    ale_frame_t       f;

    CHECK(ale_frame(&f, "SAM", "JOE", 0, NULL, false) && !strcmp(frame_text(&f), "TO SAM, TO SAM, TIS JOE"),
          "a call: %s", frame_text(&f));
    CHECK(ale_frame(&f, "JOE", "SAM", 0, NULL, true) && !strcmp(frame_text(&f), "TO JOE, TO JOE, TWAS SAM"),
          "the end of a link: %s", frame_text(&f));
    CHECK(ale_frame(&f, "SAMUEL", "JOE", 3, NULL, false) &&
              !strcmp(frame_text(&f), "TO SAM, TO SAM, TO SAM, TO SAM, DATA UEL, TO SAM, DATA UEL, TIS JOE"),
          "a scanning call: %s", frame_text(&f));
    CHECK(ale_frame(&f, "SAM", "EDWARD", 0, &all, false) &&
              !strncmp(frame_text(&f), "TO SAM, TO SAM, CMD a", 21) && f.n == 5 && f.w[2] == 0xD87FFF,
          "a call that asks for a report: %s, %06X", frame_text(&f), f.w[2]);
    CHECK(ale_word_report(f.w[2], &r) && r.ask && r.mp == 7 && r.sinad == 31 && r.ber == 31, "that report read back");
    /* CMD, "a", no question, 1 ms, 18 dB, 5 votes: 110 1100001 0 001 10010 00101 */
    CHECK(ale_report_word(&some) == 0xD84645, "a report: %06X", ale_report_word(&some));
    CHECK(ale_frame_group(&f, pair, 2, "JOE", false) == 2 &&
              !strcmp(frame_text(&f), "TO BOB, REP SAM, TO BOB, REP SAM, TIS JOE"),
          "to two of one word: %s", frame_text(&f));
    CHECK(ale_frame_group(&f, trio, 3, "JOE", true) == 3 &&
              !strcmp(frame_text(&f), "TO BOB, REP EDG, DATA AR@, TO SAM, DATA UEL, "
                                      "TO BOB, REP EDG, DATA AR@, TO SAM, DATA UEL, TWAS JOE"),
          "to three: %s", frame_text(&f));
    for (int i = 0; i < 9; i++) snprintf(many[i], ALE_ADDR_LEN, "ON%dURE", i);
    CHECK(ale_frame_group(&f, many, 9, "JOE", false) == 6 && f.n == 25, "twelve words of address are the most: %d", f.n);
    CHECK(!ale_frame(&f, "SAM", "HF?", 0, NULL, false) && !ale_frame(&f, "SAM", "@?@", 0, NULL, false) &&
              !ale_frame(&f, "S/M", "JOE", 0, NULL, false) && !f.n,
          "no frame without a sender's or with a wrong address");
    ale_frame(&f, "SAM", "JOE", 0, NULL, false);
    CHECK(ale_frame_ms(&f) == 1176, "three words last %d ms", ale_frame_ms(&f));
}

/* ---- Over the air: the modulator's samples as tx_player.c plays them, noise, and the receiver ---- */

typedef struct {
    ale_reader_t reader;
    int          done, broken, words;
    ale_reader_t got;
} listener_t;

static void hear(const ale_heard_t *h, void *ctx) {
    listener_t *l = ctx;
    ale_read_t  r;

    if (h->type == ALE_HEARD_TONES) return;
    if (h->type == ALE_HEARD_WORD) {
        l->words++;
        if (h->fresh) ale_read_start(&l->reader);
        r = ale_read_word(&l->reader, h->word, h->votes, h->noise);
    } else {
        r = ale_read_gap(&l->reader, h->tones);
    }
    if (r == ALE_READ_DONE) {
        l->done++;
        l->got = l->reader;
    }
    if (r == ALE_READ_BROKEN) l->broken++;
    if (r == ALE_READ_DONE || r == ALE_READ_BROKEN) ale_read_start(&l->reader);
}

/* A Watterson channel: two paths, each fading by itself */
typedef struct {
    double delay_s, spread_hz;      /* 0, 0: a plain one */
} fading_t;

typedef struct {
    double f[16], p[16];
} path_fade_t;

static void fade_new(path_fade_t *t, double spread) {
    for (int i = 0; i < 16; i++) {
        t->f[i] = gauss1() * spread / 2.0;
        t->p[i] = 2.0 * M_PI * rnd01();
    }
}

static void fade_at(const path_fade_t *t, double s, double *re, double *im) {
    *re = *im = 0.0;
    for (int i = 0; i < 16; i++) {
        *re += cos(2.0 * M_PI * t->f[i] * s + t->p[i]) / sqrt(32.0);
        *im += sin(2.0 * M_PI * t->f[i] * s + t->p[i]) / sqrt(32.0);
    }
}

/* snr_db in 3 kHz, as the standard counts it; off_hz: tuned beside it */
static listener_t over_the_air(const ale_frame_t *f, double snr_db, double off_hz, fading_t fading) {
    const int    R = ALE_RX_RATE, lead = R / 4 + (int)(rnd01() * R / 5), tail = R * 9 / 20;
    size_t       n = (size_t)ale_frame_ms(f) * SENT_RATE / 1000 + 1;
    int16_t     *pcm = malloc(n * sizeof(*pcm));
    ale_mod_t    m;
    listener_t   l = {0};
    ale_rx_t    *rx = ale_rx_new(hear, &l);
    path_fade_t  one, two;
    int          total, d = (int)(fading.delay_s * R + 0.5);
    double       power = 0.0, sigma, phase = 2.0 * M_PI * rnd01(), a1 = 1.0, b1 = 0.0, a2 = 0.0, b2 = 0.0;
    float       *x, *q, *y;

    ale_mod_start(&m, f, SENT_RATE);
    n = ale_mod_fill(&m, pcm, n);
    total = lead + (int)(n / 4) + tail;
    x = calloc((size_t)total, sizeof(*x));
    q = calloc((size_t)total, sizeof(*q));
    y = calloc((size_t)total, sizeof(*y));
    for (size_t i = 0; i < n / 4; i++) {
        x[lead + (int)i] = pcm[4 * i] / 32768.0f;
        power += x[lead + (int)i] * x[lead + (int)i];
    }
    power /= (double)(n / 4);
    if (off_hz != 0.0 || d)
        for (int i = 0; i < total; i++)     /* the other quadrature, to turn it with */
            for (int k = -31; k <= 31; k += 2)
                if (i - k >= 0 && i - k < total)
                    q[i] += x[i - k] * (float)(2.0 / (M_PI * k) * (0.54 + 0.46 * cos(M_PI * k / 32.0)));
    fade_new(&one, fading.spread_hz);
    fade_new(&two, fading.spread_hz);
    sigma = sqrt(power / pow(10.0, snr_db / 10.0) * (R / 2.0) / 3000.0);
    for (int i = 0; i < total; i++) {
        double t = (double)i / R, re, im, c, s;

        if (d && i % 16 == 0) {
            fade_at(&one, t, &a1, &b1);
            fade_at(&two, t, &a2, &b2);
        }
        re = x[i] * a1 - q[i] * b1;
        im = x[i] * b1 + q[i] * a1;
        if (d && i >= d) {
            re += x[i - d] * a2 - q[i - d] * b2;
            im += x[i - d] * b2 + q[i - d] * a2;
        }
        c    = off_hz != 0.0 ? cos(2.0 * M_PI * off_hz * t + phase) : 1.0;
        s    = off_hz != 0.0 ? sin(2.0 * M_PI * off_hz * t + phase) : 0.0;
        y[i] = (float)(re * c - im * s + sigma * noise());
    }
    ale_read_start(&l.reader);
    ale_rx_put(rx, y, (size_t)total);
    ale_rx_free(rx);
    free(pcm);
    free(x);
    free(q);
    free(y);
    return l;
}

static const fading_t plain = {0.0, 0.0};

/* An address of every length goes out as audio and comes back the same */
static void there_and_back(void) {
    static const char *const addr[] = {"JOE", "ON6U", "KQ6XA", "ON6URE", "VR2KQ6XA", "MISSISSIPPI", "ABCDEFGHIJKLMNO"};

    for (size_t i = 0; i < sizeof(addr) / sizeof(addr[0]); i++) {
        const char *from = addr[sizeof(addr) / sizeof(addr[0]) - 1 - i];
        ale_frame_t f;
        listener_t  l;

        ale_frame(&f, addr[i], from, 4, NULL, i & 1);
        l = over_the_air(&f, 6.0, 0.0, plain);
        CHECK(l.done == 1 && l.got.called && l.got.to_n == 1 && !strcmp(l.got.to[0], addr[i]) && l.got.have_from &&
                  !strcmp(l.got.from, from) && l.got.over == (i & 1) && !l.got.group,
              "%s called by %s was read as %s called by %s (%d frames)", addr[i], from, l.got.to_n ? l.got.to[0] : "-",
              l.got.have_from ? l.got.from : "-", l.done);
        CHECK(l.words == f.n, "%d words were sent, %d came in", f.n, l.words);
    }
}

/* ---- The kinds of call, told apart ---- */

static void kinds(void) {
    static const ale_self_t joe = {.addr = "JOE", .net = {{"HFN", 1, 3}, {"HFL", 1, 3}}, .nets = 2};
    static const struct {
        const char *to;
        ale_call_t  kind;
        const char *what;
    } call[] = {
        {"JOE", ALE_CALL_INDIVIDUAL, "an individual call"},
        {"HFL", ALE_CALL_NET, "a net call"},
        {"@?@", ALE_CALL_ALL, "an all call"},
        {"@E@", ALE_CALL_ALL, "an all call to addresses that end in E"},
        {"J?E", ALE_CALL_WILD, "a wildcard call"},
        {"???", ALE_CALL_WILD, "a wildcard call to every address of three"},
        {"@@?", ALE_CALL_ANY, "an any call"},
        {"@@E", ALE_CALL_ANY, "an any call to addresses that end in E"},
        {"@OE", ALE_CALL_ANY, "an any call to addresses that end in OE"},
        {"?@?", ALE_CALL_LINK, "a call in the link"},
        {"BOB", ALE_CALL_OTHER, "a call to another station"},
        {"JOEL", ALE_CALL_OTHER, "a call to a longer address"},
        {"HFX", ALE_CALL_OTHER, "a call to a net that is not ours"},
        {"@A@", ALE_CALL_OTHER, "an all call to addresses that end in A"},
        {"J??X", ALE_CALL_OTHER, "a wildcard call to longer addresses"},
        {"B?E", ALE_CALL_OTHER, "a wildcard call to others"},
        {"@@A", ALE_CALL_OTHER, "an any call to addresses that end in A"},
        {"@XE", ALE_CALL_OTHER, "an any call to addresses that end in XE"},
        {"@@@", ALE_CALL_OTHER, "a call to nobody"},
    };

    for (size_t i = 0; i < sizeof(call) / sizeof(call[0]); i++) {
        ale_frame_t f;
        listener_t  l;
        int         net = -1;
        bool        rings;

        CHECK(ale_frame(&f, call[i].to, "SAMUEL", 3, NULL, false), "%s is a frame", call[i].what);
        l = over_the_air(&f, 6.0, 0.0, plain);
        CHECK(l.done == 1 && l.got.to_n == 1 && !strcmp(l.got.to[0], call[i].to) && !strcmp(l.got.from, "SAMUEL"),
              "%s came in as one to %s", call[i].what, l.got.to_n ? l.got.to[0] : "-");
        CHECK(ale_call_for(&joe, l.got.to[0], &net) == call[i].kind, "%s was taken for kind %d", call[i].what,
              ale_call_for(&joe, l.got.to[0], &net));
        CHECK((call[i].kind == ALE_CALL_NET) == (net == 1), "%s is the net %d", call[i].what, net);
        /* The first word alone, as a scan meets it, stops it for all of ours, and for a longer address that begins like
         * ours: that one is told apart at its end. A scan is in no link */
        rings = ale_word_for(&joe, f.w[0]);
        CHECK(rings == ((call[i].kind != ALE_CALL_OTHER && call[i].kind != ALE_CALL_LINK) || !strcmp(call[i].to, "JOEL") ||
                        !strcmp(call[i].to, "J??X")),
              "%s %s the scan", call[i].what, rings ? "stops" : "does not stop");
    }

    /* A call to several, which is none of these, is seen as such */
    static const char pair[2][ALE_ADDR_LEN] = {"BOB", "JOE"};
    ale_frame_t       f;

    ale_frame_group(&f, pair, 2, "SAMUEL", false);
    listener_t l = over_the_air(&f, 6.0, 0.0, plain);
    CHECK(l.done == 1 && l.got.group && l.got.to_n == 2 && !strcmp(l.got.to[1], "JOE"), "a group call: %d addresses",
          l.got.to_n);
}

/* ---- The best channel ---- */

/* The standard's example (figure A-27): what station and channel cost, FROM and TO, and the orders it gives */
#define X ALE_COST_FAILED
#define N ALE_COST_NONE

static void published_orders(void) {
    static const ale_cost_t cost[5][6] = {
        /* A */ {{10, 14}, {4, 8}, {1, 2}, {0, X}, {5, 7}, {15, 11}},
        /* B */ {{9, X}, {5, 7}, {1, 4}, {3, 3}, {2, 5}, {6, 12}},
        /* C */ {{30, X}, {22, N}, {13, 17}, {8, 6}, {3, 2}, {18, N}},
        /* D */ {{1, N}, {2, 4}, {5, 7}, {12, 15}, {20, 21}, {N, N}},
        /* E */ {{N, X}, {2, 14}, {6, 6}, {7, 9}, {10, 12}, {N, X}},
    };
    static const struct {
        const char *who;
        bool        one_way;
        const char *order;
    } want[] = {
        {"B", false, "345261"},  {"A", false, "352164"},  {"BC", false, "543261"}, {"ABC", false, "532641"},
        {"DE", false, "234516"}, {"B", true, "435261"},   {"BC", true, "543261"},
    };

    for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
        ale_cost_t c[5 * 6];
        int        n = (int)strlen(want[i].who), order[6];
        char       got[7] = {0};

        for (int s = 0; s < n; s++) memcpy(&c[6 * s], cost[want[i].who[s] - 'A'], sizeof(cost[0]));
        ale_order(c, n, 6, want[i].one_way, order);
        for (int k = 0; k < 6; k++) got[k] = (char)('1' + order[k]);
        CHECK(!strcmp(got, want[i].order), "%s to %s goes C%s, the standard says C%s",
              want[i].one_way ? "a broadcast" : "a call", want[i].who, got, want[i].order);
    }
}

#undef X
#undef N

/* A station's sound on two channels, one of them stronger: received, measured, remembered, and then chosen. Both ways
 * round, so that it is not the order of the list */
static void stronger_channel(void) {
    static const int32_t hz[3] = {7185000, 14346000, 3791000};
    ale_station_t        st[4];
    int                  order[3];

    for (int strong = 0; strong < 2; strong++) {
        ale_lqa_t l;
        uint8_t   sinad[2], ber[2];

        ale_lqa_open(&l);
        for (int c = 0; c < 2; c++) {
            ale_frame_t f;
            listener_t  in;

            f.n = ale_addr_words(ALE_TWAS, "KQ6XA", f.w);
            f.n += ale_addr_words(ALE_TWAS, "KQ6XA", f.w + f.n);
            in = over_the_air(&f, c == strong ? 15.0 : 4.0, 0.0, plain);
            CHECK(in.done == 1 && in.got.have_from && !in.got.called, "the sound came in");
            ale_read_quality(&in.got, &sinad[c], &ber[c]);
            ale_lqa_heard(&l, in.got.from, hz[c], sinad[c], ber[c], 1000000);
        }
        CHECK(sinad[strong] > sinad[!strong] + 5, "the strong channel measured %d dB, the weak one %d", sinad[strong],
              sinad[!strong]);
        ale_lqa_order(&l, "KQ6XA", hz, 3, false, 1000060, order);
        CHECK(order[0] == strong && order[1] == !strong && order[2] == 2, "a call goes to channel %d, %d, %d", order[0],
              order[1], order[2]);
        CHECK(ale_lqa_stations(&l, 1000060, st, 4) == 1 && !strcmp(st[0].addr, "KQ6XA") && st[0].hz == hz[strong],
              "the station is listed on its best channel");
        ale_lqa_order(&l, "??6??", hz, 3, false, 1000060, order);
        CHECK(order[0] == strong, "so is a wildcard call that means it");
        ale_lqa_order(&l, ALE_ALLCALL, hz, 3, true, 1000060, order);
        CHECK(order[0] == strong, "and a call to everybody");

        /* A call that failed there counts more than what was heard, for an hour, or until one is answered */
        ale_lqa_failed(&l, "KQ6XA", hz[strong], 1000100);
        ale_lqa_order(&l, "KQ6XA", hz, 3, false, 1000200, order);
        CHECK(order[0] == !strong && order[2] == strong, "after a call that failed");
        ale_lqa_order(&l, "KQ6XA", hz, 3, false, 1000100 + ALE_LQA_FAILED_S + 1, order);
        CHECK(order[0] == strong, "an hour after it");
        ale_lqa_failed(&l, "KQ6XA", hz[strong], 1000100);
        ale_lqa_linked(&l, "KQ6XA", hz[strong]);
        ale_lqa_order(&l, "KQ6XA", hz, 3, false, 1000200, order);
        CHECK(order[0] == strong, "after a call that was answered");
        ale_lqa_order(&l, "KQ6XA", hz, 3, false, 1000000 + ALE_LQA_KEEP_S + 1, order);
        CHECK(order[0] == 0 && order[1] == 1 && order[2] == 2, "too old to go by: the order of the list");
        ale_lqa_close(&l);
    }
}

static void memory(void) {
    static const int32_t hz[2] = {7102000, 10145500};
    char                 path[] = "/tmp/ale_test.XXXXXX", addr[ALE_ADDR_LEN];
    int                  fd = mkstemp(path), order[2];
    ale_lqa_t            l, m;
    ale_cost_t           c;
    FILE                *f;

    ale_lqa_open(&l);
    ale_lqa_open(&m);
    ale_lqa_heard(&l, "ON6URE", hz[0], 20, 2, 5000);
    ale_lqa_told(&l, "ON6URE", hz[0], 11, 9, 5010);
    ale_lqa_failed(&l, "KQ6XA", hz[1], 5020);
    ale_lqa_heard(&l, "J?E", hz[0], 20, 2, 5000);
    ale_lqa_told(&l, "JOE", hz[0], 31, 31, 5000);
    CHECK(l.n == 2 && l.changed, "%d kept: no pattern, and no report that says nothing", l.n);
    c = ale_lqa_cost(&l, "ON6URE", hz[0], 5020);
    CHECK(c.from == 12 && c.to == 28, "30 - 20 + 2 and 30 - 11 + 9: %d %d", c.from, c.to);
    CHECK(ale_lqa_cost(&l, "ON6URE", hz[0], 5000 + 3600).from == 15, "three worse after an hour");
    CHECK(ale_lqa_save(&l, path) && !l.changed, "saved");
    f = fopen(path, "a");
    fprintf(f, "nonsense\nON6URE -5 1 1 1 1 1 1 1\nTOOLONGANADDRESSBYFAR 1 1 1 1 1 1 1 1\nON6URE 7102000 99 1 1 1 1 1 1\n");
    fclose(f);
    CHECK(ale_lqa_read(&m, path) && m.n == 2 && !m.changed, "%d read back, the nonsense left out", m.n);
    c = ale_lqa_cost(&m, "ON6URE", hz[0], 5020);
    CHECK(c.from == 12 && c.to == 28 && ale_lqa_cost(&m, "KQ6XA", hz[1], 5020).to == ALE_COST_FAILED, "the same");
    close(fd);
    unlink(path);

    for (int i = 0; i < ALE_LQA_MAX + 10; i++) {        /* full: the ones longest not heard make room */
        snprintf(addr, sizeof(addr), "S%dX", i);
        ale_lqa_heard(&l, addr, hz[0], 10, 5, 10000 + i);
    }
    CHECK(l.n == ALE_LQA_MAX && !ale_lqa_get(&l, "ON6URE", hz[0]) && !ale_lqa_get(&l, "S1X", hz[0]) &&
              ale_lqa_get(&l, addr, hz[0]) && ale_lqa_get(&l, "S500X", hz[0]),
          "%d kept", l.n);
    ale_lqa_order(&l, ALE_ALLCALL, hz, 2, false, 15000, order);
    CHECK(order[0] == 0, "the channel where they are heard");
    ale_lqa_close(&l);
    ale_lqa_close(&m);
}

/* ---- Settings and channels on the card ---- */

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");

    fputs(text, f);
    fclose(f);
}

static int at_hz(const ale_chan_t *c, int n, int32_t hz) {
    for (int i = 0; i < n; i++)
        if (c[i].hz == hz) return i;
    return -1;
}

static void settings(void) {
    static ale_chan_t c[ALE_CHANNELS], d[ALE_CHANNELS];
    char              path[] = "/tmp/ale_test.XXXXXX", lines[200];
    int               fd = mkstemp(path), n, m, scan;
    ale_setup_t       s, t;
    ale_cfg_t         cfg;
    ale_self_t        self;

    close(fd);
    ale_setup_default(&s);
    ale_setup_cfg(&s, "on6ure/p", true, &cfg);
    CHECK(!strcmp(cfg.self.addr, "ON6URE2") && cfg.self.nets == 2 && !strcmp(cfg.self.net[0].name, "HFL") &&
              !strcmp(cfg.self.net[1].name, "HFN") && cfg.self.net[1].slot == 1 && cfg.self.net[1].slots == 3,
          "out of the box: the callsign's address (%s), HFLink's two nets", cfg.self.addr);
    CHECK(cfg.call_ms == 15000 && cfg.tune_ms == 3000 && cfg.idle_ms == 360000 && !cfg.reports && cfg.listen,
          "and its times");
    ale_setup_cfg(&s, "", true, &cfg);
    CHECK(!cfg.self.addr[0], "no callsign, no address");

    strcpy(s.addr, "GURU1");
    strcpy(s.nets, "HFL:2/5,MYNET:0 X1Y");
    s.call_s = 30, s.reply_s = 0, s.idle_s = 0, s.reports = true;
    CHECK(ale_setup_save(&s, path), "saved");
    ale_setup_default(&t);
    CHECK(ale_setup_read(&t, path) && !memcmp(&s, &t, sizeof(s)), "and read back the same");
    ale_setup_cfg(&t, "ON6URE", false, &cfg);
    CHECK(!strcmp(cfg.self.addr, "GURU1") && cfg.self.nets == 3 && cfg.self.net[0].slot == 2 &&
              cfg.self.net[0].slots == 5 && cfg.self.net[1].slot == 0 && cfg.self.net[2].slot == 1 && !cfg.listen,
          "the address typed goes before the callsign's; places in the nets");
    write_file(path, "address=ON6???\nnets=HFL:4/3\ncall=999\nreply=x\nidle=-1\nreports=2\nrubbish\n=\n\nidle=30\r\n");
    ale_setup_default(&t);
    s = t;
    CHECK(ale_setup_read(&t, path) && t.idle_s == 30, "a file typed on a PC");
    t.idle_s = s.idle_s;
    CHECK(!memcmp(&s, &t, sizeof(s)), "what makes no sense in it is left out");
    CHECK(!ale_setup_nets("HFL:", &self) && !ale_setup_nets("A-B", &self) && !ale_setup_nets("HFL:1/3/5", &self) &&
              !ale_setup_nets("A B C D E F G H I", &self) && ale_setup_nets("", &self) && !self.nets,
          "nets that are none");
    unlink(path);
    CHECK(!ale_setup_read(&t, path) && !ale_chans_read(path, c, ALE_CHANNELS), "no file");

    for (int region = 1; region <= 3; region++) {
        n    = ale_chans_hflink(region, c, ALE_CHANNELS);
        scan = 0;
        for (int i = 0; i < n; i++) {
            scan += c[i].scan;
            CHECK(!i || c[i].hz > c[i - 1].hz, "in order");
        }
        /* The scan of all of them must be quicker than a call of 15 s: two channels a second */
        CHECK(n >= 20 && scan >= 12 && scan < 30, "region %d: %d channels, %d scanned", region, n, scan);
        CHECK(c[at_hz(c, n, 7102000)].scan && !strcmp(c[at_hz(c, n, 7102000)].name, "HFN") &&
                  c[at_hz(c, n, 14346000)].scan && !strcmp(c[at_hz(c, n, 14346000)].name, "HFL"),
              "7102 and 14346 everywhere");
        CHECK((at_hz(c, n, 7296000) >= 0) == (region == 2) && (at_hz(c, n, 3600500) >= 0) == (region == 3) &&
                  (at_hz(c, n, 3791000) >= 0) == (region != 3),
              "and those of region %d", region);
    }

    n = ale_chans_hflink(1, c, ALE_CHANNELS);
    CHECK(ale_chans_add(c, &n, ALE_CHANNELS, 7185000, "twice") == at_hz(c, n, 7185000), "one already there");
    m = ale_chans_add(c, &n, ALE_CHANNELS, 7185100, "my net");
    CHECK(m == at_hz(c, n, 7185000) + 1 && c[m].scan && !strcmp(c[m].name, "my net"), "a new one in its place");
    ale_chans_remove(c, &n, at_hz(c, n, 14109000));
    ale_chans_remove(c, &n, n);
    CHECK(at_hz(c, n, 14109000) < 0, "one taken out");
    CHECK(ale_chans_save(path, c, n), "saved");
    memset(d, 0, sizeof(d));
    m = ale_chans_read(path, d, ALE_CHANNELS);
    CHECK(m == n, "%d of %d read back", m, n);
    for (int i = 0; i < n; i++)
        CHECK(c[i].hz == d[i].hz && c[i].scan == d[i].scan && !strcmp(c[i].name, d[i].name), "the same: %d", c[i].hz);
    CHECK(c[ale_chans_nearest(c, n, 14200000)].hz == 14346000 && c[ale_chans_nearest(c, n, 1000)].hz == 1843000 &&
              ale_chans_nearest(c, 0, 1000) < 0,
          "the nearest one");
    snprintf(lines, sizeof(lines), "7185\n7185.0 maybe HFL\n-5 scan X\nnan scan X\n1e99 scan X\n14346.0 scan\n"
                                   "3596.0 - a name that is far too long for it\n3596.0 scan again\n");
    write_file(path, lines);
    m = ale_chans_read(path, d, ALE_CHANNELS);
    CHECK(m == 2 && d[0].hz == 3596000 && d[0].scan && strlen(d[0].name) == ALE_NAME_LEN - 1 && d[1].hz == 14346000 &&
              !d[1].name[0],
          "a file typed on a PC: %d", m);
    for (n = 0; n < ALE_CHANNELS;) ale_chans_add(c, &n, ALE_CHANNELS, 1000000 + n * 1000, "");
    CHECK(ale_chans_add(c, &n, ALE_CHANNELS, 5, "") < 0 && n == ALE_CHANNELS, "a full list takes no more");
    unlink(path);
}

/* ---- The receiver's limits ---- */

/* How many of 100 calls of three words come through whole, against what table A-II asks of a link */
static void through_noise(const char *what, double snr_db, double off_hz, fading_t fading, int least) {
    ale_frame_t f;
    int         ok = 0, wrong = 0;

    ale_frame(&f, "SAM", "JOE", 0, NULL, false);
    for (int i = 0; i < 100; i++) {
        listener_t l = over_the_air(&f, snr_db, off_hz, fading);

        if (l.done == 1 && l.got.to_n == 1 && !strcmp(l.got.to[0], "SAM") && l.got.have_from) {
            if (!strcmp(l.got.from, "JOE")) ok++;
            else wrong++;
        }
    }
    printf("  %-34s %+5.1f dB: %3d of 100 read (at least %d)%s\n", what, snr_db, ok, least,
           wrong ? ", some with a wrong address" : "");
    CHECK(ok >= least, "%s at %.1f dB: %d of 100", what, snr_db, ok);
    CHECK(wrong <= 1, "%s at %.1f dB: %d wrong addresses", what, snr_db, wrong);
}

static void limits(void) {
    static const fading_t good = {0.00052, 0.1}, poor = {0.0022, 1.0};
    listener_t            l = {0};
    ale_rx_t             *rx = ale_rx_new(hear, &l);
    float                 x[1024];

    through_noise("noise alone", -2.5, 0.0, plain, 95);
    through_noise("noise alone, 60 Hz off tune", 0.0, 60.0, plain, 95);
    through_noise("noise alone, 25 Hz off tune", -2.5, -25.0, plain, 95);
    through_noise("two paths 0.5 ms, fading 0.1 Hz", 5.5, 0.0, good, 85);
    through_noise("two paths 0.5 ms, fading 0.1 Hz", 8.5, 0.0, good, 95);
    through_noise("two paths 2.2 ms, fading 1 Hz", 6.0, 0.0, poor, 85);
    through_noise("two paths 2.2 ms, fading 1 Hz", 11.0, 0.0, poor, 95);

    ale_read_start(&l.reader);
    for (long i = 0; i < 2L * 3600 * ALE_RX_RATE / 1024; i++) {
        for (int k = 0; k < 1024; k++) x[k] = 0.1f * noise();
        ale_rx_put(rx, x, 1024);
    }
    ale_rx_free(rx);
    CHECK(!l.words && !l.done, "two hours of noise made %d words, %d frames", l.words, l.done);
}

/* ---- Somebody on the channel? ---- */

typedef enum { NOTHING, ALE_CALLS, CARRIER, SPEECH } traffic_t;

static int busy_of_100(traffic_t what, double snr_db) {
    ale_frame_t f;
    ale_mod_t   m;
    int         busy = 0;

    ale_frame(&f, "SAM", "JOE", 0, NULL, false);
    for (int i = 0; i < 100; i++) {
        ale_busy_t b;
        float      x[ALE_RX_RATE * 2];
        int16_t    pcm[ALE_RX_RATE * 2];
        double     sum = 0.0, sigma, at = rnd01() * 10.0;
        int        n = ALE_RX_RATE * 2;

        ale_mod_start(&m, &f, ALE_RX_RATE);
        for (size_t got = 0; got < (size_t)n;) {
            size_t k = ale_mod_fill(&m, pcm + got, (size_t)n - got);

            if (!k) ale_mod_start(&m, &f, ALE_RX_RATE);
            got += k;
        }
        for (int k = 0; k < n; k++) {
            double t = at + (double)k / ALE_RX_RATE, v = 0.0;

            if (what == ALE_CALLS) v = pcm[k] / 32768.0;
            if (what == CARRIER) v = sin(2.0 * M_PI * 1430.0 * t);
            if (what == SPEECH)     /* a voice of 130 Hz and its harmonics, four syllables a second */
                for (int h = 3; h < 20; h++) v += (0.55 - 0.45 * cos(2.0 * M_PI * 4.0 * t)) * sin(2.0 * M_PI * 130.0 * h * t) / h;
            x[k] = (float)v;
            sum += v * v;
        }
        sigma = what == NOTHING ? 0.1 : sqrt(sum / n / pow(10.0, snr_db / 10.0) * (ALE_RX_RATE / 2.0) / 3000.0);
        for (int k = 0; k < n; k++) x[k] += (float)(sigma * noise());
        ale_busy_start(&b);
        CHECK(ale_busy_heard(&b, 4000) == -1, "nothing heard yet says nothing");
        ale_busy_put(&b, x, (size_t)n);
        if (ale_busy_heard(&b, 4000) == 1) busy++;
    }
    return busy;
}

static void in_use(void) {
    /* Table A-I: in two seconds, SNR in 3 kHz */
    CHECK(busy_of_100(NOTHING, 0.0) <= 1, "a free channel is free");
    CHECK(busy_of_100(ALE_CALLS, 0.0) >= 80, "ALE at 0 dB");
    CHECK(busy_of_100(ALE_CALLS, 6.0) >= 99, "ALE at 6 dB");
    CHECK(busy_of_100(CARRIER, 0.0) >= 99, "a carrier at 0 dB");
    CHECK(busy_of_100(SPEECH, 6.0) >= 80, "a voice at 6 dB");
    CHECK(busy_of_100(SPEECH, 9.0) >= 99, "a voice at 9 dB");
}

int main(void) {
    golay();
    tone_order();
    addresses();
    frames();
    there_and_back();
    kinds();
    published_orders();
    stronger_channel();
    memory();
    settings();
    limits();
    in_use();
    return result("ale_test");
}
