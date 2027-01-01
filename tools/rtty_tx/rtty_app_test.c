/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of the RTTY app (src/rtty.c) and its settings (#495): Center up to 2210 Hz and past it, and the dial on the
 *  mark. The real rtty.c, rtty_tx.c, decoder (liquid-dsp) and saved settings (src/params), on a params.db made from
 *  sql/params.sql; each start of the GUI is a process of its own. The radio, the TX player and the screen are stood in
 *  for here: the radio takes the carrier's distance from the dial as radio.c does (tools/radio_wr12 has the real one).
 *
 *  - the card: a new radio has Center on 800 Hz and the dial on the carrier; one from an older version keeps its Center,
 *    800, 1000 or 1600 Hz, and has the dial on the carrier; what is set is there at the next start
 *  - Center: steps of 10 Hz from 800 up to the top, 2200 and 2210 Hz among them, a step past either end refused, at the
 *    widest shift the Shift knob has too
 *  - the dial on the carrier: nothing moves it; the text log and the logged frequency the middle of mark and space, the
 *    tones as they were, in USB and LSB, with Reverse and without
 *  - the dial on the mark: a station tuned with its mark on the dial is read, and what is sent has its mark there and
 *    its space on the same side, in USB and LSB, with Reverse, at each shift, at Center 800 to the top; the text log and
 *    the logged frequency are the dial
 *  - Center, Shift, Reverse, the presets and a shortcut's settings while it is on: the carrier moves, the mark does not
 *  - no distance left: the setting off, RTTY closed, another mode; none while RTTY is closed; back at its next opening
 *  - a transmission: the carrier stays until its end, whatever is turned meanwhile, and goes then, with the GUI's queue
 *    full for a moment too; the next one's tones are for the carrier as it is; RTTY closed under it takes it back at once
 *
 *    rtty_app_test <params.sql>
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#define _GNU_SOURCE

#include "rtty.h"

#include <math.h>
#include <pthread.h>
#include <semaphore.h>
#include <sqlite3.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "audio.h"
#include "cfg/cfg_api.h"
#include "cw_messages.h"
#include "digi_textlog.h"
#include "dsp.h"
#include "msg_box.h"
#include "params/params.h"
#include "radio.h"
#include "rtty_send.h"
#include "rtty_tx.h"
#include "scheduler.h"
#include "text_panel.h"
#include "theme.h"
#include "tx_player.h"
#include "util.h"

#define PARAMS      BOARD_DATA "/params.db"
#define DEFAULT     BOARD_SHARE "/params.default.db"
#define RX_RATE     ((float)AUDIO_CAPTURE_RATE / AUDIO_DECIM)   /* the decoder's audio (dsp.cpp) */

char start_trace_last[512];     /* ../settings_keep/stubs.c */

static struct { int checks, fails; } *count;    /* shared with the starts' processes */

static FILE *report;    /* the test's lines: a start prints its own (the migrations'), VERBOSE=1 shows them */

#define CHECK(cond, ...)                                                    \
    do {                                                                    \
        count->checks++;                                                    \
        if (!(cond)) {                                                      \
            count->fails++;                                                 \
            fprintf(report, "FAIL %s:%d: ", __FILE__, __LINE__);            \
            fprintf(report, __VA_ARGS__);                                   \
            fprintf(report, "\n");                                          \
        }                                                                   \
    } while (0)

/* ---- the radio: its dial and mode, and the carrier's distance from the dial ---- */

static int32_t      dial = 14087330;
static radio_mode_t mode = radio_mode_usb;
static int32_t      off_usb, off_lsb;
static int          moves;      /* calls that moved the carrier in either sideband */

ComputedParamInt *cfg_cur_mode = (ComputedParamInt *)&mode, *cfg_fg_freq = (ComputedParamInt *)&dial;

int32_t cparam_i_get(const ComputedParamInt *p) {
    return p == cfg_cur_mode ? (int32_t)mode : dial;
}

int32_t radio_tx_freq(void) {
    return dial;
}

void radio_set_carrier_offset(int32_t usb, int32_t lsb) {
    moves += usb != off_usb || lsb != off_lsb;
    off_usb = usb;
    off_lsb = lsb;
}

/* +1 USB, -1 LSB, 0 another mode */
static int side(void) {
    return mode == radio_mode_usb || mode == radio_mode_usb_dig ? 1
         : mode == radio_mode_lsb || mode == radio_mode_lsb_dig ? -1 : 0;
}

/* Where the base is tuned: by the sideband, on the dial in another mode (radio.c, cfg_carrier_offset_for) */
static int32_t carrier(void) {
    return dial + (side() > 0 ? off_usb : side() < 0 ? off_lsb : 0);
}

/* A tone of the audio on the air, and back */
static double on_air(double tone) {
    return carrier() + side() * tone;
}

static double in_audio(double hz) {
    return side() * (hz - carrier());
}

static observer_cb mode_cb;

Observer *subject_subscribe_and_notify(Subject *s, observer_cb fn, void *ud) {
    mode_cb = fn;
    fn(s, ud);
    return (Observer *)s;
}

static void set_mode(radio_mode_t m) {
    mode = m;
    mode_cb((Subject *)cfg_cur_mode, NULL);
}

static const char *mode_name(void) {
    return mode == radio_mode_usb ? "USB" : mode == radio_mode_usb_dig ? "USB-D" : mode == radio_mode_lsb ? "LSB"
         : mode == radio_mode_lsb_dig ? "LSB-D" : "another mode";
}

/* ---- the settings' other half, the screen, the logs ---- */

void cfg_api_init(void (*on_db_error)(const char *)) { (void)on_db_error; }
void cfg_api_start_flush_thread(void) {}
void dialog_msg_cw_append(uint32_t id, const char *val) { (void)id; (void)val; }
uint32_t theme_hex(theme_color_t c) { (void)c; return 0; }
void panel_add_tx_text(const char *text) { (void)text; }
void rtty_send_rx(char c) { (void)c; }
uint32_t lv_tick_get(void) { return (uint32_t)get_time(); }
uint32_t lv_tick_elaps(uint32_t t) { return lv_tick_get() - t; }
void msg_update_text_fmt(const char *fmt, ...) { (void)fmt; }

static void lost(const char *what) {
    fprintf(report, "FAIL: %s\n", what);
    count->fails++;
}

void msg_schedule_text_fmt(const char *fmt, ...) {
    (void)fmt;
    lost("a transmission that the player did not start");
}

static char     rx_text[512];
static uint32_t rx_hz, tx_hz;       /* the text log's, of the last character read and of the last line sent */

void panel_add_text(const char *text) {
    size_t n = strlen(rx_text);

    snprintf(rx_text + n, sizeof(rx_text) - n, "%s", text);
}

/* Observe the frequencies on the way to the real card writer. */
ParamInt *cfg_textlog, *cfg_textlog_mb;
int32_t param_i_get(const ParamInt *p) { (void)p; return 1; }

void __real_digi_textlog_rx(const char *, uint32_t, digi_textlog_sig_t, int, const char *);
void __wrap_digi_textlog_rx(const char *m, uint32_t hz, digi_textlog_sig_t kind, int sig, const char *text) {
    rx_hz = hz;
    __real_digi_textlog_rx(m, hz, kind, sig, text);
}

void __real_digi_textlog_tx(const char *, uint32_t, const char *);
void __wrap_digi_textlog_tx(const char *m, uint32_t hz, const char *text) {
    tx_hz = hz;
    __real_digi_textlog_tx(m, hz, text);
}

/* ---- the GUI's queue: one job, as put_coalesced keeps it ---- */

static scheduler_fn_t queued;
static int            full;         /* the test's: so many of the next calls find no room */
static sem_t          tx_over;      /* the TX thread's last act */

bool scheduler_put_coalesced(scheduler_fn_t fn) {
    if (full > 0) {
        full--;
        return false;
    }
    queued = fn;
    sem_post(&tx_over);
    return true;
}

static void gui_run(void) {
    scheduler_fn_t fn = queued;

    queued = NULL;
    if (fn) fn(NULL);
}

/* ---- the TX player ---- */

static sem_t tx_keyed, tx_go;       /* the radio is keyed; the test lets the transmission go on */
static double tx_mark, tx_space;    /* its tones, as the waveform steps through them */

float tx_player_base_gain_offset(void) {
    return 0.0f;
}

bool tx_player_stream(tx_fill_fn_t fill, void *ctx, int32_t offset_hz, float gain, tx_abort_fn_t abort_cb, void *arg) {
    const rtty_tx_t *t = ctx;
    int16_t          buf[2048];

    (void)gain;
    if (offset_hz != TX_PLAYER_AUDIO_HZ) lost("the player moves the VFO for RTTY");
    tx_mark = t->afsk.dphi[1] * AUDIO_PLAY_RATE / (2 * M_PI);
    tx_space = t->afsk.dphi[0] * AUDIO_PLAY_RATE / (2 * M_PI);
    fill(buf, sizeof(buf) / sizeof(buf[0]), ctx);       /* the first block before it keys */
    sem_post(&tx_keyed);
    sem_wait(&tx_go);
    do {
        if (abort_cb(arg)) return false;
    } while (fill(buf, sizeof(buf) / sizeof(buf[0]), ctx) > 0);
    return true;
}

/* The other thread's turn, five seconds of it at most */
static void wait_for(sem_t *s, const char *what) {
    struct timespec t;

    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec += 5;
    if (sem_timedwait(s, &t) != 0) {
        lost(what);
        fflush(report);
        _exit(1);
    }
}

static void tx_begin(const char *text) {
    if (!rtty_tx_send(text)) lost("a line not taken");
    wait_for(&tx_keyed, "the transmission did not start");
}

static void tx_end(void) {
    sem_post(&tx_go);
    wait_for(&tx_over, "the transmission did not end");
}

/* A whole transmission, the GUI's queue run after it */
static void transmit(void) {
    tx_begin("CQ");
    tx_end();
    gui_run();
}

/* ---- a station on the air ---- */

#define STATION     "CQ DE ON6URE 599"

static const char *left;

static int next_cb(void *ctx) {
    (void)ctx;
    return *left ? (unsigned char)*left++ : -1;
}

/* Through the receiver into the decoder: the audio of a station with its mark and its space on these frequencies, at the
 * rate the app is on, with the carrier where the radio has it. The text it reads */
static bool heard(double mark_hz, double space_hz) {
    rtty_tx_cfg_t cfg = {.rate = RX_RATE, .baud = params.rtty_rate / 100.0f, .mark_hz = in_audio(mark_hz),
                         .space_hz = in_audio(space_hz)};
    rtty_tx_t     t;
    int16_t       buf[512];
    float         x[512];
    size_t        n;

    rx_text[0] = '\0';
    rx_hz = 0;
    left = STATION;
    rtty_tx_start(&t, &cfg, next_cb, NULL, NULL);
    while ((n = rtty_tx_fill(buf, 512, &t)) > 0) {
        for (size_t i = 0; i < n; i++) x[i] = buf[i] / 32768.0f;
        rtty_put_audio_samples(n, x);
    }
    return strstr(rx_text, STATION) != NULL;
}

/* ---- the cases ---- */

static const radio_mode_t modes[] = {radio_mode_usb, radio_mode_usb_dig, radio_mode_lsb, radio_mode_lsb_dig};
static const int          shifts[] = {170, 425, 450, 850};
static const int          centers[] = {800, 1000, 2210, RTTY_CENTER_MAX};

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))

