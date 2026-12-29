/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the CW key's TX time limit with QRSS6 (#71); see the Makefile.
 *
 *  The limit is the radio's own: the CW key of src/radio.c and what the radio thread does for it (radio_key_part.c).
 *  The keyer is the real src/cw_encoder.c. Both run on one clock and one thread, so that every run is the same: the
 *  keyer's thread runs in the place where it would be started, its sleeps move the clock on, and the radio thread gets
 *  its turn every TURN_MS of it. A stuck keyer is one whose sleep comes back a minute late.
 *
 *  The key's line into the base is what counts: how long it was down, not what the keyer asked.
 *
 *  A tree without QRSS6 builds it too: what QRSS6 brought is weak here. The dash is then keyed as that tree keys
 *  everything, and its limit of 10 s lets go of it.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "cfg/cfg_api.h"
#include "cw_encoder.h"
#include "msg_box.h"
#include "cw_field.h"
#include "params/params.h"
#include "radio.h"
#include "radio_key_part.h"
#include "util.h"

/* A send in QRSS, by the dot in seconds, and a key-down with a limit of its own; QRSS3 alone, as it was before; and a
 * send in Opera, by its speed */
bool cw_encoder_send_qrss(const char *text, int dot_s, bool beacon) __attribute__((weak));
bool radio_set_morse_key_for(uint32_t ms) __attribute__((weak));
bool cw_encoder_send_qrss3(const char *text, bool beacon) __attribute__((weak));
bool cw_encoder_send_opera(const char *call, int op, bool beacon) __attribute__((weak));

/* From what QRSS is, not from the sources: a dash is three dots */
#define LIMIT_MS    10000   /* every key-down of QRSS but the one below */
#define DOT6_MS     6000
#define DASH6_MS    18000
#define DASH6_MAX   19000   /* a QRSS6 dash that does not end: a second more than its time */
#define TURN_MS     5
#define STUCK_MS    60000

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

/* ---- One clock, one thread ------------------------------------------------------------------------------------- */

static uint64_t clock_ns = 1000ULL * 1000000000ULL;
static uint64_t stuck_ns;   /* the keyer's next sleep after this comes back STUCK_MS late, once; 0: none */

uint64_t get_time(void) {
    return clock_ns / 1000000ULL;
}

static void pass_ns(uint64_t ns) {
    while (ns) {
        uint64_t step = ns < TURN_MS * 1000000ULL ? ns : TURN_MS * 1000000ULL;

        clock_ns += step;
        ns -= step;
        radio_thread_turn();
    }
}

static void pass(uint32_t ms) {
    pass_ns(ms * 1000000ULL);
}

static void sleeps(uint64_t ns) {
    pass_ns(ns);
    if (stuck_ns && clock_ns >= stuck_ns) {
        stuck_ns = 0;
        pass(STUCK_MS);
    }
}

int __wrap_nanosleep(const struct timespec *req, struct timespec *rem) {
    (void)rem;
    sleeps(req->tv_sec * 1000000000ULL + req->tv_nsec);
    return 0;
}

int __wrap_usleep(useconds_t us) {
    sleeps(us * 1000ULL);
    return 0;
}

int __wrap_clock_gettime(clockid_t c, struct timespec *ts) {
    (void)c;
    ts->tv_sec  = clock_ns / 1000000000ULL;
    ts->tv_nsec = clock_ns % 1000000000ULL;
    return 0;
}

time_t __wrap_time(time_t *t) {
    time_t now = 1793476800 + (time_t)(clock_ns / 1000000000ULL);

    if (t) *t = now;
    return now;
}

int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*fn)(void *), void *arg) {
    (void)attr;
    *t = pthread_self();
    fn(arg);
    return 0;
}

int __wrap_pthread_join(pthread_t t, void **ret) {
    (void)t;
    (void)ret;
    return 0;
}

/* ---- The key's line into the base ------------------------------------------------------------------------------ */

static struct {
    uint64_t down, up;  /* ms, up 0 while it is down */
} keyed[128];
static int  n_keyed;
static bool line;

void key_pin(bool on) {
    if (on && !line && n_keyed < 128) {
        keyed[n_keyed].down = get_time();
        keyed[n_keyed++].up = 0;
    } else if (!on && line) {
        keyed[n_keyed - 1].up = get_time();
    }
    line = on;
}

/* How long the i-th key-down lasted, ms; -1: none, or still down */
static int down_ms(int i) {
    return i < n_keyed && keyed[i].up ? (int)(keyed[i].up - keyed[i].down) : -1;
}

