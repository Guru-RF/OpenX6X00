/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of who reads CW: DeepCW by default, on the main screen and in the CW Console alike, the classic decoder
 *  when it was chosen (src/cw.cpp, src/cw_deep.c). All of it is the radio's: the settings on a database made from
 *  sql/params.sql, DeepCW with the image's weight file, the classic decoder, the Decoder button (src/button_bar.cpp)
 *  and its knob (src/radio_controls.cpp). The test is the audio thread and the LVGL thread, and plays keyed CW in
 *  noise; the panel, the browser, the voice and the console are strings here. Who read a text shows by the thread it
 *  came from. DeepCW's thread runs on the audio's time, not the PC's, and a run of the model lasts as long as the test
 *  says, so the cases are the same each time and a slow radio can be tried.
 *
 *  Nothing read may key the radio: no function that keys it is stood in for, so a call to one would not link.
 *
 *  fresh: a radio that never touched the setting, new or updated:
 *  - DeepCW reads the main screen from the first station on: the text, the browser's and the one read aloud; the
 *    button and the knob say so; nothing on noise; it runs in CW and CW-R only;
 *  - the button goes on to Classic: that decoder's text alone, not one run of the model, kept in the database; then
 *    Off: no text; then DeepCW again. Switched off and on (the long-press action): the same reader as before;
 *  - the CW Console open: the same one thread, its text to the console and none to the panel, also with the main
 *    screen's decoder off, and by the same reader; closed: the main screen's again, or none;
 *  - the CW Trainer: the classic decoder, whichever is chosen;
 *  - we transmit: what the station sent before it comes first and whole, then our keying off the sidetone (slow and
 *    fast, the last letter too, in full break-in too, and an over so short that it is decoded only afterwards), not
 *    read aloud; DeepCW never gets the sidetone; a quick answer comes once;
 *  - the tone it reads: a station a little beside the last one, one weaker than the classic decoder reads, two of a
 *    QSO on tones apart; it moves with the dial, and is the key tone again once that left the filter;
 *  - the dial: turned a little, nothing heard is lost; a jump drops what is not shown yet;
 *  - half a core: from the start of a run of the model to the next is at least twice its time, one run at a time,
 *    with fast and slow runs, through transmissions, turns of the dial, the button, the console and the modes;
 *  - a stop does not wait for a run, and no text comes after it.
 *  classic: a radio whose console was set to Classic before: Classic on the main screen too, DeepCW not even loaded.
 *  off: its decoder switched off before: off, and DeepCW with the next press.
 *  missing: no weight file on the card: the classic decoder reads, and the button says so.
 *    cw_reader_x6100 / cw_reader_x6200 <params.sql> fresh|classic|off|missing, in rootfs/usr (its share/x6100)
 */

#include "cfg/settings_manager.h"
#include "cfg/settings_manager_api.h"
#include "cw.h"
#include "dsp.h"
#include "i18n.h"
#include "knob_info.h"
#include "params/params.h"
#include "radio_controls.h"
#include "scheduler.h"

#include <pthread.h>
#include <sqlite3.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

extern "C" {
#include "audio.h"
#include "cw_decoder.h"
#include "cw_deep.h"
#include "deepcw/deepcw_stream.h"
#include "radio.h"
}

#define NONE (-999)

static int checks, fails;

static void check(bool ok, const std::string &what) {
    checks++;
    if (!ok) {
        fails++;
        printf("FAIL %s\n", what.c_str());
    }
}

static void is(const std::string &got, const std::string &want, const std::string &what) {
    check(got == want, what + ": \"" + got + "\", not \"" + want + "\"");
}

/* ---- DeepCW's thread, on the audio's time ---- */

static thread_local bool deep_thread;
static int               threads;       /* started */

static pthread_mutex_t clk     = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  clk_cnd = PTHREAD_COND_INITIALIZER;
static int64_t         now_us  = 1000000;
static int64_t         wake_us;
static enum { AT_WORK, ASLEEP, STOPPED } deep_is = STOPPED;

struct run_t {
    int64_t start, took;
};
static std::vector<run_t> runs;         /* of the model */
static int64_t            run_us = 10000;
static bool               run_on;
static size_t             fed;          /* samples DeepCW was given */
static float              read_at;      /* the tone its last step read (Hz) */

