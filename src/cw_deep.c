/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the DeepCW reader
 *
 *  The audio thread leaves the receiver's 4 kHz audio in a small buffer; this thread takes it, and once a second
 *  runs a step of DeepCW (src/deepcw/deepcw_stream.c) over the last 8 s. A run of the model takes all of one processor
 *  core while it lasts. So none starts sooner than twice its time after the last one began, whatever either was for (a
 *  step, or the end of a listening period): the reader never has more than half a core however slow the radio is.
 *  Then the text only comes later, in bigger pieces.
 *
 *  The thread is started once and sleeps while the reader is stopped. So a stop never waits for a run to end (it is
 *  the LVGL thread's), and that rest is kept over a stop and a start too.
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
#define FIFO_S      8       /* what the audio thread may leave while a run is on, or waits its turn */
#define FIFO        (FIFO_S * DEEPCW_RATE)
#define STEP_MS     1000
#define POLL_MS     50

/* LVGL thread */
static deepcw_model_t *model;
static deepcw_t       *reader;      /* the thread's, once that is there */
static bool            thread_up, missing;

/* What the audio and the LVGL threads leave for the reader's */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  wake = PTHREAD_COND_INITIALIZER;
static bool            running;
static bool            anew;            /* what was heard is dropped: a start, another frequency, audio lost */
static float           fifo[FIFO];
static size_t          fifo_n;
static struct {
    size_t at;
    float  tone;
} ends[FIFO_S + 1];                     /* where in it a listening period ended, and the tone it was read at */
static int             ends_n;
static bool            behind;          /* a period ended and its text is not given yet */
static bool            tx_now;

/* Held while a text is given: once a stop or a reset has it, no text from before comes any more */
static pthread_mutex_t giving = PTHREAD_MUTEX_INITIALIZER;
static void          (*to_text)(const char *);
static void          (*to_ahead)(const char *);
static char            gave_last;       /* the last character given */

static _Atomic float tone = 700.0f;
static atomic_int    step_ms, period_ms = STEP_MS;

static int64_t now_ms(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* With the lock */
static void forget(void) {
    fifo_n = 0;
    ends_n = 0;
    behind = false;
    anew   = true;
}

/* With the lock. What was heard up to here is read to its end and given, apart from what comes next. DeepCW reads
 * nothing under a second (deepcw_stream.h): a period that short, behind one that still waits, is not kept, so there is
 * always a place for the next */
static void end_period(void) {
    size_t from = ends_n ? ends[ends_n - 1].at : 0;

    behind = true;
    if (ends_n && fifo_n - from < DEEPCW_RATE) {
        fifo_n = from;
        return;
    }
    ends[ends_n].at   = fifo_n;
    ends[ends_n].tone = atomic_load(&tone);
    ends_n++;
}

/* What a run read, unless the reader was stopped or told to start anew meanwhile. end: the period's last text, which
 * ends its word (room for one character more in text) */
static void give(char *text, const char *ahead, bool end) {
    size_t n = strlen(text);
    bool   on;

    pthread_mutex_lock(&giving);
    pthread_mutex_lock(&lock);
    on = running && !anew;
    pthread_mutex_unlock(&lock);
    if (on) {
        if (end && (n ? text[n - 1] : gave_last) != ' ') {
            text[n++] = ' ';
            text[n]   = 0;
        }
        if (n) {
            to_text(text);
            gave_last = text[n - 1];
        }
        to_ahead(ahead);
    }
    pthread_mutex_unlock(&giving);
}

static void *work(void *arg) {
    static float take[FIFO];
    char         text[513], ahead[256];
    int64_t      began = 0;         /* the last run of the model, and the time it took */
    int          took = 0;
    bool         ended = false;     /* all of a period that ended is fed: its last run is due */
    float        ended_tone = 0.0f;

    (void)arg;
    for (;;) {
        size_t n = 0;
        bool   fresh;

        pthread_mutex_lock(&lock);
        while (!running) {
            pthread_cond_wait(&wake, &lock);
        }
        fresh = anew;
        anew  = false;
        ended = ended && !fresh;
        if (!ended) {       /* else what comes after the period waits in the buffer */
            n = ends_n ? ends[0].at : fifo_n;
            memcpy(take, fifo, n * sizeof(float));
            fifo_n -= n;
            memmove(fifo, fifo + n, fifo_n * sizeof(float));
            if (ends_n) {
                ended      = true;
                ended_tone = ends[0].tone;
                ends_n--;
                for (int i = 0; i < ends_n; i++) {
                    ends[i] = ends[i + 1];
                    ends[i].at -= n;
                }
            }
        }
        pthread_mutex_unlock(&lock);

        if (fresh) {
            deepcw_reset(reader);
            text[0] = 0;
            give(text, "", true);
        }
        deepcw_feed(reader, take, n);

        int64_t t    = now_ms();
        int     rest = 2 * took;

        if (ended && t - began >= rest) {
            deepcw_flush(reader, ended_tone, text, sizeof(text) - 1);
            began = t;
            took  = (int)(now_ms() - t) + 1;
            give(text, "", true);
            ended = false;
            pthread_mutex_lock(&lock);
            behind = ends_n > 0;
            pthread_mutex_unlock(&lock);
            continue;
        }
        if (!ended && deepcw_waiting(reader) >= DEEPCW_RATE * STEP_MS / 1000 &&
            t - began >= (rest > STEP_MS ? rest : STEP_MS)) {
            deepcw_step(reader, atomic_load(&tone), text, sizeof(text) - 1, ahead, sizeof(ahead));
            began = t;
            took  = (int)(now_ms() - t) + 1;    /* never less than it was */
            atomic_store(&step_ms, took);
            atomic_store(&period_ms, 2 * took > STEP_MS ? 2 * took : STEP_MS);
            give(text, ahead, false);
        }
        nanosleep(&(struct timespec){0, POLL_MS * 1000000L}, NULL);
    }
    return NULL;
}

bool cw_deep_start(void (*text)(const char *), void (*ahead)(const char *)) {
    pthread_t thread;

    if (cw_deep_running()) {
        return true;
    }
    if (!model) {
        model = deepcw_model_load(WEIGHTS);     /* kept once loaded: 0.8 MB */
    }
    if (!reader && model) {
        reader = deepcw_new(model);
    }
    if (!thread_up && reader && pthread_create(&thread, NULL, work, NULL) == 0) {
        pthread_detach(thread);
        thread_up = true;
    }
    missing = !thread_up;
    if (missing) {
        return false;
    }
    pthread_mutex_lock(&giving);
    to_text   = text;
    to_ahead  = ahead;
    gave_last = ' ';
    pthread_mutex_lock(&lock);
    forget();
    tx_now  = false;
    running = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_mutex_unlock(&giving);
    return true;
}

void cw_deep_stop(void) {
    pthread_mutex_lock(&giving);
    pthread_mutex_lock(&lock);
    running = false;
    behind  = false;
    pthread_mutex_unlock(&lock);
    pthread_mutex_unlock(&giving);
}

bool cw_deep_running(void) {
    bool on;

    pthread_mutex_lock(&lock);
    on = running;
    pthread_mutex_unlock(&lock);
    return on;
}

bool cw_deep_missing(void) {
    return missing;
}

void cw_deep_audio(const float *x, size_t n, bool tx) {
    pthread_mutex_lock(&lock);
    if (running) {
        if (tx && !tx_now) {
            end_period();
        }
        tx_now = tx;
        if (!tx) {
            if (n > FIFO - fifo_n) {    /* the reader is 8 s behind: never at half a core */
                forget();
                n = n > FIFO ? FIFO : n;
            }
            memcpy(fifo + fifo_n, x, n * sizeof(float));
            fifo_n += n;
        }
    }
    pthread_mutex_unlock(&lock);
}

void cw_deep_tone(float hz) {
    atomic_store(&tone, hz);
}

void cw_deep_break(void) {
    pthread_mutex_lock(&lock);
    if (running) {
        end_period();
    }
    pthread_mutex_unlock(&lock);
}

void cw_deep_reset(void) {
    pthread_mutex_lock(&giving);
    pthread_mutex_lock(&lock);
    if (running) {
        forget();
    }
    pthread_mutex_unlock(&lock);
    pthread_mutex_unlock(&giving);
}

bool cw_deep_behind(void) {
    bool b;

    pthread_mutex_lock(&lock);
    b = behind;
    pthread_mutex_unlock(&lock);
    return b;
}

int cw_deep_step_ms(void) {
    return atomic_load(&step_ms);
}

int cw_deep_period_ms(void) {
    return atomic_load(&period_ms);
}