static bool sql(const char *path, const char *s) {
    sqlite3 *d;
    bool     ok = sqlite3_open(path, &d) == SQLITE_OK && sqlite3_exec(d, s, NULL, NULL, NULL) == SQLITE_OK;

    sqlite3_close(d);
    return ok;
}

/* The GUI's start, RTTY open */
static void start(void) {
    params_init();
    rtty_init();
    rtty_set_state(RTTY_RX);
}

/* The same received characters as the panel, including the tail when the app closes (#774). */
static void session_text(void) {
    char status[64], path[128], text[sizeof(rx_text)] = "";

    start();
    rtty_set_state(RTTY_OFF);
    CHECK(access(RTTY_TEXT_DIR, F_OK) != 0, "an empty session made a file");

    rtty_set_state(RTTY_RX);
    CHECK(heard(dial + 575, dial + 1025), "the panel received '%s'", rx_text);
    digi_textlog_drain();
    digi_textlog_rtty_status(status, sizeof(status));
    CHECK(!strncmp(status, "DATA/rtty/", 10), "the panel showed '%s'", status);
    snprintf(path, sizeof(path), BOARD_DATA "/%s", status + strlen("DATA/"));
    rtty_set_state(RTTY_OFF);
    FILE *f = fopen(path, "r");
    if (f) {
        size_t n = fread(text, 1, sizeof(text) - 1, f);
        text[n] = '\0';
        fclose(f);
    }
    CHECK(!strcmp(text, rx_text), "the session file %s held '%s', the panel '%s'", path, text, rx_text);
    CHECK(!heard(dial + 575, dial + 1025), "received another block after close");
}

