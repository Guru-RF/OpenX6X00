/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 *  QRSS, Opera (#71): Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "cw_encoder.h"

#include "board.h"
#include "cw_beacon.h"
#include "cw_decoder.h"
#include "params/params.h"
#include "cfg/cfg_api.h"
#include "radio.h"
#include "panel.h"
#include "msg_box.h"
#include "opera.h"
#include "util.h"

#include "lvgl/lvgl.h"
#include <ctype.h>
#include <unistd.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>

/* QRSS: the radio thread lets go of a key down over 10 s, QRSS3's dash and a second (its TX time limit,
 * radio_set_morse_key_limit). QRSS6's dash is the only element longer than that: it goes down with a limit of its own,
 * the dash and a second (radio_set_morse_key_for), and the 10 s are back as it ends. TX QRSS_OTHER_MS past the
 * break-in delay after our key went up is someone else's */
#define QRSS_KEY_LIMIT_MS   (QRSS_DASH_MS(3) + 1000)
#define QRSS6_DASH_LIMIT_MS (QRSS_DASH_MS(6) + 1000)
#define QRSS_OTHER_MS       1500
#define QRSS_STEP_NS        50000000L   /* how often a QRSS element looks whether to stop */
#define OPERA_HOLD_NS       512000000L  /* OP1's and OP2's gaps up to this keep the transmitter keyed (hold_gaps) */

/* Why QRSS is to stop: the first reason counts */
typedef enum {
    WHY_NONE = 0, WHY_ASKED, WHY_FREQ, WHY_MODE, WHY_VFO, WHY_PTT, WHY_OTHER_TX, WHY_LIMIT, WHY_DASH6_LIMIT
} why_t;

static cw_encoder_state_t   state = CW_ENCODER_IDLE;
static pthread_t            thread;
static bool                 thread_started;

/* The sends' numbers (cw_encoder_sending): the last one given, the one the keyer is on (0 idle), the last one keyed
 * to its end, and the thread's own */
static atomic_uint          sends, sending_n, done_n;
static unsigned             thread_n;

static char                 *current_msg = NULL;
static char                 *current_char = NULL;

static int                  qrss;       /* the text goes in QRSS with a dot of so many seconds, 0 not: set before the
                                         * thread starts, read by it, as the next one */
static int                  opera;      /* the text, a callsign, goes in Opera at this speed (opera.h), 0 not */
static int                  send_wpm;   /* the send's own speed (cw_encoder_send_wpm), 0: the KEY Speed */
static cw_el_t              *plan;      /* the elements of QRSS or Opera, NULL at the keyer's speed */
static int                  plan_n;
static atomic_bool          slow_on;    /* a QRSS or Opera send or beacon, from its start until its thread let go */
static atomic_int           why;
static volatile int         send_left;  /* seconds of the QRSS or Opera send on the air */

/* A beacon's schedule: the next one's (cw_encoder_schedule), the running one's */
static bcn_sched_t          next_sched = {BCN_NOW, BCN_UNTIL_STOP, 1, BCN_NOW};
static bcn_sched_t          sched;
static volatile time_t      start_at;   /* when its first send starts */
static volatile int         sends_done;

/* The code of the character at str and its bytes, 0 when the table has none (morse_find: "\xc3\xa5", å, as Å) */
static uint8_t get_morse(char *str, char **morse) {
    const cw_characters_t *character = morse_find(str);

    if (!character)
        return 0;
    *morse = character->morse;
    return strlen(character->character);
}

static volatile bool stop_req;
static volatile bool need_train;

void cw_encoder_require_train(bool on) {
    need_train = on;
}

/* Closes the key, with a TX time limit of its own when own_ms gives one (QRSS6's dash); with the train requirement and
 * no train, or where the radio may not transmit (the radio said why, #121), stops instead: a beacon went on for hours
 * with each key refused */
static bool key_down(uint32_t own_ms) {
    if ((need_train && !param_i_get(cfg_key_train)) ||
        !(own_ms ? radio_set_morse_key_for(own_ms) : radio_set_morse_key(true))) {
        stop_req = true;
        return false;
    }
    return true;
}

static volatile int  pause_left;

/* Sleeps nsec, in short steps so a stop is quick. False when stopped. */
static bool wait_nsec(long nsec) {
    struct timespec t = {0, 0};
    while (nsec > 0 && !stop_req) {
        t.tv_nsec = nsec > 50000000L ? 50000000L : nsec;
        nanosleep(&t, NULL);
        nsec -= t.tv_nsec;
    }
    return !stop_req;
}

static void hold_tx(long world_space_nsec, bool on);

/* last: the final character of the text. Its last element puts the break-in delay set back
 * while the key is down, so the receiver returns after that delay and not the held one */
static void send_morse(char *str, long dit_nsec, long dah_nsec, bool last) {
    while (*str && !stop_req) {
        switch (*str) {
            case '.':
                if (!key_down(0)) return;
                if (last && !str[1]) hold_tx(0, false);
                wait_nsec(dit_nsec);
                radio_set_morse_key(false);
                break;

            case '-':
                if (!key_down(0)) return;
                if (last && !str[1]) hold_tx(0, false);
                wait_nsec(dah_nsec);
                radio_set_morse_key(false);
                break;

            default:
                break;
        }
        str++;
        wait_nsec(dit_nsec);
    }
    wait_nsec(dah_nsec - dit_nsec);
}

/* A message holds the transmitter through its gaps: the break-in delay set (100-130 ms for
 * the key) dropped the relay between letters and words, which clicked on and off. Longer
 * than a word space, 1 s at most; the setting is back from the last element on (send_morse). */
static void hold_tx(long world_space_nsec, bool on) {
    long ms = world_space_nsec / 1000000L + 150;
    radio_set_qsk_time(on ? (ms > 1000 ? 1000 : (uint16_t)ms) : (uint16_t)param_i_get(cfg_qsk_time));
}

/* TX held through a send's gaps, or no longer: at the keyer's speed for a word space; in OP1 and OP2 for a gap of
 * 512 ms, or the relay would click at each of their 90 gaps. In QRSS and the slower Opera the break-in delay stays as
 * set: the radio receives in every gap */
static void hold_gaps(long world_space_nsec, bool on) {
    if (!plan) {
        hold_tx(world_space_nsec, on);
    } else if (opera == 1 || opera == 2) {
        hold_tx(OPERA_HOLD_NS, on);
    }
}

/* ---- QRSS, and Opera the same way ----------------------------------------------------------------------------- */

/* The elements of text in the one or the other (qrss_plan, opera_plan) */
static int make_plan(const char *text, cw_el_t *out, int max) {
    return opera ? opera_plan(text, opera, out, max) : qrss_plan(text, qrss, out, max);
}

static void stop_for(int w) {
    int none = WHY_NONE;

    if (atomic_load(&slow_on)) {
        atomic_compare_exchange_strong(&why, &none, w);
        stop_req = true;
    }
}

/* The radio moved (the knob, a band key, CAT, TCI, the Panel, XIT): the carrier would go out beside the QRSS
 * frequency, where no grabber looks, or outside the band. radio.c's observer came first, so the base has the new
 * frequency or mode already: the key goes up here and now, not at the keyer's next look, up to 50 ms on. Nothing but
 * QRSS or Opera keys while it is on. GUI thread (settings are set there) */
static void changed_cb(Subject *subj, void *user_data) {
    (void)subj;
    if (atomic_load(&slow_on)) {
        stop_for((int)(intptr_t)user_data);
        radio_set_morse_key(false);
    }
}

/* Once, at the first QRSS or Opera: before it, the move onto QRSS's frequency is not taken for one (slow_on is still
 * off) */
static void watch_init(void) {
    static bool done;

    if (done) {
        return;
    }
    done = true;
    subject_subscribe((Subject *)cfg_band_vfoa_freq, changed_cb, (void *)WHY_FREQ);
    subject_subscribe((Subject *)cfg_band_vfob_freq, changed_cb, (void *)WHY_FREQ);
    subject_subscribe((Subject *)cfg_band_tx_shift, changed_cb, (void *)WHY_FREQ);
    subject_subscribe((Subject *)cfg_xit, changed_cb, (void *)WHY_FREQ);
    subject_subscribe((Subject *)cfg_band_vfoa_mode, changed_cb, (void *)WHY_MODE);
    subject_subscribe((Subject *)cfg_band_vfob_mode, changed_cb, (void *)WHY_MODE);
    subject_subscribe((Subject *)cfg_band_current_vfo, changed_cb, (void *)WHY_VFO);
    subject_subscribe((Subject *)cfg_band_split, changed_cb, (void *)WHY_VFO);
}

static void ts_add(struct timespec *t, uint32_t ms) {
    t->tv_sec += ms / 1000;
    t->tv_nsec += (long)(ms % 1000) * 1000000L;
    if (t->tv_nsec >= 1000000000L) {
        t->tv_sec++;
        t->tv_nsec -= 1000000000L;
    }
}

static long long ts_left_ns(const struct timespec *t, const struct timespec *now) {
    return (long long)(t->tv_sec - now->tv_sec) * 1000000000LL + (t->tv_nsec - now->tv_nsec);
}

static struct timespec send_end;
static unsigned        cuts;        /* radio_morse_key_cuts() as the send started */
static int             cut_why;     /* the TX time limit of the element keyed last: WHY_LIMIT, WHY_DASH6_LIMIT */

/* Until the deadline t, in steps of QRSS_STEP_NS: false when QRSS is to stop. The key held past the TX time limit (the
 * radio thread let go of it), or between elements (up_ms: when our key went up, 0 while it is down) the radio in TX
 * longer than the break-in delay holds it: the mic's PTT, CAT, TCI, the Panel (OP1's and OP2's gaps end before that
 * shows). The front PTT key stops it before it keys (cw_encoder_ptt_pressed) */
static bool qrss_wait(const struct timespec *t, uint64_t up_ms) {
    for (;;) {
        struct timespec now;

        clock_gettime(CLOCK_MONOTONIC, &now);
        send_left = (int)((ts_left_ns(&send_end, &now) + 999999999LL) / 1000000000LL);
        if (radio_morse_key_cuts() != cuts) {
            stop_for(cut_why);
        } else if (up_ms && radio_get_state() != RADIO_RX &&
                   get_time() - up_ms > (uint64_t)param_i_get(cfg_qsk_time) + QRSS_OTHER_MS) {
            stop_for(WHY_OTHER_TX);
        }
        if (stop_req) {
            return false;
        }

        long long ns = ts_left_ns(t, &now);

        if (ns <= 0) {
            return true;
        }

        struct timespec s = {0, ns > QRSS_STEP_NS ? QRSS_STEP_NS : (long)ns};

        nanosleep(&s, NULL);
    }
}

/* The text once in QRSS or Opera, every element on a deadline from the first one. The break-in delay: hold_gaps */
static void qrss_send(void) {
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    send_end = t;
    ts_add(&send_end, cw_plan_ms(plan, plan_n));
    cuts = radio_morse_key_cuts();
    for (int i = 0; i < plan_n && !stop_req; i++) {
        bool dash6 = qrss == 6 && plan[i].on_ms == QRSS_DASH_MS(6);     /* and nothing else past the 10 s */

        cut_why = dash6 ? WHY_DASH6_LIMIT : WHY_LIMIT;
        if (!key_down(dash6 ? QRSS6_DASH_LIMIT_MS : 0)) {
            break;
        }
        if (i == plan_n - 1) {
            hold_gaps(0, false);    /* as send_morse: receiving again soon after the last element */
        }
        ts_add(&t, plan[i].on_ms);

        bool on = qrss_wait(&t, 0);

        radio_set_morse_key(false);
        if (!on) {
            break;
        }

        uint64_t up = get_time();

        ts_add(&t, plan[i].off_ms);
        if (!qrss_wait(&t, up)) {
            break;
        }
    }
    radio_set_morse_key(false);
    send_left = 0;
}

/* Short: the message box shows about 30 characters */
static void qrss_said(void) {
    static const char *const whys[] = {
        [WHY_FREQ] = "tuned away", [WHY_MODE] = "mode changed", [WHY_VFO] = "VFO changed", [WHY_PTT] = "PTT",
        [WHY_OTHER_TX] = "other TX", [WHY_LIMIT] = "key held 10 s", [WHY_DASH6_LIMIT] = "key held 19 s",
    };
    int w = atomic_load(&why);

    if (w > WHY_ASKED && w <= WHY_DASH6_LIMIT) {
        msg_schedule_text_fmt("%s stopped: %s", opera ? "Opera" : qrss_name(qrss), whys[w]);
    }
}

/* ---- The thread ----------------------------------------------------------------------------------------------- */

/* A beacon over by its schedule: the screen says so */
static void over_said(void) {
    if (sched.until == BCN_UNTIL_SENDS) {
        msg_schedule_text_fmt("Beacon over: %i send%s", sched.sends, sched.sends == 1 ? "" : "s");
    } else {
        msg_schedule_text_fmt("Beacon over: %02i:%02i", sched.end_min / 60, sched.end_min % 60);
    }
}

/* The element times at wpm: a dit, a dah (KEY Ratio), a word space */
static void timing(int wpm, long *dit_nsec, long *dah_nsec, long *world_space_nsec) {
    *dit_nsec         = 20000000L / wpm * 60;
    *dah_nsec         = *dit_nsec * param_f_get(cfg_key_ratio);
    *world_space_nsec = *dit_nsec * 7;
}

static bool speed_step(char c) {
    return c == CW_ENCODER_FASTER || c == CW_ENCODER_SLOWER || c == CW_ENCODER_SPEED;
}

/* A character to key from p on: not only spaces and speed steps */
static bool more_signs(const char *p) {
    for (; *p; p++) {
        if (*p != ' ' && !speed_step(*p)) {
            return true;
        }
    }
    return false;
}

/* Keys the text (again after a pause, as a beacon) until done or stopped.
 * Stopping is by flag: the key is always released by this thread. */
static void * endecode_thread(void *arg) {
    (void)arg;
    int    base_wpm       = send_wpm > 0 ? send_wpm : param_i_get(cfg_key_speed);
    int    wpm            = base_wpm;
    long   dit_nsec, dah_nsec, world_space_nsec;
    time_t end            = 0;
    bool   over           = false;

    timing(wpm, &dit_nsec, &dah_nsec, &world_space_nsec);

    /* A beacon waits for its start time receiving (BEACON_WAIT, start()); its end comes from the start. A clock set
     * forward past the start starts it at once, past the end too: over, nothing sent */
    if (state != CW_ENCODER_SEND) {
        end = bcn_end_at(&sched, start_at);
        while (!stop_req && time(NULL) < start_at) {
            usleep(100000);
        }
        over = !stop_req && !bcn_may_start(&sched, end, time(NULL));
        if (!over) {
            state = CW_ENCODER_BEACON;
        }
    }
    if (!over) {
        hold_gaps(world_space_nsec, true);
    }

    while (!stop_req && !over) {
        char    *morse;
        uint8_t len;

        if (plan) {
            qrss_send();
            current_char = current_msg + strlen(current_msg);
        } else if (*current_char == ' ') {
            current_char++;
            wait_nsec(world_space_nsec - dah_nsec);
        } else if (speed_step(*current_char)) {
            /* A TCI text's speed step: the next character at the new speed, the transmitter held through its word
             * space; none after the last character, whose last element put the break-in delay back */
            if (*current_char == CW_ENCODER_SPEED) {
                wpm = base_wpm;
            } else if (*current_char == CW_ENCODER_FASTER) {
                wpm = wpm + CW_ENCODER_STEP_WPM > BOARD_KEY_SPEED_MAX ? BOARD_KEY_SPEED_MAX : wpm + CW_ENCODER_STEP_WPM;
            } else {
                wpm = wpm - CW_ENCODER_STEP_WPM < BOARD_KEY_SPEED_MIN ? BOARD_KEY_SPEED_MIN : wpm - CW_ENCODER_STEP_WPM;
            }
            timing(wpm, &dit_nsec, &dah_nsec, &world_space_nsec);
            current_char++;
            if (more_signs(current_char)) {
                hold_tx(world_space_nsec, true);
            }
        } else {
            len = get_morse(current_char, &morse);
            if (len) {
                send_morse(morse, dit_nsec, dah_nsec, !more_signs(current_char + len));
                current_char += len;
            } else {
                current_char++;
                wait_nsec(world_space_nsec - dah_nsec);
            }
        }
        if (*current_char == 0) {
            if (state == CW_ENCODER_SEND) {
                break;
            }
            if (!stop_req && !bcn_after_send(&sched, end, ++sends_done, time(NULL), params.cw_encoder_period)) {
                over = true;
                break;
            }
            state = CW_ENCODER_BEACON_IDLE;
            hold_gaps(world_space_nsec, false);     /* receive between beacons */
            for (int t = params.cw_encoder_period * 10; t > 0 && !stop_req; t--) {
                pause_left = (t + 9) / 10;
                usleep(100000);
            }
            if (!stop_req && !bcn_may_start(&sched, end, time(NULL))) {   /* the pause ran past the end */
                over = true;
                break;
            }
            wpm = base_wpm;     /* each send from the speed it started at */
            timing(wpm, &dit_nsec, &dah_nsec, &world_space_nsec);
            hold_gaps(world_space_nsec, true);
            state        = CW_ENCODER_BEACON;
            current_char = current_msg;
        }
    }
    radio_set_morse_key(false);
    hold_tx(world_space_nsec, false);
    if (plan) {
        radio_set_morse_key_limit(0);
        qrss_said();
        atomic_store(&slow_on, false);
    }
    if (over) {
        over_said();
    }
    /* All of a send keyed, before it is seen idle: whoever sees the keyer idle can tell whether it went */
    if (state == CW_ENCODER_SEND && !stop_req) {
        atomic_store(&done_n, thread_n);
    }
    state = CW_ENCODER_IDLE;
    atomic_store(&sending_n, 0);
    return NULL;
}

void cw_encoder_stop() {
    if (thread_started) {
        stop_req = true;
        pthread_join(thread, NULL);
        thread_started = false;
        radio_set_morse_key(false);
        state = CW_ENCODER_IDLE;
        atomic_store(&sending_n, 0);
    }
}

void cw_encoder_ptt_pressed(void) {
    if (atomic_load(&slow_on)) {
        stop_for(WHY_PTT);
        cw_encoder_stop();
    } else if (state == CW_ENCODER_BEACON || state == CW_ENCODER_BEACON_IDLE || state == CW_ENCODER_BEACON_WAIT) {
        cw_encoder_stop();
    }
}

/* {CALL}: my callsign; {HIS}: the other station's, the last call the decoder confirmed
 * (the one Log QSO offers), nothing when there is none */
const char *cw_encoder_expand(const char *text) {
    static char buf[512];
    const char *call = params.callsign.x;
    size_t      n    = 0;

    for (; *text && n < sizeof(buf) - 1; text++) {
        if (call[0] && !strncasecmp(text, "{CALL}", 6)) {
            for (const char *c = call; *c && n < sizeof(buf) - 1; c++) {
                buf[n++] = toupper((unsigned char)*c);
            }
            text += 5;
        } else if (!strncasecmp(text, "{HIS}", 5)) {
            for (const char *c = panel_last_call(); *c && n < sizeof(buf) - 1; c++) {
                buf[n++] = toupper((unsigned char)*c);
            }
            text += 4;
        } else {
            buf[n++] = *text;
        }
    }
    buf[n] = 0;
    return buf;
}

/* The send's number (cw_encoder_sending), 0 not started. dot_s: in QRSS; op: in Opera; both 0: at the keyer's speed or
 * at wpm */
static unsigned start(const char *text, bool beacon, int dot_s, int op, int wpm) {
    cw_encoder_stop();
    sched      = next_sched;    /* for this one only, started or not */
    next_sched = (bcn_sched_t){BCN_NOW, BCN_UNTIL_STOP, 1, BCN_NOW};

    if (!text || !*text) {
        return 0;
    }
    if (current_msg) {
        free(current_msg);
    }
    free(plan);
    plan     = NULL;
    plan_n   = 0;
    qrss     = dot_s;
    opera    = op;
    send_wpm = wpm > BOARD_KEY_SPEED_MAX ? BOARD_KEY_SPEED_MAX : wpm;
    if (send_wpm > 0 && send_wpm < BOARD_KEY_SPEED_MIN) {
        send_wpm = BOARD_KEY_SPEED_MIN;
    }
    stop_req = false;   /* before slow_on: a stop asked from now on is kept */
    if (dot_s || op) {
        int n = make_plan(text, NULL, 0);

        if (n == 0 || !(plan = malloc(n * sizeof(*plan)))) {
            current_msg = current_char = NULL;
            return 0;
        }
        plan_n = make_plan(text, plan, n);
        watch_init();
        atomic_store(&why, WHY_NONE);
        radio_set_morse_key_limit(QRSS_KEY_LIMIT_MS);
        atomic_store(&slow_on, true);
    }

    current_msg = strdup(text);
    current_char = current_msg;
    sends_done = 0;
    start_at = beacon ? bcn_start_at(&sched, time(NULL)) : time(NULL);
    state = !beacon ? CW_ENCODER_SEND : start_at > time(NULL) ? CW_ENCODER_BEACON_WAIT : CW_ENCODER_BEACON;

    pthread_attr_t attr;
    struct sched_param param;
    pthread_attr_init(&attr);
    pthread_attr_getschedparam(&attr, &param);
    param.sched_priority += 5;
    pthread_attr_setschedparam(&attr, &param);

    /* The number before the thread runs: a short send may be over before pthread_create returns */
    thread_n = atomic_fetch_add(&sends, 1) + 1;
    if (!thread_n) {
        thread_n = atomic_fetch_add(&sends, 1) + 1;     /* 0 is none */
    }
    atomic_store(&sending_n, thread_n);
    thread_started = pthread_create(&thread, &attr, endecode_thread, NULL) == 0;
    if (!thread_started) {
        state = CW_ENCODER_IDLE;
        atomic_store(&sending_n, 0);
        if (plan) {
            radio_set_morse_key_limit(0);
            atomic_store(&slow_on, false);
        }
    }
    return thread_started ? thread_n : 0;
}

unsigned cw_encoder_send(const char *text, bool beacon) {
    return start(text, beacon, 0, 0, 0);
}

unsigned cw_encoder_send_wpm(const char *text, int wpm) {
    return start(text, false, 0, 0, wpm);
}

bool cw_encoder_send_qrss(const char *text, int dot_s, bool beacon) {
    return qrss_name(dot_s) && start(text, beacon, dot_s, 0, 0) != 0;
}

bool cw_encoder_send_opera(const char *call, int op, bool beacon) {
    return opera_plan(call, op, NULL, 0) > 0 && start(call, beacon, 0, op, 0) != 0;
}

unsigned cw_encoder_sending(void) {
    return atomic_load(&sending_n);
}

unsigned cw_encoder_done(void) {
    return atomic_load(&done_n);
}

bool cw_encoder_slow(void) {
    return atomic_load(&slow_on);
}

void cw_encoder_schedule(const bcn_sched_t *s) {
    next_sched = *s;
    if (next_sched.sends < 1) {
        next_sched.sends = 1;
    }
}

int cw_encoder_wait_left(void) {
    time_t left = start_at - time(NULL);

    return state == CW_ENCODER_BEACON_WAIT && left > 0 ? (int)left : 0;
}

int cw_encoder_sends_done(void) {
    return sends_done;
}

int cw_encoder_send_left(void) {
    return send_left;
}

int cw_encoder_sent() {
    return state == CW_ENCODER_IDLE || !current_msg ? 0 : (int)(current_char - current_msg);
}

int cw_encoder_pause_left() {
    return pause_left;
}

cw_encoder_state_t cw_encoder_state() {
    return state;
}
