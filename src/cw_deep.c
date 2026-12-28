/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the DeepCW reader of the CW Console
 *
 *  The audio thread leaves the receiver's 4 kHz audio in a small buffer; this thread takes it, and once a second
 *  runs a step of DeepCW (src/deepcw/deepcw_stream.c) over the last 8 s. A step takes all of one processor core
 *  while it runs: the next one starts no sooner than a second after the last began, and no sooner than twice the
 *  time that one took, so the reader never has more than half a core however slow the radio is. Then the text only
 *  comes later, in bigger pieces.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "cw_deep.h"

#include "board.h"
#include "deepcw/deepcw_stream.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#define WEIGHTS     BOARD_SHARE "/deepcw/narrow.bin"
#define FIFO        (4 * DEEPCW_RATE)   /* what the audio thread may leave between two looks */
#define STEP_MS     1000
#define POLL_MS     50

static deepcw_model_t *model;
static deepcw_t       *reader;
static pthread_t       thread;
static atomic_bool     running;
static void          (*to_text)(const char *);
static void          (*to_ahead)(const char *);

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static float           fifo[FIFO];
static size_t          fifo_n;
static bool            fifo_lost;       /* it ran over: the reading starts anew */
static bool            tx_now, tx_began;

static _Atomic float tone = 700.0f;
static atomic_bool   reset_asked;
static atomic_int    step_ms, period_ms = STEP_MS;

static int64_t now_ms(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void give(const char *text, const char *ahead) {
    if (text[0]) {
        to_text(text);
    }
    to_ahead(ahead);
}

static void *work(void *arg) {
    static float take[FIFO];
    char         text[512], ahead[256];
    int64_t      last = 0;

    (void)arg;
    while (atomic_load(&running)) {
        size_t n;
        bool   lost, flush;

        pthread_mutex_lock(&lock);
        n = fifo_n;
        memcpy(take, fifo, n * sizeof(float));
        fifo_n    = 0;
        lost      = fifo_lost;
        flush     = tx_began;
        fifo_lost = tx_began = false;
        pthread_mutex_unlock(&lock);

        if (atomic_exchange(&reset_asked, false) || lost) {
            deepcw_reset(reader);
            give("", "");
        }
        if (flush) {    /* we transmit: all that was heard, now; our own sidetone is not read */
            deepcw_flush(reader, atomic_load(&tone), text, sizeof(text));
            give(text, "");
        }
        deepcw_feed(reader, take, n);

        int64_t t0 = now_ms();

        if (deepcw_waiting(reader) >= DEEPCW_RATE * STEP_MS / 1000 && t0 - last >= atomic_load(&period_ms)) {
            deepcw_step(reader, atomic_load(&tone), text, sizeof(text), ahead, sizeof(ahead));

            int took = (int)(now_ms() - t0);

            last = t0;
            atomic_store(&step_ms, took);
            atomic_store(&period_ms, 2 * took > STEP_MS ? 2 * took : STEP_MS);
            if (atomic_load(&running)) {
                give(text, ahead);
            }
        }
        nanosleep(&(struct timespec){0, POLL_MS * 1000000L}, NULL);
    }
    return NULL;
}

bool cw_deep_start(void (*text)(const char *), void (*ahead)(const char *)) {
    if (atomic_load(&running)) {
        return true;
    }
    if (!model) {
        model = deepcw_model_load(WEIGHTS);     /* kept once loaded: 0.8 MB */
    }
    if (!reader && model) {
        reader = deepcw_new(model);
    }
    if (!reader) {
        return false;
    }
    deepcw_reset(reader);
    pthread_mutex_lock(&lock);
    fifo_n    = 0;
    fifo_lost = tx_now = tx_began = false;
    pthread_mutex_unlock(&lock);
    to_text  = text;
    to_ahead = ahead;
    atomic_store(&step_ms, 0);
    atomic_store(&period_ms, STEP_MS);
    atomic_store(&running, true);
    if (pthread_create(&thread, NULL, work, NULL) != 0) {
        atomic_store(&running, false);
        return false;
    }
    return true;
}

void cw_deep_stop(void) {
    if (atomic_exchange(&running, false)) {
        pthread_join(thread, NULL);
    }
}

bool cw_deep_running(void) {
    return atomic_load(&running);
}

void cw_deep_audio(const float *x, size_t n, bool tx) {
    if (!atomic_load(&running)) {
        return;
    }
    pthread_mutex_lock(&lock);
    if (tx != tx_now) {
        tx_now   = tx;
        tx_began = tx_began || tx;
        if (!tx) {
            fifo_lost = true;       /* back on the receiver: a new reading */
            fifo_n    = 0;
        }
    }
    if (!tx) {
        if (n > FIFO - fifo_n) {
            fifo_lost = true;
            fifo_n    = 0;
            n         = n > FIFO ? FIFO : n;
        }
        memcpy(fifo + fifo_n, x, n * sizeof(float));
        fifo_n += n;
    }
    pthread_mutex_unlock(&lock);
}

void cw_deep_tone(float hz) {
    atomic_store(&tone, hz);
}

void cw_deep_reset(void) {
    atomic_store(&reset_asked, true);
}

int cw_deep_step_ms(void) {
    return atomic_load(&step_ms);
}

int cw_deep_period_ms(void) {
    return atomic_load(&period_ms);
}