/* The knobs, turned to a value */
static void to_center(int hz) {
    rtty_change_center((hz - params.rtty_center) / 10);
}

static void to_shift(int hz) {
    while (params.rtty_shift != hz) rtty_change_shift(1);
}

static void to_reverse(bool on) {
    if (params.rtty_reverse != on) rtty_change_reverse(1);
}

/* The space from the mark on the air: below it, above with Reverse */
static int space_from_mark(void) {
    return params.rtty_reverse ? params.rtty_shift : -params.rtty_shift;
}

/* The same frequency, to a fiftieth of a hertz (the waveform's steps are floats) */
static bool same(double a, double b) {
    return fabs(a - b) < 0.02;
}

/* What is received, before anything is sent, and what is sent have their mark on the dial, half a hertz off at the 425 Hz
 * shift (the VFO is in whole ones); what is sent its space on its side of it, and is logged there */
static void mark_on_dial(const char *what) {
    double off = params.rtty_shift == 425 ? 0.5 : 0;
    float  mark, space;

    rtty_tones(params.rtty_center, params.rtty_shift, rtty_mark_high(side(), params.rtty_reverse), &mark, &space);
    CHECK(same(fabs(on_air(mark) - dial), off), "%s, %s, %d/%d, Reverse %d: a mark on %.2f is read, the dial on %d", what,
          mode_name(), params.rtty_center, params.rtty_shift, params.rtty_reverse, on_air(mark), dial);
    transmit();
    CHECK(same(fabs(on_air(tx_mark) - dial), off) && same(on_air(tx_space) - on_air(tx_mark), space_from_mark()),
          "%s, %s, %d/%d, Reverse %d: sent with the mark on %.2f, the space on %.2f, the dial on %d", what, mode_name(),
          params.rtty_center, params.rtty_shift, params.rtty_reverse, on_air(tx_mark), on_air(tx_space), dial);
    CHECK(tx_hz == (uint32_t)dial && rtty_log_freq() == (uint32_t)dial, "%s, %s: sent text logged on %u, a QSO on %u", what,
          mode_name(), tx_hz, rtty_log_freq());
}

