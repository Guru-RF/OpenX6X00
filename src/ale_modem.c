/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE's modem (ale_modem.h).
 *
 *  Receiving: the eight tones are looked for at three tunings, 50 Hz apart (a station is easily that far off in SSB),
 *  and at eight timings, a millisecond apart: 24 paths. Each path keeps the bits of its last 64 tones, and at every
 *  tone the last 49 are tried as a word: a vote over its three copies, then the Golay code. The paths next to the right
 *  one read the same word, so the best of them is taken.
 *
 *  A word sent over and over is the same three copies wherever one begins, turned round by some bits, and one time in
 *  three the code makes a word of that too. What gives it away: bits the three copies agree on and the code calls
 *  wrong. Noise hardly ever makes one, and a wrong address is worse than none, so a word may have one at most. Once in
 *  step with a station the next word is the one due 392 ms after the last: another is taken only when that one does not
 *  come, or is far worse, and never on top of the last one unless that was far worse.
 */

#include "ale_modem.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- Frames to audio ---- */

#define AMPLITUDE   (32767.0f * 0.8f)   /* FT8's: the level the apps share fits it (tx_player.c) */
#define RAMP_MS     2                   /* the standard wants 90 % of the power within 2.5 ms */

void ale_mod_start(ale_mod_t *m, const ale_frame_t *f, int rate) {
    m->frame = *f;
    m->word  = -1;
    m->rate  = rate;
    m->at    = 0;
    m->end   = (uint64_t)f->n * ALE_WORD_TONES * (uint64_t)rate / ALE_BAUD;
}

/* Every tone makes whole turns in its 8 ms, so one clock for all of them runs through at each change, at the top of the
 * wave, as the standard has it */
size_t ale_mod_fill(ale_mod_t *m, int16_t *buf, size_t n) {
    uint64_t ramp = (uint64_t)(m->rate * RAMP_MS / 1000);
    size_t   out = 0;

    for (; out < n && m->at < m->end; out++, m->at++) {
        int      tone = (int)(m->at * ALE_BAUD / (uint64_t)m->rate), word = tone / ALE_WORD_TONES;
        uint64_t left = m->end - m->at;
        float    env = 1.0f;

        if (word != m->word) {
            m->word = word;
            ale_word_tones(m->frame.w[word], m->tone);
        }
        uint64_t turn = (uint64_t)ALE_TONE_HZ(m->tone[tone % ALE_WORD_TONES]) * m->at % (uint64_t)m->rate;

        if (m->at < ramp) env = 0.5f - 0.5f * cosf((float)M_PI * (float)m->at / (float)ramp);
        else if (left <= ramp) env = 0.5f - 0.5f * cosf((float)M_PI * (float)left / (float)ramp);
        buf[out] = (int16_t)(AMPLITUDE * env * cosf(2.0f * (float)M_PI * (float)turn / (float)m->rate));
    }
    return out;
}

/* ---- Oscillators: every frequency looked at is a multiple of 25 Hz ---- */

#define TURN 441        /* a turn of 25 Hz at 11025 Hz: n * 25 Hz goes n entries a sample */

static float turn_cos[TURN], turn_sin[TURN];

static void turn_init(void) {
    if (turn_cos[0] == 1.0f) return;
    for (int i = TURN - 1; i >= 0; i--) {       /* the first entry last: it says the table is there */
        turn_sin[i] = (float)sin(2.0 * M_PI * i / TURN);
        turn_cos[i] = (float)cos(2.0 * M_PI * i / TURN);
    }
}

/* sum += x * exp(-j w), for n frequencies from hz on, each step further */
static inline void mix(float x, int *osc, float (*sum)[2], int n, int hz, int step) {
    for (int i = 0, inc = hz / 25; i < n; i++, inc += step / 25) {
        sum[i][0] += x * turn_cos[osc[i]];
        sum[i][1] -= x * turn_sin[osc[i]];
        osc[i] += inc;
        if (osc[i] >= TURN) osc[i] -= TURN;
    }
}