extern "C" {
int __real_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *arg);
int __real_pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m);
int __real_clock_gettime(clockid_t id, struct timespec *ts);
int __real_nanosleep(const struct timespec *want, struct timespec *left);
int __real_deepcw_model_run(deepcw_model_t *m, const float *spec, int n, float *out);
void __real_deepcw_feed(deepcw_t *d, const float *x, size_t n);
int __real_deepcw_step(deepcw_t *d, float tone_hz, char *text, size_t size, char *pending, size_t psize);
}

static void sleep_us(int64_t us) {
    pthread_mutex_lock(&clk);
    wake_us = now_us + us;
    deep_is = ASLEEP;
    pthread_cond_broadcast(&clk_cnd);
    while (now_us < wake_us) {
        __real_pthread_cond_wait(&clk_cnd, &clk);
    }
    deep_is = AT_WORK;
    pthread_mutex_unlock(&clk);
}

static void *(*deep_work)(void *);

static void *deep_start(void *arg) {
    deep_thread = true;
    return deep_work(arg);
}

extern "C" {
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *arg) {
    threads++;
    deep_work = fn;
    return __real_pthread_create(t, a, deep_start, arg);
}

int __wrap_pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m) {
    if (deep_thread) {
        pthread_mutex_lock(&clk);
        deep_is = STOPPED;
        pthread_cond_broadcast(&clk_cnd);
        pthread_mutex_unlock(&clk);
    }
    int r = __real_pthread_cond_wait(c, m);

    if (deep_thread) {
        pthread_mutex_lock(&clk);
        deep_is = AT_WORK;
        pthread_mutex_unlock(&clk);
    }
    return r;
}

int __wrap_clock_gettime(clockid_t id, struct timespec *ts) {
    if (!deep_thread) {
        return __real_clock_gettime(id, ts);
    }
    pthread_mutex_lock(&clk);
    ts->tv_sec  = now_us / 1000000;
    ts->tv_nsec = now_us % 1000000 * 1000;
    pthread_mutex_unlock(&clk);
    return 0;
}

int __wrap_nanosleep(const struct timespec *want, struct timespec *left) {
    if (!deep_thread) {
        return __real_nanosleep(want, left);
    }
    sleep_us(want->tv_sec * 1000000LL + want->tv_nsec / 1000);
    return 0;
}

int __wrap_deepcw_model_run(deepcw_model_t *m, const float *spec, int n, float *out) {
    int64_t start = now_us, took = run_us;
    int     r     = __real_deepcw_model_run(m, spec, n, out);

    check(deep_thread && !run_on, "the model runs in DeepCW's thread, one run at a time");
    run_on = true;
    sleep_us(took);
    run_on = false;
    runs.push_back({start, now_us - start});
    return r;
}

void __wrap_deepcw_feed(deepcw_t *d, const float *x, size_t n) {
    fed += n;
    __real_deepcw_feed(d, x, n);
}

int __wrap_deepcw_step(deepcw_t *d, float tone_hz, char *text, size_t size, char *pending, size_t psize) {
    read_at = tone_hz;
    return __real_deepcw_step(d, tone_hz, text, size, pending, psize);
}
}

/* Until DeepCW's thread has done all it does at this time: it sleeps, or waits stopped */
static void settle() {
    bool            on = cw_deep_running();
    struct timespec end;

    __real_clock_gettime(CLOCK_REALTIME, &end);
    end.tv_sec += 20;
    pthread_mutex_lock(&clk);
    while (!(deep_is == ASLEEP && wake_us > now_us) && (on || deep_is != STOPPED)) {
        if (pthread_cond_timedwait(&clk_cnd, &clk, &end) != 0) {
            printf("FAIL DeepCW's thread hangs\n");
            fflush(stdout);
            _exit(1);
        }
    }
    pthread_mutex_unlock(&clk);
}

static void pass(int64_t us) {
    settle();
    pthread_mutex_lock(&clk);
    now_us += us;
    pthread_cond_broadcast(&clk_cnd);
    pthread_mutex_unlock(&clk);
    settle();
}

/* Half a core: from the start of a run to the next one's at least twice its time */
static void half_a_core(const std::string &what) {
    int64_t busy = 0;
    size_t  bad  = 0;

    for (size_t i = 0; i < runs.size(); i++) {
        busy += runs[i].took;
        bad  += i + 1 < runs.size() && runs[i + 1].start - runs[i].start < 2 * runs[i].took;
    }
    check(runs.size() > 5 && bad == 0, "half a core, " + what + ": " + std::to_string(bad) + " of " +
                                           std::to_string(runs.size()) + " runs followed too soon");
    if (runs.size() > 1) {
        double share = 100.0 * (busy - runs.back().took) / (runs.back().start - runs.front().start);

        check(share <= 50.0, "half a core, " + what + ": " + std::to_string(share) + " % of the time");
    }
}