static void on_carrier(const char *what) {
    CHECK(off_usb == 0 && off_lsb == 0 && carrier() == dial, "%s: the carrier %d Hz from the dial in USB, %d in LSB", what,
          off_usb, off_lsb);
}

static void new_radio(void) {
    params_init();
    CHECK(params.rtty_center == 800, "Center %d", params.rtty_center);
    CHECK(!params.rtty_mark.x && !rtty_mark_dial(), "the dial on the mark");
    CHECK(params.rtty_shift == 450 && params.rtty_reverse && params.rtty_rate == 5000, "%d/%d/%d", params.rtty_rate,
          params.rtty_shift, params.rtty_reverse);
}

static int kept_center;

static void older_card(void) {
    char s[96];

    snprintf(s, sizeof(s), "INSERT INTO params VALUES ('rtty_center', %d)", kept_center);
    CHECK(sql(PARAMS, s), "the card's Center not written");
    start();
    CHECK(params.rtty_center == kept_center && rtty_change_center(0) == kept_center, "Center %d, %d on the card",
          params.rtty_center, kept_center);
    CHECK(!rtty_mark_dial(), "the dial on the mark");
    set_mode(radio_mode_usb);
    CHECK(rtty_log_freq() == (uint32_t)(dial + kept_center), "USB: logged on %u", rtty_log_freq());
    set_mode(radio_mode_lsb);
    CHECK(rtty_log_freq() == (uint32_t)(dial - kept_center), "LSB: logged on %u", rtty_log_freq());
    on_carrier("an older version's card");
    CHECK(moves == 0, "the carrier moved %d times", moves);
}