static bool as_wanted(bool ok, int i, int ms) {
    if (!ok && down_ms(i) < 0) {
        printf("        the key %s, want it down for %.1f s\n", i < n_keyed ? "still down" : "never down", ms / 1000.0);
    } else if (!ok) {
        printf("        the key down for %.1f s, want %.1f s\n", down_ms(i) / 1000.0, ms / 1000.0);
    }
    return ok;
}

/* Let go by the radio at the limit: past it, at the radio thread's next turn */
static bool let_go_at(int i, int ms) {
    return as_wanted(down_ms(i) > ms && down_ms(i) <= ms + 2 * TURN_MS && !line, i, ms);
}

static bool lasted(int i, int ms) {
    return as_wanted(down_ms(i) == ms, i, ms);
}

/* The radio in TX while the key is down */
radio_state_t radio_get_state(void) {
    return line ? RADIO_TX : RADIO_RX;
}

void radio_set_qsk_time(uint16_t ms) {
    (void)ms;
}

/* ---- The settings and the screen ------------------------------------------------------------------------------- */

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

int32_t param_i_get(const ParamInt *p) {
    return p == cfg_key_speed ? 20 : p == cfg_qsk_time ? 100 : 0;
}

float param_f_get(const ParamFloat *p) {
    return p == cfg_key_ratio ? 3.0f : 0.0f;
}

Observer *subject_subscribe(Subject *subj, observer_cb fn, void *user_data) {
    (void)fn;
    (void)user_data;
    return (Observer *)subj;
}

params_t params = {.cw_encoder_period = 10, .callsign = {"ON6URE"}};

const char *cw_field_dx_call(void) {
    return "";
}

static char said[128];

void msg_schedule_text_fmt(const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(said, sizeof(said), fmt, ap);
    va_end(ap);
}

static bool said_is(const char *want) {
    if (strcmp(said, want)) printf("        said \"%s\", want \"%s\"\n", said, want);
    return !strcmp(said, want);
}

/* ---- The limit alone ------------------------------------------------------------------------------------------- */

static unsigned cuts;

/* The key up and forgotten, under the limit QRSS sets for as long as it is on */
static void fresh(void) {
    key_refused = false;
    radio_set_morse_key(false);
    radio_set_morse_key_limit(LIMIT_MS);
    pass(1000);
    n_keyed  = 0;
    said[0]  = 0;
    stuck_ns = 0;
    cuts     = radio_morse_key_cuts();
}

/* A QRSS6 dash as cw_encoder.c keys it; without QRSS6, as any other element */
static bool dash6_down(void) {
    return radio_set_morse_key_for ? radio_set_morse_key_for(DASH6_MAX) : radio_set_morse_key(true);
}

static void test_limit(void) {
    puts("The CW key's TX time limit while QRSS is on (src/radio.c)");

    fresh();
    dash6_down();
    pass(DASH6_MS);
    radio_set_morse_key(false);
    check(lasted(0, DASH6_MS) && radio_morse_key_cuts() == cuts, "a QRSS6 dash: the key down for all of its 18 s");

    fresh();
    dash6_down();
    pass(STUCK_MS);
    check(let_go_at(0, DASH6_MAX) && radio_morse_key_cuts() == cuts + 1,
          "a QRSS6 dash that does not end: let go at 19 s");

    fresh();
    radio_set_morse_key(true);
    pass(STUCK_MS);
    check(let_go_at(0, LIMIT_MS) && radio_morse_key_cuts() == cuts + 1,
          "an ordinary key-down that does not end: let go at 10 s");

    fresh();
    dash6_down();
    pass(DASH6_MS);
    radio_set_morse_key(false);
    pass(DOT6_MS);
    radio_set_morse_key(true);
    pass(STUCK_MS);
    check(let_go_at(1, LIMIT_MS), "an ordinary key-down after a QRSS6 dash: let go at 10 s again");

    /* The dash ended by someone else: tuned away on the GUI thread, 5 s into it */
    fresh();
    dash6_down();
    pass(5000);
    radio_set_morse_key(false);
    radio_set_morse_key(true);
    pass(STUCK_MS);
    check(lasted(0, 5000) && let_go_at(1, LIMIT_MS),
          "a QRSS6 dash let go after 5 s, the key down again at once: let go at 10 s");

    fresh();
    dash6_down();
    pass(STUCK_MS);
    radio_set_morse_key(true);
    pass(STUCK_MS);
    check(let_go_at(1, LIMIT_MS), "an ordinary key-down after a QRSS6 dash the radio let go of: let go at 10 s");

    fresh();
    dash6_down();
    pass(5000);
    radio_set_morse_key(true);
    pass(STUCK_MS);
    check(n_keyed == 1 && let_go_at(0, 5000 + LIMIT_MS),
          "an ordinary key-down 5 s into a QRSS6 dash, the key never up: 10 s from there, not the dash's");

    fresh();
    key_refused = true;
    check(!dash6_down() && n_keyed == 0, "a QRSS6 dash where the radio may not transmit: refused, the key stays up");
    key_refused = false;
    radio_set_morse_key(true);
    pass(STUCK_MS);
    check(let_go_at(0, LIMIT_MS), "an ordinary key-down after the refused one: let go at 10 s");
}

