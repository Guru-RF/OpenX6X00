/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the digital apps' TX level on the X6200 (src/tx_player.c, src/tx_level.c, #126 #123 #16
 *  #591), and an X6100's with XARA's keys (#120); see the Makefile.
 *
 *  The base: a model X6200 behind the real tx_player.c and tx_level.c. What it is driven with is the audio played, the
 *  samples' gain and the codec's (the X6200's AIF1 DA0: -120 to +24 dB in 0.75 dB steps, its output cut at full
 *  scale), as a level in dB from the default's (the level 0 dB of the apps, where the stock X6200 gives its setting at
 *  once). From its knee up the base holds the power at the setting itself; under it the power falls with the drive.
 *  After the key it comes up at most so fast (PR #140: from 0 in 0.1 W steps after each move); the band, the antenna
 *  or the supply may give less than the setting; its readings come 20 a second (2.5 in some scenarios), the power in
 *  whole tenths cut off, with noise; the ALC as the scenario reads it (the X6200's reads about 0 whatever the drive),
 *  or an X6100's, which follows the drive from the knee up; the readings at once or a little late. Each scenario sends
 *  FT8 transmissions of 12.64 s in a row, or XARA's keys that wait out the other station's CW ID in silence first, the
 *  learned level carried from one to the next as on the radio. The clock is the test's own, moved on by the audio
 *  played.
 *
 *  gdyuldin's base (#591) is the same model with its knee over the default instead of under it: it scales the audio it
 *  gets and holds the power down to the setting, never up. Its figures are the bench's (an X6200 on 1.2.4-rfg4 into a
 *  dummy load, 2 W set): 0.386 W at the default level, 0.24 W until it has measured the band. ours_bench() sends it
 *  today's FT8 and FT4 audio (src/ft8/gfsk.c) and looks at what was on the air.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include <math.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "audio.h"
#include "cfg/cfg_api.h"
#include "gfsk.h"
#include "msg.h"
#include "params/params.h"
#include "radio.h"
#include "tx_level.h"
#include "tx_meters.h"
#include "tx_player.h"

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

/* ---- The clock: the audio played moves it on ---------------------------------------------------------------- */

static _Atomic uint64_t virt_ns = 1000ULL * 1000000000ULL;

int __real_clock_gettime(clockid_t c, struct timespec *ts);
int __wrap_clock_gettime(clockid_t c, struct timespec *ts) {
    if (c != CLOCK_MONOTONIC) return __real_clock_gettime(c, ts);
    uint64_t ns = atomic_load(&virt_ns);
    ts->tv_sec  = ns / 1000000000ULL;
    ts->tv_nsec = ns % 1000000000ULL;
    return 0;
}

/* ---- The settings ------------------------------------------------------------------------------------------- */

static float setting;       /* PWR */
ParamFloat  *cfg_pwr = (ParamFloat *)&setting;
params_t     params  = {.line_in = 10};

float param_f_get(const ParamFloat *p) {
    return *(const float *)p;
}

float tx_digital_cap(void) { return 7.0f; }

float cfg_pwr_max_get(void) {
    return 8.0f;    /* the X6200 on an external supply */
}

void params_float_set(params_float_t *p, float v) {
    p->x = v;
}

void params_str_set(params_str_t *p, const char *v) {
    snprintf(p->x, sizeof(p->x), "%s", v);
}

static int zero_w_said;     /* "TX 0 W" on the screen */

void msg_schedule_text_fmt(const char *fmt, ...) {
    zero_w_said += !strncmp(fmt, "TX 0 W", 6);
}

/* ---- The model X6200 ---------------------------------------------------------------------------------------- */

typedef struct {
    const char *name;
    float       pwr;        /* PWR, W */
    float       knee_db;    /* the drive (dB from the default's) from which the base holds its setting */
    float       reach_w;    /* the most this band, antenna and supply give, 0 the setting */
    float       ramp_w_s;   /* after the key the power comes up at most this fast, W a second, 0 at once */
    float       alc;        /* the ALC read while on the air... */
    float       alc_share;  /* ...in this share of the readings (RF picked up now and then), 0 never */
    float       noise_w;    /* the power reading's noise, +- W, before its cut to tenths */
    float       over;       /* the power read is the output times this, 0 as 1 */
    float       start_db;   /* the learned level the first transmission starts from */
    int         txs;        /* transmissions in a row */
    int         read_every; /* a reading every this many 50 ms, 0 as 1 (20 a second): fewer, and their noise shows */
    float       quiet_s;    /* each key this long in silence, then 2.6 s of audio (XARA after the other's QRT), 0 FT8 */
    float       alc_db;     /* an X6100: its ALC follows the drive, this much a dB over the knee; 0 the X6200's */
    float       lag_s;      /* the readings show the base this long before (the audio queued, the base's own lag) */
    float       cold_db;    /* gdyuldin's base: this much held back until it has measured the band (COLD_OFF_W) */
    int         audio;      /* what each transmission sends: the FT8 tone (0), or one of audio_t */
    float       spike_s;    /* one stray reading in each transmission, the first from here on, 0 none... */
    float       spike_w;    /* ...reads this */
    float       spike_alc;  /* ...or this ALC, the power as it is... */
    float       spike_for_s;    /* ...and all those in this long, 0 the one */
    bool        limiter;    /* the power held and the ALC read as gdyuldin's base does it (base_limit), not alc */
    const char *ver;        /* the firmware it reports, NULL as start() has it */
} scenario_t;

static const scenario_t *sc;

static struct {
    bool     modem;
    float    pwr;           /* what tx_player set, 0 the setting */
    uint64_t key_ns;
    float    codec_db;      /* the codec's playback level */
    float    drive_db;      /* the last audio's level, dB from the default's */
    bool     clipped;       /* the codec's output went over full scale */
    bool     cold;          /* cold_db held back still */
    const char *ver;        /* the firmware it reports, NULL Xiegu's */
    float    slow;          /* limiter: what its slow limiter leaves of the audio */
    float    held_w;        /* limiter: the power it holds, and its ALC */
    float    held_alc;
} base;

/* One transmission as it was on the air, a point each 50 ms from its first audio: how the base was driven, and what the
 * GUI read then (the power of the audio lag_s before) */
#define TRACE_MAX 400

static struct {
    float drive[TRACE_MAX];
    float pwr[TRACE_MAX];
    float alc[TRACE_MAX];
    int   n;                /* points */
    int   audio;            /* those with audio: after them the queue only plays out */
} trace;

/* One transmission as the meters saw it */
static struct {
    float at2;              /* the power read 2 s in */
    float min, max;         /* after 1.5 s */
    float sum_last;         /* the last 3 s */
    int   n_last;
    bool  clipped;
    float top_drive;        /* the most the base was driven with, dB from the default's */
    bool  spiked;           /* its stray reading came */
} tx;

static uint8_t  reading_id;
static float    reading_pwr, reading_alc;
static unsigned rnd = 1;
static float    stop_at_s;      /* radio.c's band_stop this far into a transmission (#121), 0 none */
static unsigned band_stops;

static float rnd01(void) {
    rnd = rnd * 1103515245u + 12345u;
    return ((rnd >> 8) & 0xFFFF) / 65536.0f;
}

/* The mode (#224): the one in use, what radio_set_tx_mode set for the transmission (-1 none), the base's as it keyed,
 * and the calls: none while keyed */
static int32_t    mode_in_use = radio_mode_usb_dig;
ComputedParamInt *cfg_cur_mode = (ComputedParamInt *)&mode_in_use;
static int        tx_mode_set = -1, mode_at_key = -1, mode_calls;
static bool       mode_on_air;

int32_t cparam_i_get(const ComputedParamInt *p) {
    return *(const int32_t *)p;
}

void radio_set_tx_mode(int mode) {
    tx_mode_set = mode;
    mode_calls++;
    mode_on_air |= base.modem;
}

int radio_tx_mode(void) {
    return tx_mode_set;
}

radio_state_t radio_get_state(void) {
    return base.modem ? RADIO_TX : RADIO_RX;
}

bool radio_get_modem(void) {
    return base.modem;
}

void radio_set_modem(bool on) {
    if (on && !base.modem) {
        base.key_ns = atomic_load(&virt_ns);
        mode_at_key = tx_mode_set >= 0 ? tx_mode_set : mode_in_use;
    }
    base.modem = on;
}

static int32_t dial = 3573000;

int32_t radio_tx_freq(void) {
    return dial;
}

void radio_set_tx_freq(int32_t f) {
    (void)f;
}

void radio_set_pwr(float w) {
    base.pwr = w;
}

uint32_t radio_caps(void) {
    return sc->alc_db > 0.0f ? HW_CAP_TX_LEVEL : HW_CAP_TX_LEVEL | HW_CAP_TX_NO_ALC;
}

unsigned radio_band_stops(void) {
    return band_stops;
}

const char *radio_base_ver_str(void) {
    return base.ver ? base.ver : "1.0.8";
}

/* The X6200's AIF1 DA0: down to a whole step, as ALSA sets it (audio.c mixer_db) */
float audio_set_play_vol(float db) {
    float d = db > 24.0f ? 24.0f : db < -120.0f ? -120.0f : db;

    base.codec_db = floorf(d / 0.75f + 1e-4f) * 0.75f;
    return base.codec_db;
}

void audio_gain_db(int16_t *buf, size_t n, float g, int16_t *out) {
    float k = powf(10.0f, g / 20.0f);

    for (size_t i = 0; i < n; i++) out[i] = (int16_t)lrintf(fmaxf(-32767.0f, fminf(32767.0f, buf[i] * k)));
}

void audio_gain_db_transition(int16_t *buf, size_t n, float g1, float g2, int16_t *out) {
    for (size_t i = 0; i < n; i++) {
        float k = powf(10.0f, (g1 + (g2 - g1) * i / n) / 20.0f);

        out[i] = (int16_t)lrintf(fmaxf(-32767.0f, fminf(32767.0f, buf[i] * k)));
    }
}

/* The FT8 tone at 0.8 of full scale (gfsk.c) at the default level: what the stock X6200 is driven with */
#define TONE_AMP    (32767.0f * 0.8f)
#define DEFAULT_RMS (TONE_AMP / sqrtf(2.0f) * powf(10.0f, -9.4f / 20.0f))

/* The drive of the last 3.2 s, a 50 ms tick each, for readings that come late */
#define DRIVE_HIST 64

static float    drive_hist[DRIVE_HIST];
static unsigned drive_ticks;

/* gdyuldin's base gives its full gain once the power is enough to measure the band by. On the bench's FT8 0.2 W until the
 * first 0.5 dB, then 0.4 W a fifth of a second later */
#define COLD_OFF_W 0.26f

/* The drive the readings show now */
static float drive_read(void) {
    return drive_hist[(drive_ticks - 1 - (unsigned)lrintf(sc->lag_s / 0.05f)) % DRIVE_HIST];
}

static float set_w(void) {
    return base.pwr > 0.0f ? base.pwr : setting;
}

/* gdyuldin's base as it holds the power (Guru-RF/X6200-Baseband 02dfac38, App/app_alc.c), 50 ms of it. The slow
 * limiter comes down while the power is over 1.03 times the setting, goes up again while it is under 0.97 and stays
 * between the two, from one transmission to the next too; the fast one leaves 1.05 times the setting. The ALC it
 * reports is what the lower of them takes off, with what is still over the setting: its square root, 10 for 16 dB */
static void base_limit(void) {
    float set  = set_w();
    float in   = set * powf(10.0f, (drive_read() - sc->knee_db) / 10.0f);
    float fast = fminf(1.0f, 1.05f * set / in);
    float left, db;

    for (int ms = 0; ms < 50; ms++) {
        float g = base.slow, p = in * fminf(g * g, fast);

        if (p > 1.03f * set) base.slow += (g * sqrtf(set / p) - g) / 50.0f;
        if (p < 0.97f * set) base.slow += (1.0f - g) / (p < 0.05f * set ? 10000.0f : 1000.0f);
    }
    left          = fminf(base.slow * base.slow, fast);
    base.held_w   = in * left;
    db            = -10.0f * log10f(left) + fmaxf(0.0f, 10.0f * log10f(base.held_w / set));
    base.held_alc = fminf(10.0f, floorf(100.0f * sqrtf(db / 16.0f) + 0.5f) / 10.0f);
}

/* One reading of the base: what it puts out for the drive, after the key, at the band's top */
static void base_reading(void) {
    float s     = (atomic_load(&virt_ns) - base.key_ns) / 1e9f;
    float set   = set_w();
    float drive = drive_read() - (base.cold ? sc->cold_db : 0.0f);
    float p     = drive >= sc->knee_db ? set : set * powf(10.0f, (drive - sc->knee_db) / 10.0f);

    if (sc->limiter) p = base.held_w;
    if (p >= COLD_OFF_W) base.cold = false;

    if (sc->reach_w > 0.0f && p > sc->reach_w) p = sc->reach_w;
    if (sc->ramp_w_s > 0.0f) p = fminf(p, floorf(s * sc->ramp_w_s * 10.0f) / 10.0f);
    p *= sc->over > 0.0f ? sc->over : 1.0f;
    p += sc->noise_w * (2.0f * rnd01() - 1.0f);
    reading_alc = sc->alc_share > 0.0f && rnd01() < sc->alc_share ? sc->alc : sc->limiter ? base.held_alc : 0.0f;
    if (sc->alc_db > 0.0f) reading_alc = fminf(10.0f, fmaxf(reading_alc, (drive - sc->knee_db) * sc->alc_db));
    if (sc->spike_s > 0.0f && s >= sc->spike_s && (!tx.spiked || s < sc->spike_s + sc->spike_for_s)) {
        if (sc->spike_alc > 0.0f) reading_alc = sc->spike_alc;
        else p = sc->spike_w;
        tx.spiked = true;
    }
    reading_pwr = p > 0.0f ? floorf(p * 10.0f + 1e-4f) / 10.0f : 0.0f;
    reading_id++;

    if (s >= 2.0f && tx.at2 < 0.0f) tx.at2 = reading_pwr;
    if (s >= 1.5f) {
        tx.min = fminf(tx.min, reading_pwr);
        tx.max = fmaxf(tx.max, reading_pwr);
    }
    if (s >= 12.64f - 3.0f) {
        tx.sum_last += reading_pwr;
        tx.n_last++;
    }
}

bool tx_info_refresh(uint8_t *s, float *alc, float *pwr, float *swr) {
    if (*s == reading_id) return false;
    *s = reading_id;
    if (alc) *alc = reading_alc;
    if (pwr) *pwr = reading_pwr;
    if (swr) *swr = 1.1f;
    return true;
}

void tx_info_set_length(float s) {
    (void)s;
}

/* 50 ms on: the base driven at drive_db, a reading */
static void base_tick(float drive_db) {
    static unsigned ticks;

    atomic_fetch_add(&virt_ns, 50000000ULL);
    drive_hist[drive_ticks++ % DRIVE_HIST] = drive_db;
    if (base.modem && sc->limiter) base_limit();
    if (base.modem && ++ticks % (unsigned)(sc->read_every > 0 ? sc->read_every : 1) == 0) base_reading();
    if (trace.n < TRACE_MAX) {
        trace.drive[trace.n] = drive_db;
        trace.alc[trace.n]   = reading_alc;
        trace.pwr[trace.n++] = reading_pwr;
    }
}

/* The audio goes out in real time: the clock moves on by it, the base reads 20 times a second */
int audio_play(int16_t *buf, size_t n) {
    static uint64_t carry_ns;
    float           k = powf(10.0f, base.codec_db / 20.0f);
    double          sum = 0.0;

    for (size_t i = 0; i < n; i++) {
        float v = buf[i] * k;

        if (fabsf(v) > 32767.0f) {
            v = copysignf(32767.0f, v);
            base.clipped = tx.clipped = true;
        }
        sum += (double)v * v;
    }
    base.drive_db = 10.0f * log10f((float)(sum / n) / (DEFAULT_RMS * DEFAULT_RMS) + 1e-12f);
    tx.top_drive  = fmaxf(tx.top_drive, base.drive_db);

    carry_ns += (uint64_t)n * 1000000000ULL / AUDIO_PLAY_RATE;
    while (carry_ns >= 50000000ULL) {
        carry_ns -= 50000000ULL;
        base_tick(base.drive_db);
        trace.audio = trace.n;
        if (base.modem && stop_at_s > 0.0f && (atomic_load(&virt_ns) - base.key_ns) / 1e9f >= stop_at_s) {
            band_stops++;       /* as band_stop: the count, then the modem bit */
            base.modem = false;
        }
    }
    return (int)n;
}

/* The queue plays out, keyed still: the readings of its audio come after the last block was handed over */
void audio_play_wait(void) {
    for (int i = 0; i < (int)lrintf(sc->lag_s / 0.05f); i++) base_tick(-99.0f);
}

/* ---- The transmissions -------------------------------------------------------------------------------------- */

#define FT8_SAMPLES (AUDIO_PLAY_RATE * 1264 / 100)    /* 12.64 s */

static int16_t ft8[FT8_SAMPLES];

/* XARA's key after the other station's QRT (code 3): keyed in silence while that station identifies (9 to 12 blank
 * words, 2.7-3.6 s), then its own CW ID, here 2.6 s of tone */
#define ID_SAMPLES (AUDIO_PLAY_RATE * 26 / 10)

static int16_t idkey[AUDIO_PLAY_RATE * 4 + ID_SAMPLES];

/* What a transmission sends (scenario_t.audio): the apps' own synthesis (src/ft8/gfsk.c) with any message, and PSK31's
 * envelope (psk_tx.c mod_fill), whose level goes to nothing and back at each reversal */
typedef enum { AUDIO_TONE, AUDIO_FT8, AUDIO_FT4, AUDIO_FT2, AUDIO_PSK, AUDIO_KINDS } audio_t;

static struct {
    int16_t *pcm;
    uint32_t n;
} audio[AUDIO_KINDS];

static void audio_make(void) {
    static const struct {
        int   symbols, tones;
        float bt, period;
    } ftx[AUDIO_KINDS] = {
        [AUDIO_FT8] = {79, 8, FT8_SYMBOL_BT, 0.160f},   /* 12.64 s */
        [AUDIO_FT4] = {105, 4, FT4_SYMBOL_BT, 0.048f},  /* 5.04 s */
        [AUDIO_FT2] = {105, 4, FT4_SYMBOL_BT, 0.024f},  /* 2.52 s */
    };

    for (uint32_t i = 0; i < FT8_SAMPLES; i++)
        ft8[i] = (int16_t)lrintf(TONE_AMP * sinf(2.0f * (float)M_PI * TX_PLAYER_AUDIO_HZ * i / AUDIO_PLAY_RATE));
    audio[AUDIO_TONE].pcm = ft8;
    audio[AUDIO_TONE].n   = FT8_SAMPLES;
    for (int k = AUDIO_FT8; k <= AUDIO_FT2; k++) {
        uint8_t sym[128];

        for (int i = 0; i < ftx[k].symbols; i++) sym[i] = (uint8_t)(rnd01() * ftx[k].tones);
        audio[k].pcm = gfsk_synth(sym, ftx[k].symbols, TX_PLAYER_AUDIO_HZ, ftx[k].bt, ftx[k].period, AUDIO_PLAY_RATE,
                                  &audio[k].n);
    }

    static int16_t psk[FT8_SAMPLES];
    const uint32_t bit  = AUDIO_PLAY_RATE * 32 / 1000;      /* 31.25 a second */
    float          sign = 1.0f;
    bool           one  = false;

    for (uint32_t i = 0; i < FT8_SAMPLES; i++) {
        if (i % bit == 0) one = rnd01() < 0.6f;
        psk[i] = (int16_t)lrintf(TONE_AMP * sinf(2.0f * (float)M_PI * TX_PLAYER_AUDIO_HZ * i / AUDIO_PLAY_RATE)
                                 * sign * (one ? 1.0f : cosf((float)M_PI * (i % bit) / bit)));
        if (!one && i % bit == bit - 1) sign = -sign;
    }
    audio[AUDIO_PSK].pcm = psk;
    audio[AUDIO_PSK].n   = FT8_SAMPLES;
}

/* A new row of transmissions: the scenario's radio, base and level */
static void start(const scenario_t *s) {
    sc          = s;
    setting     = s->pwr;
    base        = (typeof(base)){.cold = s->cold_db > 0.0f, .slow = 1.0f};
    zero_w_said = 0;
    rnd         = 1;
    params.ft8_output_gain_offset.x = s->start_db;
    dial       += 1000;     /* another frequency: nothing left of the scenario before */
    if (s->cold_db > 0.0f || s->knee_db > 6.0f) base.ver = "1.2.4-rfg4";
    if (s->ver) base.ver = s->ver;
    params_str_set(&params.ft8_output_gain_base, radio_base_ver_str());     /* start_db was found on it */
}

/* One transmission, or one such key; the base starts from 0 W, as after each move */
static void send(void) {
    tx = (typeof(tx)){.at2 = -1.0f, .min = 99.0f, .top_drive = -99.0f};
    trace.n = trace.audio = 0;
    base.drive_db = -99.0f;
    for (int i = 0; i < DRIVE_HIST; i++) drive_hist[i] = -99.0f;
    if (sc->quiet_s > 0.0f) {
        uint32_t quiet = (uint32_t)(sc->quiet_s * AUDIO_PLAY_RATE);

        memset(idkey, 0, quiet * sizeof(int16_t));
        memcpy(idkey + quiet, ft8, ID_SAMPLES * sizeof(int16_t));
        tx_player_play(idkey, quiet + ID_SAMPLES, 1325, tx_player_base_gain_offset(), NULL, NULL);
    } else {
        tx_player_play(audio[sc->audio].pcm, audio[sc->audio].n, 1325, tx_player_base_gain_offset(), NULL, NULL);
    }
    atomic_fetch_add(&virt_ns, 2360000000ULL);      /* the rest of the slot */
}

typedef struct {
    float first_at2, last_at2;      /* the power 2 s in, first and last transmission */
    float lowest;                   /* the lowest power read after 1.5 s, all transmissions */
    float level_top, level_end;     /* the learned level: the highest, and after the last */
    float drive_top;                /* the most the base was driven with, dB from the default's */
    int   clipped;                  /* transmissions whose audio went over the codec's full scale */
    int   zero_w;                   /* "TX 0 W" said */
    int   short_txs;                /* transmissions whose last 3 s averaged under 90 % of the setting */
} result_t;

static result_t run(const scenario_t *s, bool verbose) {
    result_t r = {.lowest = 99.0f, .level_top = -99.0f, .drive_top = -99.0f};

    start(s);
    if (verbose) printf("  %s\n", s->name);
    for (int i = 0; i < s->txs; i++) {
        float before = params.ft8_output_gain_offset.x;

        send();

        float last = tx.n_last ? tx.sum_last / tx.n_last : 0.0f;

        if (i == 0) r.first_at2 = tx.at2;
        r.last_at2  = tx.at2;
        r.lowest    = fminf(r.lowest, tx.min);
        r.level_top = fmaxf(r.level_top, params.ft8_output_gain_offset.x);
        r.drive_top = fmaxf(r.drive_top, tx.top_drive);
        r.clipped  += tx.clipped;
        r.short_txs += last < 0.9f * fminf(s->pwr, s->reach_w > 0.0f ? s->reach_w : s->pwr);
        if (verbose && (i < 4 || i == s->txs - 1 || i % 10 == 9))
            printf("      tx %2d: level %6.1f -> %6.1f dB, power 2 s in %.1f W, %.1f-%.1f W, last 3 s %.2f W%s\n",
                   i + 1, before, params.ft8_output_gain_offset.x, tx.at2, tx.min, tx.max, last,
                   tx.clipped ? ", clipped" : "");
    }
    r.level_end = params.ft8_output_gain_offset.x;
    r.zero_w    = zero_w_said;
    return r;
}

/* The same, and what tx_player logged meanwhile (its stderr) in log */
static result_t run_logged(const scenario_t *s, bool verbose, char *log, size_t size) {
    FILE    *t     = tmpfile();
    int      saved = dup(2);
    result_t r;

    fflush(stderr);
    dup2(fileno(t), 2);
    r = run(s, verbose);
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    rewind(t);
    log[fread(log, 1, size - 1, t)] = 0;
    fclose(t);
    return r;
}

/* tx_player's line for each key that moved the level: how many, and whether each decided only in the audio after its
 * silence (blocks of 2048 samples, the first TX_LEVEL_QUIET_BLOCKS of sound after it not counted), every window at
 * most a fast step up */
static int level_lines(const char *log, int silent_want, int *bad) {
    int n = 0;

    *bad = 0;
    for (const char *l = log; (l = strstr(l, "tx_player: level ")); l++) {
        float from, to;
        int   windows, blocks, silent;

        if (sscanf(l, "tx_player: level %f -> %f dB, %d windows decided in %d blocks, %d of them silent", &from, &to,
                   &windows, &blocks, &silent) != 5) {
            (*bad)++;
            continue;
        }
        n++;
        *bad += silent != silent_want || windows > (blocks - silent - TX_LEVEL_QUIET_BLOCKS) / TX_LEVEL_WINDOW_BLOCKS
             || to - from > windows * TX_LEVEL_UP_FAST_DB + 0.01f;
    }
    return n;
}

/* ---- gdyuldin's base (#591) ---------------------------------------------------------------------------------- */

/* The raises of the drive in the last transmission. Those less than a second apart are one climb: 0.5 dB each half
 * second for seven seconds was #591 */
typedef struct {
    int   raises;
    float most_db;      /* the most in one raise */
    float climb_s;      /* the longest climb, from its first raise to its last */
    float top_db;       /* the most the base was driven over where the transmission began */
} climbs_t;

static climbs_t climbs(void) {
    climbs_t c = {0};
    float    raise = 0.0f;
    int      first = -99, last = -99;

    for (int i = 3; i < trace.audio - 2; i++) {     /* its first and last block have the waveform's own ramps */
        float up = trace.drive[i] - trace.drive[i - 1];

        c.top_db = fmaxf(c.top_db, trace.drive[i] - trace.drive[2]);
        if (up < 0.03f) continue;
        if (i - last > 2) {     /* else the same one, its ramp over two points */
            c.raises++;
            raise = 0.0f;
        }
        if (i - last > 20) first = i;
        last      = i;
        raise    += up;
        c.most_db = fmaxf(c.most_db, raise);
        c.climb_s = fmaxf(c.climb_s, (last - first) * 0.05f);
    }
    return c;
}

/* The lowest power read for the audio from from_s into the last transmission to to_s (0: to its last block) */
static float air_min(float from_s, float to_s) {
    int   lag = (int)lrintf(sc->lag_s / 0.05f);
    int   end = to_s > 0.0f ? (int)lrintf(to_s / 0.05f) : trace.audio - 2;
    float w   = 99.0f;

    for (int i = (int)lrintf(from_s / 0.05f); i < end && i + lag < trace.n; i++) w = fminf(w, trace.pwr[i + lag]);
    return w;
}

static void say(bool verbose, int k) {
    climbs_t c = climbs();

    if (verbose)
        printf("      tx %2d: level then %5.2f dB, %.1f W at first, %.1f W at the end, %d raises, at most %.2f dB, the "
               "longest climb %.1f s\n", k, params.ft8_output_gain_offset.x, air_min(0.3f, 0.8f),
               air_min(trace.audio * 0.05f - 0.6f, 0.0f), c.raises, c.most_db, c.climb_s);
}

/* The bench's radio of #591: an X6200 on gdyuldin's 1.2.4-rfg4, a 50 ohm dummy load, 2.0 W set, read by the GUI. Its
 * FT8 over at 14.074 MHz read 0.2 W for 2.5 s, then 1 dB a second up to 1.4 W from 10 s on; the FT4 over 40 s later
 * began at 0.3 W again and got to 0.6 W. The loop as it was does the same on this model, value for value within a
 * reading's step */
#define OURS .pwr = 2.0f, .knee_db = 7.14f, .lag_s = 0.85f

static void ours_bench(bool verbose) {
    static const scenario_t ft8_cold = {.name = "gdyuldin's base (#591), FT8 at 2 W", OURS, .cold_db = 2.0f,
                                        .audio = AUDIO_FT8};
    static const scenario_t ft4 = {.name = "the same, FT4", OURS, .audio = AUDIO_FT4};
    static const scenario_t ft2 = {.name = "the same, FT2 (2.52 s)", OURS, .audio = AUDIO_FT2};
    climbs_t c;
    float    end;

    if (verbose) printf("  %s\n", ft8_cold.name);
    start(&ft8_cold);
    send();
    say(verbose, 1);
    c = climbs();
    check(c.climb_s < 1.0f, "%s: no climb a second long in the first transmission (%.1f s, %d raises)", ft8_cold.name,
          c.climb_s, c.raises);
    check(air_min(5.5f, 0.0f) >= 1.8f, "%s: the first at the setting from 5.5 s on (never under %.1f W)", ft8_cold.name,
          air_min(5.5f, 0.0f));
    send();
    say(verbose, 2);
    c = climbs();
    check(air_min(0.3f, 0.0f) >= 1.8f && c.top_db <= 0.5f, "%s: the second there from its start (never under %.1f W, the "
          "drive up %.2f dB)", ft8_cold.name, air_min(0.3f, 0.0f), c.top_db);

    /* As on the bench: FT4 after FT8, the level theirs both */
    sc = &ft4;
    send();
    say(verbose, 3);
    check(air_min(0.3f, 0.0f) >= 1.8f, "%s after it: from its start (never under %.1f W)", ft4.name, air_min(0.3f, 0.0f));

    if (verbose) printf("  %s\n", ft4.name);
    start(&ft4);
    send();
    say(verbose, 1);
    c   = climbs();
    end = air_min(4.4f, 0.0f);
    check(c.climb_s < 1.0f && end >= 1.4f, "%s: the first transmission up to %.1f W, no climb a second long (%.1f s)",
          ft4.name, end, c.climb_s);
    send();
    say(verbose, 2);
    check(air_min(0.3f, 0.0f) >= end, "%s: the second no lower than that (%.1f W)", ft4.name, air_min(0.3f, 0.0f));
    send();
    say(verbose, 3);
    check(air_min(0.3f, 0.0f) >= 1.8f, "%s: the third at the setting from its start (%.1f W)", ft4.name,
          air_min(0.3f, 0.0f));

    /* Over before a step up can be read in it: the next one goes on with the step */
    if (verbose) printf("  %s\n", ft2.name);
    start(&ft2);
    for (int i = 1; i <= 6; i++) {
        send();
        say(verbose, i);
    }
    check(air_min(0.3f, 0.0f) >= 1.8f, "%s: at the setting by the sixth (%.1f W)", ft2.name, air_min(0.3f, 0.0f));
}

/* The drive a second before the end of the last transmission, over where it began */
static float drive_end(void) {
    return trace.drive[trace.audio - 20] - trace.drive[2];
}

/* The seconds the last transmission was driven over where it began */
static float drive_up_s(void) {
    int n = 0;

    for (int i = 3; i < trace.audio - 2; i++) n += trace.drive[i] - trace.drive[2] > 0.3f;
    return n * 0.05f;
}

/* The most the last transmission's drive rose from one second to the next: PSK's own swings are averaged out */
static float rise_a_second(void) {
    float most = 0.0f, was = 0.0f;

    for (int s = 0; (s + 1) * 20 <= trace.audio - 2; s++) {
        float sum = 0.0f;

        for (int i = 0; i < 20; i++) sum += powf(10.0f, trace.drive[s * 20 + i] / 10.0f);
        if (s > 0) most = fmaxf(most, 10.0f * log10f(sum / was));
        was = sum;
    }
    return most;
}

/* What the measured steps leave alone: a base that gives no more (#126), a stray reading, a level that varies, and
 * another base, dial or power */
static void ours_bounds(bool verbose) {
    static const scenario_t steady = {.name = "a steady 0.4 W of the 2 W whatever the drive, FT8", OURS, .reach_w = 0.4f,
                                      .audio = AUDIO_FT8};
    static const scenario_t half = {.name = "1.0 W of the 2 W at most, FT8", OURS, .reach_w = 1.0f, .audio = AUDIO_FT8};
    static const scenario_t edge = {.name = "0.6 W of 1 W at most, on the edge of two readings, 2.5 a second, FT8",
                                    .pwr = 1.0f, .knee_db = 7.14f, .reach_w = 0.6f, .lag_s = 0.85f, .noise_w = 0.02f,
                                    .read_every = 8, .audio = AUDIO_FT8};
    static const scenario_t ft8_at = {.name = "gdyuldin's base, FT8", OURS, .audio = AUDIO_FT8};
    static const scenario_t ft2 = {.name = "gdyuldin's base, FT2", OURS, .audio = AUDIO_FT2};
    static const scenario_t psk = {.name = "gdyuldin's base, PSK31", OURS, .audio = AUDIO_PSK};
    static const scenario_t psk_needy = {.name = "Xiegu's base, a radio that needs 2 dB over the default, PSK31",
                                         .pwr = 2.0f, .knee_db = 2.0f, .lag_s = 0.85f, .audio = AUDIO_PSK};
    climbs_t c;
    int      raises = 0;
    float    top = 0.0f, up_s = 0.0f, left = 0.0f, level;

    if (verbose) printf("  %s\n", steady.name);
    start(&steady);
    for (int i = 1; i <= 10; i++) {
        send();
        say(verbose && i < 3, i);
        c      = climbs();
        raises = c.raises > raises ? c.raises : raises;
        top    = fmaxf(top, c.top_db);
        up_s   = fmaxf(up_s, drive_up_s());
        left   = fmaxf(left, fabsf(drive_end()));
    }
    check(raises <= 1 && top <= TX_LEVEL_STEP_MAX_DB + 0.1f, "%s: no climb, at most one step in a transmission (%d, up "
          "%.1f dB)", steady.name, raises, top);
    check(up_s <= 3.0f && left < 0.05f && fabsf(params.ft8_output_gain_offset.x) < 0.05f, "%s: the step back after "
          "%.1f s, the level %.1f dB after 10", steady.name, up_s, params.ft8_output_gain_offset.x);

    if (verbose) printf("  %s\n", half.name);
    start(&half);
    for (int i = 1; i <= 2; i++) {
        send();
        say(verbose, i);
    }
    level = params.ft8_output_gain_offset.x;
    check(air_min(0.3f, 0.0f) >= 0.9f, "%s: the second there from its start (never under %.1f W)", half.name,
          air_min(0.3f, 0.0f));
    for (int i = 3; i <= 30; i++) send();
    check(level <= 6.2f && fabsf(params.ft8_output_gain_offset.x - level) < 0.05f, "%s: the level %.1f dB after 2, %.1f "
          "after 30", half.name, level, params.ft8_output_gain_offset.x);

    if (verbose) printf("  %s\n", edge.name);
    start(&edge);
    for (int i = 1; i <= 100; i++) send();
    say(verbose, 100);
    check(params.ft8_output_gain_offset.x <= 6.2f, "%s: the level %.1f dB after 100", edge.name,
          params.ft8_output_gain_offset.x);

    /* Any PWR: found in the first transmission, there from the start of the next */
    static const float pwrs[] = {0.5f, 1.0f, 5.0f, 7.0f};

    for (size_t i = 0; i < sizeof(pwrs) / sizeof(pwrs[0]); i++) {
        scenario_t s = ft8_at;

        s.pwr = pwrs[i];
        start(&s);
        send();
        c = climbs();
        send();
        check(c.climb_s < 1.0f && air_min(0.3f, 0.0f) >= s.pwr - 0.15f && params.ft8_output_gain_offset.x < 8.0f,
              "%s at %.1f W: no climb a second long, the second there from its start (never under %.1f W), the level "
              "%.1f dB", s.name, s.pwr, air_min(0.3f, 0.0f), params.ft8_output_gain_offset.x);
    }

    /* One stray reading a transmission, wherever it comes: nothing moves at the setting, the level is found all the
     * same under it */
    int   moved = 0, n = 0;
    float low = 99.0f, high = -99.0f, end = 99.0f;

    for (int k = 0; k < 2 * 2 * 3 * 24; k++) {
        static const float w[] = {0.0f, 4.9f, 9.9f};
        scenario_t         s   = ft8_at;

        s.read_every = k & 1 ? 8 : 1;
        s.knee_db    = k & 2 ? 7.14f : -6.0f;
        s.start_db   = k & 2 ? 7.0f : 0.0f;
        s.spike_w    = w[k / 4 % 3];
        s.spike_s    = 1.5f + 0.35f * (k / 12);
        start(&s);
        send();
        n++;
        moved += climbs().raises > 0 || fabsf(drive_end()) > 0.05f
              || fabsf(params.ft8_output_gain_offset.x - s.start_db) > 0.05f;
        if (!(k & 2)) continue;
        s.start_db = 0.0f;
        start(&s);
        send();
        low  = fminf(low, params.ft8_output_gain_offset.x);
        high = fmaxf(high, params.ft8_output_gain_offset.x);
        end  = fminf(end, air_min(trace.audio * 0.05f - 0.6f, 0.0f));
    }
    check(moved == 0, "one stray reading (0, 4.9 or 9.9 W) in a transmission at the setting: the drive moved in %d of %d",
          moved, n);
    check(low >= 6.0f && high <= 8.0f && end >= 1.8f, "one in the first transmission on gdyuldin's base: the level %.1f to "
          "%.1f dB all the same, its end never under %.1f W", low, high, end);

    /* A level that varies: the half-second steps as they were, up to where they went, kept only once it is found */
    if (verbose) printf("  %s\n", psk.name);
    start(&psk);
    send();
    say(verbose, 1);
    c = climbs();
    check(rise_a_second() <= 1.5f && c.top_db >= 5.0f && c.top_db <= 5.8f && params.ft8_output_gain_offset.x == 0.0f,
          "%s: at most %.1f dB a second, %.2f dB up at the end, the level then %.1f dB", psk.name, rise_a_second(),
          c.top_db, params.ft8_output_gain_offset.x);
    if (verbose) printf("  %s\n", psk_needy.name);
    start(&psk_needy);
    for (int i = 1; i <= 3; i++) {
        send();
        say(verbose, i);
    }
    level = params.ft8_output_gain_offset.x;
    check(level >= 2.0f && level <= 4.5f, "%s: found, %.1f dB", psk_needy.name, level);

    /* What gdyuldin's base needed is not for another one, nor what no base is known of; its own version keeps it */
    start(&ft8_at);
    send();
    level = params.ft8_output_gain_offset.x;
    send();
    check(level >= 6.0f && fabsf(trace.drive[2] - level) < 0.1f, "%s: the next one from the level found, %.1f dB",
          ft8_at.name, trace.drive[2]);

    static const scenario_t xiegu = {.name = "Xiegu's base after it", .pwr = 2.0f, .knee_db = -6.0f, .lag_s = 0.85f,
                                     .audio = AUDIO_FT8};

    sc       = &xiegu;
    base.ver = "1.0.8";
    send();
    check(tx.top_drive < 0.3f && fabsf(params.ft8_output_gain_offset.x) < 0.05f
              && !strcmp(params.ft8_output_gain_base.x, "1.0.8"),
          "%s: from the default again, at most %.1f dB, the level %.1f dB", xiegu.name, tx.top_drive,
          params.ft8_output_gain_offset.x);

    scenario_t down = xiegu;

    down.start_db = -3.0f;
    start(&down);
    params_str_set(&params.ft8_output_gain_base, "");
    send();
    check(fabsf(params.ft8_output_gain_offset.x + 3.0f) < 0.05f, "a level under the default of a base not known: kept "
          "(%.1f dB)", params.ft8_output_gain_offset.x);

    /* FT2's step up that could not be read is for the next one like it only */
    float with, other, moved_pwr, own, after_own;

    start(&ft2);
    send();
    send();
    with = trace.drive[2];
    start(&ft2);
    send();
    dial += 7000;
    send();
    other = trace.drive[2];
    start(&ft2);
    send();
    setting = 5.0f;
    send();
    moved_pwr = trace.drive[2];
    start(&ft2);
    send();
    tx_player_set_pwr(ft2.pwr);     /* a beacon's or a TUNE's own, the same as PWR */
    send();
    own = trace.drive[2];
    tx_player_set_pwr(0.0f);
    send();
    after_own = trace.drive[2];
    check(with >= 5.9f && fabsf(other) < 0.1f && fabsf(moved_pwr) < 0.1f && fabsf(own) < 0.1f
              && fabsf(after_own - with) < 0.1f,
          "%s: the next one from %.1f dB, from %.1f on another dial, %.1f at another PWR, %.1f at an app's own power and "
          "%.1f after that", ft2.name, with, other, moved_pwr, own, after_own);

    /* That step, and then nothing came out at all: from the default, without the step */
    static const scenario_t dead = {.name = "", OURS, .reach_w = 0.05f, .audio = AUDIO_FT2};

    start(&ft2);
    send();
    sc = &dead;
    send();
    sc = &ft2;
    send();
    check(zero_w_said == 1 && fabsf(trace.drive[2]) < 0.1f, "%s: after one that read 0 W all along the next from %.1f dB",
          ft2.name, trace.drive[2]);

    /* FT8's last block fades out: the window it cuts into, with one reading so far, decides nothing. Judged as a
     * varying signal's it stepped the drive up, for the next transmission to find. A whole window before it */
    static int16_t fade[2048];
    tx_level_t     l;
    float          d = 0.0f;

    for (int i = 0; i < 2048; i++) fade[i] = (int16_t)(ft8[i] * (2047 - i) / 2048);
    tx_level_start(&l, 2.0f);
    l.power_hold = true;
    for (int i = 0; i < 60; i++) {
        d += fabsf(tx_level_block(&l, true, i == 33 || i == 36 || i == 50, 0.3f, 0.0f));
        tx_level_audio(&l, i < 59 ? ft8 + (i % 8) * 2048 : fade, 2048);
    }
    d += fabsf(tx_level_block(&l, true, false, 0.0f, 0.0f));
    check(d == 0.0f && l.level_n == 0 && l.windows == 1, "one reading in the window that the fading last block cuts into: the drive moved "
          "by %.2f dB", d);

    /* Stopped by the radio with the step made: nothing kept (#121) */
    start(&ft8_at);
    stop_at_s = 4.0f;
    send();
    stop_at_s = 0.0f;
    check(params.ft8_output_gain_offset.x == 0.0f, "%s stopped by the radio 4 s in: the level stays at %.1f dB",
          ft8_at.name, params.ft8_output_gain_offset.x);
}

/* ---- gdyuldin's base from 1.2.4-rfg8 on ---------------------------------------------------------------------- */

/* The bench's X6200 on 1.2.4-rfg8, which takes the audio 8 dB louder, 1.0 W set, FT8 at 14.074 MHz: the +6.90 dB kept
 * was rfg7's, so the transmission began at the default, and read 1.0 W and ALC 1.8 from its start to its end. On rfg7
 * the default gave 0.2 W, and +6.97 dB 0.9 W, with ALC 0 */
#define RFG8 .pwr = 1.0f, .knee_db = -0.52f, .lag_s = 0.85f, .limiter = true, .ver = "1.2.4-rfg8"
#define RFG7 .pwr = 1.0f, .knee_db = 6.98f, .lag_s = 0.85f, .ver = "1.2.4-rfg7"

/* The most ALC read for the audio from from_s into the last transmission on, to to_s (0: to its last block) */
static float air_alc(float from_s, float to_s) {
    int   lag = (int)lrintf(sc->lag_s / 0.05f);
    int   end = to_s > 0.0f ? (int)lrintf(to_s / 0.05f) : trace.audio - 2;
    float a   = 0.0f;

    for (int i = (int)lrintf(from_s / 0.05f); i < end && i + lag < trace.n; i++) a = fmaxf(a, trace.alc[i + lag]);
    return a;
}

static void rfg8_bench(bool verbose) {
    static const scenario_t ft8 = {.name = "1.2.4-rfg8, FT8 at 1 W", RFG8, .start_db = 6.9f, .audio = AUDIO_FT8};
    static const scenario_t rfg7 = {.name = "1.2.4-rfg7, FT8 at 1 W", RFG7, .audio = AUDIO_FT8};
    int   moved = 0;
    float level;

    if (verbose) printf("  %s\n", ft8.name);
    start(&ft8);
    params_str_set(&params.ft8_output_gain_base, "1.2.4-rfg7");
    send();
    say(verbose, 1);
    level = params.ft8_output_gain_offset.x;
    check(tx.top_drive < 0.1f && air_min(0.3f, 1.0f) >= 0.99f && fabsf(air_alc(0.3f, 1.0f) - 1.8f) < 0.05f,
          "%s: rfg7's +6.9 dB not applied, the drive at most %.1f dB: %.1f W and ALC %.1f at first, as on the bench",
          ft8.name, tx.top_drive, air_min(0.3f, 1.0f), air_alc(0.3f, 1.0f));
    check(level > -1.0f && level < -0.1f && air_alc(8.0f, 0.0f) < TX_LEVEL_ALC_SHOWS && air_min(8.0f, 0.0f) >= 0.9f
              && !strcmp(params.ft8_output_gain_base.x, "1.2.4-rfg8"),
          "%s: down until the ALC is under 1 (%.1f, %.1f W), the level %.2f dB kept as rfg8's", ft8.name,
          air_alc(8.0f, 0.0f), air_min(8.0f, 0.0f), level);
    for (int i = 2; i <= 30; i++) {
        send();
        say(verbose && i < 4, i);
        moved += fabsf(trace.drive[2] - level) > 0.05f || climbs().raises > 0 || fabsf(drive_end()) > 0.05f
              || fabsf(params.ft8_output_gain_offset.x - level) > 0.01f || air_alc(0.3f, 0.0f) >= TX_LEVEL_ALC_SHOWS;
    }
    check(moved == 0, "%s: the next 29 begin at that level and stay there, the ALC under 1 (%d not)", ft8.name, moved);

    /* Any PWR, FT8 a little into its limiter and FT4 4 dB: down to where the ALC is under 1, and no step up again for
     * the up to 3 % less that the base holds then (4.8 W of 5, 6.7 of 7) */
    static const float pwrs[] = {0.5f, 2.0f, 5.0f, 7.0f};

    for (int k = 0; k < 2 * 4; k++) {
        scenario_t s = ft8;
        float      low = 99.0f, alc = 0.0f;
        int        raises = 0;

        s.name     = k & 1 ? "1.2.4-rfg8, FT4" : "1.2.4-rfg8, FT8";
        s.audio    = k & 1 ? AUDIO_FT4 : AUDIO_FT8;
        s.knee_db  = k & 1 ? -4.0f : -0.52f;
        s.pwr      = pwrs[k / 2];
        s.start_db = 0.0f;
        start(&s);
        for (int i = 1; i <= 8; i++) send();
        level = params.ft8_output_gain_offset.x;
        for (int i = 9; i <= 20; i++) {
            send();
            raises += climbs().raises;
            low     = fminf(low, air_min(0.3f, 0.0f));
            alc     = fmaxf(alc, air_alc(0.3f, 0.0f));
        }
        check(level < -0.1f && fabsf(level - s.knee_db) < 0.4f && fabsf(params.ft8_output_gain_offset.x - level) < 0.01f
                  && raises == 0 && alc < TX_LEVEL_ALC_SHOWS && low >= 0.97f * s.pwr - 0.15f,
              "%s at %.1f W, %.1f dB into the limiter at the default: the level %.2f dB after 8, %.2f after 20, %d "
              "raises, ALC %.1f, never under %.1f W", s.name, s.pwr, -s.knee_db, level,
              params.ft8_output_gain_offset.x, raises, alc, low);
    }

    /* Short of the setting it climbs as before, on rfg7 whatever its ALC reads: nothing, 10 once, 1.8 all along */
    static const scenario_t needy = {.name = "1.2.4-rfg8 where the band needs 3 dB more, FT8", .pwr = 1.0f,
                                     .knee_db = 3.0f, .lag_s = 0.85f, .limiter = true, .ver = "1.2.4-rfg8",
                                     .audio = AUDIO_FT8};

    start(&needy);
    send();
    say(verbose, 1);
    send();
    level = params.ft8_output_gain_offset.x;
    check(level >= 2.4f && level <= 3.2f && air_min(0.3f, 0.0f) >= 0.8f && air_alc(0.3f, 0.0f) < TX_LEVEL_ALC_SHOWS,
          "%s: up to %.1f dB, never under %.1f W in the second", needy.name, level, air_min(0.3f, 0.0f));
    for (int k = 0; k < 3; k++) {
        static const char *alc[] = {"0", "10 in one reading", "1.8 in all"};
        scenario_t         s     = rfg7;
        float              first;

        s.spike_s   = k == 1 ? 5.0f : 0.0f;
        s.spike_alc = 10.0f;
        s.alc       = 1.8f;
        s.alc_share = k == 2 ? 1.0f : 0.0f;
        start(&s);
        send();
        first = air_min(0.3f, 1.0f);
        send();
        level = params.ft8_output_gain_offset.x;
        check(fabsf(first - 0.2f) < 0.05f && level >= 6.5f && level <= 7.5f && air_min(0.3f, 0.0f) >= 0.9f,
              "%s, ALC %s: %.1f W at the default, up to %.2f dB and never under %.1f W in the second", s.name, alc[k],
              first, level, air_min(0.3f, 0.0f));
    }
}

/* Which bases the ALC counts on, and what it does not do there */
static void rfg8_bounds(void) {
    static const scenario_t rfg8 = {.name = "1.2.4-rfg8, FT8", RFG8, .audio = AUDIO_FT8};
    static const struct {
        const char *ver;
        bool        down;
    } vers[] = {{"1.0.8", false}, {"1.2.4", false}, {"1.2.4-rfg0", false}, {"1.2.4-rfg7", false}, {"?", false},
                {"1.2.4-rfg8", true}, {"1.2.4-rfg9", true}, {"1.2.4-rfg10", true}};

    for (size_t i = 0; i < sizeof(vers) / sizeof(vers[0]); i++) {
        scenario_t s = rfg8;

        s.ver = vers[i].ver;
        start(&s);
        for (int k = 0; k < 3; k++) send();
        check(vers[i].down ? params.ft8_output_gain_offset.x < -0.1f : params.ft8_output_gain_offset.x == 0.0f,
              "a base that reports %s, 1 W and ALC 1.8 at the default: the level %.2f dB", vers[i].ver,
              params.ft8_output_gain_offset.x);
    }

    /* A stray ALC of 10 in each transmission, wherever it comes, one reading or 0.3 s of them, 20 readings a second or
     * 3: nothing moves at the setting, on rfg7 either */
    int moved = 0, n = 0;

    for (int k = 0; k < 2 * 2 * 2 * 24; k++) {
        static const scenario_t rfg7 = {.name = "", RFG7, .start_db = 7.2f, .audio = AUDIO_FT8};
        scenario_t              s    = k & 1 ? rfg7 : rfg8;

        if (!(k & 1)) s.start_db = -0.6f;
        s.read_every  = k & 2 ? 6 : 1;
        s.spike_for_s = k & 4 ? 0.3f : 0.0f;
        s.spike_alc   = 10.0f;
        s.spike_s     = 1.5f + 0.35f * (k / 8);
        start(&s);
        send();
        n++;
        moved += climbs().raises > 0 || fabsf(drive_end()) > 0.05f
              || fabsf(params.ft8_output_gain_offset.x - s.start_db) > 0.05f;
    }
    check(moved == 0, "a stray ALC of 10 in a transmission at the setting, on rfg8 and rfg7: the drive moved in %d of "
          "%d", moved, n);

    /* An ALC that is not the drive's in every reading (#123): on rfg8 a step under the setting at most, which the next
     * transmission without it makes up for (at 0.1 W no reading tells), and never down to "TX 0 W" */
    static const float pwrs[] = {0.1f, 0.2f, 0.5f, 1.0f, 5.0f};

    for (size_t i = 0; i < sizeof(pwrs) / sizeof(pwrs[0]); i++) {
        scenario_t clean = rfg8, stray = rfg8;
        float      low = 99.0f;

        clean.pwr = stray.pwr = pwrs[i];
        clean.start_db  = -0.6f;
        stray.alc       = 10.0f;
        stray.alc_share = 1.0f;
        start(&clean);
        send();
        sc = &stray;
        send();
        sc = &clean;
        for (int k = 0; k < 2; k++) send();
        low = air_min(0.3f, 0.0f);
        check(zero_w_said == 0 && low >= 0.88f * pwrs[i] - 0.1f && params.ft8_output_gain_offset.x > -1.4f,
              "%s at %.1f W, after one with ALC 10 all along: %.1f W in the second, the level %.2f dB, \"TX 0 W\" %d "
              "times", rfg8.name, pwrs[i], low, params.ft8_output_gain_offset.x, zero_w_said);
    }

    /* The power held under the setting, with an ALC (a high SWR, an amplifier's ALC line): less drive is no help */
    static const scenario_t held = {.name = "1.2.4-rfg8, 0.6 W of 1 W with ALC 5, FT8", .pwr = 1.0f, .knee_db = -0.52f,
                                    .reach_w = 0.6f, .alc = 5.0f, .alc_share = 1.0f, .lag_s = 0.85f,
                                    .ver = "1.2.4-rfg8", .txs = 10, .audio = AUDIO_FT8};
    result_t r = run(&held, false);

    check(fabsf(r.level_end) < 0.05f, "%s: the level %.2f dB after 10", held.name, r.level_end);

    /* An ALC that no drive takes away: down to the floor (tx_player.c LEARNED_MIN_DB), and held there */
    static const scenario_t bottom = {.name = "1.2.4-rfg8, ALC 5 whatever the drive, FT8", .pwr = 1.0f,
                                      .knee_db = -80.0f, .alc = 5.0f, .alc_share = 1.0f, .lag_s = 0.85f,
                                      .ver = "1.2.4-rfg8", .start_db = -30.0f, .txs = 20, .audio = AUDIO_FT8};

    r = run(&bottom, false);
    check(fabsf(r.level_end + 42.0f) < 0.01f && r.zero_w == 0, "%s: the level %.1f dB after 20", bottom.name,
          r.level_end);

    /* 0.1 W, whose reading is 0.0 W from 3 % under on */
    scenario_t least = rfg8;

    least.pwr = 0.1f;
    least.txs = 20;
    r = run(&least, false);
    check(r.level_end > -1.0f && r.level_end < -0.1f && r.zero_w == 0, "%s at 0.1 W: the level %.2f dB after 20",
          rfg8.name, r.level_end);

    /* The readings alone, 3 % under 7 W, where the base stops: no step up. A signal that varies (PSK, OFDM) reads that
     * too, as the base holds its peaks, and its ALC comes and goes with them: in most readings of two windows in a row
     * it counts, and again two windows after a step was read */
    static const struct {
        const char *name;
        bool        constant;
        float       alc[3];     /* its readings, in turn */
        int         silence;    /* a block of silence each so many, 0 none: one window at most between two */
        int         steps;      /* down in 130 blocks */
    } reads[] = {{"a constant level, ALC 0", true, {0.0f, 0.0f, 0.0f}, 0, 0},
                 {"one that varies, ALC 0", false, {0.0f, 0.0f, 0.0f}, 0, 0},
                 {"one that varies, ALC 2 in two readings of three", false, {0.0f, 2.0f, 2.0f}, 0, 2},
                 {"one that varies, ALC 10 in one of three", false, {10.0f, 0.0f, 0.0f}, 0, 0},
                 {"one that varies, ALC 2, a silence after each window", false, {2.0f, 2.0f, 2.0f}, 34, 0}};

    for (size_t k = 0; k < sizeof(reads) / sizeof(reads[0]); k++) {
        tx_level_t l;
        int        down = 0, up = 0;

        tx_level_start(&l, 7.0f);
        l.power_hold = l.alc_follows = true;
        for (int i = 0; i < 130; i++) {
            bool  sound = reads[k].silence == 0 || i % reads[k].silence != 0;
            float d     = tx_level_block(&l, sound, true, 6.7f, reads[k].alc[i % 3]);

            down += d < 0.0f;
            up   += d > 0.0f;
            if (reads[k].constant) tx_level_audio(&l, ft8 + (i % 8) * 2048, 2048);
        }
        check(down == reads[k].steps && up == 0, "1.2.4-rfg8, 6.7 W of 7 read, %s: %d steps down in 6 s and %d up",
              reads[k].name, down, up);
    }
}

int main(int argc, char **argv) {
    bool verbose = argc > 1 && !strcmp(argv[1], "-v");

    audio_make();

    static const scenario_t bench = {"the bench X6200 into a dummy load, 7 W, up in about 1 s", 7.0f, -6.0f, 0, 7.0f,
                                     0, 0, 0, 0, 0.0f, 30};
    static const scenario_t ceiling = {"#126's radio: the learned level at the codec's top, 33.4 dB", 7.0f, -6.0f, 0,
                                       7.0f, 0, 0, 0, 0, 33.4f, 30};
    static const scenario_t ramp = {"the power up in 3.5 s at 7 W (0.1 W steps, 2 W a second)", 7.0f, -6.0f, 0, 2.0f,
                                    0, 0, 0, 0, 0.0f, 40};
    static const scenario_t reach = {"7 W asked, 6 W the most on this band, readings +-0.15 W", 7.0f, -6.0f, 6.0f, 7.0f,
                                     0, 0, 0.15f, 0, 0.0f, 60};
    static const scenario_t pickup = {"RF picked up on 80 m: ALC 10 in 40 % of the readings, 7 W", 7.0f, -6.0f, 0,
                                      7.0f, 10.0f, 0.4f, 0, 0, 0.0f, 30};
    static const scenario_t pickup2 = {"the same at 2 W, ALC 6 in two thirds of the readings", 2.0f, -6.0f, 0, 2.0f,
                                       6.0f, 0.67f, 0, 0, 0.0f, 30};
    static const scenario_t needy = {"a radio that needs 4 dB over the default (#16), 5 W", 5.0f, 4.0f, 0, 5.0f, 0, 0,
                                     0.05f, 0, 0.0f, 20};
    static const scenario_t needy_slow = {"the same, its power up in 2.5 s (2 W a second)", 5.0f, 4.0f, 0, 2.0f, 0, 0,
                                          0.05f, 0, 0.0f, 20};
    static const scenario_t knocked = {"a level knocked 16 dB down (#16), 5 W", 5.0f, -6.0f, 0, 5.0f, 0, 0, 0, 0,
                                       -16.0f, 10};
    static const scenario_t overread = {"the power read 30 % over, 5 W", 5.0f, -6.0f, 0, 5.0f, 0, 0, 0, 1.3f, 0.0f, 30};
    static const scenario_t reach_slow = {"7 W asked, 6 W on this band, readings +-0.15 W 2.5 a second", 7.0f, -6.0f,
                                          6.0f, 7.0f, 0, 0, 0.15f, 0, 0.0f, 100, 8};
    static const scenario_t hover = {"the power a hair under 7 W (6.95), readings +-0.1 W 2.5 a second", 7.0f, -6.0f,
                                     6.95f, 7.0f, 0, 0, 0.1f, 0, 0.0f, 300, 8};
    static const scenario_t needy_noisy = {"a radio that needs 4 dB over the default, readings +-0.1 W 2.5 a second",
                                           5.0f, 4.0f, 0, 7.0f, 0, 0, 0.1f, 0, 0.0f, 40, 8};
    static const scenario_t needy_reach = {"the same, 4.5 W the most at 5 W asked", 5.0f, 4.0f, 4.5f, 7.0f, 0, 0,
                                           0.1f, 0, 0.0f, 40, 8};

    result_t r;

    printf("The level across transmissions: FT8 on the X6200, then an X6100, and XARA's keys with silence\n");
    r = run(&bench, verbose);
    check(r.first_at2 >= 6.9f && r.lowest >= 6.9f, "%s: %.1f W from the first, never under %.1f W", bench.name,
          r.first_at2, r.lowest);
    check(fabsf(r.level_end) <= 0.5f && r.clipped == 0, "%s: the level stays at %.1f dB, the audio unclipped",
          bench.name, r.level_end);

    r = run(&ceiling, verbose);
    check(r.clipped == 0, "%s: no transmission clipped in the codec (%d did)", ceiling.name, r.clipped);
    check(r.level_end <= 9.5f && r.drive_top <= 9.5f, "%s: the level %.1f dB, the drive at most %.1f dB over the default",
          ceiling.name, r.level_end, r.drive_top);
    check(r.lowest >= 6.9f, "%s: still 7 W, never under %.1f W", ceiling.name, r.lowest);

    r = run(&ramp, verbose);
    check(r.level_top <= 9.5f && r.clipped == 0, "%s: the level at most %.1f dB, %d clipped", ramp.name, r.level_top,
          r.clipped);
    check(r.short_txs == 0, "%s: every transmission ends at the setting (%d short)", ramp.name, r.short_txs);

    r = run(&reach, verbose);
    check(r.level_top <= 9.5f && r.clipped == 0, "%s: the level at most %.1f dB, %d clipped", reach.name, r.level_top,
          r.clipped);
    check(r.short_txs == 0, "%s: every transmission ends at the band's 6 W (%d short)", reach.name, r.short_txs);

    r = run(&pickup, verbose);
    check(r.zero_w == 0 && r.lowest >= 6.9f, "%s: never under %.1f W, \"TX 0 W\" %d times", pickup.name, r.lowest,
          r.zero_w);
    check(r.short_txs == 0, "%s: no transmission short (%d)", pickup.name, r.short_txs);

    r = run(&pickup2, verbose);
    check(r.zero_w == 0 && r.lowest >= 1.9f, "%s: never under %.1f W, \"TX 0 W\" %d times", pickup2.name, r.lowest,
          r.zero_w);

    r = run(&needy, verbose);
    check(r.last_at2 >= 4.9f, "%s: %.1f W 2 s in from the second transmission on", needy.name, r.last_at2);
    check(r.short_txs <= 1, "%s: at most the first short (%d)", needy.name, r.short_txs);

    r = run(&needy_slow, verbose);
    check(r.level_end >= 3.5f && r.level_end <= 5.0f && r.short_txs <= 1,
          "%s: the level %.1f dB, where the power comes, %d short", needy_slow.name, r.level_end, r.short_txs);

    r = run(&knocked, verbose);
    check(r.last_at2 >= 4.9f && r.short_txs <= 1, "%s: back at %.1f W, %d short", knocked.name, r.last_at2,
          r.short_txs);

    /* The radio stopped the transmission 6 s in, moved outside the amateur bands (#121): what it climbed is not kept */
    static const scenario_t knocked1 = {"the same, one transmission", 5.0f, -6.0f, 0, 5.0f, 0, 0, 0, 0, -16.0f, 1, 0};
    r = run(&knocked1, verbose);
    float climbed = r.level_end;
    stop_at_s = 6.0f;
    r = run(&knocked1, verbose);
    stop_at_s = 0.0f;
    check(climbed > -16.0f && r.level_end == -16.0f, "%s, stopped by the radio 6 s in: the level stays at %.1f dB "
          "(%.1f dB without the stop)", knocked1.name, r.level_end, climbed);

    r = run(&overread, verbose);
    check(r.zero_w == 0 && r.short_txs <= 2, "%s: the level comes down to where the reading fits, %d short, "
          "\"TX 0 W\" %d times", overread.name, r.short_txs, r.zero_w);

    /* The readings' noise and 0.1 W steps against the steps up: none kept that brought nothing, a needed one kept */
    r = run(&reach_slow, verbose);
    check(r.level_top <= 0.5f && r.short_txs == 0, "%s: the level at most %.1f dB, %d short", reach_slow.name,
          r.level_top, r.short_txs);

    r = run(&hover, verbose);
    check(r.level_end <= 0.5f && r.short_txs == 0, "%s: the level %.1f dB after 300, %d short", hover.name, r.level_end,
          r.short_txs);

    r = run(&needy_noisy, verbose);
    check(r.level_end >= 3.5f && r.level_end <= 4.5f && r.short_txs <= 1, "%s: the level %.1f dB, %d short",
          needy_noisy.name, r.level_end, r.short_txs);

    r = run(&needy_reach, verbose);
    check(r.level_end >= 3.0f && r.level_end <= 4.5f && r.short_txs <= 1, "%s: the level %.1f dB, %d short",
          needy_reach.name, r.level_end, r.short_txs);

    /* An X6100's ALC follows the drive: the level settles where it reads about 1 */
    static const scenario_t x6100 = {.name = "an X6100 (its ALC 0.6 a dB over the knee), 5 W", .pwr = 5.0f,
                                     .knee_db = -6.0f, .start_db = -8.0f, .txs = 10, .alc_db = 0.6f};
    r = run(&x6100, verbose);
    check(r.level_end >= -4.75f && r.level_end <= -3.5f && r.short_txs <= 1, "%s: the level %.1f dB, ALC about 1, "
          "%d short", x6100.name, r.level_end, r.short_txs);

    /* XARA's keys after the other station's QRT: the silence before its CW ID is not a power short of the setting.
     * It moved the level up 0.5 dB a window, kept for every app: on the X6100 towards where the ALC reads 3, on the
     * X6200 to the codec's top. The readings come half a second late */
    static const scenario_t id_x6100 = {.name = "the same, XARA's keys with 3 s of silence before the CW ID",
                                        .pwr = 5.0f, .knee_db = -6.0f, .start_db = -4.0f, .txs = 30, .quiet_s = 3.0f,
                                        .alc_db = 0.6f, .lag_s = 0.5f};
    r = run(&id_x6100, verbose);
    check(r.level_top <= -3.5f && r.level_end >= -4.5f, "%s: the level %.1f dB after %d, at most %.1f dB",
          id_x6100.name, r.level_end, id_x6100.txs, r.level_top);

    /* Their audio still counts: from 2.5 dB under, they bring the level up to where the ALC reads about 1 */
    static const scenario_t id_low = {.name = "the same, from 2.5 dB under", .pwr = 5.0f, .knee_db = -6.0f,
                                      .start_db = -6.5f, .txs = 30, .quiet_s = 3.0f, .alc_db = 0.6f, .lag_s = 0.5f};
    static char             log[16384];
    int                     bad, silent = (int)(id_low.quiet_s * AUDIO_PLAY_RATE) / 2048;

    r = run_logged(&id_low, verbose, log, sizeof(log));
    check(r.level_end >= -4.75f && r.level_end <= -3.5f, "%s: the level %.1f dB after %d", id_low.name, r.level_end,
          id_low.txs);
    /* What the bench reads in the GUI's log: before, about 7 windows of such a key were decided, 4 in its silence */
    int lines = level_lines(log, silent, &bad);
    check(lines > 0 && bad == 0, "%s: %d keys logged the level they moved, each with its %d blocks of silence and "
          "windows decided only in the audio after them (%d not)", id_low.name, lines, silent, bad);

    static const scenario_t id_x6200 = {.name = "the bench X6200, XARA's keys with 3.6 s of silence before the CW ID",
                                        .pwr = 7.0f, .knee_db = -6.0f, .ramp_w_s = 7.0f, .txs = 30, .quiet_s = 3.6f,
                                        .lag_s = 0.5f};
    r = run(&id_x6200, verbose);
    check(r.level_top <= 0.5f && r.level_end >= -0.5f, "%s: the level %.1f dB after %d, at most %.1f dB",
          id_x6200.name, r.level_end, id_x6200.txs, r.level_top);

    /* The mode (#224): an app in LSB or USB (SSTV, RTTY, WeFax keep the radio's) goes out in LSB-D or USB-D, without
     * the base's compressor, and the mode is back after the unkey; a data mode, CW and FM as they are, and a TUNE's
     * own USB-D (tune_tx.c sets it before and puts it back after) left to it */
    static const scenario_t one = {.name = "one transmission", .pwr = 5.0f, .knee_db = -6.0f, .txs = 1,
                                   .alc_db = 0.6f};
    static const struct {
        const char *name;
        int         in_use, set_before, keyed;
    } modes[] = {
        {"LSB (SSTV on 40 m, RTTY)", radio_mode_lsb, -1, radio_mode_lsb_dig},
        {"USB (SSTV on 20 m, WeFax, RTTY in USB)", radio_mode_usb, -1, radio_mode_usb_dig},
        {"USB-D (FT8)", radio_mode_usb_dig, -1, radio_mode_usb_dig},
        {"LSB-D", radio_mode_lsb_dig, -1, radio_mode_lsb_dig},
        {"CW", radio_mode_cw, -1, radio_mode_cw},
        {"FM", radio_mode_nfm, -1, radio_mode_nfm},
        {"a TUNE in LSB, in its own USB-D", radio_mode_lsb, radio_mode_usb_dig, radio_mode_usb_dig},
    };

    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        bool changed = modes[i].set_before < 0 && modes[i].keyed != modes[i].in_use;

        mode_in_use = modes[i].in_use;
        tx_mode_set = modes[i].set_before;
        mode_at_key = -1;
        mode_calls  = 0;
        mode_on_air = false;
        run(&one, false);
        check(mode_at_key == modes[i].keyed && !mode_on_air && tx_mode_set == modes[i].set_before
              && mode_calls == (changed ? 2 : 0), "%s: keyed in mode %d (%d wanted), %d calls, none on the air: %s, "
              "after it %d", modes[i].name, mode_at_key, modes[i].keyed, mode_calls, mode_on_air ? "no" : "yes",
              tx_mode_set);
    }
    mode_in_use = radio_mode_usb_dig;
    tx_mode_set = -1;

    ours_bench(verbose);
    ours_bounds(verbose);
    rfg8_bench(verbose);
    rfg8_bounds();

    printf("TXLEVEL %s: %d of %d cases\n", good == cases ? "OK" : "FAILED", good, cases);
    return good == cases ? 0 : 1;
}