static void set_and_kept(void) {
    start();
    to_center(2210);
    rtty_mark_dial_set(true);
    params_flush();
}

static void next_start(void) {
    params_init();
    CHECK(params.rtty_center == 2210 && rtty_mark_dial(), "Center %d, the dial on the %s", params.rtty_center,
          rtty_mark_dial() ? "mark" : "carrier");
    rtty_mark_dial_set(false);
    params_flush();
}

static void start_after(void) {
    params_init();
    CHECK(params.rtty_center == 2210 && !rtty_mark_dial(), "Center %d, the dial on the %s", params.rtty_center,
          rtty_mark_dial() ? "mark" : "carrier");
}

static void center(void) {
    int widest = 0;

    start();
    CHECK(rtty_change_center(-1) == 800, "a step below 800: %d", params.rtty_center);
    for (int hz = 810; hz <= RTTY_CENTER_MAX; hz += 10) {
        CHECK(rtty_change_center(1) == hz, "a step up to %d: %d", hz, params.rtty_center);
    }
    CHECK(rtty_change_center(1) == RTTY_CENTER_MAX, "a step past the top: %d", params.rtty_center);
    CHECK(rtty_change_center(100) == RTTY_CENTER_MAX, "a fast turn past the top: %d", params.rtty_center);
    CHECK(rtty_change_center(-1) == RTTY_CENTER_MAX - 10, "a step down from it: %d", params.rtty_center);
    to_center(2200);
    CHECK(params.rtty_center == 2200, "2200: %d", params.rtty_center);
    CHECK(rtty_change_center(1) == 2210, "2210: %d", params.rtty_center);
    for (int i = 0; i < 4; i++) {
        int s = rtty_change_shift(1);

        widest = s > widest ? s : widest;
        CHECK(params.rtty_center == 2210, "2210 at the %d Hz shift: %d", s, params.rtty_center);
    }
    CHECK(widest == 850, "the widest shift %d", widest);
    on_carrier("Center turned");
}