/* ---- The keyer under it ----------------------------------------------------------------------------------------- */

static bool send_qrss(const char *text, int dot_s) {
    if (cw_encoder_send_qrss) {
        return cw_encoder_send_qrss(text, dot_s, false);
    }
    return dot_s == 3 && cw_encoder_send_qrss3(text, false);
}

/* The keyer stuck from ms into the send on */
static void stuck_at(uint32_t ms) {
    stuck_ns = clock_ns + ms * 1000000ULL;
}

static void test_keyer(void) {
    puts("QRSS sent by src/cw_encoder.c under it");

    fresh();
    check(send_qrss("T", 6) && n_keyed == 1 && lasted(0, DASH6_MS) && !line && said_is(""),
          "T in QRSS6: a dash of 18 s, whole");

    fresh();
    check(send_qrss("NE", 6) && n_keyed == 3 && lasted(0, DASH6_MS) && lasted(1, DOT6_MS) && lasted(2, DOT6_MS) &&
          keyed[1].down - keyed[0].up == DOT6_MS && keyed[2].down - keyed[1].up == DASH6_MS && said_is(""),
          "NE in QRSS6: 18 s, a gap of 6 s, 6 s, a gap of 18 s, 6 s");

    fresh();
    stuck_at(3000);
    check(send_qrss("TT", 6) && n_keyed == 1 && let_go_at(0, DASH6_MAX) && said_is("QRSS6 stopped: key held 19 s"),
          "the keyer stuck in a QRSS6 dash: let go at 19 s, said so, no element after");

    fresh();
    stuck_at(3000);
    check(send_qrss("EE", 6) && n_keyed == 1 && let_go_at(0, LIMIT_MS) && said_is("QRSS6 stopped: key held 10 s"),
          "the keyer stuck in a QRSS6 dot: let go at 10 s, said so, no element after");

    fresh();
    stuck_at(DASH6_MS + DOT6_MS + 1000);
    check(send_qrss("NT", 6) && n_keyed == 2 && lasted(0, DASH6_MS) && let_go_at(1, LIMIT_MS) &&
          said_is("QRSS6 stopped: key held 10 s"), "the keyer stuck in the dot after a QRSS6 dash: let go at 10 s");

    fresh();
    stuck_at(3000);
    check(send_qrss("TT", 3) && n_keyed == 1 && let_go_at(0, LIMIT_MS) && said_is("QRSS3 stopped: key held 10 s"),
          "the keyer stuck in a QRSS3 dash: let go at 10 s, as before QRSS6");
}

static void test_opera(void) {
    int longest = 0;

    puts("Opera sent by src/cw_encoder.c under it");

    fresh();
    cw_encoder_send_opera("ON6URE", 8, false);
    for (int i = 0; i < n_keyed; i++) {
        if (down_ms(i) > longest) longest = down_ms(i);
    }
    check(n_keyed > 80 && longest == 4096 && !line && radio_morse_key_cuts() == cuts && said_is(""),
          "ON6URE in OP8, the slowest: whole, the key never down over 4.1 s");

    fresh();
    stuck_at(1000);
    check(cw_encoder_send_opera("ON6URE", 8, false) && n_keyed == 1 && let_go_at(0, LIMIT_MS) &&
          said_is("Opera stopped: key held 10 s"), "the keyer stuck in an element of Opera: let go at 10 s, said so");
}

int main(void) {
    test_limit();
    test_keyer();
    if (cw_encoder_send_opera) {
        test_opera();
    }
    printf("%d of %d cases ok\n", good, cases);
    return good == cases ? 0 : 1;
}
