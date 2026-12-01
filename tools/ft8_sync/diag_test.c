/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of the FT8 decoder's record of each slot (src/ft8/slot_diag.h, #228), with the real decoder thread
 *  (src/ft8/audio_worker.c) and the real decoder (src/ft8/worker.c, ft8_lib), on a clock of the test's own: the
 *  thread's clocks and its sleep are the test's (--wrap of clock_gettime and pthread_cond_timedwait). Each of its
 *  turns comes 100 ms after the last as on the radio, a callback that holds it takes the time the test says and none
 *  of the PC's, and the audio comes in fragments of 0.1 s, each fed as its last sample comes (in the callback that
 *  holds the thread too). The thread and the test take turns: the result is the same at every run. About 1 s.
 *
 *  The audio: FT8, five stations calling CQ in every slot over noise: 1000 and 1600 Hz on time (DT +0.1 and +0.2 s),
 *  2000, 2300 and 2600 Hz with late clocks (DT +1.88, +1.96 and +2.04 s). A late clock's last data symbols come in
 *  the waterfall's last blocks, and where depends on the waterfall's start (the fragment the drain fell in, up to
 *  0.1 s either side of the slot's start): a station needs all 93 blocks there, so that the slot's last pass decodes
 *  it, the waterfall full; one before it is decoded by the pass before (92 blocks), one after it not at all. 80 ms
 *  apart, one of the three at least needs all 93 blocks wherever the waterfall starts. The app's callbacks are
 *  stand-ins that do what the case asks; a hold "in the last pass" is on its first decode there.
 *
 *  1. The record on (run 1), slot by slot: the first slot is a part of one; a slot as it should be (its blocks, its
 *     decodes those the app had, one in the last pass at least, no drops, the drain within the thread's 100 ms pace)
 *     whose GUI queue takes the first of its rows and refuses the others and the waterfall rows, a wait for room of
 *     60 ms; the next one clean of all that; a callback in the last pass that holds the thread 2.25 s (sleeping: no
 *     CPU), so that the next slot's audio starts about 2.25 s late, about 80 blocks; one in the last pass that holds
 *     it 3.5 s computing (CPU), which the 3 s buffer can't hold (fragments dropped) and the next slot's 72 blocks
 *     can't decode; the thread held 3.5 s in the middle of a slot (its decodes' time stamp lost); a slot as it should
 *     be after all that. The numbers in a row.
 *  2. The ring (run 2, noise): no record taken for 18 slots, 16 kept and 2 dropped; the next record says 2 dropped
 *     and its number shows the gap, as the lines do (ft8_slot_diag_flush), and the closing line the 19 made.
 *  3. Nothing of a run before (run 3): the first record of a decoder started again, its counts its own.
 *  4. The record off (run 4): no record, no line, and the decoder thread reads no clock more than before (one
 *     CLOCK_REALTIME a turn and one a sleep, nothing else); the app's calls do nothing; its slot 1 decodes what run
 *     1's did, the same audio.
 *  5. The line of a record (ft8_slot_diag_format) and the switch (ft8_slot_diag_wanted_in).
 *
 *    diag_test
 */

#include "ft8/audio_worker.h"
#include "ft8/slot_diag.h"
#include "ft8/worker.h"

#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define RATE       11025
#define NS         1000000000LL
#define MS         1000000LL
#define SLOT_NS    (15 * NS)
#define FRAGMENT   1103                 /* 0.1 s, as PulseAudio's */
#define MINUTE     1764590400LL         /* a minute's start: run 1's slot 0 */
#define SLOTS      32
#define NONE       FT8_SLOT_DIAG_NONE

static int bad, cases;

static void check(bool ok, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    cases++;
    if (ok) return;
    bad++;
    printf("WRONG ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

/* ---- the clock and the decoder thread's sleep, the test's ---- */

static pthread_t    main_thread;
static atomic_llong vt;                 /* CLOCK_REALTIME and CLOCK_MONOTONIC, ns since 1970 */
static atomic_llong vcpu;               /* the decoder thread's CPU time */
static atomic_bool  lockstep;           /* its sleeps are the test's; off: it sleeps as it likes */
static long long    wake_at;            /* the end of the sleep it is in */
static sem_t        parked, go;
static atomic_int   reads[3];           /* the decoder thread's clock reads: REALTIME, MONOTONIC, THREAD_CPUTIME */
static atomic_int   sleeps;

int __real_clock_gettime(clockid_t id, struct timespec *ts);
int __real_pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t);

static bool decoder_thread(void) {
    return !pthread_equal(pthread_self(), main_thread);
}

int __wrap_clock_gettime(clockid_t id, struct timespec *ts) {
    long long ns;

    if (id == CLOCK_REALTIME || id == CLOCK_MONOTONIC) {
        ns = atomic_load(&vt);
        if (decoder_thread()) atomic_fetch_add(&reads[id == CLOCK_REALTIME ? 0 : 1], 1);
    } else if (id == CLOCK_THREAD_CPUTIME_ID && decoder_thread()) {
        ns = atomic_load(&vcpu);
        atomic_fetch_add(&reads[2], 1);
    } else {
        return __real_clock_gettime(id, ts);
    }
    ts->tv_sec  = ns / NS;
    ts->tv_nsec = ns % NS;
    return 0;
}

/* The decoder thread's 100 ms sleep: it waits for the test, which moves the clock to its end */
int __wrap_pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t) {
    if (!atomic_load(&lockstep)) {          /* as it stops: a real wait, the stop's broadcast wakes it */
        struct timespec now;

        __real_clock_gettime(CLOCK_REALTIME, &now);
        now.tv_nsec += 2000000;
        if (now.tv_nsec >= NS) {
            now.tv_sec++;
            now.tv_nsec -= NS;
        }
        return __real_pthread_cond_timedwait(c, m, &now);
    }
    atomic_fetch_add(&sleeps, 1);
    wake_at = (long long)t->tv_sec * NS + t->tv_nsec;
    pthread_mutex_unlock(m);
    sem_post(&parked);
    sem_wait(&go);
    pthread_mutex_lock(m);
    return ETIMEDOUT;
}

/* audio_worker.c's milliseconds (util.h): the waterfall's pace */
uint64_t get_time(void) {
    return (uint64_t)atomic_load(&vt) / MS;
}

/* ---- the audio ---- */

static const struct {
    const char *text;
    int         hz;
    float       dt;
} stations[] = {
    {"CQ K1ABC FN42", 1000, 0.1f},      /* on time */
    {"CQ K2ABC FN31", 1600, 0.2f},
    {"CQ K3ABC FN20", 2000, 1.88f},     /* late clocks */
    {"CQ K4ABC EM10", 2300, 1.96f},
    {"CQ K5ABC DM79", 2600, 2.04f},
};
#define NST    ((int)(sizeof(stations) / sizeof(stations[0])))
#define ONTIME 2                        /* stations[0] and [1] */

static int16_t        *tx[NST];
static uint32_t        ntx[NST];
static bool            signals;
static long long       base_ns;         /* the run's slot 0 */
static long long       next_frag;       /* the next fragment fed, counted from base_ns */
static audio_worker_t *worker;

static float noise(long long k) {
    uint64_t x = (uint64_t)k * 0x9E3779B97F4A7C15ULL;

    x ^= x >> 31;
    x *= 0xBF58476D1CE4E5B9ULL;
    x ^= x >> 29;
    return 0.01f * ((float)(x >> 40) / (float)(1 << 24) - 0.5f);
}

/* Sample k of the run's audio: the stations of its slot, and the end of the late one of the slot before */
static float sample_at(long long k) {
    long long slot = k / (15 * RATE);
    float     v    = noise(k);

    if (!signals) return v;
    for (int s = 0; s < NST; s++)
        for (long long j = slot - 1; j <= slot; j++) {
            long long at = j * 15 * RATE + llroundf((0.5f + stations[s].dt) * RATE);

            if (j >= 0 && k >= at && k - at < (long long)ntx[s]) v += tx[s][k - at] / 32768.0f * 0.1f;
        }
    return v;
}

/* The fragments that came by t, each fed as its last sample comes; then the clock at t */
static void feed_until(long long t) {
    float frag[FRAGMENT];

    for (;;) {
        long long end = base_ns + (next_frag + 1) * FRAGMENT * NS / RATE;

        if (end > t) break;
        for (int i = 0; i < FRAGMENT; i++) frag[i] = sample_at(next_frag * FRAGMENT + i);
        atomic_store(&vt, end);
        audio_worker_feed(worker, FRAGMENT, frag);
        next_frag++;
    }
    atomic_store(&vt, t);
}

/* A callback holds the decoder thread ns: the audio of that time comes meanwhile; busy: computing all along */
static void hold(long long ns, bool busy) {
    feed_until(atomic_load(&vt) + ns);
    if (busy) atomic_fetch_add(&vcpu, ns);
}

/* The thread's sleep to its end, the audio of it fed, then its turns until it sleeps again */
static void step(void) {
    feed_until(wake_at);
    sem_post(&go);
    sem_wait(&parked);
}

/* ---- the app's callbacks: what each slot of the run asks of them ---- */

static struct {
    long long msg_hold[SLOTS];          /* the slot's first decode in its last pass holds the thread this long */
    bool      msg_busy[SLOTS];
    long long tick_hold[SLOTS];         /* on_tick, 5 s into the slot */
    int       row_room[SLOTS];          /* the GUI queue takes this many rows of the slot; -1 all */
    int       rows[SLOTS];
    bool      wf_refuse[SLOTS];         /* the GUI queue refuses the slot's waterfall rows */
    long long gui_wait[SLOTS];          /* the first decode waits this long for room in the GUI queue */
    bool      held[SLOTS], ticked[SLOTS], waited[SLOTS];
} plan;

static int        heard[SLOTS][NST];    /* decodes by slot (of their audio's start) and station */
static int        heard_last[SLOTS];    /* of them in the slot's last pass: the waterfall full */
static int        heard_on[NST];        /* run 1's slot 1, for run 4's */
static int        unstamped;            /* decodes with no time stamp */
static int        diag_on_in_cb;        /* audio_worker_diag_on() in a callback */
static atomic_int ticks;                /* on_tick: one a turn */

static int slot_of(long long ns) {
    long long j = (ns - base_ns) / SLOT_NS;

    return j < 0 ? 0 : j >= SLOTS ? SLOTS - 1 : (int)j;
}

/* The slot of a decode: its audio's start, which is from 0.1 s before the slot's start (the fragment the drain fell
 * in) to 3.5 s after it here; with no stamp, the clock's less 1 s */
static void on_message(const char *text, int snr, float freq_hz, float time_sec, const slot_info_t *info,
                       void *ctx) {
    int j = slot_of(info->rx_start_ns ? info->rx_start_ns + NS : atomic_load(&vt) - NS);

    (void)text, (void)snr, (void)time_sec, (void)ctx;
    if (audio_worker_diag_on()) diag_on_in_cb++;
    if (!info->rx_start_ns) unstamped++;
    for (int s = 0; s < NST; s++)
        if (fabsf(freq_hz - stations[s].hz) < 10.0f) heard[j][s]++;
    if (plan.gui_wait[j] && !plan.waited[j]) {
        plan.waited[j] = true;
        hold(plan.gui_wait[j], false);
        audio_worker_diag_wait(plan.gui_wait[j], false);
    }
    /* The waterfall full: in the slot's last pass (audio_worker.c decodes it as it fills, then starts the next) */
    if (ftx_worker_is_full()) {
        heard_last[j]++;
        if (plan.msg_hold[j] && !plan.held[j]) {
            plan.held[j] = true;
            hold(plan.msg_hold[j], plan.msg_busy[j]);
        }
    }
    audio_worker_diag_row(plan.row_room[j] < 0 || plan.rows[j]++ < plan.row_room[j]);
}

static void on_psd(const float *psd, uint16_t nfft, float sec, const slot_info_t *info, void *ctx) {
    (void)psd, (void)nfft, (void)info, (void)ctx;
    audio_worker_diag_wf(!(plan.wf_refuse[slot_of(atomic_load(&vt))] && sec >= 1.0f && sec < 14.0f));
}

static void on_tick(const slot_info_t *info, bool new_slot, float sec, void *ctx) {
    int j = slot_of(atomic_load(&vt));

    (void)info, (void)ctx;
    atomic_fetch_add(&ticks, 1);
    if (!new_slot && sec >= 5.0f && plan.tick_hold[j] && !plan.ticked[j]) {
        plan.ticked[j] = true;
        hold(plan.tick_hold[j], false);
    }
}

/* ---- a run: the decoder made, started at t0 (the clock), stopped at the end ---- */

static ft8_slot_diag_t recs[64];
static int             nrecs;

static void plan_clear(void) {
    memset(&plan, 0, sizeof(plan));
    for (int j = 0; j < SLOTS; j++) plan.row_room[j] = -1;
    memset(heard, 0, sizeof(heard));
    memset(heard_last, 0, sizeof(heard_last));
    unstamped     = 0;
    diag_on_in_cb = 0;
}

static void run_start(long long base, long long t0, bool diag, uint32_t run, bool with_signals) {
    audio_worker_cb_t cb = {.on_message = on_message, .on_psd = on_psd, .on_tick = on_tick};

    base_ns = base;
    signals = with_signals;
    nrecs   = 0;
    atomic_store(&vt, t0);
    next_frag = (t0 - base) * RATE / (FRAGMENT * NS);
    worker    = audio_worker_create(RATE, FTX_PROTOCOL_FT8, 200, 3000, &cb);
    if (!worker) {
        check(false, "the decoder made");
        exit(1);
    }
    if (diag) audio_worker_diag_start(worker, run);
    /* Made before the thread starts: the encoder and the decoder share ft8_lib's call table */
    for (int s = 0; s < NST; s++)
        if (!ftx_worker_generate_tx_samples(stations[s].text, stations[s].hz, RATE, &tx[s], &ntx[s])) {
            check(false, "the encoder makes %s", stations[s].text);
            exit(1);
        }
    atomic_store(&reads[0], 0);
    atomic_store(&reads[1], 0);
    atomic_store(&reads[2], 0);
    atomic_store(&sleeps, 0);
    atomic_store(&ticks, 0);
    atomic_store(&lockstep, true);
    audio_worker_start(worker);
    sem_wait(&parked);
}

/* Turns until the clock reaches t; take: the records taken after each sleep, as the GUI's timer does */
static void run_until(long long t, bool take) {
    while (wake_at < t) {
        step();
        while (take && nrecs < (int)(sizeof(recs) / sizeof(recs[0])) && audio_worker_diag_take(worker, &recs[nrecs]))
            nrecs++;
    }
}

/* The thread let go and joined; the decoder stays for what the test reads of it */
static void run_stop(void) {
    atomic_store(&lockstep, false);
    sem_post(&go);
    audio_worker_stop(worker);
}

static void run_free(void) {
    audio_worker_destroy(worker);
    worker = NULL;
    for (int s = 0; s < NST; s++) {
        free(tx[s]);
        tx[s] = NULL;
    }
}

static long long ms(long long ns) {
    return ns == NONE ? -99999 : (ns >= 0 ? ns + MS / 2 : ns - MS / 2) / MS;
}

static void print_recs(const char *what) {
    printf("  %s:\n  seq  slot first drain   wf  det   end blk full bblk fdrop lost srch cand try  ok out"
           " turn turnc rows rref wfref gpn  gpw\n", what);
    for (int i = 0; i < nrecs; i++) {
        const ft8_slot_diag_t *r = &recs[i];

        printf("  %3u %5lld %5d %5lld %4lld %4lld %5lld %3u %4u %4u %5u %4d %4u %4u %3u %3u %3u %4lld %5lld %4u %4u"
               " %5u %3u %4lld\n", r->seq, (r->utc_ns - base_ns) / SLOT_NS, r->first, ms(r->drain_ns), ms(r->wf_ns),
               ms(r->det_ns), ms(r->end_ns), r->blk, r->full, r->bblk, r->fdrop, r->lost, r->dec.searches,
               r->dec.candidates, r->dec.tried, r->dec.decoded, r->dec.delivered, ms(r->turn_ns), ms(r->turnc_ns),
               r->rows, r->rref, r->wfref, r->gpn, ms(r->gpw_ns));
    }
}

/* The record of slot j of the run, NULL none */
static const ft8_slot_diag_t *rec_of(int j) {
    for (int i = 0; i < nrecs; i++)
        if (recs[i].utc_ns == base_ns + j * SLOT_NS) return &recs[i];
    return NULL;
}

/* The decodes the app had of slot j; of them the late clocks' */
static int heard_in(int j, int from) {
    int n = 0;

    for (int s = from; s < NST; s++) n += heard[j][s];
    return n;
}

/* A slot as it should be: its audio from the drain within the thread's pace, its blocks and its waterfall filled,
 * the stations on time and a late clock or more decoded, one in the last pass at least, the record's decodes those
 * the app had */
static void check_clean(int j) {
    const ft8_slot_diag_t *r = rec_of(j);

    check(r != NULL, "slot %d: a record", j);
    if (!r) return;
    check(!r->first && r->drain_ns != NONE && r->drain_ns >= 0 && r->drain_ns <= 200 * MS,
          "slot %d: its audio kept from the drain within 200 ms of its start (%lld ms)", j, ms(r->drain_ns));
    check(r->wf_ns != NONE && r->wf_ns >= -150 * MS && r->wf_ns <= 250 * MS,
          "slot %d: the waterfall's first sample by its stamp near the drain (%lld ms)", j, ms(r->wf_ns));
    check(r->blk >= 92 && r->blk <= 95 && r->full == 1, "slot %d: 92 to 95 blocks into the decoder, a waterfall filled"
          " (%u, %u)", j, r->blk, r->full);
    check(r->fdrop == 0 && r->sdrop == 0 && !r->lost, "slot %d: no audio refused (%u fragments)", j, r->fdrop);
    check(r->fed >= 14 * RATE && r->fed <= 16 * RATE, "slot %d: about 15 s of samples taken in (%u)", j, r->fed);
    check(heard[j][0] == 1 && heard[j][1] == 1 && heard_in(j, ONTIME) >= 1 && heard_last[j] >= 1,
          "slot %d: the stations on time decoded, %d late clocks, %d in the last pass", j, heard_in(j, ONTIME),
          heard_last[j]);
    for (int s = 0; s < NST; s++) check(heard[j][s] <= 1, "slot %d: station %d once at most (%d)", j, s, heard[j][s]);
    check(r->dec.delivered == (uint32_t)heard_in(j, 0), "slot %d: the record's decodes, the app's (%u, %d)", j,
          r->dec.delivered, heard_in(j, 0));
    check(r->dec.decoded == r->dec.duplicates + r->dec.table_full + r->dec.unpack_errors + r->dec.delivered,
          "slot %d: the decodes add up (%u)", j, r->dec.decoded);
    check(r->dec.table_full == 0 && r->dec.searches >= 1 && r->dec.candidates >= 3 && r->dec.tried >= 3,
          "slot %d: searched, %u candidates, %u tried, none lost to the table", j, r->dec.candidates, r->dec.tried);
    check(r->det_ns >= 0 && r->det_ns <= 200 * MS && r->end_ns >= r->det_ns && r->end_ns <= 200 * MS,
          "slot %d: its end seen and drained within 200 ms (%lld, %lld ms)", j, ms(r->det_ns), ms(r->end_ns));
}

/* ---- 1. the record on, slot by slot ---- */

static void record_on(void) {
    plan_clear();
    plan.row_room[1]  = 1;              /* slot 1: the GUI queue takes the first row, refuses the others */
    plan.wf_refuse[1] = true;
    plan.gui_wait[1]  = 60 * MS;
    plan.msg_hold[3]  = 2250 * MS;      /* slot 3: the first decode's callback 2.25 s, sleeping */
    plan.msg_hold[5]  = 3500 * MS;      /* slot 5: 3.5 s, computing */
    plan.msg_busy[5]  = true;
    plan.tick_hold[7] = 3500 * MS;      /* slot 7: the thread held 3.5 s in the middle */

    run_start(MINUTE * NS, MINUTE * NS + 12050 * MS, true, 1, true);
    run_until(MINUTE * NS + 9 * SLOT_NS + NS, true);
    print_recs("run 1, the record on");
    int real = atomic_load(&reads[0]), mono = atomic_load(&reads[1]), cpu = atomic_load(&reads[2]);
    run_stop();
    memcpy(heard_on, heard[1], sizeof(heard_on));

    check(nrecs == 9, "9 records, slots 0 to 8 (%d)", nrecs);
    for (int i = 0; i < nrecs; i++) {
        check(recs[i].run == 1 && recs[i].seq == (uint32_t)i + 1 && recs[i].drop == 0 && recs[i].proto == 1,
              "record %d: run 1, its number, none dropped, FT8", i + 1);
        check(recs[i].utc_ns == MINUTE * NS + i * SLOT_NS, "record %d: slot %d's start", i + 1, i);
        if (i) check(recs[i].drain_ns == recs[i - 1].end_ns, "record %d: its drain is the end of the one before", i + 1);
    }
    check(mono > 0 && cpu > 0, "the record on reads the clocks it needs (%d monotonic, %d CPU)", mono, cpu);
    check(diag_on_in_cb > 0, "audio_worker_diag_on() in the decoder's callbacks");
    (void)real;
    if (nrecs < 9) {
        run_free();
        return;
    }

    /* slot 0: from the decoder's start, 3 s */
    const ft8_slot_diag_t *r = &recs[0];
    check(r->first && r->drain_ns == NONE, "slot 0: the run's first, no drain began it");
    check(r->blk >= 17 && r->blk <= 20 && r->dec.searches == 0, "slot 0: 3 s of it, %u blocks, no search", r->blk);

    /* slot 1: the GUI queue full for its rows after the first and its waterfall rows, a wait of 60 ms */
    check_clean(1);
    r = &recs[1];
    check(r->rows == r->dec.delivered && r->rows >= 3 && r->rref == r->rows - 1,
          "slot 1: a row offered a decode, those after the first refused (%u, %u)", r->rows, r->rref);
    check(r->wfref >= 28 && r->wfref <= 34, "slot 1: its waterfall rows refused, 2.5 a second (%u)", r->wfref);
    check(r->gpn == 1 && r->gpd == 0 && r->gpw_ns == 60 * MS, "slot 1: one wait of 60 ms for the GUI queue");

    /* slot 2: nothing of slot 1's */
    check_clean(2);
    r = &recs[2];
    check(r->rows == r->dec.delivered && r->rref == 0 && r->wfref == 0 && r->gpn == 0 && r->gpw_ns == 0,
          "slot 2: its own rows, nothing refused, no wait (%u, %u, %u)", r->rows, r->rref, r->wfref);

    /* slot 3: a callback in its last pass 2.25 s, sleeping: a long turn with no CPU (scheduling), drained late */
    r = &recs[3];
    check(plan.held[3] && heard_last[3] >= 1, "slot 3: a decode in its last pass, held");
    check(r->turn_ns >= 2250 * MS && r->turnc_ns < 100 * MS,
          "slot 3: the longest turn 2.25 s or more (%lld ms), of little CPU (%lld ms)", ms(r->turn_ns),
          ms(r->turnc_ns));
    check(r->cb_ns >= 2250 * MS && r->last_ns >= 2250 * MS && r->lcb_ns >= 2250 * MS,
          "slot 3: the time in the callback, in a last pass (%lld, %lld ms)", ms(r->cb_ns), ms(r->last_ns));
    check(r->end_ns >= 2150 * MS && r->end_ns <= 2500 * MS && r->end_ns >= r->det_ns,
          "slot 3: drained %lld ms after its end: the hold, from its last pass about the end, and a turn's pace",
          ms(r->end_ns));
    check(r->fdrop == 0, "slot 3: 2.25 s fits the 3 s buffer");

    /* slot 4: its audio from the drain 2.25 s late: about 80 blocks */
    r = &recs[4];
    check(r->drain_ns >= 2150 * MS && r->drain_ns <= 2500 * MS && r->drain_ns == recs[3].end_ns,
          "slot 4: its audio kept from %lld ms, slot 3's end", ms(r->drain_ns));
    check(r->wf_ns != NONE && r->wf_ns > r->drain_ns - 150 * MS && r->wf_ns <= r->drain_ns,
          "slot 4: the waterfall's first sample in the fragment of the drain (%lld ms)", ms(r->wf_ns));
    check(r->blk >= 76 && r->blk <= 84, "slot 4: about 80 blocks (%u)", r->blk);
    check(r->dec.delivered == (uint32_t)heard_in(4, 0) && r->rows == r->dec.delivered,
          "slot 4: the record's decodes, the app's (%u, %d)", r->dec.delivered, heard_in(4, 0));
    check(r->fdrop == 0 && r->turn_ns < 2000 * MS && r->gpn == 0, "slot 4: none of slot 3's drops or turns");

    /* slot 5: a callback 3.5 s computing: a long turn of as much CPU (the decoder's cost), the buffer overflows */
    r = &recs[5];
    check(plan.held[5] && heard_last[5] >= 1, "slot 5: a decode in its last pass, held");
    check(r->turn_ns >= 3500 * MS && r->turnc_ns >= 3500 * MS,
          "slot 5: the longest turn 3.5 s or more of as much CPU (%lld, %lld ms)", ms(r->turn_ns), ms(r->turnc_ns));
    check(r->lastc_ns >= 3500 * MS, "slot 5: the CPU in its last pass (%lld ms)", ms(r->lastc_ns));
    check(r->fdrop >= 3 && r->sdrop == r->fdrop * FRAGMENT, "slot 5: %u fragments refused, %u samples", r->fdrop,
          r->sdrop);

    /* slot 6: 3.5 s late, 72 blocks: not enough for a search; nothing of slot 5's drops */
    r = &recs[6];
    check(r->drain_ns >= 3400 * MS && r->drain_ns <= 3750 * MS && r->drain_ns == recs[5].end_ns,
          "slot 6: its audio from %lld ms, slot 5's end", ms(r->drain_ns));
    check(r->wf_ns != NONE && r->wf_ns > r->drain_ns - 150 * MS && r->wf_ns <= r->drain_ns,
          "slot 6: the waterfall's first sample in the fragment of the drain (%lld ms)", ms(r->wf_ns));
    check(r->blk >= 68 && r->blk <= 75 && r->dec.searches == 0 && r->dec.delivered == 0,
          "slot 6: %u blocks, no search, no decode", r->blk);
    check(r->fdrop == 0 && r->sdrop == 0 && !r->lost, "slot 6: no audio refused (%u)", r->fdrop);

    /* slot 7: the thread held 3.5 s in the middle: fragments dropped before its last blocks, its stamp lost */
    r = &recs[7];
    check(plan.ticked[7], "slot 7: on_tick held");
    check(r->fdrop >= 3 && r->sdrop == r->fdrop * FRAGMENT && r->lost,
          "slot 7: %u fragments refused in the middle, its stamp lost (%d)", r->fdrop, r->lost);
    check(r->turn_ns >= 3500 * MS && r->turnc_ns < 100 * MS, "slot 7: a turn of 3.5 s, little CPU (%lld, %lld)",
          ms(r->turn_ns), ms(r->turnc_ns));

    /* slot 8: as it should be again */
    check_clean(8);
    check(recs[8].rows == recs[8].dec.delivered && recs[8].rref == 0 && recs[8].wfref == 0, "slot 8: its rows taken");
    run_free();
}

/* ---- 2. the ring: records not taken, dropped and counted; the lines ---- */

static char lines[64][FT8_SLOT_DIAG_LINE];
static int  nlines;

static void line_cb(const char *text, void *ctx) {
    (void)ctx;
    if (nlines < 64) snprintf(lines[nlines++], FT8_SLOT_DIAG_LINE, "%s", text);
}

static long long field(const char *line, const char *name) {
    char        key[32];
    const char *p;

    snprintf(key, sizeof(key), "\"%s\":", name);
    p = strstr(line, key);
    return p ? strtoll(p + strlen(key), NULL, 10) : -1;
}

static void ring(void) {
    long long base = (MINUTE + 300) * NS;

    plan_clear();
    run_start(base, base + 14 * NS, true, 2, false);
    run_until(base + 18 * SLOT_NS + 5 * NS, false);       /* 18 slots ended, nothing taken */
    nlines = 0;
    int n = ft8_slot_diag_flush(worker, 0, line_cb, NULL);
    check(n == 16 && nlines == 16, "16 records kept of 18, taken as 16 lines (%d)", n);
    for (int i = 0; i < nlines; i++)
        check(field(lines[i], "seq") == i + 1 && field(lines[i], "drop") == 0 && field(lines[i], "run") == 2,
              "line %d: record %d, none dropped before it (%s)", i + 1, i + 1, lines[i]);
    run_until(base + 19 * SLOT_NS + 13 * NS, false);      /* one slot more, and 13 s of the next: searches */
    nlines = 0;
    n = ft8_slot_diag_flush(worker, 0, line_cb, NULL);
    check(n == 1 && field(lines[0], "seq") == 19 && field(lines[0], "drop") == 2,
          "the next record: 19, 2 dropped before it, 17 and 18 missing (%s)", n ? lines[0] : "none");
    run_stop();
    nlines = 0;
    ft8_slot_diag_close(worker, 3, line_cb, NULL);
    check(nlines == 1 && field(lines[0], "close") == 1 && field(lines[0], "made") == 19 &&
          field(lines[0], "drop") == 2 && field(lines[0], "run") == 2 && field(lines[0], "pan") == 3,
          "the closing line: run 2, 19 made, 2 dropped (%s)", nlines ? lines[0] : "none");
    uint32_t run = 0, made = 0, dropped = 0;
    check(audio_worker_diag_totals(worker, &run, &made, &dropped) && run == 2 && made == 19 && dropped == 2,
          "the totals: run 2, 19 made, 2 dropped (%u %u %u)", run, made, dropped);
    nlines = 0;
    check(ft8_slot_diag_flush(worker, 0, line_cb, NULL) == 0 && nlines == 0, "nothing more to take");
    run_free();         /* with 13 s of a slot's searches in ft8_lib's counts, never taken */
}

/* ---- 3. a decoder started again: nothing of the run before ---- */

static void again(void) {
    long long base = (MINUTE + 600) * NS;

    plan_clear();
    run_start(base, base + 10 * NS, true, 3, true);       /* 5 s to the slot's end: 31 blocks, no search */
    run_until(base + SLOT_NS + NS, true);
    print_recs("run 3, started again");
    run_stop();
    check(nrecs == 1, "run 3: one record (%d)", nrecs);
    if (nrecs) {
        const ft8_slot_diag_t *r = &recs[0];

        check(r->run == 3 && r->seq == 1 && r->drop == 0 && r->first && r->drain_ns == NONE,
              "run 3: its first record, number 1, none dropped");
        check(r->dec.searches == 0 && r->dec.candidates == 0 && r->dec.tried == 0 && r->dec.delivered == 0,
              "run 3: no search of its own, none of run 2's counted (%u searches)", r->dec.searches);
        check(r->fdrop == 0 && r->rows == 0 && r->blk >= 29 && r->blk <= 33, "run 3: its own audio, %u blocks",
              r->blk);
    }
    run_free();
}

/* ---- 4. the record off ---- */

static void record_off(void) {
    long long base = (MINUTE + 900) * NS;
    ft8_slot_diag_t r;

    plan_clear();
    plan.row_room[1]  = 0;              /* the app's calls as with the record on: they do nothing */
    plan.wf_refuse[1] = true;
    run_start(base, base + 12050 * MS, false, 4, true);
    run_until(base + 2 * SLOT_NS + 2 * NS, false);
    int real = atomic_load(&reads[0]), mono = atomic_load(&reads[1]), cpu = atomic_load(&reads[2]);
    int nsleeps = atomic_load(&sleeps), nticks = atomic_load(&ticks);
    bool taken = audio_worker_diag_take(worker, &r);
    run_stop();

    check(heard[1][0] == 1 && heard[1][1] == 1 && !memcmp(heard[1], heard_on, sizeof(heard_on)),
          "off: slot 1 decodes what run 1's did, the record on (%d %d %d %d %d, %d %d %d %d %d)", heard[1][0],
          heard[1][1], heard[1][2], heard[1][3], heard[1][4], heard_on[0], heard_on[1], heard_on[2], heard_on[3],
          heard_on[4]);
    check(!taken, "off: no record");
    check(diag_on_in_cb == 0, "off: audio_worker_diag_on() false in the callbacks");
    check(mono == 0 && cpu == 0, "off: the decoder thread reads no other clock (%d monotonic, %d CPU)", mono, cpu);
    check(real == nticks + nsleeps, "off: one CLOCK_REALTIME a turn and one a sleep (%d, %d turns, %d sleeps)", real,
          nticks, nsleeps);
    nlines = 0;
    check(ft8_slot_diag_flush(worker, 1, line_cb, NULL) == 0, "off: no line");
    ft8_slot_diag_close(worker, 1, line_cb, NULL);
    uint32_t run = 0, made = 0, dropped = 0;
    check(nlines == 0 && !audio_worker_diag_totals(worker, &run, &made, &dropped), "off: no closing line, no totals");
    run_free();
}

/* ---- 5. the line, the switch ---- */

static void line_and_switch(void) {
    ft8_slot_diag_t r = {
        .run = 2, .seq = 7, .drop = 1, .proto = 1, .first = false, .lost = true,
        .utc_ns = 1764590415LL * NS + 500 * MS + 123456,
        .drain_ns = 2250 * MS + 400000, .wf_ns = NONE, .det_ns = 51 * MS, .end_ns = 2301 * MS + 600000,
        .fed = 140123, .fdrop = 2, .sdrop = 2206, .blk = 79, .full = 0, .bblk = 79,
        .dec = {.searches = 3, .candidates = 41, .last_searches = 1, .last_dropped = 5, .tried = 12, .decoded = 4,
                .duplicates = 1, .table_full = 0, .unpack_errors = 0, .delivered = 3},
        .dec_ns = 812 * MS, .last_ns = 640 * MS, .lastc_ns = 600 * MS, .cb_ns = 7 * MS, .lcb_ns = 6 * MS,
        .turn_ns = 2290 * MS, .turnc_ns = 45 * MS, .cpu_ns = 980 * MS,
        .rows = 3, .rref = 1, .wfref = 0, .gpn = 1, .gpd = 0, .gpw_ns = 60 * MS,
    };
    char        buf[FT8_SLOT_DIAG_LINE], small[40];
    const char *want = "ft8d {\"v\":1,\"run\":2,\"seq\":7,\"drop\":1,\"proto\":1,\"utc\":1764590415.500,\"first\":0,"
                       "\"drain\":2250,\"wf\":null,\"det\":51,\"end\":2302,\"fed\":140123,\"fdrop\":2,\"sdrop\":2206,"
                       "\"lost\":1,\"blk\":79,\"full\":0,\"bblk\":79,\"srch\":3,\"cand\":41,\"dsrch\":1,\"disc\":5,"
                       "\"try\":12,\"ok\":4,\"dup\":1,\"tfull\":0,\"unp\":0,\"out\":3,\"dec\":812,\"last\":640,"
                       "\"lastc\":600,\"cb\":7,\"lcb\":6,\"turn\":2290,\"turnc\":45,\"cpu\":980,\"rows\":3,\"rref\":1,"
                       "\"wfref\":0,\"gpn\":1,\"gpw\":60,\"gpd\":0,\"pan\":1}";
    size_t      n    = ft8_slot_diag_format(buf, sizeof(buf), &r, 1);

    check(!strcmp(buf, want) && n == strlen(want), "the line of a record:\n  %s\n  wanted\n  %s", buf, want);
    r.first = true;
    r.drain_ns = NONE;
    r.wf_ns    = -48 * MS - 600000;
    ft8_slot_diag_format(buf, sizeof(buf), &r, 0);
    check(strstr(buf, "\"first\":1,\"drain\":null,\"wf\":-49,") && strstr(buf, "\"pan\":0}"),
          "null for no drain, a negative time rounded: %s", buf);
    memset(small, 'x', sizeof(small));
    ft8_slot_diag_format(small, 20, &r, 0);
    check(memchr(small, '\0', 20) && small[20] == 'x', "a line cut short at the room it has");

    const char *flag = "build/data/ft8_diag_test_flag";
    FILE       *f;

    unlink(flag);
    check(!ft8_slot_diag_wanted_in(NULL, flag), "the switch: off with neither");
    check(!ft8_slot_diag_wanted_in("0", flag) && !ft8_slot_diag_wanted_in("", flag), "the switch: off with 0 or ''");
    check(ft8_slot_diag_wanted_in("1", flag), "the switch: on with " FT8_SLOT_DIAG_ENV "=1");
    if ((f = fopen(flag, "w"))) fclose(f);
    check(ft8_slot_diag_wanted_in(NULL, flag), "the switch: on with the file there");
    unlink(flag);
    check(!ft8_slot_diag_wanted_in(NULL, NULL), "the switch: off with no file to look for");
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    main_thread = pthread_self();
    sem_init(&parked, 0, 0);
    sem_init(&go, 0, 0);

    line_and_switch();
    record_on();
    ring();
    again();
    record_off();
    printf("%d of %d right\n", cases - bad, cases);
    return bad != 0;
}
