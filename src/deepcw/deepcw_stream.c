/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - DeepCW on running audio
 *
 *  Every step the model (deepcw_model.c) reads the last seconds of audio again, and the steps' readings of the same
 *  moment are averaged before a character is taken: the way e04's DeepCW streams. The spectrogram, its
 *  normalisation, the joining of the steps (the weights of a step's frames, their freezing 2 s behind the newest
 *  audio, the 4 s of older audio read along) and the reading of the characters (CTC, a pause of 2 s as a word space)
 *  follow e04's example decoder, deepcw-engine's examples/python/decode_morse.py (MIT, Copyright (c) 2026 e04),
 *  written again in C with fixed memory. What differs:
 *
 *    - the audio is the CW receiver's, 4 kHz: 320 samples a frame every 60, the model's 80 ms and 15 ms and its
 *      12.5 Hz bins (the example's are 256 and 48 at 3200 Hz);
 *    - only the bins around the tone are worked out, and three of them are the narrow model's input, as
 *      web-deep-cw-decoder gives it a station picked out of a pile-up: which three is looked for in the audio (follow);
 *    - a step reads 8 s at most (the example 12): the model's work grows faster than the audio it is given;
 *    - a word's space is given when the pause is settled, not with the next word's first character.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "deepcw_stream.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define FFT         320                             /* 80 ms */
#define HOP         60                              /* 15 ms */
#define OUT_HOP     (2 * HOP)                       /* the model gives a frame for every two */
#define BIN_HZ      ((float)DEEPCW_RATE / FFT)      /* 12.5 */
#define WINDOW      (DEEPCW_WINDOW_S * DEEPCW_RATE)
#define RING        (16 * DEEPCW_RATE)
#define FPS         ((float)DEEPCW_RATE / OUT_HOP)
#define LEFT_FRAMES 133                             /* 4 s of settled audio read along */
#define GUARD       67                              /* 2 s: newer than that is not settled */
#define EDGE_FRAMES 6   /* 180 ms */
#define WORD_FRAMES 67                              /* 2 s without a character: a word's end */
#define LEFT_RAMP_S 2.0f                            /* a step's first and last frames count less */
#define RIGHT_RAMP_S 1.0f
#define MIN_WEIGHT  1e-3f
#define UNCOVERED   -30.0f
#define ROWS        1024                            /* frames not yet given: 30 s */
#define OUT_MAX     (WINDOW / OUT_HOP + 2)
#define NEAR        4                               /* bins on each side of the tone where a station may be: 50 Hz */
#define TONES       (2 * NEAR + 1)
#define NEAR_BINS   (TONES + DEEPCW_BINS - 1)       /* and those around the outer ones */
#define HEARD_OVER  7.0f                            /* a frame's strongest tone is a station's from so far over the noise */
#define HEARD_NEAR  40                              /* frames, 0.6 s */
#define HEARD_MIN   5                               /* frames of the 1.2 s around */

typedef struct {
    int cls, start, end;
} span_t;

enum { PREV_NONE, PREV_CHAR, PREV_SPACE };

struct deepcw {
    deepcw_model_t *model;

    float    ring[RING];
    uint64_t total;                 /* samples since the reset */
    uint64_t stepped;               /* of them, read by the last step */

    /* The steps joined: for the frames from row_base on, the weighted sum of their log probabilities */
    float sums[ROWS][DEEPCW_CLASSES];
    float weights[ROWS];
    int   row_base, rows;
    int   covered_end, frozen_end, committed_end;
    int   prev, blank_frames;
    bool  has_text, space_given;

    /* A step's work */
    float  seg[WINDOW + FFT + HOP];
    float  near[DEEPCW_FRAMES][NEAR_BINS];
    int    top[DEEPCW_FRAMES];
    float  spec[DEEPCW_FRAMES * DEEPCW_BINS], sorted[DEEPCW_FRAMES * TONES];
    float  logp[OUT_MAX * DEEPCW_CLASSES], dil[OUT_MAX * DEEPCW_CLASSES];
    float  win[FFT];
    int    arg[ROWS], idx[ROWS];
    span_t spans[ROWS];
};

deepcw_t *deepcw_new(deepcw_model_t *model) {
    deepcw_t *d = model ? malloc(sizeof(*d)) : NULL;

    if (d) {
        d->model = model;
        for (int i = 0; i < FFT; i++) {
            d->win[i] = 0.5f - 0.5f * cosf(2.0f * (float)M_PI * i / FFT);
        }
        deepcw_reset(d);
    }
    return d;
}

void deepcw_free(deepcw_t *d) {
    free(d);
}

void deepcw_reset(deepcw_t *d) {
    d->total = d->stepped = 0;
    d->row_base = d->rows = 0;
    d->covered_end = d->frozen_end = d->committed_end = 0;
    d->prev = PREV_NONE;
    d->blank_frames = 0;
    d->has_text = d->space_given = false;
}

void deepcw_feed(deepcw_t *d, const float *x, size_t n) {
    for (size_t i = 0; i < n; i++) {
        d->ring[d->total++ % RING] = x[i];
    }
}

size_t deepcw_waiting(const deepcw_t *d) {
    return d->total - d->stepped;
}

static int cmp_float(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;

    return (x > y) - (x < y);
}

/* The three bins the model reads, frame by frame, out of the near ones: around the tone asked for wherever that is
 * heard within 0.6 s, however strong another station beside it is; where it is silent for longer, around the tone near
 * it that is heard there. The tone asked for is where the CW decoder's lock is now, and that is not always the
 * station's in all of the audio: the lock can hold a station 31 Hz beside its tone (its PLL compares phases 32 ms
 * apart), and in a QSO it is on the tone of the one that answers while the last letters of the one before are still
 * to be settled */
static void follow(deepcw_t *d, int frames) {
    int   heard[TONES] = {0}, at = NEAR, n = 0;
    float noise;

    for (int f = 0; f < frames; f++) {
        for (int k = 1; k <= TONES; k++) {
            d->sorted[n++] = d->near[f][k] * d->near[f][k];
        }
    }
    qsort(d->sorted, n, sizeof(float), cmp_float);
    noise = d->sorted[n / 2] / 0.69f;       /* the median of noise power is that much of its mean */

    for (int f = 0; f < frames; f++) {
        const float *m = d->near[f] + 1;
        int          k = 0;

        for (int j = 1; j < TONES; j++) {
            k = m[j] > m[k] ? j : k;
        }
        d->top[f] = m[k] * m[k] > HEARD_OVER * noise ? k : -1;
    }
    for (int f = -HEARD_NEAR; f < frames; f++) {
        int in = f + HEARD_NEAR, out = f - HEARD_NEAR - 1, k = 0;

        if (in < frames && d->top[in] >= 0) {
            heard[d->top[in]]++;
        }
        if (out >= 0 && d->top[out] >= 0) {
            heard[d->top[out]]--;
        }
        if (f < 0) {
            continue;
        }
        for (int j = 1; j < TONES; j++) {
            k = heard[j] > heard[k] ? j : k;
        }
        if (heard[NEAR - 1] + heard[NEAR] + heard[NEAR + 1] >= HEARD_MIN) {
            at = NEAR;
        } else if (heard[k] >= HEARD_MIN) {
            at = k;
        }
        memcpy(d->spec + f * DEEPCW_BINS, d->near[f] + at, sizeof(float) * DEEPCW_BINS);
    }
}

/* The audio from start on, len samples, as the model's input: the magnitudes of the station's three bins at or near
 * tone_hz, each frame centred on a multiple of HOP (the audio mirrored at both ends), as log(1 + magnitude / noise
 * level); the noise level from the value nine tenths of them stay under. Returns the frames */
static int spectrogram(deepcw_t *d, uint64_t start, int len, float tone_hz) {
    int   pad = FFT / 2, frames = 1 + len / HOP, bin = lroundf(tone_hz / BIN_HZ);
    float *a = d->seg + pad;
    float cs[NEAR_BINS][FFT], sn[NEAR_BINS][FFT];

    bin = bin < NEAR + 2 ? NEAR + 2 : bin > FFT / 2 - 2 - NEAR ? FFT / 2 - 2 - NEAR : bin;
    for (int i = 0; i < len; i++) {
        a[i] = d->ring[(start + i) % RING];
    }
    for (int i = 0; i < pad; i++) {
        d->seg[i]             = a[pad - i];
        d->seg[pad + len + i] = a[len - 2 - i];
    }
    for (int b = 0; b < NEAR_BINS; b++) {
        for (int i = 0; i < FFT; i++) {
            float ph = 2.0f * (float)M_PI * (bin - NEAR - 1 + b) * i / FFT;

            cs[b][i] = d->win[i] * cosf(ph);
            sn[b][i] = d->win[i] * sinf(ph);
        }
    }
    frames = frames > DEEPCW_FRAMES ? DEEPCW_FRAMES : frames;
    for (int f = 0; f < frames; f++) {
        const float *x = d->seg + f * HOP;

        for (int b = 0; b < NEAR_BINS; b++) {
            float re = 0.0f, im = 0.0f;

            for (int i = 0; i < FFT; i++) {
                re += x[i] * cs[b][i];
                im += x[i] * sn[b][i];
            }
            d->near[f][b] = sqrtf(re * re + im * im);
        }
    }
    follow(d, frames);

    int   n = frames * DEEPCW_BINS;
    float noise;

    for (int i = 0; i < n; i++) {
        d->sorted[i] = d->spec[i];
    }
    qsort(d->sorted, n, sizeof(float), cmp_float);
    noise = d->sorted[(int)floorf(0.9f * (n - 1))] / sqrtf(-2.0f * logf(0.1f));
    noise = fmaxf(noise, fmaxf(d->sorted[n - 1] * 1e-3f, 1e-5f));
    for (int i = 0; i < n; i++) {
        d->spec[i] = log1pf(d->spec[i] / noise);
    }
    return frames;
}

static void log_softmax(float *p) {
    float top = p[0], sum = 0.0f;

    for (int c = 1; c < DEEPCW_CLASSES; c++) {
        top = p[c] > top ? p[c] : top;
    }
    for (int c = 0; c < DEEPCW_CLASSES; c++) {
        sum += expf(p[c] - top);
    }
    sum = top + logf(sum);
    for (int c = 0; c < DEEPCW_CLASSES; c++) {
        p[c] -= sum;
    }
}

static float smoothstep(float v) {
    v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    return v * v * (3.0f - 2.0f * v);
}

/* A step's count log probabilities, of the frames from start on, into the sums: a character class may be a frame
 * early or late between two steps (the best of the three frames), the blank not; a frame near the step's ends counts
 * less; a frozen frame is left alone */
static void add_window(deepcw_t *d, int start, int count, bool final) {
    int end = start + count;

    while (d->row_base + d->rows < end) {
        memset(d->sums[d->rows], 0, sizeof(d->sums[0]));
        d->weights[d->rows++] = 0.0f;
    }
    for (int t = 0; t < count; t++) {
        float *o = d->dil + t * DEEPCW_CLASSES;

        for (int c = 0; c < DEEPCW_CLASSES; c++) {
            float v = d->logp[t * DEEPCW_CLASSES + c];

            if (c != DEEPCW_BLANK) {
                if (t > 0) {
                    v = fmaxf(v, d->logp[(t - 1) * DEEPCW_CLASSES + c]);
                }
                if (t + 1 < count) {
                    v = fmaxf(v, d->logp[(t + 1) * DEEPCW_CLASSES + c]);
                }
            }
            o[c] = v;
        }
        log_softmax(o);
    }
    for (int t = d->frozen_end > start ? d->frozen_end - start : 0; t < count; t++) {
        float left  = start == 0 ? 1.0f : smoothstep(t / FPS / LEFT_RAMP_S);
        float right = final ? 1.0f : smoothstep((count - 1 - t) / FPS / RIGHT_RAMP_S);
        float w     = fmaxf(MIN_WEIGHT, left * right);
        int   row   = start + t - d->row_base;

        for (int c = 0; c < DEEPCW_CLASSES; c++) {
            d->sums[row][c] += w * d->dil[t * DEEPCW_CLASSES + c];
        }
        d->weights[row] += w;
    }
    d->covered_end = end > d->covered_end ? end : d->covered_end;
    if (final) {
        d->frozen_end = d->covered_end;
    } else if (end - GUARD > d->frozen_end) {
        d->frozen_end = end - GUARD;
    }
}

/* The spans' characters, a ' ' where a space span is between two of them, appended to out. *lead: a space span
 * came before the first character */
static size_t lane_text(const span_t *s, int n, char *out, size_t at, size_t size, bool *lead) {
    bool any = false, space = false;

    for (int i = 0; i < n; i++) {
        if (s[i].cls == DEEPCW_SPACE) {
            if (any) {
                space = true;
            } else if (lead) {
                *lead = true;
            }
            continue;
        }
        if (space && at + 1 < size) {
            out[at++] = ' ';
        }
        space = false;
        any   = true;
        if (at + 1 < size) {
            out[at++] = deepcw_chars[s[i].cls];
        }
    }
    return at;
}

/* The frames not yet given, read: what is settled into text, the rest into pending */
static size_t take(deepcw_t *d, char *text, size_t size, char *pending, size_t psize, bool final) {
    int    start = d->committed_end, n = d->covered_end - start, ns = 0, committed = 0;
    size_t at = 0;

    if (pending && psize) {
        pending[0] = 0;
    }
    if (n <= 0) {
        return 0;
    }
    for (int t = 0; t < n; t++) {
        int   row = start + t - d->row_base, top = DEEPCW_BLANK;
        float w = d->weights[row];

        if (w > 0.0f) {
            top = 0;
            for (int c = 1; c < DEEPCW_CLASSES; c++) {
                top = d->sums[row][c] > d->sums[row][top] ? c : top;
            }
        }
        d->arg[t] = d->idx[t] = top;
    }

    /* A run of blanks as long as a word's pause, between two characters: a space */
    for (int t = 0, previous = d->prev == PREV_CHAR ? -2 : d->prev == PREV_SPACE ? DEEPCW_SPACE : -1; t < n;) {
        if (d->idx[t] != DEEPCW_BLANK) {
            previous = d->idx[t++];
            continue;
        }
        int run = t;

        while (t < n && d->idx[t] == DEEPCW_BLANK) {
            t++;
        }
        int following = t < n ? d->idx[t] : -1;
        int length    = t - run + (run == 0 ? d->blank_frames : 0);

        if (length >= WORD_FRAMES && previous != -1 && previous != DEEPCW_SPACE && following >= 0 &&
            following != DEEPCW_SPACE) {
            for (int i = run; i < t; i++) {
                d->idx[i] = DEEPCW_SPACE;
            }
        }
    }

    /* CTC: a class once for each run of it, the blank between two of the same */
    for (int t = 0, last = -1; t < n; t++) {
        int c = d->idx[t];

        if (c == DEEPCW_BLANK) {
            last = -1;
        } else if (c == last) {
            d->spans[ns - 1].end = start + t;
        } else {
            d->spans[ns++] = (span_t){c, start + t, start + t};
            last           = c;
        }
    }

    for (int i = 0; i < ns && (final || d->spans[i].end + 1 < d->frozen_end); i++) {
        if (d->spans[i].cls != DEEPCW_SPACE) {
            committed = i + 1;
        }
    }
    if (committed > 0) {
        bool lead = !d->has_text || d->prev == PREV_SPACE;
        char word[ROWS + 1];
        size_t len = lane_text(d->spans, committed, word, 0, sizeof(word), &lead);

        if (lead && d->has_text && !d->space_given && at + 1 < size) {
            text[at++] = ' ';
        }
        for (size_t i = 0; i < len && at + 1 < size; i++) {
            text[at++] = word[i];
        }
        d->has_text      = true;
        d->space_given   = false;
        d->committed_end = d->spans[committed - 1].end + 1;
        d->prev          = PREV_CHAR;
        d->blank_frames  = 0;
    }

    /* The frames up to the next character, as far as they are settled, are done with: a space or a pause in them is
     * remembered for the next step */
    int release = d->frozen_end, next = -1;

    for (int i = committed; i < ns && next < 0; i++) {
        if (d->spans[i].cls != DEEPCW_SPACE) {
            next = i;
        }
    }
    if (next >= 0 && d->spans[next].start < release) {
        release = d->spans[next].start;
    }
    release -= 1;
    if (release > d->committed_end) {
        for (int f = d->committed_end; f < release; f++) {
            if (d->arg[f - start] == DEEPCW_SPACE) {
                d->prev         = PREV_SPACE;
                d->blank_frames = 0;
            } else {
                d->blank_frames++;
            }
        }
        d->committed_end = release;
    }
    /* A word's pause is settled: its space now, the parser has the whole word */
    if (d->has_text && !d->space_given && at + 1 < size &&
        (d->prev == PREV_SPACE || (d->prev == PREV_CHAR && d->blank_frames >= WORD_FRAMES))) {
        text[at++]     = ' ';
        d->space_given = true;
        d->prev        = PREV_SPACE;
    }

    int drop = d->committed_end - d->row_base;

    if (drop > 0) {
        drop = drop > d->rows ? d->rows : drop;
        memmove(d->sums, d->sums + drop, sizeof(d->sums[0]) * (d->rows - drop));
        memmove(d->weights, d->weights + drop, sizeof(float) * (d->rows - drop));
        d->rows     -= drop;
        d->row_base += drop;
    }

    if (pending && psize > 2) {
        bool   lead = d->prev == PREV_SPACE && !d->space_given;
        int    first = committed;
        size_t p;

        while (first < ns && d->spans[first].end < d->committed_end) {
            first++;
        }
        /* A character at the very end of the audio is one still being keyed, read from its first elements (the D
         * of DL1ABC as "T", then "N"): it is shown once more of it was heard */
        int count = ns - first;

        if (count > 0 && d->spans[ns - 1].cls != DEEPCW_SPACE && d->spans[ns - 1].end >= d->covered_end - EDGE_FRAMES) {
            count--;
        }
        p = lane_text(d->spans + first, count, pending, 1, psize, &lead);
        pending[p] = 0;
        if (p > 1 && lead && d->has_text) {
            pending[0] = ' ';
        } else {
            memmove(pending, pending + 1, p);
        }
    }
    return at;
}

static int step(deepcw_t *d, float tone_hz, char *text, size_t size, char *pending, size_t psize, bool final) {
    size_t at = 0;

    if (pending && psize) {
        pending[0] = 0;
    }
    if (size) {
        text[0] = 0;
    }
    if (!size || d->total < DEEPCW_RATE) {
        return 0;
    }
    d->stepped = d->total;

    /* From the frame the settled audio read along starts at, or 8 s back */
    int      context = d->frozen_end > LEFT_FRAMES ? d->frozen_end - LEFT_FRAMES : 0, start = context;
    uint64_t end = d->total;

    if (end > WINDOW) {
        int need = (int)((end - WINDOW + OUT_HOP - 1) / OUT_HOP);

        start = need > start ? need : start;
    }
    int len    = (int)(end - (uint64_t)start * OUT_HOP);
    int frames = spectrogram(d, (uint64_t)start * OUT_HOP, len, tone_hz);
    int count  = deepcw_model_run(d->model, d->spec, frames, d->logp);

    if (count <= 0 || start + count - d->row_base > ROWS) {
        deepcw_reset(d);        /* never with the sizes above */
        return 0;
    }
    add_window(d, start, count, final);
    at = take(d, text, size, pending, psize, final);
    text[at] = 0;
    return (int)at;
}

int deepcw_step(deepcw_t *d, float tone_hz, char *text, size_t size, char *pending, size_t psize) {
    return step(d, tone_hz, text, size, pending, psize, false);
}

int deepcw_flush(deepcw_t *d, float tone_hz, char *text, size_t size) {
    int n = step(d, tone_hz, text, size, NULL, 0, true);

    deepcw_reset(d);
    return n;
}
