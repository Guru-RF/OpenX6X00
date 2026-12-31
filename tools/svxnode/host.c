/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the SvxLink repeater: the radio's own node.c, voice_net.c and voice_link.c, and the
 *  helper x6100-svxnode as they start it, on a radio of this file's making. test.py drives it.
 *
 *  Its commands, a line each on stdin, each answered with "= ok" or "= <why not>":
 *    mode off|transmit|receive|simplex        set reflector|callsign|talkgroup|password [<value>]     (Settings)
 *    par <setting> <n>       a setting of the radio's by its name in the table below
 *    hear <file>             the receiver hears it once (s16le, 44.1 kHz)     carrier <ms>    a loud steady tone
 *    ptt press|release       the operator's PTT key       cat press|release     the same by CAT
 *    swr                     the SWR protection stops the transmission
 *    status                  = <mode> <connected 0|1> <text>
 *    ca                      = <the SHA-256 of the CA shown to be confirmed, or -> <the one confirmed, or ->
 *    confirm <sha256>        the operator says yes to it (Settings' Reflector's CA)
 *  What happens, on stdout after the ms of the PC's monotonic clock:
 *    key on|off              the transmitter              say <text>     a message on the screen
 *    badge <text>            the main screen's badge      speaker        the network's audio path touched the speaker
 *    power <W>               set for a transmission, or back     too much power     keyed with more than the apps may
 *  What went on the air is in air-<n>.s16 (44.1 kHz), one file a key down.
 *
 *  The receiver hears our own transmitter while it is keyed and, louder than any station, for TAIL_MS after: a radio
 *  coming back to receive before its squelch closes.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "node.h"

#include "audio.h"
#include "cfg/cfg_api.h"
#include "cw_encoder.h"
#include "gui_events.h"
#include "i18n.h"
#include "lvgl/lvgl.h"
#include "mic_shy.h"
#include "msg_box.h"
#include "params/params.h"
#include "radio.h"
#include "scheduler.h"
#include "tx_player.h"
#include "voice.h"
#include "voice_net.h"

#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define TAIL_MS   250
#define RX_BLOCK  1024

static pthread_mutex_t out_lock = PTHREAD_MUTEX_INITIALIZER;