/* ---- Audio to words ---- */

#define TUNINGS     3
#define TUNING_HZ   50
#define TIMINGS     8           /* of 1 ms: the tone's 8 */
#define WORD_STEPS  (ALE_WORD_TONES * TIMINGS)
#define BITS49      ((UINT64_C(1) << 49) - 1)
#define RING        16384       /* audio kept: a word is 4322 samples, and may be told of a word late */

/* The share of the strongest tone in the energy of all eight, of 255: 0.34 on noise, 0.46 where a word just comes
 * through, 1 on a clean signal */
#define CLEAR_WORD  102         /* 0.40, a word long: less is not looked at */
#define CLEAR_TONES 128         /* 0.50, over 20 tones: ALE is there */

/* Nothing is there after the last word: tones counted from its end, 20 at least, on average less clear than this. The
 * longer it was looked at the closer it may come to a weak signal's */
#define QUIET_TONES 20
#define QUIET_AT(n) (94 + ((n) - QUIET_TONES) / 2)      /* 0.37 after 20 tones, 0.42 after 48 */

/* Of the word's 48 votes, those that must be unanimous (12 are by chance): 28 for a word out of nowhere, fewer where
 * one is due */
#define VOTES_FRESH 28
#define VOTES_DUE   24
#define AGREED_WRONG 1          /* bits all three copies had and the code turned over */

/* What makes one word better than another: clear tones, and few of the 147 bits received wrong */
#define MERIT_BIT   100
#define MERIT_OTHER (10 * MERIT_BIT)    /* so much better than another word: that one was read out of step */
#define OVERLAP     (WORD_STEPS / 3)    /* two words cannot both be good and share more of the air than this */

#define GAPS_MAX    75          /* half a minute without a word: no longer in step with anything */
#define GAP_QUIET   20          /* a quiet one counts for this many: four of them */

typedef struct {
    uint64_t bits[3];           /* its last 64 tones, the newest lowest */
    uint8_t  clear[64];         /* the share of the strongest, a tone each */
    unsigned at;
    uint32_t clear_word, clear_20;
} path_t;

typedef struct {
    bool       on;
    uint64_t   first, step;     /* when it was seen first, and at its best */
    int        tuning;
    int32_t    merit;
    ale_word_t word;
    int        votes;
} found_t;

struct ale_rx {
    ale_heard_fn_t fn;
    void          *ctx;
    int            osc[TUNINGS][ALE_TONES];
    float          sum[TUNINGS][ALE_TONES][2];
    float          part[TIMINGS][TUNINGS][ALE_TONES][2];    /* the last 8 ms, one by one */
    path_t         path[TUNINGS][TIMINGS];
    float          audio[RING];
    uint64_t       n;           /* samples taken */
    uint64_t       skip;        /* not looked at before this one */
    uint64_t       step, step_end;      /* milliseconds done, and the sample that ends the next */
    uint64_t       since;       /* steps before this one were of something else */
    found_t        fresh, due;
    bool           locked;      /* in step with a station */
    uint64_t       lock;        /* the step its last word ended, or was to end */
    int32_t        lock_merit;          /* that word's; none after a gap */
    int            lock_tuning, gaps;
    int            tail_n, tail;        /* the tones since then on its path, and how clear, added up */
    bool           gap_said;
    uint64_t       tones_said;
};

ale_rx_t *ale_rx_new(ale_heard_fn_t fn, void *ctx) {
    ale_rx_t *rx = calloc(1, sizeof(*rx));

    if (!rx) return NULL;
    turn_init();
    rx->fn  = fn;
    rx->ctx = ctx;
    ale_rx_restart(rx, 0);
    return rx;
}

void ale_rx_free(ale_rx_t *rx) {
    free(rx);
}

uint64_t ale_rx_samples(const ale_rx_t *rx) {
    return rx->n;
}

