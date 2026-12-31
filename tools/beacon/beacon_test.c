/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the MSG > CW beacon (#71); see the Makefile.
 *
 *  The key: radio_set_morse_key below logs each change on the test's clock. The base: in TX while the key is down and
 *  for its tail after (the break-in delay), and in TX from elsewhere when a test says so (the mic's PTT). The radio
 *  thread's TX time limit is a cut at a time a test chooses, as radio.c makes it: the key let go and the count moved.
 *  The keyer's sleeps move the clock on, the wall clock (time()) with it; events fire on its thread as the clock
 *  passes them. The schedule's rules run in UTC and in a time zone with summer time.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "cfg/cfg_api.h"
#include "cw_beacon.h"
#include "cw_encoder.h"
#include "msg_box.h"
#include "opera.h"
#include "cw_field.h"
#include "params/params.h"
#include "radio.h"
#include "util.h"

static int cases, good;

static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    cases++;
    good += ok;
    printf("%s ", ok ? "  ok " : "  BAD");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

/* ---- The clock: the keyer's sleeps move it on; the test's own thread sleeps for real ---------------------------- */

static _Atomic uint64_t virt_ns = 1000ULL * 1000000000ULL;
static pthread_t        main_thread;

/* The wall clock: wall_at() sets it, the keyer's sleeps move it on with the rest */
static time_t   wall0;
static uint64_t wall_ns0;

static void wall_at(time_t t) {
    wall0    = t;
    wall_ns0 = atomic_load(&virt_ns);
}

time_t __wrap_time(time_t *t) {
    time_t now = wall0 + (time_t)((atomic_load(&virt_ns) - wall_ns0) / 1000000000ULL);

    if (t) *t = now;
    return now;
}

int __real_clock_gettime(clockid_t c, struct timespec *ts);
int __real_nanosleep(const struct timespec *req, struct timespec *rem);
int __real_usleep(useconds_t us);

static bool keyer_thread(void) {
    return !pthread_equal(pthread_self(), main_thread);
}

static uint64_t now_ms(void) {
    return atomic_load(&virt_ns) / 1000000ULL;
}

uint64_t get_time(void) {
    return now_ms();
}

static void tick(void);

int __wrap_clock_gettime(clockid_t c, struct timespec *ts) {
    if (c != CLOCK_MONOTONIC || !keyer_thread()) {
        return __real_clock_gettime(c, ts);
    }

    uint64_t ns = atomic_load(&virt_ns);

    ts->tv_sec  = ns / 1000000000ULL;
    ts->tv_nsec = ns % 1000000000ULL;
    return 0;
}

int __wrap_nanosleep(const struct timespec *req, struct timespec *rem) {
    if (!keyer_thread()) {
        return __real_nanosleep(req, rem);
    }
    atomic_fetch_add(&virt_ns, (uint64_t)req->tv_sec * 1000000000ULL + req->tv_nsec);
    tick();
    return 0;
}

/* What each sleep takes over its time, as on the radio: the beacon's pause of 100 ms sleeps comes out longer */
static uint32_t usleep_extra_us;

int __wrap_usleep(useconds_t us) {
    if (!keyer_thread()) {
        return __real_usleep(us);
    }
    atomic_fetch_add(&virt_ns, ((uint64_t)us + usleep_extra_us) * 1000ULL);
    tick();
    return 0;
}

/* ---- The settings, the subjects, the screen ------------------------------------------------------------------- */

static char dummies[16];
ParamInt   *cfg_key_speed        = (ParamInt *)&dummies[0];
ParamInt   *cfg_key_train        = (ParamInt *)&dummies[1];
ParamInt   *cfg_qsk_time         = (ParamInt *)&dummies[2];
ParamFloat *cfg_key_ratio        = (ParamFloat *)&dummies[3];
ParamInt   *cfg_band_vfoa_freq   = (ParamInt *)&dummies[4];
ParamInt   *cfg_band_vfob_freq   = (ParamInt *)&dummies[5];
ParamInt   *cfg_band_vfoa_mode   = (ParamInt *)&dummies[6];
ParamInt   *cfg_band_vfob_mode   = (ParamInt *)&dummies[7];
ParamInt   *cfg_band_current_vfo = (ParamInt *)&dummies[8];
ParamInt   *cfg_band_split       = (ParamInt *)&dummies[9];
ParamInt   *cfg_band_tx_shift    = (ParamInt *)&dummies[10];
ParamInt   *cfg_xit              = (ParamInt *)&dummies[11];

static int qsk = 100;   /* the break-in delay set, ms */

int32_t param_i_get(const ParamInt *p) {
    if (p == cfg_key_speed) return 20;
    if (p == cfg_qsk_time) return qsk;
    return 0;
}

float param_f_get(const ParamFloat *p) {
    return p == cfg_key_ratio ? 3.0f : 0.0f;
}

static struct {
    Subject    *subj;
    observer_cb fn;
    void       *user_data;
} subs[16];
static int n_subs;

Observer *subject_subscribe(Subject *subj, observer_cb fn, void *user_data) {
    subs[n_subs].subj      = subj;
    subs[n_subs].fn        = fn;
    subs[n_subs].user_data = user_data;
    return (Observer *)&subs[n_subs++];
}

/* A setting changed: its observers, on the thread that changed it (Subject::notify) */
static void changed(void *subj) {
    for (int i = 0; i < n_subs; i++) {
        if (subs[i].subj == subj) {
            subs[i].fn(subs[i].subj, subs[i].user_data);
        }
    }
}

params_t params = {.cw_encoder_period = 10, .callsign = {"ON6URE"}};

const char *cw_field_dx_call(void) {
    return "";
}

static pthread_mutex_t mux = PTHREAD_MUTEX_INITIALIZER;
static char            said[128];

void msg_schedule_text_fmt(const char *fmt, ...) {
    va_list ap;

    pthread_mutex_lock(&mux);
    va_start(ap, fmt);
    vsnprintf(said, sizeof(said), fmt, ap);
    va_end(ap);
    pthread_mutex_unlock(&mux);
}

/* ---- The key and the base --------------------------------------------------------------------------------------- */

#define KEYLOG_MAX 20000

static struct {
    uint32_t t;     /* ms from the test's start */
    bool     on;
    uint32_t own;   /* a key-down's TX time limit of its own (radio_set_morse_key_for), 0: none */
} keylog[KEYLOG_MAX];
static int      n_key;
static bool     key_on;
static uint64_t key_up_ms;
static uint64_t t0;             /* the test's start, ms */
static uint32_t tail_ms = 100;  /* the base in TX after the key went up */
static bool     other_tx;       /* TX from elsewhere */
static uint32_t limit_ms;       /* radio_set_morse_key_limit */
static uint32_t limit_max;      /* the highest asked in the test */
static unsigned cuts;
static int      qsk_set[64];    /* radio_set_qsk_time, in order */
static int      qsk_key[64];    /* and how often the key had gone up or down by then */
static int      n_qsk;
static int      qsk_now;        /* the last one, also when the log is full */
static bool     refuse;         /* a key down refused, as radio.c refuses one where the radio may not transmit (#121) */

static bool key(bool on, uint32_t own_ms) {
    if (on && refuse) {
        return false;
    }
    pthread_mutex_lock(&mux);
    if (on != key_on && n_key < KEYLOG_MAX) {
        keylog[n_key].t   = (uint32_t)(now_ms() - t0);
        keylog[n_key].on  = on;
        keylog[n_key].own = own_ms;
        n_key++;
    }
    if (key_on && !on) {
        key_up_ms = now_ms();
    }
    key_on = on;
    pthread_mutex_unlock(&mux);
    return true;
}

bool radio_set_morse_key(bool on) {
    return key(on, 0);
}

bool radio_set_morse_key_for(uint32_t ms) {
    return key(true, ms);
}

radio_state_t radio_get_state(void) {
    return key_on || now_ms() - key_up_ms < tail_ms || other_tx ? RADIO_TX : RADIO_RX;
}

void radio_set_qsk_time(uint16_t ms) {
    if (n_qsk < 64) {
        qsk_key[n_qsk]   = n_key;
        qsk_set[n_qsk++] = ms;
    }
    qsk_now = ms;
}

void radio_set_morse_key_limit(uint32_t ms) {
    limit_ms = ms;
    if (ms > limit_max) limit_max = ms;
}

unsigned radio_morse_key_cuts(void) {
    return cuts;
}

/* ---- Events at a time from the test's start, on the keyer's thread ---------------------------------------------- */

typedef enum { EV_FREQ = 1, EV_MODE, EV_SPLIT, EV_OTHER_TX, EV_CUT, EV_HOLD, EV_XIT, EV_CLOCK } ev_t;

static struct {
    uint32_t at;
    ev_t     what;
    bool     done;
} evs[8];
static int n_evs;

/* EV_HOLD: the keyer waits there until the test lets it go, the key as it was */
static atomic_bool held, hold_release;
static time_t      clock_set_to;    /* EV_CLOCK: the wall clock set to it (NTP, GPS, by hand) */

static void at(uint32_t ms, ev_t what) {
    evs[n_evs].at     = ms;
    evs[n_evs].what   = what;
    evs[n_evs++].done = false;
}

static void tick(void) {
    uint64_t t = now_ms() - t0;

    for (int i = 0; i < n_evs; i++) {
        if (evs[i].done || t < evs[i].at) {
            continue;
        }
        evs[i].done = true;
        switch (evs[i].what) {
            case EV_FREQ:       changed(cfg_band_vfoa_freq); break;
            case EV_MODE:       changed(cfg_band_vfoa_mode); break;
            case EV_SPLIT:      changed(cfg_band_split); break;
            case EV_XIT:        changed(cfg_xit); break;
            case EV_CLOCK:      wall_at(clock_set_to); break;
            case EV_OTHER_TX:   other_tx = true; break;
            case EV_CUT:        /* as radio.c's morse_limit_check */
                if (key_on) {
                    radio_set_morse_key(false);
                    cuts++;
                }
                break;
            case EV_HOLD:
                atomic_store(&held, true);
                while (!atomic_load(&hold_release)) {
                    struct timespec s = {0, 1000000};

                    __real_nanosleep(&s, NULL);
                }
                atomic_store(&held, false);
                break;
        }
    }
}

/* ---- Helpers ---------------------------------------------------------------------------------------------------- */

static void reset(void) {
    pthread_mutex_lock(&mux);
    n_key = 0;
    key_on = false;
    said[0] = 0;
    pthread_mutex_unlock(&mux);
    n_evs = 0;
    other_tx = false;
    refuse = false;
    tail_ms = 100;
    qsk = 100;
    limit_max = 0;
    n_qsk = 0;
    usleep_extra_us = 0;
    atomic_store(&hold_release, false);
    t0 = now_ms();
}

/* The keyer done by itself (a send, a stop it found), joined; false: still on after 5 s of real time */
static bool wait_idle(void) {
    for (int i = 0; i < 5000; i++) {
        if (cw_encoder_state() == CW_ENCODER_IDLE) {
            cw_encoder_stop();
            return true;
        }
        usleep(1000);
    }
    return false;
}

static bool said_is(const char *want) {
    pthread_mutex_lock(&mux);
    bool same = strcmp(said, want) == 0;
    pthread_mutex_unlock(&mux);
    if (!same) printf("        said \"%s\", want \"%s\"\n", said, want);
    return same;
}

/* The key log as elements: on, then off up to the next key down (0 after the last); false if it does not alternate
 * down, up, from down */
static int log_elements(cw_el_t *el, int max) {
    int n = 0;

    for (int i = 0; i + 1 < n_key && n < max; i += 2) {
        if (!keylog[i].on || keylog[i + 1].on) return -1;
        el[n].on_ms  = keylog[i + 1].t - keylog[i].t;
        el[n].off_ms = i + 2 < n_key ? keylog[i + 2].t - keylog[i + 1].t : 0;
        n++;
    }
    return n_key % 2 ? -1 : n;
}

static bool same_plan(const cw_el_t *a, int na, const cw_el_t *b, int nb) {
    if (na != nb) {
        printf("        %d elements, want %d\n", na, nb);
        return false;
    }
    for (int i = 0; i < na; i++) {
        if (a[i].on_ms != b[i].on_ms || a[i].off_ms != b[i].off_ms) {
            printf("        element %d: %u on %u off, want %u on %u off\n", i, a[i].on_ms, a[i].off_ms, b[i].on_ms,
                   b[i].off_ms);
            return false;
        }
    }
    return true;
}

static bool key_left_up(void) {
    return !key_on && limit_ms == 0 && !cw_encoder_slow();
}

/* ---- The rules alone ------------------------------------------------------------------------------------------- */

/* want in QRSS3's ms; QRSS6 takes twice as long everywhere */
static bool plan_is(const char *text, const uint32_t *want, int n) {
    cw_el_t el[64], w[32];
    bool    ok = true;

    for (int dot_s = 3; dot_s <= 6; dot_s += 3) {
        int got = qrss_plan(text, dot_s, el, 64);

        for (int i = 0; i < n; i++) {
            w[i].on_ms  = want[2 * i] * dot_s / 3;
            w[i].off_ms = want[2 * i + 1] * dot_s / 3;
        }
        ok &= same_plan(el, got, w, n);
    }
    return ok;
}

static void test_plan(void) {
    puts("QRSS elements (cw_beacon.c): in QRSS3, and twice as long in QRSS6");

    static const uint32_t e[] = {3000, 0}, t[] = {9000, 0}, a[] = {3000, 3000, 9000, 0},
                          et[] = {3000, 9000, 9000, 0}, e_t[] = {3000, 21000, 9000, 0},
                          ar[] = {3000, 3000, 9000, 3000, 3000, 3000, 9000, 3000, 3000, 0};

    check(plan_is("E", e, 1), "E: a dot of 3 s, 6 s in QRSS6");
    check(plan_is("T", t, 1), "T: a dash of 9 s, 18 s in QRSS6");
    check(plan_is("A", a, 2), "A: 3 s between the elements of a character, 6 s in QRSS6");
    check(plan_is("ET", et, 2), "ET: 9 s between characters, 18 s in QRSS6");
    check(plan_is("E T", e_t, 2), "E T: 21 s between words, 42 s in QRSS6");
    check(plan_is("  E   T  ", e_t, 2), "spaces at the start and the end not sent, a run of them one word space");
    check(plan_is("E#T", e_t, 2), "a character the table does not have: a word space");
    check(plan_is("e", e, 1), "lower case as upper");
    check(plan_is("<AR>", ar, 5), "the prosign <AR> as one character");
    check(qrss_plan("", 3, NULL, 0) == 0 && qrss_plan("   ", 3, NULL, 0) == 0 && qrss_plan(NULL, 3, NULL, 0) == 0,
          "nothing to send: no elements");

    cw_el_t two[2];
    check(qrss_plan("TEST", 3, two, 2) == 6 && two[0].on_ms == 9000 && two[0].off_ms == 9000 &&
          two[1].on_ms == 3000 && two[1].off_ms == 9000, "out too small: all counted, the first ones filled");

    cw_el_t el[512];
    int     n = qrss_plan("PARIS", 3, el, 512);
    check(cw_plan_ms(el, n) == 43 * QRSS_DOT_MS(3), "PARIS takes 43 dots (the 50 of PARIS timing less its word space)");
    n = qrss_plan("E E", 3, el, 512);
    check(cw_plan_ms(el, n) == 27000, "E E: 3 s + 21 s + 3 s");

    /* Every character of the table, and the beacon text the issue thinks of */
    const char *text = "CQ CQ DE ON6URE ON6URE QRSS3 TEST 0123456789 .,?/=+-@!:;'\"$_ <AR> <SK> <BK> <KN> <SOS> K";
    for (uint32_t dot = 3; dot <= 6; dot += 3) {
        bool     ok   = true;
        uint32_t down = 0;

        n = qrss_plan(text, dot, el, 512);
        for (int i = 0; i < n; i++) {
            uint32_t on = el[i].on_ms, off = el[i].off_ms, d = dot * 1000;

            ok &= on == d || on == 3 * d;
            ok &= i + 1 < n ? off == d || off == 3 * d || off == 7 * d : off == 0;
            if (on > down) down = on;
        }
        check(ok && down == 3000 * dot && n > 100,
              "%s, %d elements: the key never down more than %u s, every gap %u, %u or %u s", qrss_name(dot), n,
              3 * dot, dot, 3 * dot, 7 * dot);
    }

    /* A callsign of 57 dots (counted by hand): the 6 minutes of #71 */
    n = qrss_plan("ON6URE", 6, el, 512);
    check(cw_plan_ms(el, n) == 57 * 6000, "ON6URE in QRSS6: 5 min 42 s");
    n = qrss_plan("ON6URE", 3, el, 512);
    check(cw_plan_ms(el, n) == 57 * 3000, "and in QRSS3: 2 min 51 s");
    check(!qrss_name(0) && !qrss_name(1) && !qrss_name(10), "no other dot has a name");
}

static void test_bands(void) {
    puts("QRSS bands and frequencies");
    check(qrss_band_of(10140050) == 0 && qrss_band_of(3569900) == 1, "10.140050 is 30 m, 3.569900 is 80 m");
    check(qrss_band_of(10100000) == 0 && qrss_band_of(10150000) == 0 && qrss_band_of(10150001) == -1 &&
          qrss_band_of(3499999) == -1 && qrss_band_of(7040000) == -1, "the band edges; 40 m none");
    check(qrss_freq(0, 0) == 10140050 && qrss_freq(1, 0) == 3569900, "none chosen: the window's middle");
    check(qrss_bands[0].freq_hz > qrss_bands[0].win_lo_hz && qrss_bands[0].freq_hz < qrss_bands[0].win_hi_hz &&
          qrss_bands[1].freq_hz > qrss_bands[1].win_lo_hz && qrss_bands[1].freq_hz < qrss_bands[1].win_hi_hz,
          "the presets inside their windows");
    check(qrss_freq(0, 10140080) == 10140080 && qrss_freq(0, 7040000) == 10140050,
          "a choice on the band kept, one off it gives the preset");
    check(qrss_freq_step(0, 0, 3) == 10140080 && qrss_freq_step(0, 10140080, -3) == 0,
          "MFK steps of 10 Hz; back on the preset it is 0 again");
    check(qrss_freq_step(1, 0, -1000000) == 3500000 && qrss_freq_step(1, 3999990, 5) == 4000000,
          "kept between the band's edges");
}

/* The radio thread's TX time limit (radio.c morse_limit_check): the key went down at down (made odd), now is when that
 * thread read its clock. A key down after that read, or in its millisecond, was cut at once: one in a few dozen QRSS3
 * elements, with the screen saying the key had been held 10 s */
static void test_key_limit(void) {
    puts("QRSS's TX time limit (radio.c)");
    check(!key_limit_over(5000, 5000 | 1, 10000), "the key down in the millisecond the radio thread read: not held");
    check(!key_limit_over(5000, 5003, 10000), "the key down after the radio thread read its clock: not held");
    check(!key_limit_over(15001, 5001, 10000) && key_limit_over(15002, 5001, 10000),
          "held 10 s: not over; a millisecond more: over");
    check(!key_limit_over(0x00000800u, 0xFFFFF801u, 10000) && key_limit_over(0x00002800u, 0xFFFFF801u, 10000),
          "over the wrap of the 32-bit milliseconds: 4 s held not over, 12 s over");
    check(!key_limit_over(99999, 1, 0) && !key_limit_over(99999, 0, 10000), "no limit, or the key up: never over");
}

/* ---- The keyer, on its thread ---------------------------------------------------------------------------------- */

/* The key-downs with a TX time limit of their own; *right (may be NULL): each of them a dash of 18 s and its limit
 * 19 s, and no dash of 18 s without one */
static int own_limits(bool *right) {
    int n = 0;

    if (right) *right = true;
    for (int i = 0; i + 1 < n_key; i += 2) {
        bool dash6 = keylog[i + 1].t - keylog[i].t == 18000;

        n += keylog[i].own != 0;
        if (right) *right &= keylog[i].own == (dash6 ? 19000u : 0u);
    }
    return n;
}

static void test_qrss_send(void) {
    puts("QRSS3 sent by cw_encoder.c");

    cw_el_t want[64], got[64];
    int     nw, ng;

    reset();
    nw = qrss_plan("ET E", 3, want, 64);
    check(cw_encoder_send_qrss("ET E", 3, false) && cw_encoder_slow(), "started");
    check(wait_idle(), "done by itself");
    ng = log_elements(got, 64);
    check(same_plan(got, ng, want, nw), "the key as planned: dot 3 s, 9 s, dash 9 s, 21 s, dot 3 s");
    check(said_is("") && key_left_up(), "nothing said, the key up, the TX time limit off");
    check(limit_max == 10000 && !own_limits(NULL), "the TX time limit while it sent: 10 s, for every element");

    bool qsk_kept = true;
    for (int i = 0; i < n_qsk; i++) qsk_kept &= qsk_set[i] == qsk;
    check(qsk_kept, "the break-in delay left as set: the radio receives in every gap");

    /* A long break-in delay, and the base's TX flag later still: its own TX after each element, not someone else's */
    reset();
    qsk     = 1000;
    tail_ms = 2400;
    nw = qrss_plan("TEST", 3, want, 64);
    cw_encoder_send_qrss("TEST", 3, false);
    check(wait_idle(), "TEST with a 1 s break-in delay, the base in TX 2.4 s after each element");
    ng = log_elements(got, 64);
    check(same_plan(got, ng, want, nw) && said_is(""), "the base's own TX after the key is not taken for another's");

    /* A beacon: the pause after each send, then again */
    reset();
    at(27000, EV_FREQ);
    cw_encoder_send_qrss("E", 3, true);
    check(wait_idle(), "a beacon, stopped by a change of frequency");
    check(n_key == 6 && keylog[0].t == 0 && keylog[1].t == 3000 && keylog[2].t == 13000 && keylog[3].t == 16000 &&
          keylog[4].t == 26000 && keylog[5].t <= 27050, "sends at 0, 13 and 26 s: the 10 s pause after each");
    check(said_is("QRSS3 stopped: tuned away") && key_left_up(), "said so, the key up within 50 ms of the change");
}

static void *stop_thread(void *arg) {
    (void)arg;
    cw_encoder_stop();
    return NULL;
}

/* QRSS6: its dash alone lasts longer than the TX time limit, and alone has a limit of its own (guard_test.c: what the
 * radio does with it) */
static void test_qrss6(void) {
    puts("QRSS6 sent by cw_encoder.c");

    cw_el_t want[256], got[256];
    int     nw, ng;
    bool    right;

    reset();
    nw = qrss_plan("ET E", 6, want, 256);
    check(cw_encoder_send_qrss("ET E", 6, false) && cw_encoder_slow(), "started");
    check(wait_idle(), "done by itself");
    ng = log_elements(got, 256);
    check(same_plan(got, ng, want, nw), "the key as planned: dot 6 s, 18 s, dash 18 s, 42 s, dot 6 s");
    check(limit_max == 10000 && own_limits(&right) == 1 && right && keylog[2].own == 19000,
          "the TX time limit stays 10 s, the dash alone goes down with 19 s of its own");
    check(said_is("") && key_left_up(), "nothing said, the key up, the TX time limit off");

    bool qsk_kept = true;
    for (int i = 0; i < n_qsk; i++) qsk_kept &= qsk_set[i] == qsk;
    check(qsk_kept, "the break-in delay left as set: the radio receives in every gap");

    reset();
    nw = qrss_plan("CQ DE ON6URE 73 <AR>", 6, want, 256);
    cw_encoder_send_qrss("CQ DE ON6URE 73 <AR>", 6, false);
    check(wait_idle(), "CQ DE ON6URE 73 <AR>");
    ng = log_elements(got, 256);
    check(same_plan(got, ng, want, nw) && own_limits(&right) == 19 && right && limit_max == 10000,
          "%d elements as planned: its 19 dashes with a limit of their own, no dot with one", ng);

    /* A beacon: 18 s, a pause of 10 s, and tuned away 15 s into the second dash, past the 10 s */
    reset();
    at(43000, EV_FREQ);
    cw_encoder_send_qrss("T", 6, true);
    check(wait_idle() && n_key == 4 && keylog[1].t == 18000 && keylog[2].t == 28000 && keylog[3].t >= 43000 &&
          keylog[3].t <= 43050, "a beacon, tuned away 15 s into its second dash: the key up within 50 ms");
    check(said_is("QRSS6 stopped: tuned away") && key_left_up(), "said so, nothing keyed after");

    /* ESC 15 s into a dash */
    pthread_t th;

    reset();
    at(15000, EV_HOLD);
    cw_encoder_send_qrss("T", 6, true);
    while (!atomic_load(&held)) usleep(1000);
    pthread_create(&th, NULL, stop_thread, NULL);
    usleep(20000);
    atomic_store(&hold_release, true);
    pthread_join(th, NULL);
    check(n_key == 2 && keylog[1].t == 15000 && said_is("") && key_left_up(),
          "cw_encoder_stop() 15 s into a dash: the key up then, nothing said");

    reset();
    check(!cw_encoder_send_qrss("E", 10, false) && !cw_encoder_send_qrss("E", 0, false) && n_key == 0 && key_left_up(),
          "no other dot is sent");
}

/* Opera goes the way of QRSS: the same timing, stops and TX time limit (opera_test.c: which elements) */
static void test_opera(void) {
    puts("Opera sent by cw_encoder.c");

    cw_el_t want[128], got[128];
    int     nw, ng;

    for (int op = 1; op <= 8; op *= 2) {
        bool held = true;

        reset();
        nw = opera_plan("ON6URE", op, want, 128);
        check(cw_encoder_send_opera("ON6URE", op, false) && cw_encoder_slow() && wait_idle(), "ON6URE in OP%d", op);
        ng = log_elements(got, 128);
        check(same_plan(got, ng, want, nw) && said_is("") && key_left_up(), "its %d elements as planned", ng);
        check(limit_max == 10000 && !own_limits(NULL), "the TX time limit 10 s, for every element");
        if (op <= 2) {
            held = n_qsk == 3 && qsk_set[0] == 662 && qsk_key[0] == 0 && qsk_set[1] == qsk &&
                   qsk_key[1] == 2 * ng - 1 && qsk_set[2] == qsk;
        } else {
            for (int i = 0; i < n_qsk; i++) held &= qsk_set[i] == qsk;
        }
        check(held, op <= 2 ? "the transmitter held through gaps of 0.5 s, the break-in delay back in the last element"
                            : "the break-in delay left as set: the radio receives in every gap");
    }

    /* A beacon in OP1: the send, the pause with the break-in delay as set, tuned away 5 s into the next send */
    uint32_t len, again;

    reset();
    nw    = opera_plan("ON6URE", 1, want, 128);
    len   = cw_plan_ms(want, nw);
    again = len + 10000;
    at(again + 5000, EV_FREQ);
    cw_encoder_send_opera("ON6URE", 1, true);
    check(wait_idle() && n_key > 2 * nw && keylog[2 * nw - 1].t == len && keylog[2 * nw].t == again &&
          keylog[n_key - 1].t <= again + 5050, "a beacon in OP1: again 10 s after its end, tuned away 5 s into it");
    check(n_qsk > 4 && qsk_set[2] == qsk && qsk_key[2] == 2 * nw && qsk_set[3] == 662 && qsk_key[3] == 2 * nw &&
          qsk_now == qsk, "the break-in delay as set in the pause, and after it stopped");
    check(said_is("Opera stopped: tuned away") && key_left_up(), "said so, nothing keyed after");

    /* Another TX in a gap of OP8 (2 or 4 s): the first one after 20 s */
    reset();
    at(20000, EV_OTHER_TX);
    cw_encoder_send_opera("ON6URE", 8, false);
    check(wait_idle() && n_key % 2 == 0 && keylog[n_key - 1].t < 30000 && said_is("Opera stopped: other TX") &&
          key_left_up(), "the radio in TX in a gap of OP8, from elsewhere: stopped, no element after");

    reset();
    cw_encoder_send_opera("ON6URE", 2, true);
    usleep(2000);
    cw_encoder_ptt_pressed();
    check(cw_encoder_state() == CW_ENCODER_IDLE && said_is("Opera stopped: PTT") && key_left_up() && qsk_now == qsk,
          "the front PTT key: stopped, said so, the key up, the break-in delay back");

    reset();
    check(!cw_encoder_send_opera("ON6URE/P", 2, false) && !cw_encoder_send_opera("", 2, true) &&
          !cw_encoder_send_opera("ON6URE", 3, false) && !cw_encoder_send_opera("ON6URE", 0, false) && n_key == 0 &&
          key_left_up(), "a callsign or a speed it does not have: not started, nothing keyed");

    /* The next send is not in Opera: at the keyer's speed, and in QRSS */
    reset();
    cw_encoder_send("E", false);
    check(wait_idle() && n_key == 2 && keylog[1].t == 60 && limit_max == 0, "CW after it: at the keyer's speed");
    reset();
    cw_encoder_send_qrss("E", 3, false);
    check(wait_idle() && n_key == 2 && keylog[1].t == 3000 && qsk_set[0] == qsk, "QRSS3 after it: a dot of 3 s");
}

static void test_qrss_stops(void) {
    puts("QRSS3 stops");

    reset();
    at(4000, EV_MODE);
    cw_encoder_send_qrss("T", 3, true);
    check(wait_idle() && n_key == 2 && keylog[1].t >= 4000 && keylog[1].t <= 4050,
          "mode changed during a dash: the key up within 50 ms");
    check(said_is("QRSS3 stopped: mode changed") && key_left_up(), "said so, nothing keyed after");

    reset();
    at(5000, EV_SPLIT);
    cw_encoder_send_qrss("EE", 3, false);
    check(wait_idle() && n_key == 2 && said_is("QRSS3 stopped: VFO changed") && key_left_up(),
          "split turned on in a gap: stopped before the next element");

    /* XIT turned during a dash: the base adds it to the carrier, which leaves the QRSS frequency */
    reset();
    at(6000, EV_XIT);
    cw_encoder_send_qrss("T", 3, true);
    check(wait_idle() && n_key == 2 && keylog[1].t >= 6000 && keylog[1].t <= 6050 &&
          said_is("QRSS3 stopped: tuned away") && key_left_up(), "XIT changed during a dash: the key up within 50 ms");

    /* The mic's PTT in the 9 s gap of EE (3-12 s): another TX, seen once the base's own tail is over */
    reset();
    at(5000, EV_OTHER_TX);
    cw_encoder_send_qrss("EE", 3, false);
    check(wait_idle() && n_key == 2 && said_is("QRSS3 stopped: other TX") && key_left_up(),
          "the radio in TX between elements, from elsewhere: stopped, no element after");

    /* The radio thread's TX time limit let go of the key during the dash */
    reset();
    at(4000, EV_CUT);
    cw_encoder_send_qrss("TT", 3, true);
    check(wait_idle() && n_key == 2 && keylog[1].t == 4000, "the key let go by the radio at 4 s, never down again");
    check(said_is("QRSS3 stopped: key held 10 s") && key_left_up(), "said so");

    /* The front PTT key on a beacon: it stops before PTT keys */
    reset();
    cw_encoder_send_qrss("E", 3, true);
    usleep(2000);
    cw_encoder_ptt_pressed();
    check(cw_encoder_state() == CW_ENCODER_IDLE && said_is("QRSS3 stopped: PTT") && key_left_up(),
          "the front PTT key: stopped, said so, the key up");

    /* ESC (the dialog closes) in the middle of a dash: the key goes up at once */
    pthread_t th;

    reset();
    at(4500, EV_HOLD);
    cw_encoder_send_qrss("T", 3, true);
    while (!atomic_load(&held)) usleep(1000);
    check(key_on, "held at 4.5 s with the key down");
    pthread_create(&th, NULL, stop_thread, NULL);
    usleep(20000);
    atomic_store(&hold_release, true);
    pthread_join(th, NULL);
    check(n_key == 2 && keylog[1].t == 4500 && said_is("") && key_left_up(),
          "cw_encoder_stop(): the key up at 4.5 s, nothing said");

    /* The knob turned on the GUI thread while the keyer sleeps in a dash: the base has the new frequency at once, so
     * the key goes up then, not at the keyer's next look */
    bool up_at_once;

    reset();
    at(4500, EV_HOLD);
    cw_encoder_send_qrss("T", 3, true);
    while (!atomic_load(&held)) usleep(1000);
    changed(cfg_band_vfoa_freq);
    pthread_mutex_lock(&mux);
    up_at_once = !key_on;
    pthread_mutex_unlock(&mux);
    atomic_store(&hold_release, true);
    check(wait_idle() && up_at_once && n_key == 2 && keylog[1].t == 4500 && said_is("QRSS3 stopped: tuned away") &&
          key_left_up(), "tuned away in the middle of a dash: the key up on the GUI thread, before the keyer looks");
}

/* ---- The schedule ---------------------------------------------------------------------------------------------- */

static time_t utc(int y, int mo, int d, int h, int mi, int sec) {
    struct tm tm = {.tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = h, .tm_min = mi, .tm_sec = sec};

    return timegm(&tm);
}

static void zone_set(const char *tz) {
    setenv("TZ", tz, 1);
    tzset();
}

#define HM(h, m) ((h) * 60 + (m))

static void test_sched_rules(void) {
    puts("The schedule's rules (cw_beacon.c)");

    zone_set("UTC0");
    time_t now = utc(2026, 10, 31, 19, 42, 30);

    check(bcn_next(now, HM(20, 0)) == utc(2026, 10, 31, 20, 0, 0), "19:42:30, start 20:00: today at 20:00");
    check(bcn_next(now, HM(19, 42)) == now, "start 19:42, its minute: at once");
    check(bcn_next(now, HM(19, 41)) == utc(2026, 11, 1, 19, 41, 0), "start 19:41, gone by: tomorrow");
    check(bcn_next(now, HM(0, 0)) == utc(2026, 11, 1, 0, 0, 0), "start 00:00: after midnight");

    bcn_sched_t at_once = {BCN_NOW, BCN_UNTIL_STOP, 10, BCN_NOW}, at20 = {HM(20, 0), BCN_UNTIL_TIME, 10, HM(21, 0)};
    time_t      t20     = utc(2026, 10, 31, 20, 0, 0);

    check(bcn_start_at(&at_once, now) == now && bcn_start_at(&at20, now) == t20, "the first send: now, or at the start");
    check(bcn_end_at(&at20, t20) == utc(2026, 10, 31, 21, 0, 0), "20:00 to 21:00: the end the same day");
    at20.end_min = HM(20, 0);
    check(bcn_end_at(&at20, t20) == utc(2026, 11, 1, 20, 0, 0), "an end at the start's minute: 24 hours on");
    at20.end_min = HM(1, 0);
    check(bcn_end_at(&at20, t20) == utc(2026, 11, 1, 1, 0, 0), "20:00 to 01:00: past midnight");
    check(bcn_end_days(&at20, t20, now) == 1, "20:00 to 01:00, at 19:42: the end tomorrow");
    bcn_sched_t now21 = {BCN_NOW, BCN_UNTIL_TIME, 10, HM(21, 0)}, late = {HM(19, 0), BCN_UNTIL_TIME, 10, HM(1, 0)};
    check(bcn_end_days(&now21, now, now) == 0, "Start Now at 19:42, until 21:00: today");
    check(bcn_end_days(&now21, utc(2026, 10, 31, 21, 5, 0), utc(2026, 10, 31, 21, 5, 0)) == 1,
          "Start Now at 21:05, until 21:00: tomorrow, about a day of beacon (#71)");
    check(bcn_end_days(&late, bcn_start_at(&late, now), now) == 2,
          "at 19:42, from 19:00 (tomorrow's) to 01:00: the day after tomorrow");
    at20.until = BCN_UNTIL_SENDS;
    check(bcn_end_at(&at20, t20) == 0, "no end time when it goes by sends");
    check(bcn_end_days(&at20, t20, now) == 0, "no end time, no day");

    bcn_sched_t three = {BCN_NOW, BCN_UNTIL_SENDS, 3, BCN_NOW}, to21 = {BCN_NOW, BCN_UNTIL_TIME, 10, HM(21, 0)};
    time_t      end   = utc(2026, 10, 31, 21, 0, 0);

    check(bcn_after_send(&three, 0, 1, now, 30) == now + 30 && bcn_after_send(&three, 0, 2, now, 30) == now + 30,
          "3 sends: after the 1st and the 2nd, the next after the pause");
    check(bcn_after_send(&three, 0, 3, now, 30) == 0, "3 sends: over after the 3rd, no pause");
    check(bcn_after_send(&to21, end, 5, utc(2026, 10, 31, 20, 59, 0), 30) == utc(2026, 10, 31, 20, 59, 30),
          "until 21:00: a send starting at 20:59:30 still goes");
    check(bcn_after_send(&to21, end, 5, utc(2026, 10, 31, 20, 59, 30), 30) == 0 &&
          bcn_after_send(&to21, end, 5, utc(2026, 10, 31, 20, 59, 45), 30) == 0,
          "until 21:00: none starts at 21:00 or after");
    check(bcn_after_send(&at_once, 0, 500, now, 120) == now + 120, "until stopped: again and again");
    check(bcn_may_start(&to21, end, end - 1) && !bcn_may_start(&to21, end, end) &&
          !bcn_may_start(&to21, end, end + 600), "until 21:00: a send may start at 20:59:59, not at 21:00 or after");
    check(bcn_may_start(&three, 0, end + 600) && bcn_may_start(&at_once, 0, end + 600),
          "by sends, or until stopped: any time");

    /* The screen clock in a time zone with summer time (Belgium) */
    zone_set("CET-1CEST,M3.5.0,M10.5.0/3");
    check(bcn_min_of(now) == HM(20, 42), "19:42 UTC is 20:42 on a CET clock");
    check(bcn_next(now, HM(21, 0)) == utc(2026, 10, 31, 20, 0, 0), "start 21:00 on the CET clock: 20:00 UTC");
    check(bcn_next(utc(2026, 3, 28, 11, 0, 0), HM(11, 30)) == utc(2026, 3, 29, 9, 30, 0),
          "11:30 gone by on the Saturday before summer time: Sunday 11:30 CEST, 23 hours on");
    check(bcn_next(utc(2026, 10, 24, 12, 0, 0), HM(12, 0)) == utc(2026, 10, 25, 11, 0, 0),
          "12:00 on the Saturday before winter time: Sunday 12:00 CET, 25 hours on");
    zone_set("UTC0");

    /* The MFK's steps */
    check(bcn_step_start(BCN_NOW, 1, HM(19, 42)) == HM(19, 45), "start: from Now one step on is the next 5 minutes");
    check(bcn_step_start(HM(19, 45), -1, HM(19, 42)) == BCN_NOW, "and one back is Now again");
    check(bcn_step_start(BCN_NOW, -1, HM(19, 42)) == HM(19, 40), "back from Now: the last time of the round");
    check(bcn_step_start(HM(23, 55), 1, HM(19, 42)) == HM(0, 0), "23:55 on: 00:00");
    check(bcn_step_start(BCN_NOW, 289, HM(19, 42)) == BCN_NOW, "Now and 288 times: a full round");
    check(bcn_step_end(BCN_NOW, 11, HM(20, 0)) == HM(21, 0), "end: an hour after a 20:00 start to begin with");
    check(bcn_step_end(HM(21, 0), -1, HM(20, 0)) == HM(20, 55) && bcn_step_end(HM(20, 5), -1, HM(20, 0)) == HM(20, 0),
          "end: 5 minutes back, round past the start");
    check(bcn_step_sends(10, 5) == 15 && bcn_step_sends(1, -3) == 1 && bcn_step_sends(98, 5) == BCN_SENDS_MAX,
          "sends: 1 to 99");
}

static void *ptt_thread(void *arg) {
    (void)arg;
    cw_encoder_ptt_pressed();
    return NULL;
}

static void test_sched_keyer(void) {
    puts("The schedule in cw_encoder.c");

    bcn_sched_t s;
    pthread_t   th;

    /* At 19:59:30 a beacon for 20:00: it waits, receiving, then sends */
    reset();
    wall_at(utc(2026, 10, 31, 19, 59, 30));
    at(10000, EV_HOLD);
    at(40000, EV_FREQ);
    s = (bcn_sched_t){HM(20, 0), BCN_UNTIL_STOP, 10, BCN_NOW};
    cw_encoder_schedule(&s);
    cw_encoder_send_qrss("E", 3, true);
    while (!atomic_load(&held)) usleep(1000);
    check(cw_encoder_state() == CW_ENCODER_BEACON_WAIT && cw_encoder_wait_left() == 20 && n_key == 0 && !key_on,
          "10 s in: waiting, 20 s to go, the key never down");
    atomic_store(&hold_release, true);
    check(wait_idle() && n_key >= 2 && keylog[0].t == 30000 && keylog[1].t == 33000,
          "the first send at 20:00:00, 30 s on");

    /* 3 sends, the pause 10 s */
    reset();
    s = (bcn_sched_t){BCN_NOW, BCN_UNTIL_SENDS, 3, BCN_NOW};
    cw_encoder_schedule(&s);
    cw_encoder_send_qrss("E", 3, true);
    check(wait_idle() && n_key == 6 && keylog[2].t == 13000 && keylog[4].t == 26000 && keylog[5].t == 29000,
          "3 sends at 0, 13 and 26 s, nothing after");
    check(said_is("Beacon over: 3 sends") && key_left_up() && cw_encoder_sends_done() == 3, "said so, the key up");

    /* The schedule was that beacon's only: the next one runs until stopped */
    reset();
    at(30000, EV_FREQ);
    cw_encoder_send_qrss("E", 3, true);
    check(wait_idle() && n_key == 6 && said_is("QRSS3 stopped: tuned away"),
          "the next beacon without a schedule: on until stopped (here by tuning away at 30 s)");

    /* Until 20:01, from 20:00:00, the pause 30 s: sends at 0 and 33 s; one at 66 s would be past the end */
    reset();
    wall_at(utc(2026, 10, 31, 20, 0, 0));
    s = (bcn_sched_t){BCN_NOW, BCN_UNTIL_TIME, 10, HM(20, 1)};
    params.cw_encoder_period = 30;
    cw_encoder_schedule(&s);
    cw_encoder_send_qrss("E", 3, true);
    check(wait_idle() && n_key == 4 && keylog[2].t == 33000 && said_is("Beacon over: 20:01") && key_left_up(),
          "until 20:01: sends at 20:00:00 and 20:00:33, none at 20:01:06");

    /* A send on the air at the end is finished: TT from 20:00:40 takes 27 s, past 20:01 */
    reset();
    wall_at(utc(2026, 10, 31, 20, 0, 40));
    params.cw_encoder_period = 10;
    cw_encoder_schedule(&s);
    cw_encoder_send_qrss("TT", 3, true);
    check(wait_idle() && n_key == 4 && keylog[3].t == 27000 && said_is("Beacon over: 20:01"),
          "the send on the air at 20:01 goes on to its end, at 20:01:07, and is the last");

    /* The pause runs a little long on the radio (1 ms on each of its 100 ms sleeps here): EEEE ends at 20:00:49.96,
     * the next would start at 20:00:59 by the clock's second but goes at 20:01:00.06. It is not sent */
    reset();
    wall_at(utc(2026, 10, 31, 20, 0, 49));
    usleep_extra_us = 1000;
    params.cw_encoder_period = 10;
    s = (bcn_sched_t){BCN_NOW, BCN_UNTIL_TIME, 10, HM(20, 1)};
    cw_encoder_schedule(&s);
    cw_encoder_send("EEEE", true);
    check(wait_idle() && n_key == 8 && said_is("Beacon over: 20:01") && !key_on,
          "until 20:01, a pause that ends at 20:01:00.06: no send starts after it");

    /* The clock set forward while the beacon waits (NTP at the WiFi's connect, a GPS fix, by hand) */
    reset();
    wall_at(utc(2026, 10, 31, 19, 59, 30));
    clock_set_to = utc(2026, 10, 31, 20, 45, 0);
    at(10000, EV_CLOCK);
    s = (bcn_sched_t){HM(20, 0), BCN_UNTIL_TIME, 10, HM(20, 30)};
    cw_encoder_schedule(&s);
    cw_encoder_send_qrss("E", 3, true);
    check(wait_idle() && n_key == 0 && said_is("Beacon over: 20:30") && key_left_up(),
          "20:00 to 20:30, the clock set from 19:59:40 to 20:45: over, nothing sent");

    reset();
    wall_at(utc(2026, 10, 31, 19, 59, 30));
    clock_set_to = utc(2026, 10, 31, 20, 10, 0);
    at(10000, EV_CLOCK);
    at(20000, EV_FREQ);
    cw_encoder_schedule(&s);
    cw_encoder_send_qrss("E", 3, true);
    check(wait_idle() && n_key >= 2 && keylog[0].t >= 10000 && keylog[0].t <= 10100,
          "20:00 to 20:30, the clock set from 19:59:40 to 20:10: it starts at once");

    /* At the keyer's speed too: 2 sends of a 60 ms dot, 10 s apart */
    reset();
    s = (bcn_sched_t){BCN_NOW, BCN_UNTIL_SENDS, 2, BCN_NOW};
    cw_encoder_schedule(&s);
    cw_encoder_send("E", true);
    check(wait_idle() && n_key == 4 && keylog[2].t >= 10000 && said_is("Beacon over: 2 sends") && !key_on,
          "a CW beacon of 2 sends: 2 dots, over");

    /* The front PTT key while a CW beacon waits for its start: stopped, never keyed */
    reset();
    wall_at(utc(2026, 10, 31, 19, 0, 0));
    at(5000, EV_HOLD);
    s = (bcn_sched_t){HM(20, 0), BCN_UNTIL_SENDS, 5, BCN_NOW};
    cw_encoder_schedule(&s);
    cw_encoder_send("E", true);
    while (!atomic_load(&held)) usleep(1000);
    pthread_create(&th, NULL, ptt_thread, NULL);
    usleep(20000);
    atomic_store(&hold_release, true);
    pthread_join(th, NULL);
    check(cw_encoder_state() == CW_ENCODER_IDLE && n_key == 0 && !key_on && said_is(""),
          "the front PTT key during the wait: stopped, the key never down");
}

/* The CW keyer's own path is as it was: a dot at the keyer's speed, the break-in delay held through the message */
static void test_cw(void) {
    puts("CW at the keyer's speed");
    reset();
    cw_encoder_send("E", false);
    check(wait_idle() && n_key == 2 && keylog[1].t - keylog[0].t == 60, "E at 20 WPM: a 60 ms dot");
    check(n_qsk >= 2 && qsk_set[0] == 7 * 60 + 150 && qsk_set[n_qsk - 1] == qsk,
          "the break-in delay held for a word space and 150 ms, then back");
    check(key_left_up() && limit_max == 0, "no TX time limit for CW");

    reset();
    cw_encoder_send("E", true);
    usleep(2000);
    cw_encoder_ptt_pressed();
    check(cw_encoder_state() == CW_ENCODER_IDLE && !key_on && said_is(""), "a CW beacon stops on the front PTT key");

    /* The radio refuses the key (outside the amateur bands, #121): the beacon stops at its first element, it went on
     * for hours with each key refused */
    reset();
    refuse = true;
    cw_encoder_send("TEST", true);
    check(wait_idle() && n_key == 0 && !key_on, "a CW beacon whose key the radio refuses: stopped, never keyed");
    reset();
    refuse = true;
    cw_encoder_send("EE", false);
    check(wait_idle() && n_key == 0 && !key_on, "a message refused: stopped, never keyed");
}

/* The time a dot of the key log took, the i-th element */
static uint32_t dot_ms(int i) {
    return keylog[2 * i + 1].t - keylog[2 * i].t;
}

/* The CW Trainer's calls at their own speed while KEY Speed, the paddle's, stays (#270): the send at its speed, within
 * 5 to 50 WPM, the next one at KEY Speed again */
static void test_cw_wpm(void) {
    puts("CW at a speed of its own");
    reset();
    cw_encoder_send_wpm("E", 40);
    check(wait_idle() && n_key == 2 && dot_ms(0) == 30, "E at 40 WPM, KEY Speed 20: a 30 ms dot");
    check(n_qsk >= 2 && qsk_set[0] == 7 * 30 + 150 && qsk_set[n_qsk - 1] == qsk,
          "the break-in delay held for its word space and 150 ms, then back");
    reset();
    cw_encoder_send("E", false);
    check(wait_idle() && n_key == 2 && dot_ms(0) == 60, "the next send at KEY Speed again: a 60 ms dot");
    reset();
    cw_encoder_send_wpm("E", 3);
    check(wait_idle() && n_key == 2 && dot_ms(0) == 240, "3 WPM keyed at 5: a 240 ms dot");
    reset();
    cw_encoder_send_wpm("E", 60);
    check(wait_idle() && n_key == 2 && dot_ms(0) == 24, "60 WPM keyed at 50: a 24 ms dot");
}

/* A TCI client's text (#179, tci_server.c): every send has its number, the keyer tells which one it is on and the last
 * keyed to its end, which a send stopped or refused is not. The speed steps of its text: 5 WPM up or down for the rest
 * of it, within 5 to 50, back to KEY Speed; the transmitter held for the word space at each new speed, none after the
 * last character */
static void test_cw_tci(void) {
    unsigned n1, n2, n3;

    puts("CW from a TCI client: the send's number, the speed steps");
    reset();
    n1 = cw_encoder_send("E", false);
    check(n1 && cw_encoder_sending() == n1, "a send's number, the keyer on it");
    check(wait_idle() && !cw_encoder_sending() && cw_encoder_done() == n1, "keyed to its end: idle, done says its number");
    reset();
    at(500, EV_HOLD);           /* the keyer held in the middle of the text while it is stopped */
    n2 = cw_encoder_send("TEST TEST TEST", false);
    while (!atomic_load(&held)) usleep(1000);
    pthread_t th;
    pthread_create(&th, NULL, stop_thread, NULL);
    usleep(20000);
    atomic_store(&hold_release, true);
    pthread_join(th, NULL);
    check(n2 > n1 && !cw_encoder_sending() && cw_encoder_done() == n1 && key_left_up(), "stopped: not done");
    reset();
    refuse = true;
    n3 = cw_encoder_send("EE", false);
    check(wait_idle() && n3 > n2 && cw_encoder_done() == n1, "its key refused: not done");
    check(cw_encoder_keyed() == n2, "{LOG}: the last accepted key was in the stopped send, none in the refused one");
    check(!cw_encoder_send("", false), "nothing to send: no number");

    reset();
    cw_encoder_send("E" "\x01" "E" "\x02\x02" "E" "\x03" "E", false);
    check(wait_idle() && n_key == 8 && dot_ms(0) == 60 && dot_ms(1) == 48 && dot_ms(2) >= 79 && dot_ms(2) <= 80 &&
          dot_ms(3) == 60, "E at 20 WPM, a step up 25, two down 15, back 20: dots of 60, 48, 80, 60 ms");
    check(n_qsk == 7 && qsk_set[1] == 7 * 48 + 150 && qsk_set[3] == 559 + 150 && qsk_set[4] == 7 * 60 + 150 &&
          qsk_set[6] == qsk, "the transmitter held for the word space at each speed, then the break-in delay back");
    reset();
    cw_encoder_send("\x01\x01\x01\x01\x01\x01\x01\x01" "E" "\x02\x02\x02\x02\x02\x02\x02\x02\x02\x02\x02\x02" "E",
                    false);
    check(wait_idle() && n_key == 4 && dot_ms(0) == 24 && dot_ms(1) == 240, "steps keep to 5 to 50 WPM: 24 ms, 240 ms");
    reset();
    cw_encoder_send("E" "\x03", false);
    check(wait_idle() && n_key == 2 && n_qsk == 3 && qsk_set[1] == qsk, "a step after the last character holds nothing");
}

int main(void) {
    main_thread = pthread_self();
    test_plan();
    test_bands();
    test_key_limit();
    test_qrss_send();
    test_qrss6();
    test_opera();
    test_qrss_stops();
    test_cw();
    test_cw_wpm();
    test_cw_tci();
    test_sched_rules();
    test_sched_keyer();
    printf("%d of %d cases ok\n", good, cases);
    return good == cases ? 0 : 1;
}