/* ---- Where the text goes, and what the radio is ---- */

struct place_t {
    std::string text, deep, classic;

    void add(const char *t) {
        text += t;
        (deep_thread ? deep : classic) += t;
    }
    void clear() {
        *this = {};
    }
};
static place_t       panel, browser, voice, console;
static std::string   console_own, ahead, note;
static radio_state_t state = RADIO_RX;
#ifdef BOARD_X6200
static const uint32_t caps = HW_CAP_CW_TONE_RISES;      /* Xiegu's base */
#else
static const uint32_t caps = 0;
#endif

params_t params;

void knobs_set_mfk_param(cfg_ctrl_t) {
    abort();
}

extern "C" {
void _lv_log_add(lv_log_level_t, const char *, int, const char *, const char *, ...) {}

lv_res_t lv_async_call(lv_async_cb_t, void *) {     /* the delayed observers, none of them the test's */
    return LV_RES_OK;
}

lv_res_t lv_async_call_cancel(lv_async_cb_t, void *) {
    return LV_RES_OK;
}

bool scheduler_on_gui_thread() {
    return true;
}

bool scheduler_put(scheduler_fn_t, void *, size_t) {    /* the speed in the frequency strip */
    return true;
}

const char *i18n_tr(const char *s) {
    return s;
}

char *params_iambic_mode_str_ger(radio_iambic_mode_t) {
    abort();
}

void msg_update_text_fmt(const char *fmt, ...) {
    char    line[128];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    note = line;
}

radio_state_t radio_get_state() {
    return state;
}

uint32_t radio_caps(void) {
    return caps;
}

int radio_cw_tone_dir(radio_mode_t mode) {      /* as radio.c has it */
    if (mode == radio_mode_cwr || (mode == radio_mode_cw && (caps & HW_CAP_CW_TONE_RISES))) {
        return 1;
    }
    return mode == radio_mode_cw ? -1 : 0;
}

void cw_tune_set_freq(float) {}
void freq_strip_set_wpm(int) {}
void lcd_panel_cw_text(const char *) {}
void panel_set_info(const char *) {}

void panel_add_text(const char *text) {
    panel.add(text);
}

void remote_server_cw_text(const char *text) {
    browser.add(text);
}

void voice_text_add(const char *text) {
    voice.add(text);
}
}

/* The CW Console, as dialog_cw_console.c opens and closes it */
static void console_text(const char *text, bool own) {
    console.add(text);
    if (own) console_own += text;
}

static void console_ahead(const char *text) {
    if (text[0]) ahead = text;
}

static void console_open(bool on) {
    if (on) {
        cw_decoder_set_sink(console_text, [](int) {});
        cw_console_set(console_ahead);
    } else {
        cw_console_set(nullptr);
        cw_decoder_set_sink(nullptr, nullptr);
    }
}

static void clear() {
    for (place_t *p : {&panel, &browser, &voice, &console}) p->clear();
    console_own = ahead = note = "";
}

/* Blanks as one, none at the ends */
static std::string words(const std::string &s) {
    std::istringstream in(s);
    std::string        w, out;

    while (in >> w) out += (out.empty() ? "" : " ") + w;
    return out;
}

/* ---- The Decoder button and the knob ---- */

/* The button itself and what makes it, cut from src/button_bar.cpp (see the Makefile) */
using label_fn_t = const char *(*)();
using action_t   = void (*)(button_data_t *);

static void knob_press(button_data_t *) {}
static void knob_bind_hold(button_data_t *) {}

#include "build/decoder_button.inc"

/* The key on the screen, drawn as the bar does: again when what it follows changes */
static std::string on_screen;

static void draw(Subject *, void *) {
    on_screen = btn_cw_decoder.label_fn();
    std::replace(on_screen.begin(), on_screen.end(), '\n', ' ');
}

static std::string knob(int diff) {
    std::string line(64, '\0');

    controls_encoder_update(CTRL_CW_DECODER, diff, line);
    return line.c_str();
}

static void press() {
    note.clear();
    btn_cw_decoder.press(&btn_cw_decoder);
}