static uint64_t step_sample(uint64_t step) {
    return step * ALE_RX_RATE / 1000;
}

void ale_rx_restart(ale_rx_t *rx, int ms) {
    memset(rx->path, 0, sizeof(rx->path));
    memset(rx->sum, 0, sizeof(rx->sum));
    rx->fresh.on = rx->due.on = rx->locked = false;
    rx->skip     = rx->n + (uint64_t)ms * ALE_RX_RATE / 1000;
    rx->step     = rx->skip * 1000 / ALE_RX_RATE + 1;
    rx->step_end = step_sample(rx->step + 1);
    rx->since    = rx->step;
    rx->tones_said = 0;
}

/* Noise and distortion over the whole of a word just read, which the standard's SINAD is the inverse of: its tones are
 * known now, so each is fitted to the middle 6 ms of its 8, clear of the changes and of a path a millisecond late, and
 * what the fit leaves is the rest. First how far off they are, from the turn between the two halves */
static float word_noise(const ale_rx_t *rx, uint64_t step, int tuning, ale_word_t w, float *off_hz) {
    const double len = (double)ALE_RX_RATE / ALE_BAUD;
    double       start = (double)step_sample(step) - ALE_WORD_TONES * len;
    uint8_t      tone[ALE_WORD_TONES];
    float        re = 0.0f, im = 0.0f, rest = 0.0f, whole = 0.0f;

    ale_word_tones(w, tone);
    if (start < (double)rx->skip || rx->n - (uint64_t)start > RING) return -1.0f;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < ALE_WORD_TONES; i++) {
            uint64_t from = (uint64_t)(start + (i + 0.125) * len) + 1;
            int      n = (int)(len * 0.75), half = n / 2;
            float    hz = ALE_TONE_HZ(tone[i]) + (tuning - 1) * TUNING_HZ + *off_hz;
            float    a = 2.0f * (float)M_PI * hz / ALE_RX_RATE, tc = cosf(a), ts = sinf(a), c = 1.0f, s = 0.0f;
            float    xc = 0.0f, xs = 0.0f, cc = 0.0f, ss = 0.0f, cs = 0.0f, xx = 0.0f, hc = 0.0f, hs = 0.0f;

            for (int k = 0; k < n; k++) {
                float x = rx->audio[(from + (uint64_t)k) % RING], next = c * tc - s * ts;

                if (k == half) {
                    hc = xc;
                    hs = xs;
                }
                xc += x * c;
                xs += x * s;
                cc += c * c;
                ss += s * s;
                cs += c * s;
                xx += x * x;
                s = s * tc + c * ts;
                c = next;
            }
            if (!pass) {        /* second half times the first's conjugate, both as x exp(-jw) */
                float bc = xc - hc, bs = xs - hs;

                re += bc * hc + bs * hs;
                im += bc * hs - bs * hc;
                continue;
            }
            float det = cc * ss - cs * cs;
            float fit = det > 0.0f ? (xc * (xc * ss - xs * cs) + xs * (xs * cc - xc * cs)) / det : 0.0f;

            rest += fmaxf(xx - fit, 0.0f);
            whole += xx;
        }
        if (!pass) {
            *off_hz = atan2f(im, re) / (2.0f * (float)M_PI * 0.375f / ALE_BAUD);
            if (fabsf(*off_hz) > TUNING_HZ) *off_hz = 0.0f;     /* noise, or not this tuning's */
        }
    }
    *off_hz += (float)((tuning - 1) * TUNING_HZ);
    return whole > 0.0f ? rest / whole : 1.0f;
}

/* In step with the word that ends at step, or was to end there */
static void lock_at(ale_rx_t *rx, uint64_t step, int32_t merit) {
    rx->lock       = step;
    rx->lock_merit = merit;
    rx->tail       = 0;
    rx->tail_n     = 0;
    rx->gap_said   = false;
}