/* The setting off: as before it was there */
static void dial_carrier(void) {
    start();
    for (int m = 0; m < N(modes); m++) {
        set_mode(modes[m]);
        for (int r = 0; r <= 1; r++) {
            to_reverse(r);
            for (int c = 0; c < N(centers); c++) {
                double middle;

                to_shift(170);
                to_center(centers[c]);
                middle = dial + side() * centers[c];
                CHECK(rtty_log_freq() == (uint32_t)middle, "%s, Center %d: logged on %u", mode_name(), centers[c],
                      rtty_log_freq());
                CHECK(heard(middle - space_from_mark() / 2.0, middle + space_from_mark() / 2.0) &&
                      rx_hz == (uint32_t)middle, "%s, Center %d, Reverse %d: read \"%s\", logged on %u", mode_name(),
                      centers[c], r, rx_text, rx_hz);
                transmit();
                CHECK(same((on_air(tx_mark) + on_air(tx_space)) / 2, middle) &&
                      same(on_air(tx_space) - on_air(tx_mark), space_from_mark()) && tx_hz == (uint32_t)middle,
                      "%s, Center %d, Reverse %d: sent with the mark on %.0f and the space on %.0f, logged on %u",
                      mode_name(), centers[c], r, on_air(tx_mark), on_air(tx_space), tx_hz);
            }
        }
    }
    on_carrier("the setting off");
    CHECK(moves == 0, "the carrier moved %d times", moves);
}

static void dial_mark(void) {
    start();
    rtty_mark_dial_set(true);
    for (int m = 0; m < N(modes); m++) {
        set_mode(modes[m]);
        for (int r = 0; r <= 1; r++) {
            to_reverse(r);
            for (int s = 0; s < N(shifts); s++) {
                to_shift(shifts[s]);
                for (int c = 0; c < N(centers); c++) {
                    to_center(centers[c]);
                    mark_on_dial("the dial on the mark");
                    CHECK(heard(dial, dial + space_from_mark()) && rx_hz == (uint32_t)dial,
                          "%s, %d/%d, Reverse %d: a station with its mark on the dial read as \"%s\", logged on %u",
                          mode_name(), centers[c], shifts[s], r, rx_text, rx_hz);
                }
            }
        }
    }
    CHECK(dial == 14087330, "the dial moved to %d", dial);
}

/* Each knob, a step at a time, with the setting on */
static void turned(void) {
    start();
    rtty_mark_dial_set(true);
    for (int m = 0; m < N(modes); m += 2) {
        int before;

        set_mode(modes[m]);
        mark_on_dial("as it was");
        before = moves;
        for (int i = 0; i < 3; i++) {
            rtty_change_center(i == 1 ? -1 : 1);
            CHECK(moves == ++before, "a step of Center moves the carrier");
            mark_on_dial("Center turned");
        }
        for (int i = 0; i < 4; i++) {
            rtty_change_shift(1);
            CHECK(moves == ++before, "a step of Shift moves the carrier");
            mark_on_dial("Shift turned");
        }
        for (int i = 0; i < 2; i++) {
            rtty_change_reverse(1);
            CHECK(moves == ++before, "Reverse moves the carrier");
            mark_on_dial("Reverse turned");
        }
        rtty_preset_set(RTTY_PRESET_HAM);
        mark_on_dial("the Ham preset");
        rtty_preset_set(RTTY_PRESET_WEATHER);
        mark_on_dial("the Weather preset");
        before = moves;
        rtty_change_rate(1);
        rtty_change_rate(-1);
        rtty_change_center(0);
        rtty_change_shift(0);
        rtty_change_reverse(0);
        CHECK(moves == before, "the rate or no turn at all moves it");
    }
    CHECK(dial == 14087330, "the dial moved to %d", dial);

    /* GhostNet's shortcut: its shift and Reverse for this time, the operator's after */
    rtty_set_state(RTTY_OFF);
    rtty_open_with(4545, 170, false);
    rtty_set_state(RTTY_RX);
    CHECK(params.rtty_shift == 170 && !params.rtty_reverse, "the shortcut's settings");
    mark_on_dial("opened by a shortcut");
    rtty_set_state(RTTY_OFF);
    on_carrier("closed after a shortcut");
    CHECK(params.rtty_shift == 450 && params.rtty_reverse, "the operator's settings");
}