static void shows(const std::string &want, const std::string &what) {
    is(on_screen, "Decoder: " + want, what + ", the button");
    is(knob(0), "CW decoder: " + want, what + ", the knob");
}

/* ---- The settings ---- */

static sqlite3 *db;

static void exec(const std::string &q) {
    char *err = nullptr;

    if (sqlite3_exec(db, q.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        printf("SQL failed: %s\n", err ? err : "?");
        exit(2);
    }
}

/* The stored value, NONE without a row; the pending writes flushed first, as the flush thread does */
static int row(const char *name) {
    sqlite3_stmt *st;
    int           v = NONE;

    cfg_sm.flush_all();
    sqlite3_prepare_v2(db, "SELECT val FROM params WHERE name = ?", -1, &st, nullptr);
    sqlite3_bind_text(st, 1, name, -1, SQLITE_STATIC);
    if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return v;
}

static void mode(int32_t m) {
    cfg_sm.cp_cur_mode.set(m);
}

/* ---- The audio ---- */

static constexpr double FS = (double)AUDIO_CAPTURE_RATE / AUDIO_DECIM;

static const char *morse(char c) {
    static const char *const letters[] = {".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-",
                                          ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-",
                                          ".--", "-..-", "-.--", "--.."};
    static const char *const digits[]  = {"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...",
                                          "---..", "----."};

    return c >= 'A' && c <= 'Z' ? letters[c - 'A'] : c >= '0' && c <= '9' ? digits[c - '0'] : "";
}

/* s of audio, the tone where key() says so: a block at a time as dsp.cpp gives it, in CW alone, and the time passes */
template <typename K> static void audio(double s, double hz, double level, double noise, K key) {
    static std::mt19937               gen(5);
    static std::normal_distribution<> normal;
    static double                     phase, e;
    float                             x[256];

    for (size_t at = 0, n = s * FS; at < n;) {
        size_t k = std::min(n - at, std::size(x));

        for (size_t i = 0; i < k; i++) {
            e     += (key((at + i) / FS) - e) * 0.02;       /* its edges: about 5 ms */
            phase += 2 * M_PI * hz / FS;
            x[i]   = level * e * std::sin(phase) + noise * normal(gen);
        }
        int32_t m = cfg_sm.cp_cur_mode.get();

        if ((m == radio_mode_cw || m == radio_mode_cwr) && cw_audio_wanted()) {
            cw_put_audio_samples(k, x);
        }
        pass(k / FS * 1e6);
        at += k;
    }
}

static double tone = 700;       /* the station's, in the audio */

static void quiet(double s) {
    audio(s, tone, 0, 0.01, [](double) { return 0; });
}

/* text keyed, up to the end of its last mark */
static void keyed(const std::string &text, double wpm, double hz, double level, double noise) {
    double                                 dit = 1.2 / wpm, t = 0, end = 0;
    std::vector<std::pair<double, double>> marks;

    for (char c : text) {
        if (c == ' ') {
            t += 4 * dit;
            continue;
        }
        for (const char *m = morse(c); *m; m++) {
            end = t + (*m == '.' ? 1 : 3) * dit;
            marks.push_back({t, end});
            t = end + dit;
        }
        t += 2 * dit;
    }
    size_t i = 0;

    audio(end, hz, level, noise, [&](double at) {
        while (i < marks.size() && at >= marks[i].second) i++;
        return i < marks.size() && at >= marks[i].first;
    });
}

/* A station on the band */
static void band(const std::string &text, double wpm = 22) {
    keyed(text, wpm, tone, 0.1, 0.01);
}

/* We send, at the KEY Speed: the radio in TX with its sidetone, which it leaves hang s after the last mark */
static void send(const std::string &text, double wpm, double hang = 0.15) {
    cfg_sm.p_key_speed.set((int32_t)wpm);
    state = RADIO_TX;
    keyed(text, wpm, 700, 0.3, 0.0005);
    audio(hang, 700, 0, 0.0005, [](double) { return 0; });
    state = RADIO_RX;
}

static const std::string CQ = "CQ CQ DE ON6URE ON6URE K";

/* The classic decoder's first characters after a start are for finding the tone and the speed */
static void tune_in() {
    band("VVV VVV");
    quiet(4);
    clear();
}

/* ---- The cases ---- */

static void by(const place_t &p, bool deep, const std::string &want, const std::string &what) {
    is(words(p.text), want, what);
    check((deep ? p.classic : p.deep).empty(), what + ": read by " + (deep ? "DeepCW" : "the classic decoder") + " alone");
}

/* The first start: nothing stored */
static void start_fresh() {
    check(row("cw_console_deep") == NONE && row("cw_decoder") == NONE, "never set: no row");
    shows("DeepCW", "never set");
    band(CQ, 18);
    quiet(4);
    by(panel, true, CQ, "the first station after the GUI's start");
    clear();

    mode(radio_mode_usb);
    check(!cw_deep_running(), "not in CW: nothing reads");
    mode(radio_mode_cw);
    check(cw_deep_running(), "in CW: DeepCW reads");
    band(CQ);
    quiet(4);
    by(panel, true, CQ, "the main screen by default");
    by(browser, true, CQ, "the browser's text by default");
    by(voice, true, CQ, "read aloud by default");
    check(row("cw_console_deep") == NONE, "DeepCW by default: still no row");

    clear();
    quiet(40);
    is(words(panel.text), "", "noise alone");

    mode(radio_mode_cwr);
    check(cw_deep_running(), "CW-R: DeepCW reads");
    mode(radio_mode_cw);
}

static void button() {
    press();
    shows("Classic", "a press");
    check(!cw_deep_running() && row("cw_console_deep") == 0 && cfg_sm.p_cw_decoder.get(), "a press: Classic, stored");
    clear();
    runs.clear();
    band(CQ);
    quiet(4);
    by(panel, false, CQ, "the main screen, Classic chosen");
    by(browser, false, CQ, "the browser's text, Classic chosen");
    by(voice, false, CQ, "read aloud, Classic chosen");
    check(runs.empty(), "Classic chosen: the model does not run");

    /* The long-press action, Settings and the browser switch it on and off */
    cfg_sm.p_cw_decoder.set(false);
    shows("Off", "switched off");
    cfg_sm.p_cw_decoder.set(true);
    shows("Classic", "switched on again");

    press();
    shows("Off", "a second press");
    check(!cw_deep_running() && row("cw_decoder") == 0, "a second press: off, stored");
    clear();
    band(CQ);
    quiet(4);
    is(panel.text + browser.text + voice.text, "", "off");
    check(runs.empty(), "off: the model does not run");

    press();
    shows("DeepCW", "a third press");
    check(cw_deep_running() && row("cw_decoder") == 1 && row("cw_console_deep") == 1, "a third press: DeepCW, stored");
    clear();
    band(CQ);
    quiet(4);
    by(panel, true, CQ, "DeepCW again");

    is(knob(1), "CW decoder: Classic", "the knob a step on");
    is(knob(1), "CW decoder: Off", "the knob two steps on");
    is(knob(-1), "CW decoder: Classic", "the knob a step back");
    is(knob(-1), "CW decoder: DeepCW", "the knob two steps back");
    is(knob(-1), "CW decoder: Off", "the knob a step back from DeepCW");
    check(cfg_sm.p_cw_deep.get(), "off from DeepCW: the console's reader stays DeepCW");
    is(knob(1), "CW decoder: DeepCW", "the knob a step on from Off");
    shows("DeepCW", "after the knob");
}

static void with_console() {
    clear();
    band("CQ CQ DE DL1ABC");
    quiet(3.5);
    console_open(true);
    band("DL1ABC DL1ABC K");
    quiet(4);
    is(words(panel.text), "CQ CQ DE DL1ABC", "the main screen before the console");
    by(console, true, "DL1ABC DL1ABC K", "the console, the main screen's reader");
    check(!ahead.empty() && std::string("DL1ABC DL1ABC K ").find(words(ahead)) != std::string::npos,
          "the console: what is read ahead: \"" + ahead + "\"");
    check(threads == 1, "the console: no second reader");
    quiet(3);       /* the space after its last word too */
    console_open(false);
    check(cw_deep_running(), "the console closed: the main screen's reader goes on");
    clear();
    band("TU GL");
    quiet(4);
    by(panel, true, "TU GL", "the main screen after the console");
    is(console.text, "", "the console closed: no text there");
    check(panel.text[0] == ' ', "the main screen after the console: apart from what was there");

    /* The console's Decoder button is the main screen's */
    console_open(true);
    cfg_sm.p_cw_deep.set(false);
    shows("Classic", "the console's Decoder button");
    clear();
    band(CQ);
    quiet(4);
    by(console, false, CQ, "the console, Classic chosen");
    console_open(false);
    clear();
    band(CQ);
    quiet(4);
    by(panel, false, CQ, "the main screen, Classic chosen in the console");
    cfg_sm.p_cw_deep.set(true);

    /* The main screen's decoder off: the console reads all the same */
    cfg_sm.p_cw_decoder.set(false);
    check(!cw_deep_running(), "off, no console: DeepCW stopped");
    console_open(true);
    clear();
    band(CQ);
    quiet(4);
    by(console, true, CQ, "the console with the main screen's decoder off");
    is(panel.text, "", "the main screen off with the console open");
    console_open(false);
    check(!cw_deep_running(), "the console closed, the decoder off: DeepCW stopped");
    cfg_sm.p_cw_decoder.set(true);
    check(cw_deep_running() && threads == 1, "on again: the same one thread");
}

static void with_trainer() {
    cw_decoder_set_sink(console_text, [](int) {});
    cw_trainer_set(true);
    check(!cw_deep_running(), "the CW Trainer open: DeepCW stopped");
    clear();
    band("KMRTU");
    quiet(4);
    by(console, false, "KMRTU", "the CW Trainer");
    cw_trainer_set(false);
    cw_decoder_set_sink(nullptr, nullptr);
    check(cw_deep_running(), "the CW Trainer closed: DeepCW reads");
}

static void transmit(const std::string &what) {
    const struct {
        double wpm, hang;
    } ways[] = {{10, 0.02}, {13, 0.1}, {20, 0.15}, {30, 0.3}};

    for (auto &w : ways) {
        std::string at = what + ", our keying at " + std::to_string((int)w.wpm) + " WPM";

        quiet(3);
        clear();
        band("ON6URE DE DL1ABC K");
        quiet(0.3);
        send("DL1ABC DE ON6URE UR 599 K", w.wpm, w.hang);
        quiet(0.25);
        band("R 5NN TU", 28);
        quiet(5);
        is(words(panel.text), "ON6URE DE DL1ABC K DL1ABC DE ON6URE UR 599 K R 5NN TU", at + ": both sides, in order");
        is(words(panel.deep), "ON6URE DE DL1ABC K R 5NN TU", at + ": the station's by DeepCW");
        is(words(panel.classic), "DL1ABC DE ON6URE UR 599 K", at + ": ours off the sidetone");
        is(words(voice.text), "ON6URE DE DL1ABC K R 5NN TU", at + ": ours is not read aloud");
        is(words(browser.text), words(panel.text), at + ": the browser's text");
    }

    /* Not a sample of the sidetone: only what came between */
    quiet(3);
    fed = 0;
    send("CQ CQ CQ DE ON6URE ON6URE K", 20);
    check(fed < 0.2 * DEEPCW_RATE, what + ": DeepCW does not get the sidetone (" + std::to_string(fed) + " samples)");

    /* Full break-in: the receiver between our words */
    quiet(3);
    clear();
    for (const char *w : {"TNX", "FER", "CALL", "ES", "73"}) {
        send(w, 25, 0.05);
        quiet(1.2 / 25 * 7 - 0.05);
    }
    quiet(4);
    is(words(panel.text), "TNX FER CALL ES 73", what + ": full break-in");
    check(panel.deep.empty(), what + ": full break-in, nothing of it by DeepCW");

    /* The console gets ours marked */
    console_open(true);
    clear();
    band("QRZ DE G4AAA");
    quiet(0.2);
    send("G4AAA DE ON6URE", 18);
    quiet(4);
    is(words(console.text), "QRZ DE G4AAA G4AAA DE ON6URE", what + ": in the console");
    is(words(console_own), "G4AAA DE ON6URE", what + ": in the console, ours marked");
    console_open(false);
}

static void turn(int32_t hz) {
    cfg_sm.cp_fg_freq.set(cfg_sm.cp_fg_freq.get() + hz);
}

/* The first marks after a pause are decoded up to a second later: a station's when we send already, ours when the
 * radio is back in RX. Whose they are is told by when they were heard */
static void short_overs() {
    quiet(3);
    for (double pause : {0.2, 0.5}) {
        std::string at = "a short over after " + std::to_string((int)(pause * 1000)) + " ms";

        clear();
        band("ON6URE UR 5NN TU EE");
        quiet(pause);
        send("EE", 25, 0.02);
        quiet(5);
        is(words(panel.deep), "ON6URE UR 5NN TU EE", at + ", the station's");
        is(words(panel.classic), "EE", at + ", ours");
    }

    /* The classic decoder has the station's letter too, waiting for two more before it shows any: not as ours */
    clear();
    band("K");
    quiet(0.5);
    send("UR 599", 20);
    quiet(5);
    is(words(panel.deep), "K", "a letter alone");
    is(words(panel.classic), "UR 599", "our over after a letter alone");
}

static bool near(double hz) {
    return std::fabs(read_at - hz) < 15;
}

static void tones() {
    int dir = radio_cw_tone_dir(radio_mode_cw);

    /* The classic decoder's lock may stay where the last station was, some 31 Hz beside this one */
    for (double hz : {693, 712, 700, 731, 669}) {
        quiet(4);
        clear();
        tone = hz;
        band(CQ, 18);
        quiet(4);
        by(panel, true, CQ, "a station at " + std::to_string((int)hz) + " Hz");
    }

    /* 5 dB under the noise in 2.5 kHz */
    clear();
    tone = 700;
    keyed(CQ, 20, tone, 0.0055, 0.01);
    quiet(4);
    by(panel, true, CQ, "a weak station");

    /* The one that answers, on its own tone, while the last letters of the first are not shown yet */
    clear();
    band("CQ CQ DE ON6URE ON6URE K", 20);
    quiet(0.9);
    tone = 738;
    band("ON6URE DE G4AAA G4AAA K", 24);
    quiet(4);
    by(panel, true, "CQ CQ DE ON6URE ON6URE K ON6URE DE G4AAA G4AAA K", "two stations 38 Hz apart");

    /* The dial takes the tone along, up to the filter's edge (1100 Hz); a station is then tuned to at the key tone */
    tone = 1000;
    band(CQ);
    check(near(1000), "a station at 1000 Hz is read at " + std::to_string(read_at));
    turn(dir * 60);
    quiet(2);
    check(near(1060), "the dial turned 60 Hz: read at " + std::to_string(read_at));
    turn(dir * 60);
    quiet(2);
    check(near(700), "its tone out of the filter: read at " + std::to_string(read_at));
    tone = 700;
}

static void dial() {
    int dir = radio_cw_tone_dir(radio_mode_cw);

    /* A little, in a pause between two words: the last words were not shown yet */
    quiet(3);
    clear();
    band("CQ CQ DE DL1ABC");
    quiet(0.4);
    turn(-100);
    tone -= dir * 100;
    band("DL1ABC DL1ABC K");
    quiet(4);
    by(panel, true, "CQ CQ DE DL1ABC DL1ABC DL1ABC K", "the dial turned a little");
    turn(100);
    tone += dir * 100;

    /* To another frequency: what was heard on the old one does not come any more */
    quiet(3);
    clear();
    band("CQ TEST DE DL1ABC DL1ABC");
    std::string before = panel.text;

    turn(12000);
    quiet(0.5);
    band("QRZ DE G4AAA G4AAA");
    quiet(4);
    is(words(panel.text), words(before + " QRZ DE G4AAA G4AAA"), "the dial jumped");
    turn(-12000);
}

/* Everything that starts, stops or ends a reading, with runs of the model that long */
static void load(int64_t us) {
    std::string what = "runs of " + std::to_string(us / 1000) + " ms";

    quiet(3);
    runs.clear();
    run_us = us;
    band(CQ);
    for (int i = 0; i < 4; i++) {
        turn(i % 2 ? -30 : 30);
        band("TEST DE DL1ABC");
        send("R", 25);
        band("TU");
        send("73", 25);
        for (int k = 0; k < 3; k++) {       /* the button round to DeepCW again */
            press();
            quiet(0.03);
        }
        band("CQ DE G4AAA");
        console_open(true);
        band("G4AAA K");
        console_open(false);
        mode(radio_mode_usb);
        quiet(0.1);
        mode(radio_mode_cw);
        band("QRZ");
        turn(i % 2 ? -5000 : 5000);
        band("QRL");
    }
    quiet(4);
    half_a_core(what);
}

static void slow_radio() {
    /* What the reader is for is still there with a run of 0.45 s */
    run_us = 450000;
    quiet(3);
    clear();
    runs.clear();
    band(CQ);
    quiet(5);
    by(panel, true, CQ, "runs of 450 ms");
    half_a_core("runs of 450 ms, one text");
    transmit("runs of 450 ms");
}

static void stop_in_a_run() {
    quiet(3);
    run_us = 3000000;
    band("CQ CQ DE DL1ABC");
    quiet(0.5);
    for (int i = 0; i < 400 && !run_on; i++) quiet(0.02);
    check(run_on, "a run of 3 s is on");
    clear();

    auto    real = std::chrono::steady_clock::now();
    int64_t then = now_us;

    press();
    check(now_us == then && std::chrono::steady_clock::now() - real < std::chrono::milliseconds(200),
          "Classic chosen while the model runs: at once");
    band(CQ);
    quiet(4);
    by(panel, false, CQ, "and no text of DeepCW's after it");
    press();
    press();
    run_us = 10000;
    quiet(1);
    clear();
    band(CQ);
    quiet(4);
    by(panel, true, CQ, "DeepCW after that");
}

/* ---- The GUI's start ---- */

static void gui_start(const char *sql_path, const std::string &rows) {
    std::ifstream     f(sql_path);
    std::stringstream sql;

    sql << f.rdbuf();
    check(f.good() && sqlite3_open(":memory:", &db) == SQLITE_OK, "params.sql and the database opened");
    exec(sql.str());
    if (!rows.empty()) exec(rows);
    check(cfg_db_init(db), "cfg_db_init");
    cfg_api_init(nullptr);
    mode(radio_mode_cw);
    cfg_sm.cp_fg_freq.set(14030000);
    btn_cw_decoder.subj->subscribe_and_notify(draw);
    cw_init();
}

int main(int argc, char **argv) {
    std::string how = argc == 3 ? argv[2] : "";

    if (how == "fresh") {
        gui_start(argv[1], "");
        start_fresh();
        button();
        with_console();
        with_trainer();
        transmit("runs of 10 ms");
        short_overs();
        tones();
        dial();
        for (int64_t us : {10000, 450000, 1500000}) load(us);
        slow_radio();
        stop_in_a_run();
        check(threads == 1, "one thread of DeepCW's in all: " + std::to_string(threads));
    } else if (how == "classic") {
        gui_start(argv[1], "INSERT INTO params VALUES ('cw_console_deep', 0)");
        shows("Classic", "Classic chosen before");
        tune_in();
        band(CQ);
        quiet(4);
        by(panel, false, CQ, "Classic chosen before, the main screen");
        console_open(true);
        clear();
        band(CQ);
        quiet(4);
        by(console, false, CQ, "Classic chosen before, the console");
        console_open(false);
        check(threads == 0 && runs.empty(), "Classic chosen before: DeepCW was never started");
    } else if (how == "off") {
        gui_start(argv[1], "INSERT INTO params VALUES ('cw_decoder', 0)");
        shows("Off", "switched off before");
        band(CQ);
        quiet(4);
        is(panel.text, "", "switched off before");
        check(threads == 0 && !cw_deep_running(), "switched off before: DeepCW was never started");
        press();
        shows("DeepCW", "the first press");
        clear();
        band(CQ);
        quiet(4);
        by(panel, true, CQ, "after the first press");
    } else if (how == "missing") {
        gui_start(argv[1], "");
        check(threads == 0 && !cw_deep_running() && !cw_reads_deep(), "no weight file: DeepCW is not there");
        tune_in();
        band(CQ);
        quiet(4);
        by(panel, false, CQ, "no weight file: the main screen");
        is(knob(0), "CW decoder: Classic", "no weight file: the knob");
        is(btn_cw_decoder.label_fn(), "Decoder:\nClassic", "no weight file: the button");
        press();
        press();
        press();
        check(note == "DeepCW is not on this card: Classic", "no weight file: DeepCW pressed: \"" + note + "\"");
        check(cfg_sm.p_cw_deep.get(), "no weight file: the setting stays, for a card that has it");
        console_open(true);
        clear();
        band(CQ);
        quiet(4);
        by(console, false, CQ, "no weight file: the console");
        console_open(false);
    } else {
        fprintf(stderr, "usage: cw_reader_test <params.sql> fresh|classic|off|missing\n");
        return 2;
    }
    printf("cw_reader (%s), %s: %d checks, %d failed\n",
#ifdef BOARD_X6200
           "X6200",
#else
           "X6100",
#endif
           how.c_str(), checks, fails);
    fflush(stdout);
    _exit(fails != 0);      /* DeepCW's thread is still there: no destructors under it */
}