static void say_word(ale_rx_t *rx, const found_t *f, bool fresh) {
    ale_heard_t h = {.type = ALE_HEARD_WORD, .fresh = fresh, .tones = true, .word = f->word, .votes = f->votes};

    h.at    = step_sample(f->step);
    h.noise = word_noise(rx, f->step, f->tuning, f->word, &h.off_hz);
    rx->locked      = true;
    rx->lock_tuning = f->tuning;
    rx->gaps        = 0;
    rx->fresh.on = rx->due.on = false;
    lock_at(rx, f->step, f->merit);
    rx->fn(&h, rx->ctx);
}

static void say_gap(ale_rx_t *rx, bool tones) {
    ale_heard_t h = {.type = ALE_HEARD_GAP, .tones = tones, .at = step_sample(rx->step)};

    rx->gaps += tones ? 1 : GAP_QUIET;
    if (rx->gaps > GAPS_MAX) rx->locked = false;
    rx->fn(&h, rx->ctx);
}

/* A word as they come: an address in the characters it may have, whole or its next part, or anything where a word is
 * due. A lone word of a message is not taken */
static bool likely(ale_word_t w, bool due) {
    ale_pre_t  pre = ale_word_pre(w);
    ale_addr_t type;
    char       ch[4];

    if (due && (pre == ALE_CMD || pre == ALE_DATA || pre == ALE_REP)) return true;
    ale_word_chars(w, ch);
    if (ch[0] != '@' && ch[0] != '?' && ch[2] == '@') ch[ch[1] == '@' ? 1 : 2] = '\0';     /* what filled it up */
    type = ale_addr_type(ch);
    switch (pre) {
        case ALE_TO:
        case ALE_THRU:
            return type != ALE_ADDR_BAD;
        case ALE_CMD:
            return false;
        default:
            return type == ALE_ADDR_PLAIN;
    }
}

/* The last 49 tones of a path as a word. due: one is expected here. need: of its votes unanimous */
static bool try_word(const path_t *p, bool due, int need, found_t *f) {
    uint64_t   a = p->bits[0] & BITS49, b = (p->bits[0] >> 49 | p->bits[1] << 15) & BITS49;
    uint64_t   c = (p->bits[1] >> 34 | p->bits[2] << 30) & BITS49, sent;
    int        votes = __builtin_popcountll(((a ^ b) | (a ^ c)) >> 1);     /* the stuff bit has none */
    ale_word_t w;

    if (p->clear_word < CLEAR_WORD * ALE_WORD_TONES || 48 - votes < need) return false;
    if (ale_bits_word((a & b) | (a & c) | (b & c), &w) < 0 || !likely(w, due)) return false;
    sent = ale_word_bits(w);
    a ^= sent;
    b ^= sent;
    c ^= sent;
    if (__builtin_popcountll(a & b & c) > AGREED_WRONG) return false;
    f->word  = w;
    f->votes = votes;
    f->merit = (int32_t)p->clear_word -
               MERIT_BIT * (__builtin_popcountll(a) + __builtin_popcountll(b) + __builtin_popcountll(c));
    return true;
}

static void keep(found_t *best, const found_t *f, uint64_t step, int tuning) {
    uint64_t first = best->on ? best->first : step;

    if (best->on && f->merit <= best->merit) return;
    *best        = *f;
    best->on     = true;
    best->first  = first;
    best->step   = step;
    best->tuning = tuning;
}

/* Tones as ALE's, before a word of them is whole: clear ones, which change nearly every time and are not two or three
 * alone (RTTY, a carrier) */
static bool tones_there(const path_t *p) {
    unsigned seen = 0, changes = 0, was = 8;

    if (p->clear_20 < CLEAR_TONES * 20) return false;
    for (int i = 0; i < 20; i++) {
        unsigned v = (unsigned)(p->bits[0] >> 3 * i & 7);

        seen |= 1u << v;
        changes += v != was;
        was = v;
    }
    return __builtin_popcount(seen) >= 4 && changes >= 11;
}