static void none_left(void) {
    static const radio_mode_t others[] = {radio_mode_cw, radio_mode_cwr, radio_mode_am, radio_mode_nfm};

    start();
    rtty_mark_dial_set(true);
    for (int m = 0; m < N(modes); m++) {
        set_mode(modes[m]);
        CHECK(carrier() != dial, "%s: the carrier on the dial with the setting on", mode_name());
        rtty_mark_dial_set(false);
        on_carrier("the setting off again");
        CHECK(rtty_log_freq() == (uint32_t)(dial + side() * params.rtty_center), "%s: logged on %u", mode_name(),
              rtty_log_freq());
        rtty_mark_dial_set(true);
        CHECK(carrier() != dial && rtty_log_freq() == (uint32_t)dial, "%s: and on again", mode_name());

        rtty_set_state(RTTY_OFF);
        on_carrier("RTTY closed");
        rtty_mark_dial_set(false);
        rtty_mark_dial_set(true);
        rtty_change_center(1);
        rtty_change_shift(1);
        rtty_change_reverse(1);
        on_carrier("set and turned with RTTY closed");
        rtty_set_state(RTTY_RX);
        mark_on_dial("RTTY opened again");
        rtty_set_state(RTTY_RX);
        mark_on_dial("and once more");
    }
    for (int i = 0; i < N(others); i++) {
        set_mode(others[i]);
        CHECK(carrier() == dial, "another mode: the carrier %d Hz from the dial", carrier() - dial);
        CHECK(!rtty_tx_send("CQ"), "sent in another mode");
        set_mode(radio_mode_lsb);
        mark_on_dial("back in LSB");
    }
}

static void under_tx(void) {
    int32_t at;
    int     before;

    start();
    rtty_mark_dial_set(true);
    for (int m = 0; m < N(modes); m += 2) {
        set_mode(modes[m]);
        to_center(1000);

        /* Turned while it sends: the carrier its tones were made for, to the end */
        tx_begin("CQ");
        at = carrier();
        before = moves;
        CHECK(same(on_air(tx_mark), dial), "%s: sent with the mark on %.2f", mode_name(), on_air(tx_mark));
        rtty_change_center(5);
        rtty_change_shift(1);
        rtty_change_reverse(1);
        rtty_preset_set(RTTY_PRESET_HAM);
        rtty_mark_dial_set(false);
        rtty_mark_dial_set(true);
        CHECK(rtty_tx_send("AND ON") && carrier() == at && moves == before, "%s: the carrier moved while it sends",
              mode_name());
        tx_end();
        CHECK(!rtty_tx_on() && rtty_get_state() == RTTY_RX, "still sending");
        gui_run();
        CHECK(moves == before + 1 && carrier() != at, "%s: the carrier still where the tones were", mode_name());
        mark_on_dial("after a transmission");

        /* The next one before the GUI's queue ran: for the settings as they are now */
        tx_begin("CQ");
        rtty_change_reverse(1);
        rtty_change_center(-3);
        tx_end();
        tx_begin("CQ");
        CHECK(same(on_air(tx_mark), dial), "%s: one right after it sent with the mark on %.2f", mode_name(),
              on_air(tx_mark));
        gui_run();
        CHECK(same(on_air(tx_mark), dial), "%s: moved under it to %.2f", mode_name(), on_air(tx_mark));
        tx_end();
        gui_run();

        /* The setting off while it sends: the dial's carrier at its end */
        tx_begin("CQ");
        rtty_mark_dial_set(false);
        CHECK(carrier() != dial, "%s: the carrier moved while it sends", mode_name());
        tx_end();
        gui_run();
        on_carrier("the setting off in a transmission");

        /* And on, the GUI's queue full for a moment at the end */
        tx_begin("CQ");
        rtty_mark_dial_set(true);
        on_carrier("the setting on in a transmission");
        full = 5;
        tx_end();
        CHECK(full == 0 && queued != NULL, "%s: not asked for again", mode_name());
        gui_run();
        mark_on_dial("the queue full for a moment");

        /* RTTY closed under it: at once, and nothing comes back at its end */
        tx_begin("CQ");
        rtty_set_state(RTTY_OFF);
        on_carrier("RTTY closed in a transmission");
        tx_end();
        gui_run();
        on_carrier("and after its end");
        rtty_set_state(RTTY_RX);

        /* Closed and opened again before it ends */
        tx_begin("CQ");
        rtty_set_state(RTTY_OFF);
        rtty_set_state(RTTY_RX);
        tx_end();
        gui_run();
        mark_on_dial("opened again in a transmission");

        /* Stop TX */
        tx_begin("CQ");
        rtty_change_center(1);
        rtty_tx_stop();
        tx_end();
        gui_run();
        mark_on_dial("Stop TX");
    }
}