uint64_t get_time(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

static void event(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void event(const char *fmt, ...) {
    va_list ap;

    pthread_mutex_lock(&out_lock);
    printf("%llu ", (unsigned long long)get_time());
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
    fflush(stdout);
    pthread_mutex_unlock(&out_lock);
}

/* ---------- the settings ---------- */

struct ParamInt { const char *name; atomic_int v; };
struct ParamFloat { float v; };
struct ComputedParamInt { atomic_int v; };

static struct ParamInt table[] = {
    {"squelch", 20}, {"vfo", RADIO_VFO_A}, {"freq_a", 29600000}, {"freq_b", 29600000}, {"split", 0}, {"ctcss", 0},
    {"outside", 0}, {"gain", 0}, {"limit", 120}, {"id_min", 0}, {"mode", radio_mode_nfm},
    {"xvtr", 0},        /* a transverter covers 70-71 MHz, on */
    {"no_tx", 0},       /* the TX ranges have no room for the frequency */
    {"slow", 0},        /* ms the base takes to set the power */
};
enum { P_SQL, P_VFO, P_A, P_B, P_SPLIT, P_CTCSS, P_OUTSIDE, P_GAIN, P_LIMIT, P_ID, P_MODE, P_XVTR, P_NO_TX, P_SLOW };

static struct ParamFloat       pwr = {8.0f};        /* the operator's, more than an app may use */
static struct ComputedParamInt cur_mode;

ParamInt *cfg_squelch = &table[P_SQL], *cfg_band_current_vfo = &table[P_VFO], *cfg_band_vfoa_freq = &table[P_A],
         *cfg_band_vfob_freq = &table[P_B], *cfg_link_ctcss = &table[P_CTCSS],
         *cfg_tx_outside_bands = &table[P_OUTSIDE], *cfg_voice_msg_gain = &table[P_GAIN],
         *cfg_repeater_limit = &table[P_LIMIT], *cfg_repeater_id_min = &table[P_ID],
         *cfg_band_split = &table[P_SPLIT];
ParamFloat       *cfg_pwr      = &pwr;
ComputedParamInt *cfg_cur_mode = &cur_mode;
params_t          params       = {.callsign = {"N0BBB"}};

int32_t param_i_get(const ParamInt *p) { return atomic_load(&p->v); }
void    param_i_set(ParamInt *p, int32_t v) { atomic_store(&p->v, v); }
float   param_f_get(const ParamFloat *p) { return p->v; }
int32_t cparam_i_get(const ComputedParamInt *p) { (void)p; return atomic_load(&table[P_MODE].v); }
float tx_digital_cap(void) { return 7.0f; }

float   cfg_pwr_max_get(void) { return 10.0f; }

int32_t cfg_transverter_shift_for(int32_t f) {
    return atomic_load(&table[P_XVTR].v) && f >= 70000000 && f <= 71000000 ? 42000000 : 0;
}
bool cfg_is_tx_freq(int32_t f) {
    return (f >= 100000 && f <= 55000000) || cfg_transverter_shift_for(f) != 0;
}
const char *cfg_tx_refusal(int32_t f) {
    (void)f;
    return atomic_load(&table[P_NO_TX].v) ? "outside the TX ranges (Settings > TX Cal)" : NULL;
}
const char *i18n_tr(const char *s) { return s; }

/* ---------- the radio ---------- */

static atomic_bool     modem, ptt;
static _Atomic uint64_t unkeyed_ms;
static atomic_uint     swr_trips;
static atomic_bool     claimed;
static void          (*prepare_fn)(void);
static pthread_mutex_t air_lock = PTHREAD_MUTEX_INITIALIZER;
static FILE           *air;
static int             air_n;
static _Atomic uint64_t air_until_us;       /* what was given to the codec plays until then */

int32_t radio_tx_freq(void) {
    return param_i_get(&table[param_i_get(&table[P_SPLIT]) ? P_B : P_A]);
}
int32_t radio_key_freq(void) { return radio_tx_freq(); }
radio_state_t radio_get_state(void) { return atomic_load(&modem) || atomic_load(&ptt) ? RADIO_TX : RADIO_RX; }
bool     radio_get_ptt(void) { return atomic_load(&ptt); }
bool     radio_get_modem(void) { return atomic_load(&modem); }
unsigned radio_swr_trips(void) { return atomic_load(&swr_trips); }
unsigned radio_band_stops(void) { return 0; }
void     radio_set_tx_prepare_fn(void (*fn)(void)) { prepare_fn = fn; }

/* The practice window should stay busy, never record or play. */
void voice_practice(bool open) { (void)open; abort(); }
bool voice_practice_say(const char *text) { (void)text; abort(); }
void voice_stop(void) { abort(); }
bool voice_busy(void) { abort(); }
bool voice_practice_failed(void) { abort(); }
bool audio_user_drained(audio_user_t u) { (void)u; abort(); }
static atomic_uint listeners;
static atomic_bool hold_at_key;

bool radio_listen_only(radio_listener_t who, bool on) {
    if (on && radio_get_state() != RADIO_RX) return false;
    if (on) atomic_fetch_or(&listeners, who);
    else atomic_fetch_and(&listeners, ~who);
    return true;
}
bool radio_rx_private(void) { return atomic_load(&listeners) & RADIO_MIC_SHY; }
const char *radio_listen_reason(void) { return atomic_load(&listeners) ? "listen only" : NULL; }

static _Atomic float set_w = 8.0f;

void radio_set_pwr(float w) {
    event("power %.1f", w);
    usleep((useconds_t)param_i_get(&table[P_SLOW]) * 1000);
    atomic_store(&set_w, w);
}

radio_tx_result_t radio_set_modem(bool on) {
    char name[32];

    if (on && (radio_listen_reason() || atomic_exchange(&hold_at_key, false))) {
        event("held at key");
        return RADIO_TX_HELD;
    }
    if (on && prepare_fn) prepare_fn();
    if (atomic_exchange(&modem, on) == on) return RADIO_TX_ALLOWED;
    if (on && atomic_load(&set_w) > tx_digital_cap()) event("too much power");
    pthread_mutex_lock(&air_lock);
    if (on) {
        snprintf(name, sizeof(name), "air-%d.s16", air_n++);
        air = fopen(name, "wb");
    } else {
        atomic_store(&unkeyed_ms, get_time());
        if (air) fclose(air);
        air = NULL;
    }
    pthread_mutex_unlock(&air_lock);
    event("key %s", on ? "on" : "off");
    return RADIO_TX_ALLOWED;
}

static uint64_t now_us(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000 + (uint64_t)ts.tv_nsec / 1000;
}

/* As the codec takes it: at its own pace, 60 ms ahead at most */
int audio_play(int16_t *buf, size_t n) {
    uint64_t now = now_us(), until = atomic_load(&air_until_us);

    pthread_mutex_lock(&air_lock);
    if (air) fwrite(buf, sizeof(*buf), n, air);
    else event("audio to the codec, not keyed");
    pthread_mutex_unlock(&air_lock);
    if (until < now) until = now;
    until += n * 1000000ull / AUDIO_PLAY_RATE;
    atomic_store(&air_until_us, until);
    if (until > now + 60000) usleep((useconds_t)(until - now - 60000));
    return 0;
}
void audio_play_wait(void) {
    uint64_t now = now_us(), until = atomic_load(&air_until_us);

    if (until > now) usleep((useconds_t)(until - now));
}
void audio_play_flush(void) { atomic_store(&air_until_us, 0); }
void audio_gain_db(int16_t *buf, size_t n, float gain, int16_t *out) {
    float k = powf(10.0f, gain / 20.0f);

    for (size_t i = 0; i < n; i++) out[i] = (int16_t)(buf[i] * k);
}

/* The speaker: a repeater has nothing to do there */
int    audio_user_open(audio_user_t u) { (void)u; event("speaker"); return 0; }
void   audio_user_close(audio_user_t u) { (void)u; event("speaker"); }
void   audio_user_claim(audio_user_t u) { (void)u; event("speaker"); }
void   audio_user_release(audio_user_t u) { (void)u; event("speaker"); }
void   audio_user_rec(audio_user_t u, bool on) { (void)u; (void)on; event("speaker"); }
size_t audio_user_write(audio_user_t u, const int16_t *b, size_t n) { (void)u; (void)b; event("speaker"); return n; }
void   audio_user_flush(audio_user_t u) { (void)u; event("speaker"); }

bool tx_player_claim(void) { return !atomic_exchange(&claimed, true); }
void tx_player_release(void) { atomic_store(&claimed, false); }
bool tx_player_busy(void) { return atomic_load(&claimed); }
cw_encoder_state_t cw_encoder_state(void) { return CW_ENCODER_IDLE; }

/* The receiver's audio, the thread the radio's codec has: silence with the squelch closed */
static pthread_mutex_t heard_lock = PTHREAD_MUTEX_INITIALIZER;
static int16_t        *heard;
static size_t          heard_n, heard_at;
static atomic_int      carrier_n;       /* samples of it still to come */
static atomic_bool     quit;

static void *receiver(void *arg) {
    int16_t  buf[RX_BLOCK];
    uint64_t next  = now_us();
    unsigned phase = 0;

    (void)arg;
    while (!atomic_load(&quit)) {
        bool own  = atomic_load(&modem);
        bool tail = !own && atomic_load(&unkeyed_ms) && get_time() - atomic_load(&unkeyed_ms) < TAIL_MS;

        pthread_mutex_lock(&heard_lock);
        for (int i = 0; i < RX_BLOCK; i++, phase++) {
            int16_t tone = (int16_t)(9000.0 * sin(2.0 * M_PI * 440.0 * phase / AUDIO_CAPTURE_RATE));

            buf[i] = 0;
            if (own || tail) buf[i] = tone;
            if (heard_at < heard_n) {
                if (!own && !tail) buf[i] = heard[heard_at];
                heard_at++;
            } else if (atomic_load(&carrier_n) > 0) {
                atomic_fetch_sub(&carrier_n, 1);
                buf[i] = tone;
            }
        }
        pthread_mutex_unlock(&heard_lock);
        if (!mic_shy_capture(RX_BLOCK, buf)) vnet_put_rx(RX_BLOCK, buf);
        next += RX_BLOCK * 1000000ull / AUDIO_CAPTURE_RATE;
        uint64_t now = now_us();
        if (next > now) usleep((useconds_t)(next - now));
    }
    return NULL;
}

/* ---------- the GUI thread ---------- */

struct lv_timer_t { lv_timer_cb_t cb; uint32_t period; uint64_t due; int32_t left; bool on; };
static lv_timer_t timers[8];

/* The repeating ones next, before the session's threads have had a turn: the tightest order the GUI thread can have */
static void timers_due(void) {
    for (size_t i = 0; i < sizeof(timers) / sizeof(timers[0]); i++) {
        if (timers[i].left < 0) timers[i].due = 0;
    }
}

lv_timer_t *lv_timer_create(lv_timer_cb_t cb, uint32_t period, void *user) {
    (void)user;
    for (size_t i = 0; i < sizeof(timers) / sizeof(timers[0]); i++) {
        if (timers[i].on) continue;
        timers[i] = (lv_timer_t){.cb = cb, .period = period, .due = get_time() + period, .left = -1, .on = true};
        return &timers[i];
    }
    abort();
}
void lv_timer_del(lv_timer_t *t) { t->on = false; }
void lv_timer_set_repeat_count(lv_timer_t *t, int32_t n) { t->left = n; }

static void timers_run(void) {
    for (size_t i = 0; i < sizeof(timers) / sizeof(timers[0]); i++) {
        lv_timer_t *t = &timers[i];

        if (!t->on || get_time() < t->due) continue;
        t->due = get_time() + t->period;
        bool last = t->left > 0 && --t->left == 0;
        if (last) t->on = false;
        t->cb(t);
    }
}

struct lv_obj_t { char text[160]; bool hidden; };
static lv_obj_t badge;
const lv_font_t sony_22;

lv_obj_t   *lv_layer_top(void) { return NULL; }
lv_obj_t   *lv_label_create(lv_obj_t *parent) { (void)parent; badge.hidden = true; return &badge; }
bool        lv_obj_is_valid(const lv_obj_t *o) { return o != NULL; }
const char *lv_label_get_text(const lv_obj_t *o) { return o->text; }
bool        lv_obj_has_flag(const lv_obj_t *o, int f) { return f == LV_OBJ_FLAG_HIDDEN && o->hidden; }
void        lv_label_set_text(lv_obj_t *o, const char *text) {
    if (strcmp(o->text, text)) event("badge %s", text);
    snprintf(o->text, sizeof(o->text), "%s", text);
}
void lv_obj_add_flag(lv_obj_t *o, int f) {
    if (f == LV_OBJ_FLAG_HIDDEN && !o->hidden) event("badge");
    if (f == LV_OBJ_FLAG_HIDDEN) o->hidden = true, o->text[0] = 0;
}
void lv_obj_clear_flag(lv_obj_t *o, int f) { if (f == LV_OBJ_FLAG_HIDDEN) o->hidden = false; }
bool dialog_is_run(void) { return false; }

static pthread_mutex_t q_lock = PTHREAD_MUTEX_INITIALIZER;
static scheduler_fn_t  queue[32];
static int             queued;

bool scheduler_put_noargs(scheduler_fn_t fn) {
    pthread_mutex_lock(&q_lock);
    bool ok = queued < 32;
    if (ok) queue[queued++] = fn;
    pthread_mutex_unlock(&q_lock);
    return ok;
}

static void scheduled_run(void) {
    scheduler_fn_t now[32];
    int            n;

    pthread_mutex_lock(&q_lock);
    n = queued;
    memcpy(now, queue, sizeof(now));
    queued = 0;
    pthread_mutex_unlock(&q_lock);
    for (int i = 0; i < n; i++) now[i](NULL);
}

static void say(const char *fmt, va_list ap) {
    char text[256];

    vsnprintf(text, sizeof(text), fmt, ap);
    event("say %s", text);
}
void msg_update_text_fmt(const char *fmt, ...) { va_list ap; va_start(ap, fmt); say(fmt, ap); va_end(ap); }
void msg_schedule_text_fmt(const char *fmt, ...) { va_list ap; va_start(ap, fmt); say(fmt, ap); va_end(ap); }
void msg_schedule_long_text_fmt(const char *fmt, ...) { va_list ap; va_start(ap, fmt); say(fmt, ap); va_end(ap); }

/* ---------- the commands ---------- */

static const char *hear(const char *file) {
    FILE   *f = fopen(file, "rb");
    long    n;
    int16_t *pcm;

    if (!f) return "no such file";
    fseek(f, 0, SEEK_END);
    n = ftell(f) / 2;
    rewind(f);
    pcm = malloc((size_t)n * 2);
    n   = (long)fread(pcm, 2, (size_t)n, f);
    fclose(f);
    pthread_mutex_lock(&heard_lock);
    free(heard);
    heard    = pcm;
    heard_n  = (size_t)n;
    heard_at = 0;
    pthread_mutex_unlock(&heard_lock);
    return NULL;
}

static const char *command(char *l) {
    static const char *const modes[] = {"off", "transmit", "receive", "simplex"};
    static const char *const items[] = {"reflector", "callsign", "talkgroup", "password"};
    char *a = strchr(l, ' ');

    if (a) *a++ = 0;
    else a = l + strlen(l);
    if (!strcmp(l, "mode")) {
        for (int i = 0; i < 4; i++) if (!strcmp(a, modes[i])) return node_set_mode((node_mode_t)i);
    } else if (!strcmp(l, "set")) {
        char *v = strchr(a, ' ');

        if (v) *v++ = 0;
        for (int i = 0; i < 4; i++) if (!strcmp(a, items[i])) return node_set((node_item_t)i, v ? v : "");
    } else if (!strcmp(l, "par")) {
        char name[16];
        int  v;

        if (sscanf(a, "%15s %d", name, &v) == 2) {
            for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
                if (!strcmp(name, table[i].name)) return param_i_set(&table[i], v), NULL;
            }
        }
    } else if (!strcmp(l, "call")) {
        snprintf(params.callsign.x, sizeof(params.callsign.x), "%s", a);
        return NULL;
    } else if (!strcmp(l, "hear")) {
        return hear(a);
    } else if (!strcmp(l, "carrier")) {
        atomic_store(&carrier_n, atoi(a) * (AUDIO_CAPTURE_RATE / 1000));
        return NULL;
    } else if (!strcmp(l, "hold_at_key")) {
        atomic_store(&hold_at_key, true);
        return NULL;
    } else if (!strcmp(l, "sdr")) {
        return radio_listen_only(RADIO_WEB_SDR, !strcmp(a, "on")) ? NULL : "busy";
    } else if (!strcmp(l, "practice")) {
        if (!strcmp(a, "on")) {
            const mic_shy_t *s = mic_shy_open();
            if (s->state != MIC_BUSY || !strstr(s->notice, "voice link")) return "practice started";
        } else mic_shy_close();
        return NULL;
    } else if (!strcmp(l, "swr")) {
        atomic_fetch_add(&swr_trips, 1);
        radio_set_modem(false);
        return NULL;
    } else if (!strcmp(l, "ptt") || !strcmp(l, "cat")) {
        bool press = !strcmp(a, "press");
        bool app   = *l == 'p' && vnet_ptt_key(press ? KEYPAD_PRESS : KEYPAD_RELEASE);

        atomic_store(&ptt, press && !app);
        return app ? "the app took the key" : NULL;
    } else if (!strcmp(l, "status")) {
        static char   text[192];
        node_status_t s;

        node_status(&s);
        snprintf(text, sizeof(text), "%s %d %s", modes[s.mode], s.connected, s.text);
        return text;
    } else if (!strcmp(l, "ca")) {
        static char   text[2 * NODE_SHA_LEN + 2];
        char          confirmed[NODE_SHA_LEN + 1] = "-";
        node_status_t s;

        node_status(&s);
        node_ca(confirmed);
        snprintf(text, sizeof(text), "%s %s", s.ca[0] ? s.ca : "-", confirmed);
        return text;
    } else if (!strcmp(l, "confirm")) {
        return node_confirm_ca(a);
    }
    return "what?";
}

int main(void) {
    static char line[512];
    size_t      n = 0;
    pthread_t   t;

    pthread_create(&t, NULL, receiver, NULL);
    for (;;) {
        struct pollfd p = {.fd = 0, .events = POLLIN};

        if (poll(&p, 1, 5) > 0) {
            ssize_t r = read(0, line + n, sizeof(line) - 1 - n);

            if (r <= 0) break;
            n += (size_t)r;
            line[n] = 0;
            for (char *e; (e = strchr(line, '\n'));) {
                *e = 0;
                const char *why = command(line);
                event("= %s", why ? why : "ok");
                timers_due();
                timers_run();
                n -= (size_t)(e + 1 - line);
                memmove(line, e + 1, n + 1);
            }
        }
        scheduled_run();
        timers_run();
    }
    node_set_mode(NODE_OFF);
    for (int i = 0; i < 1000 && vnet_current(); i++) {      /* the helper to its end, as the GUI would */
        scheduled_run();
        usleep(5000);
    }
    atomic_store(&quit, true);
    pthread_join(t, NULL);
    pthread_mutex_lock(&heard_lock);
    free(heard);
    pthread_mutex_unlock(&heard_lock);
    return vnet_current() ? 1 : 0;
}