/* The tone that ended just now on a path: its bits, and how clear it was */
static void path_tone(path_t *p, float (*part)[TUNINGS][ALE_TONES][2], int t) {
    float    best = 0.0f, all = 0.0f;
    unsigned tone = 0;
    uint8_t  clear;

    for (unsigned k = 0; k < ALE_TONES; k++) {
        float re = 0.0f, im = 0.0f, e;

        for (int i = 0; i < TIMINGS; i++) {
            re += part[i][t][k][0];
            im += part[i][t][k][1];
        }
        e = re * re + im * im;
        all += e;
        if (e > best) {
            best = e;
            tone = k;
        }
    }
    clear = all > 0.0f ? (uint8_t)(255.0f * best / all) : 0;
    p->clear_word += clear - (uint32_t)p->clear[(p->at - ALE_WORD_TONES) & 63];
    p->clear_20 += clear - (uint32_t)p->clear[(p->at - 20) & 63];
    p->clear[p->at++ & 63] = clear;
    p->bits[2] = p->bits[2] << 3 | p->bits[1] >> 61;
    p->bits[1] = p->bits[1] << 3 | p->bits[0] >> 61;
    p->bits[0] = p->bits[0] << 3 | ale_tone_bits(tone);
}

/* The time of the word that was due is over */
static void word_due(ale_rx_t *rx) {
    if (rx->fresh.on && (!rx->due.on || rx->fresh.merit > rx->due.merit + MERIT_OTHER)) {
        found_t f = rx->fresh;

        say_word(rx, &f, true);
    } else if (rx->due.on) {
        found_t f = rx->due;

        say_word(rx, &f, false);
    } else {
        bool said = rx->gap_said;

        lock_at(rx, rx->lock + WORD_STEPS, INT32_MIN / 2);
        if (!said) say_gap(rx, true);
    }
}

/* A millisecond more: the paths of this timing have a tone more */
static void step_done(ale_rx_t *rx) {
    int     timing = (int)(rx->step % TIMINGS);
    bool    tones = false, in_step = rx->locked && !rx->gaps && !rx->gap_said;
    int64_t past = rx->locked ? (int64_t)(rx->step - rx->lock) : 0;     /* since the last word's end */
    int64_t due = past - WORD_STEPS;

    memcpy(rx->part[timing], rx->sum, sizeof(rx->sum));
    memset(rx->sum, 0, sizeof(rx->sum));
    if (rx->step <= rx->since + TIMINGS) return;
    for (int t = 0; t < TUNINGS; t++) {
        path_t *p = &rx->path[t][timing];
        found_t f;

        path_tone(p, rx->part, t);
        tones = tones || tones_there(p);
        /* A few milliseconds beside a word its tones still read: that is no other */
        if (rx->locked && due >= -3 && due <= 3) {
            if (try_word(p, true, rx->gaps ? VOTES_FRESH : VOTES_DUE, &f)) keep(&rx->due, &f, rx->step, t);
        } else if (!rx->locked || (past >= TIMINGS && (due < -7 || due > 7))) {
            if (try_word(p, false, VOTES_FRESH, &f) &&
                (!rx->locked || past >= WORD_STEPS - OVERLAP || f.merit > rx->lock_merit + MERIT_OTHER))
                keep(&rx->fresh, &f, rx->step, t);
        }
    }

    if (rx->locked && due == 4) {
        word_due(rx);
    } else if (rx->fresh.on && !in_step && rx->step >= rx->fresh.first + TIMINGS - 1) {
        found_t f = rx->fresh;

        say_word(rx, &f, true);
    } else if (rx->locked && past > 0 && past % TIMINGS == 0) {
        const path_t *p = &rx->path[rx->lock_tuning][timing];

        rx->tail += p->clear[(p->at - 1) & 63];
        rx->tail_n++;
        if (!rx->gap_said && rx->tail_n >= QUIET_TONES && rx->tail < rx->tail_n * QUIET_AT(rx->tail_n)) {
            rx->gap_said = true;        /* the frame is over, or in a deep fade */
            say_gap(rx, false);
        }
    }
    if (tones && !rx->locked && !rx->fresh.on && rx->step - rx->tones_said >= 100) {
        ale_heard_t h = {.type = ALE_HEARD_TONES, .tones = true, .at = step_sample(rx->step)};

        rx->tones_said = rx->step;
        rx->fn(&h, rx->ctx);
    }
}