/* A start of the GUI in a process of its own: params.db's code keeps its state */
static void run(const char *name, void (*fn)(void)) {
    int   before = count->fails, status;
    pid_t pid;

    fflush(stdout);
    pid = fork();
    if (pid == 0) {
        report = fdopen(dup(1), "w");
        if (!getenv("VERBOSE") && (!freopen("/dev/null", "w", stdout) || !freopen("/dev/null", "w", stderr))) _exit(2);
        sem_init(&tx_keyed, 0, 0);
        sem_init(&tx_go, 0, 0);
        sem_init(&tx_over, 0, 0);
        fn();
        fflush(report);
        _exit(0);
    }
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        printf("FAIL %s: ended with status %d\n", name, status);
        count->fails++;
    }
    printf("%-62s %s\n", name, count->fails == before ? "ok" : "FAILED");
}

/* The card of a new radio */
static void new_card(void) {
    if (system("rm -rf " BOARD_DATA " && mkdir -p " BOARD_DATA " " KEEP_DIR " && cp " DEFAULT " " PARAMS) != 0) exit(2);
}

int main(int argc, char **argv) {
    static char text[1 << 20];
    FILE       *f = argc == 2 ? fopen(argv[1], "r") : NULL;

    if (!f || !fread(text, 1, sizeof(text) - 1, f)) {
        fprintf(stderr, "usage: rtty_app_test <params.sql>\n");
        return 2;
    }
    fclose(f);
    report = stdout;
    count = mmap(NULL, sizeof(*count), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (system("rm -rf " BOARD_SHARE " && mkdir -p " BOARD_SHARE) != 0 || !sql(DEFAULT, text)) {
        fprintf(stderr, "no defaults made from %s\n", argv[1]);
        return 2;
    }

    new_card();
    run("received text on the panel and on DATA", session_text);
    new_card();
    run("a new radio: Center 800, the dial on the carrier", new_radio);
    for (int hz = 800; hz <= 1600; hz += hz == 800 ? 200 : 600) {
        char name[64];

        new_card();
        kept_center = hz;
        snprintf(name, sizeof(name), "an older version's card, Center %d", hz);
        run(name, older_card);
    }
    new_card();
    run("Center 2210 and the dial on the mark set", set_and_kept);
    run("the next start: both there, the dial set back", next_start);
    run("and the one after", start_after);
    new_card();
    run("Center's steps and ends", center);
    new_card();
    run("the dial on the carrier: as before", dial_carrier);
    new_card();
    run("the dial on the mark: sent, read and logged", dial_mark);
    new_card();
    run("Center, Shift, Reverse, presets: the mark stays", turned);
    new_card();
    run("off, closed, another mode: nothing left", none_left);
    new_card();
    run("a transmission", under_tx);

    printf("%d checks, %d failed\n", count->checks, count->fails);
    return count->fails != 0;
}