void ale_rx_put(ale_rx_t *rx, const float *x, size_t n) {
    for (size_t i = 0; i < n; i++) {
        rx->audio[rx->n++ % RING] = x[i];
        if (rx->n <= rx->skip) continue;
        for (int t = 0; t < TUNINGS; t++)
            mix(x[i], rx->osc[t], rx->sum[t], ALE_TONES, ALE_TONE_HZ(0) + (t - 1) * TUNING_HZ, 250);
        if (rx->n < rx->step_end) continue;
        rx->step++;
        step_done(rx);
        rx->step_end = step_sample(rx->step + 1);
    }
}

/* ---- Is the channel in use? ---- */

#define BLOCK       (ALE_RX_RATE / 50)
#define LINE        1.9f        /* a line this many times its surroundings: on noise the highest is at most 1.5 */
#define SWING       1.9f        /* the loudest tenth over the quietest tenth: on noise at most 1.5 */

void ale_busy_start(ale_busy_t *b) {
    turn_init();
    memset(b, 0, sizeof(*b));
}

void ale_busy_put(ale_busy_t *b, const float *x, size_t n) {
    for (size_t i = 0; i < n; i++) {
        mix(x[i], b->osc, b->sum, ALE_BUSY_BINS, 500, 50);
        if (++b->fill < BLOCK) continue;
        for (int k = 0; k < ALE_BUSY_BINS; k++)
            b->power[b->blocks % ALE_BUSY_BLOCKS][k] = b->sum[k][0] * b->sum[k][0] + b->sum[k][1] * b->sum[k][1];
        memset(b->sum, 0, sizeof(b->sum));
        b->fill = 0;
        b->blocks++;
    }
}

static int by_size(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;

    return (x > y) - (x < y);
}

int ale_busy_heard(const ale_busy_t *b, int ms) {
    int   blocks = ms / 20, pairs;
    float line[ALE_BUSY_BINS] = {0}, loud[ALE_BUSY_BLOCKS / 2] = {0};

    if (blocks > ALE_BUSY_BLOCKS) blocks = ALE_BUSY_BLOCKS;
    if ((unsigned)blocks > b->blocks) blocks = (int)b->blocks;
    if (blocks < 25) return -1;
    pairs = blocks / 2;
    for (int i = 0; i < blocks; i++) {
        const float *power = b->power[(b->blocks - (unsigned)(blocks - i)) % ALE_BUSY_BLOCKS];

        for (int k = 0; k < ALE_BUSY_BINS; k++) {
            line[k] += power[k];
            if (i / 2 < pairs) loud[i / 2] += power[k];
        }
    }
    for (int k = 0; k < ALE_BUSY_BINS; k++) {
        int   lo = k < 6 ? 0 : k - 6, hi = k > ALE_BUSY_BINS - 7 ? ALE_BUSY_BINS - 1 : k + 6;
        float near[13];

        memcpy(near, line + lo, sizeof(float) * (size_t)(hi - lo + 1));
        qsort(near, (size_t)(hi - lo + 1), sizeof(near[0]), by_size);
        if (line[k] > LINE * near[(hi - lo) / 2]) return 1;
    }
    qsort(loud, (size_t)pairs, sizeof(loud[0]), by_size);
    return loud[pairs - 1 - pairs / 10] > SWING * loud[pairs / 10];
}
