/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */
#define _GNU_SOURCE

#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include <math.h>
#include <stdatomic.h>

#include <pulse/pulseaudio.h>
#include <pulse/rtclock.h>
#include <alsa/asoundlib.h>
#include <alsa/mixer.h>

#include "lvgl/lvgl.h"
#include "board.h"
#include "audio.h"
#include "meter.h"
#include "dsp.h"
#include "params/params.h"
#include "cfg/cfg_api.h"
#include "btaudio.h"
#include "audio_owner.h"
#include "radio.h"
#include "util.h"
#include "voice_eq.h"

#define AUDIO_RATE_MS   100
#define PA_CONNECT_TRIES 20     /* a second apart: PulseAudio still coming up, or x6100_daemon restarting it */

static pa_threaded_mainloop *mloop;
static pa_mainloop_api      *mlapi;
static pa_context           *ctx;

static pa_stream            *play_stm;
static char                 *play_device = BOARD_PA_SINK;

/* Local playback on the Bluetooth headphones (audio_play_bt_begin), per
 * thread: the TX players never see it, so TX audio always goes to the codec. */
static __thread pa_stream   *bt_stm = NULL;

static pa_stream            *capture_stm;
static char                 *capture_device = BOARD_PA_SOURCE;

static pa_stream            *monitor_stm = NULL;
static bool                 monitor_wanted; /* the Recorder window is open (audio_peak_watch) */

static float                peak_db = -60.0f;
static bool                 connected;      /* the context was READY once */

/* The apps' own streams (audio_user_*) and who has the speaker (audio_owner.h). owner_lock first, the mainloop's
 * lock inside it; the speaker's mode is set with owner_lock held, the radio's lock inside it (radio_set_play_mode) */
static pthread_mutex_t      owner_lock = PTHREAD_MUTEX_INITIALIZER;
static audio_owner_t        owner;
static audio_owner_out_t    owner_now = {AUDIO_PLAY_OFF, false};    /* as applied */
static pa_stream            *user_stm[AUDIO_USERS];
static pa_operation         *user_drain[AUDIO_USERS];
static bool                 listen_cut[AUDIO_USERS];    /* a key cut the listener since its begin */
static uint64_t             cut_ms[AUDIO_USERS];        /* when the last cut came (get_time) */
#define LISTEN_PIECE        1024    /* samples a write: a stream may never have room for a much bigger one */


/* On the mainloop thread, with its lock held */
static void on_state_change(pa_context *c, void *userdata) {
    pa_context_state_t st = pa_context_get_state(c);

    if (connected && (st == PA_CONTEXT_FAILED || st == PA_CONTEXT_TERMINATED)) {
        /* PulseAudio went away under us: every stream is dead, the receiver is silent and the
         * waterfall stands. Out, so x6100_daemon brings PulseAudio and us back. */
        LV_LOG_ERROR("PulseAudio gone (%s): exiting for a restart", pa_strerror(pa_context_errno(c)));
        fflush(stdout);
        fflush(stderr);
        _exit(AUDIO_EXIT_NO_SERVER);
    }
    pa_threaded_mainloop_signal(mloop, 0);
}

/* Connects ctx, trying PA_CONNECT_TRIES times a second apart; exits when PulseAudio never answers.
 * The wait needs the mainloop lock: without it pa_threaded_mainloop_wait() returns at once, and a
 * context that failed (no PulseAudio) had the old loop spinning on one core for ever. */
static void context_connect(void) {
    pa_threaded_mainloop_lock(mloop);
    for (int attempt = 1;; attempt++) {
        pa_context_state_t st = PA_CONTEXT_FAILED;

        ctx = pa_context_new(mlapi, "X6100 GUI");
        pa_context_set_state_callback(ctx, on_state_change, NULL);
        if (pa_context_connect(ctx, NULL, PA_CONTEXT_NOAUTOSPAWN, NULL) >= 0) {
            while ((st = pa_context_get_state(ctx)) != PA_CONTEXT_READY && st != PA_CONTEXT_FAILED &&
                   st != PA_CONTEXT_TERMINATED) {
                pa_threaded_mainloop_wait(mloop);
            }
        }
        if (st == PA_CONTEXT_READY) {
            break;
        }
        LV_LOG_ERROR("PulseAudio: %s (try %d of %d)", pa_strerror(pa_context_errno(ctx)), attempt, PA_CONNECT_TRIES);
        pa_context_unref(ctx);
        ctx = NULL;
        if (attempt >= PA_CONNECT_TRIES) {
            pa_threaded_mainloop_unlock(mloop);
            LV_LOG_ERROR("No PulseAudio: exiting for a restart");
            exit(AUDIO_EXIT_NO_SERVER);
        }
        pa_threaded_mainloop_unlock(mloop);
        sleep(1);
        pa_threaded_mainloop_lock(mloop);
    }
    connected = true;
    pa_threaded_mainloop_unlock(mloop);
}

/* The receiver's audio to the decoders and the recorders. A peek gives data, or a hole (no
 * buffer, a byte count: samples the server lost) that is still to be dropped, or nothing;
 * the hole goes on as silence so the decoders keep their timing (audit A19) */
static void read_callback(pa_stream *s, size_t nbytes, void *udata) {
    const void *buf = NULL;

    if (pa_stream_peek(s, &buf, &nbytes) < 0) {
        LV_LOG_WARN("Capture: %s", pa_strerror(pa_context_errno(ctx)));
        return;
    }
    if (nbytes == 0)
        return;
    if (buf) {
        dsp_put_audio_samples(nbytes / 2, (int16_t *) buf);
    } else {
        static int16_t silence[1024];

        for (size_t left = nbytes / 2; left; ) {
            size_t n = left < 1024 ? left : 1024;

            dsp_put_audio_samples(n, silence);
            left -= n;
        }
    }
    pa_stream_drop(s);
}

void audio_init() {
    audio_set_rec_vol(0.0f);
    audio_set_play_vol(0.0f);

    mloop = pa_threaded_mainloop_new();
    pa_threaded_mainloop_start(mloop);

    mlapi = pa_threaded_mainloop_get_api(mloop);
    context_connect();

    LV_LOG_USER("Connected");

    pa_buffer_attr  attr;

    pa_sample_spec  spec = {
        .format = PA_SAMPLE_S16NE,
        .channels = 1
    };

    memset(&attr, 0xff, sizeof(attr));
    int res;

    /* Play */

    spec.rate = AUDIO_PLAY_RATE,
    attr.fragsize = pa_usec_to_bytes(AUDIO_RATE_MS * PA_USEC_PER_MSEC, &spec);
    attr.tlength = attr.fragsize * 8;

    play_stm = pa_stream_new(ctx, "X6100 GUI Play", &spec, NULL);

    pa_threaded_mainloop_lock(mloop);
    /* DONT_MOVE: a Bluetooth device that connects must not take the radio audio. */
    res = pa_stream_connect_playback(play_stm, play_device, &attr, PA_STREAM_ADJUST_LATENCY | PA_STREAM_DONT_MOVE, NULL, NULL);
    if (res < 0) {
        LV_LOG_ERROR("pa_stream_connect_playback() failed: %s", pa_strerror(pa_context_errno(ctx)));
    }
    pa_threaded_mainloop_unlock(mloop);

    /* Capture */

    spec.rate = AUDIO_CAPTURE_RATE,
    attr.fragsize = attr.tlength = pa_usec_to_bytes(AUDIO_RATE_MS * PA_USEC_PER_MSEC, &spec);

    capture_stm = pa_stream_new(ctx, "X6100 GUI Capture", &spec, NULL);

    pa_threaded_mainloop_lock(mloop);
    pa_stream_set_read_callback(capture_stm, read_callback, NULL);
    res = pa_stream_connect_record(capture_stm, capture_device, &attr, PA_STREAM_ADJUST_LATENCY | PA_STREAM_DONT_MOVE);
    if (res < 0) {
        LV_LOG_ERROR("pa_stream_connect_record() failed: %s", pa_strerror(pa_context_errno(ctx)));
    }
    pa_threaded_mainloop_unlock(mloop);
}

void audio_mixer_setup(radio_base_ver_t base_ver) {
    int res;
    // overall level
    res = system("amixer sset 'Headphone',0 63,63"); // max output level
    // Play level from app to radio (for FT8)
    res = system("amixer sset 'AIF1 DA0',0 160,160");

    // capture audio from radio
    res = system("amixer sset 'Mic1',0 0,0 cap");
    // mic boost
#ifdef BOARD_X6200
    res = system("amixer sset 'Mic1 Boost',0 0");     /* as the stock X6200 GUI sets it */
#else
    if (base_ver.rev >= 12) {
        // no need for mic boost on r12 and later
        res = system("amixer sset 'Mic1 Boost',0 0");
    } else {
        res = system("amixer sset 'Mic1 Boost',0 1");
    }
#endif
    // disable capturing from mixer
    res = system("amixer sset 'Mixer',0 nocap");
    res = system("amixer sset 'ADC Gain',0 3");
    res = system("amixer sset 'AIF1 AD0',0 160,160");
    res = system("amixer sset 'AIF1 AD0 Stereo',0 'Mix Mono'"); // Another option - Sum Mono
    res = system("amixer sset 'AIF1 Data Digital ADC',0 cap");
}

static pa_stream *cur_stm(void) {
    return bt_stm ? bt_stm : play_stm;
}

int audio_play(int16_t *samples_buf, size_t samples) {
    pa_stream *stm = cur_stm();

    while (true) {
        size_t size;

        pa_threaded_mainloop_lock(mloop);
        size = pa_stream_writable_size(stm);
        pa_threaded_mainloop_unlock(mloop);

        if (size >= (samples * 2)) {
            break;
        }

        usleep(1000);
    }

    pa_threaded_mainloop_lock(mloop);
    int res = pa_stream_write(stm, samples_buf, samples * 2, NULL, 0, PA_SEEK_RELATIVE);
    pa_threaded_mainloop_unlock(mloop);

    if (res < 0) {
        LV_LOG_ERROR("pa_stream_write() failed: %s", pa_strerror(pa_context_errno(ctx)));
    }

    return res;
}

/* Drops the queued audio, so a stop is immediate. */
void audio_play_flush() {
    pa_operation *op;

    pa_threaded_mainloop_lock(mloop);
    op = pa_stream_flush(cur_stm(), NULL, NULL);
    if (op) {
        pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(mloop);
}

void audio_play_wait() {
    pa_operation *op;
    int r;

    pa_threaded_mainloop_lock(mloop);
    op = pa_stream_drain(cur_stm(), NULL, NULL);
    pa_threaded_mainloop_unlock(mloop);

    if (!op) {
        return;     /* stream gone (headphones disconnected while playing) */
    }

    while (true) {
        pa_threaded_mainloop_lock(mloop);
        r = pa_operation_get_state(op);
        pa_threaded_mainloop_unlock(mloop);

        if (r == PA_OPERATION_DONE || r == PA_OPERATION_CANCELLED) {
            break;
        }

        usleep(1000);
    }

    pa_operation_unref(op);
}

static void on_stream_state(pa_stream *s, void *userdata) {
    pa_threaded_mainloop_signal(mloop, 0);
}

/* Local playback (voice message preview, recordings, alerts) into the
 * Bluetooth headphones while they replace the speaker, as SP2KMO's
 * audio_create_player_on() / bt_audio_playback_begin() in openx6100.
 * True: audio_play() from this thread goes to the headphones until
 * audio_play_bt_end(), and the caller must not set AUDIO_PLAY_ON.
 * False: no headphones, play on the speaker as before.
 * DONT_MOVE: if the headphones go away the stream ends, it never lands
 * on the codec (the modulator input). */
/* RX quiet in the headphones while a local sound plays there, as upstream does (SP2KMO): the
 * btaudio-ctl loopback ("Loopback from ...") into the same sink is muted, then unmuted.
 * Counted: muted from the first local playback (audio_play_bt_begin, a claim of audio_user_* on the headphones) to
 * the end of the last, so one ending never unmutes it under another. A GUI crash mid-play leaves it muted until
 * btaudio-ctl loads the loopback again (headphones reconnect) */
static int      loop_mute_refs;     /* with the mainloop locked */
static uint32_t loop_mute_sink;

/* The request in the userdata: the sink's index and the mute bit, so a quick mute and unmute keep their own */
static void loop_mute_cb(pa_context *c, const pa_sink_input_info *i, int eol, void *u) {
    uintptr_t req = (uintptr_t)u;

    if (eol || !i || i->sink != (uint32_t)(req >> 1) || !i->name || strncmp(i->name, "Loopback", 8)) {
        return;
    }
    pa_operation_unref(pa_context_set_sink_input_mute(c, i->index, (int)(req & 1), NULL, NULL));
}

/* With the mainloop locked */
static void loop_mute_set(uint32_t sink, bool mute) {
    uintptr_t req = ((uintptr_t)sink << 1) | (mute ? 1 : 0);

    pa_operation_unref(pa_context_get_sink_input_info_list(ctx, loop_mute_cb, (void *)req));
}

/* With the mainloop locked: one local playback more (d > 0, on the sink of s) or one less */
static void loop_mute_ref(pa_stream *s, int d) {
    if (d > 0) {
        if (loop_mute_refs++ == 0) {
            loop_mute_sink = pa_stream_get_device_index(s);
            loop_mute_set(loop_mute_sink, true);
        }
    } else if (loop_mute_refs > 0 && --loop_mute_refs == 0) {
        loop_mute_set(loop_mute_sink, false);
    }
}

#define STREAM_OPEN_LIMIT_US (3 * PA_USEC_PER_SEC)

/* The mainloop's timer at the end of stream_open's wait */
static void stream_open_late(pa_mainloop_api *a, pa_time_event *e, const struct timeval *tv, void *late) {
    (void)a; (void)e; (void)tv;
    *(bool *)late = true;
    pa_threaded_mainloop_signal(mloop, 0);
}

/* A playback stream on sink, ready, or NULL. With the mainloop locked */
static pa_stream *stream_open(const char *name, const char *sink, const pa_buffer_attr *attr) {
    pa_sample_spec    spec = { .format = PA_SAMPLE_S16NE, .rate = AUDIO_PLAY_RATE, .channels = 1 };
    pa_stream_state_t st = PA_STREAM_FAILED;
    pa_stream         *s = pa_stream_new(ctx, name, &spec, NULL);

    bool              late = false;
    pa_time_event     *limit;

    pa_stream_set_state_callback(s, on_stream_state, NULL);
    /* the wait has an end: a stream PulseAudio never readies (or never fails) would hold its caller, and with it
     * owner_lock and every app's sound, for ever */
    limit = pa_context_rttime_new(ctx, pa_rtclock_now() + STREAM_OPEN_LIMIT_US, stream_open_late, &late);
    if (pa_stream_connect_playback(s, sink, attr, PA_STREAM_ADJUST_LATENCY | PA_STREAM_DONT_MOVE, NULL, NULL) == 0) {
        while ((st = pa_stream_get_state(s)) == PA_STREAM_CREATING && !late) {
            pa_threaded_mainloop_wait(mloop);
        }
    }
    if (limit) {
        mlapi->time_free(limit);
    }
    pa_stream_set_state_callback(s, NULL, NULL);
    if (late) {
        LV_LOG_ERROR("Play on %s: not ready in %d s", sink, (int)(STREAM_OPEN_LIMIT_US / PA_USEC_PER_SEC));
    }
    if (st != PA_STREAM_READY) {
        LV_LOG_ERROR("Play on %s failed", sink);
        pa_stream_disconnect(s);
        pa_stream_unref(s);
        s = NULL;
    }
    return s;
}

/* Audio from a network client (the TCI server) into the codec, from the playing thread as audio_play_bt_begin:
 * 100 ms queued at most and playing from 60 ms, where play_stm queues 800 ms */
bool audio_play_lowlat_begin(void) {
    pa_sample_spec spec = { .format = PA_SAMPLE_S16NE, .rate = AUDIO_PLAY_RATE, .channels = 1 };
    pa_buffer_attr attr;

    if (bt_stm) {
        return false;
    }
    memset(&attr, 0xff, sizeof(attr));
    attr.tlength = pa_usec_to_bytes(100 * PA_USEC_PER_MSEC, &spec);
    attr.prebuf  = pa_usec_to_bytes(60 * PA_USEC_PER_MSEC, &spec);
    attr.minreq  = pa_usec_to_bytes(10 * PA_USEC_PER_MSEC, &spec);

    pa_threaded_mainloop_lock(mloop);
    bt_stm = stream_open("X6100 GUI Network voice", play_device, &attr);
    pa_threaded_mainloop_unlock(mloop);
    return bt_stm != NULL;
}

void audio_play_lowlat_end(void) {
    if (!bt_stm) {
        return;
    }
    pa_threaded_mainloop_lock(mloop);
    pa_stream_disconnect(bt_stm);
    pa_stream_unref(bt_stm);
    pa_threaded_mainloop_unlock(mloop);
    bt_stm = NULL;
}

/* The headset's mic on the air (the PTT key with a hands-free headset on a dongle, screen_main.c): recorded from its
 * source and written into the codec as it comes, both streams driven by the mainloop (mic_read_cb), as little queued
 * as the TCI's voice (audio_play_lowlat_begin). The base takes it while the modem is keyed. One at a time */
#define MIC_PIECE   32768   /* bytes a write at most (v0.3.15's bound on a write) */

static pa_stream    *mic_rec;
static pa_stream    *mic_play;
static atomic_bool   mic_lost;     /* the headset went away under it: the PTT key lets go (screen_main.c) */
static veq_t         mic_eq;       /* Settings > Bluetooth > MIC (TX): the EQ, and the meter the auto EQ learns from */
static veq_meter_t   mic_meter;
static atomic_bool   mic_voice;    /* the meter hears the voice now: the ALC readings count (screen_main.c) */

/* The level going to the radio, after the gain and the EQ, for the meter on the air (screen_main.c): fast up, slower
 * down; its top over the last MIC_PEAK_HOLD_S; and the gain, which the auto gain moves while the voice is on (F4OLI,
 * 13/12/2026: "s'adapte avec un très léger délai"), held in the pauses where it would only raise the noise */
#define MIC_PEAK_HOLD_S     2.0f
#define MIC_FALL_DB_S       20.0f
#define MIC_MEAN_S          1.0f      /* the meter's colour: the voice's mean, the ALC's measure, not each syllable */
#define MIC_AGC_DOWN_X      3.0f      /* down this much faster than up: a shout is cut before it is heard twice */
#define MIC_AGC_SHOUT_DB    20.0f     /* ...a shout: a block this far over the target; a voice's loud syllables reach +15 */
static _Atomic float mic_lvl_db  = MIC_METER_MIN_DB;
static _Atomic float mic_peak_db = MIC_METER_MIN_DB;
static _Atomic float mic_mean_db = MIC_METER_MIN_DB;   /* the voice's mean over the last MIC_MEAN_S, held in the pauses */
static _Atomic float mic_gain_db;
static float         mic_peak_age;    /* s */
static bool          mic_agc;
static float         mic_agc_tau;     /* s */
static double        mic_voice_sum;   /* the voice blocks' level after the gain, for the log (screen_main.c) */
static int           mic_voice_n;

static float block_db(const int16_t *x, size_t n) {
    double e = 0.0;

    for (size_t i = 0; i < n; i++) e += (double)x[i] * x[i];
    return n ? 10.0f * log10f((float)(e / n) / (32768.0f * 32768.0f) + 1e-12f) : MIC_METER_MIN_DB;
}

/* One block in (the headset's) and out (to the radio): the meter, and the auto gain for the next block */
static void mic_level_run(const int16_t *in, const int16_t *out, size_t n) {
    float dt   = (float)n / AUDIO_PLAY_RATE;
    float lvl  = block_db(out, n), shown = atomic_load(&mic_lvl_db), peak = atomic_load(&mic_peak_db);
    float in_db = block_db(in, n);
    bool  voice = in_db > mic_meter.floor_db + VEQ_VOICE_DB && in_db > VEQ_FLOOR_DBFS;

    shown = lvl > shown ? lvl : LV_MAX(lvl, shown - MIC_FALL_DB_S * dt);
    atomic_store(&mic_lvl_db, shown);
    mic_peak_age += dt;
    if (shown >= peak || mic_peak_age > MIC_PEAK_HOLD_S) {
        atomic_store(&mic_peak_db, shown);
        mic_peak_age = shown >= peak ? 0.0f : mic_peak_age;
    }
    if (voice) {
        float m = atomic_load(&mic_mean_db);

        atomic_store(&mic_mean_db, m + LV_MIN(dt / MIC_MEAN_S, 1.0f) * (lvl - m));
        mic_voice_sum += lvl;
        mic_voice_n++;
    }
    /* The auto gain adds up what goes to the radio against the target, the voice blocks' mean in dB as the log measures
     * it (screen_main.c), set against the ALC: that mean lands on the target. Aiming each block of 10 ms at it, with the
     * faster down on each loud syllable, held the voice 3-5 dB under (simulator, 14/12/2026) */
    if (mic_agc && voice) {
        float g = atomic_load(&mic_gain_db);
        float a = dt / mic_agc_tau * (lvl > MIC_TARGET_DB + MIC_AGC_SHOUT_DB ? MIC_AGC_DOWN_X : 1.0f);

        atomic_store(&mic_gain_db, LV_CLAMP(-20.0f, g + LV_MIN(a, 1.0f) * (MIC_TARGET_DB - lvl), 20.0f));
    } else if (!mic_agc) {
        atomic_store(&mic_gain_db, (float)param_i_get(cfg_bt_mic_gain));
    }
}

static void mic_read_cb(pa_stream *s, size_t nbytes, void *udata) {
    const void *buf = NULL;
    void       *out = NULL;
    size_t      n;

    if (pa_stream_peek(s, &buf, &nbytes) < 0 || nbytes == 0) {
        return;
    }
    if (buf) {
        /* The voice as the headset gives it, before the EQ: what the auto EQ makes up for */
        veq_meter_run(&mic_meter, buf, nbytes / 2);
        atomic_store(&mic_voice, mic_meter.hold && mic_meter.activity > 0.3f);
    }
    n = LV_MIN(LV_MIN(mic_play ? pa_stream_writable_size(mic_play) : 0, nbytes), MIC_PIECE) & ~(size_t)1;
    /* a hole (buf NULL) or no room: dropped, the voice stays on time */
    if (buf && n && pa_stream_begin_write(mic_play, &out, &n) == 0 && out) {
        n &= ~(size_t)1;
        /* Settings > Bluetooth > Mic gain and the EQ, read at each block: they change on the air */
        if (param_i_get(cfg_bt_mic_eq) == VEQ_OFF) {
            veq_set(&mic_eq, 0, 0, 0);
        } else {
            veq_set(&mic_eq, param_i_get(cfg_bt_mic_eq_bass), param_i_get(cfg_bt_mic_eq_mid),
                    param_i_get(cfg_bt_mic_eq_treble));
        }
        veq_run(&mic_eq, buf, out, n / 2, atomic_load(&mic_gain_db));
        mic_level_run(buf, out, n / 2);
        pa_stream_write(mic_play, out, n, NULL, 0, PA_SEEK_RELATIVE);
    }
    pa_stream_drop(s);
}

static void mic_state_cb(pa_stream *s, void *userdata) {
    pa_stream_state_t st = pa_stream_get_state(s);

    if (st == PA_STREAM_FAILED || st == PA_STREAM_TERMINATED) {
        atomic_store(&mic_lost, true);
    }
    pa_threaded_mainloop_signal(mloop, 0);
}

/* The source suspended under the stream, which stays READY: PulseAudio's Bluetooth module does it when the headset
 * closes its audio link and stays connected ("the remote end closed the stream", 16.1); no voice comes any more. A
 * stream made on a source already asleep is not told so this way (stream.c: only a READY stream is) */
static void mic_suspended_cb(pa_stream *s, void *userdata) {
    if (pa_stream_is_suspended(s) == 1) {
        atomic_store(&mic_lost, true);
    }
}

/* With the mainloop locked */
static void mic_close(void) {
    if (mic_rec) {
        pa_stream_set_read_callback(mic_rec, NULL, NULL);
        pa_stream_set_state_callback(mic_rec, NULL, NULL);
        pa_stream_set_suspended_callback(mic_rec, NULL, NULL);
        pa_stream_disconnect(mic_rec);
        pa_stream_unref(mic_rec);
        mic_rec = NULL;
    }
    if (mic_play) {
        pa_stream_disconnect(mic_play);
        pa_stream_unref(mic_play);
        mic_play = NULL;
    }
}

/* The record stream on the headset's source, ready, as stream_open readies a playback: its wait has an end too.
 * With the mainloop locked */
static bool mic_rec_open(const char *source) {
    pa_sample_spec    spec = { .format = PA_SAMPLE_S16NE, .rate = AUDIO_PLAY_RATE, .channels = 1 };
    pa_buffer_attr    attr;
    pa_stream_state_t st = PA_STREAM_FAILED;
    bool              late = false;
    pa_time_event     *limit;

    memset(&attr, 0xff, sizeof(attr));
    attr.fragsize = pa_usec_to_bytes(10 * PA_USEC_PER_MSEC, &spec);
    mic_rec = pa_stream_new(ctx, "X6100 GUI Headset mic", &spec, NULL);
    pa_stream_set_state_callback(mic_rec, mic_state_cb, NULL);
    pa_stream_set_suspended_callback(mic_rec, mic_suspended_cb, NULL);
    pa_stream_set_read_callback(mic_rec, mic_read_cb, NULL);
    limit = pa_context_rttime_new(ctx, pa_rtclock_now() + STREAM_OPEN_LIMIT_US, stream_open_late, &late);
    /* DONT_MOVE: the headset gone, the stream ends, never another source on the air */
    if (pa_stream_connect_record(mic_rec, source, &attr, PA_STREAM_ADJUST_LATENCY | PA_STREAM_DONT_MOVE) == 0) {
        while ((st = pa_stream_get_state(mic_rec)) == PA_STREAM_CREATING && !late) {
            pa_threaded_mainloop_wait(mloop);
        }
    }
    if (limit) {
        mlapi->time_free(limit);
    }
    if (st != PA_STREAM_READY) {
        LV_LOG_ERROR("Headset mic %s: %s", source, late ? "not ready in time" : "failed");
    }
    return st == PA_STREAM_READY;
}

static void mic_info_cb(pa_context *c, const pa_source_info *i, int eol, void *muted) {
    (void)c; (void)eol;
    if (i) {
        *(bool *)muted = i->mute || pa_cvolume_max(&i->volume) == PA_VOLUME_MUTED;
    }
    pa_threaded_mainloop_signal(mloop, 0);
}

/* A headset muted by its own button says so with a microphone gain of 0 (AT+VGM), which PulseAudio keeps as the
 * source's volume */
bool audio_mic_bt_muted(const char *source) {
    bool           muted = false, late = false;
    pa_operation  *op;
    pa_time_event *limit;

    pa_threaded_mainloop_lock(mloop);
    limit = pa_context_rttime_new(ctx, pa_rtclock_now() + STREAM_OPEN_LIMIT_US, stream_open_late, &late);
    op    = pa_context_get_source_info_by_name(ctx, source, mic_info_cb, &muted);
    while (op && pa_operation_get_state(op) == PA_OPERATION_RUNNING && !late) {
        pa_threaded_mainloop_wait(mloop);
    }
    if (op) {
        pa_operation_cancel(op);    /* late: its answer would come to a bool no longer there */
        pa_operation_unref(op);
    }
    if (limit) {
        mlapi->time_free(limit);
    }
    pa_threaded_mainloop_unlock(mloop);
    return muted;
}

bool audio_mic_bt_begin(const char *source) {
    pa_sample_spec spec = { .format = PA_SAMPLE_S16NE, .rate = AUDIO_PLAY_RATE, .channels = 1 };
    pa_buffer_attr attr;
    bool           ok = false;

    memset(&attr, 0xff, sizeof(attr));
    attr.tlength = pa_usec_to_bytes(100 * PA_USEC_PER_MSEC, &spec);
    attr.prebuf  = pa_usec_to_bytes(60 * PA_USEC_PER_MSEC, &spec);
    attr.minreq  = pa_usec_to_bytes(10 * PA_USEC_PER_MSEC, &spec);

    pa_threaded_mainloop_lock(mloop);
    if (!mic_rec && !mic_play) {
        atomic_store(&mic_lost, false);
        atomic_store(&mic_voice, false);
        veq_init(&mic_eq, AUDIO_PLAY_RATE);
        veq_fade_in(&mic_eq, 100);      /* the first syllable into the ALC: 17.9 W where 7 W was set (24/11) */
        veq_meter_init(&mic_meter, AUDIO_PLAY_RATE);
        atomic_store(&mic_gain_db, (float)param_i_get(cfg_bt_mic_gain));
        atomic_store(&mic_lvl_db, MIC_METER_MIN_DB);
        atomic_store(&mic_peak_db, MIC_METER_MIN_DB);
        atomic_store(&mic_mean_db, MIC_TARGET_DB);
        mic_peak_age  = 0.0f;
        mic_agc       = param_i_get(cfg_bt_mic_agc);
        mic_agc_tau   = param_i_get(cfg_bt_mic_agc_t) / 10.0f;
        mic_voice_sum = 0.0;
        mic_voice_n   = 0;
        mic_play = stream_open("X6100 GUI Headset mic", play_device, &attr);
        ok = mic_play && mic_rec_open(source);
        if (!ok) {
            mic_close();
        }
    }
    pa_threaded_mainloop_unlock(mloop);
    return ok;
}

void audio_mic_bt_end(void) {
    pa_threaded_mainloop_lock(mloop);
    mic_close();
    pa_threaded_mainloop_unlock(mloop);
}

bool audio_mic_bt_lost(void) {
    return atomic_load(&mic_lost);
}

bool audio_mic_bt_voice(void) {
    return atomic_load(&mic_voice);
}

float audio_mic_bt_mean_db(void) {
    return atomic_load(&mic_mean_db);
}

void audio_mic_bt_meter(float *level_db, float *peak_db, float *gain_db) {
    if (level_db) *level_db = atomic_load(&mic_lvl_db);
    if (peak_db) *peak_db = atomic_load(&mic_peak_db);
    if (gain_db) *gain_db = atomic_load(&mic_gain_db);
}

float audio_mic_bt_voice_db(void) {
    float db;

    pa_threaded_mainloop_lock(mloop);
    db = mic_voice_n ? (float)(mic_voice_sum / mic_voice_n) : MIC_METER_MIN_DB;
    pa_threaded_mainloop_unlock(mloop);
    return db;
}

bool audio_mic_bt_learn(int db[3], int *overs) {
    bool moved;

    pa_threaded_mainloop_lock(mloop);
    moved = !mic_rec && veq_learn(&mic_meter, db, overs);
    pa_threaded_mainloop_unlock(mloop);
    return moved;
}

/* audio_play without waiting: writes what fits and drops the rest, false when nothing fitted.
 * Not all or nothing: the server may cut the buffer to the prebuf size, and a stream that never
 * has room for a whole block never reaches its prebuf and never starts */
bool audio_play_if_room(int16_t *samples_buf, size_t samples) {
    pa_threaded_mainloop_lock(mloop);
    size_t bytes = LV_MIN(pa_stream_writable_size(cur_stm()), samples * 2) & ~(size_t)1;
    if (bytes) {
        pa_stream_write(cur_stm(), samples_buf, bytes, NULL, 0, PA_SEEK_RELATIVE);
    }
    pa_threaded_mainloop_unlock(mloop);
    return bytes > 0;
}

bool audio_play_bt_begin(void) {
    char              sink[128];
    pa_sample_spec    spec = { .format = PA_SAMPLE_S16NE, .rate = AUDIO_PLAY_RATE, .channels = 1 };
    pa_buffer_attr    attr;
    pa_stream         *s;

    if (bt_stm || !btaudio_hp_sink(sink, sizeof(sink))) {
        return false;
    }
    memset(&attr, 0xff, sizeof(attr));
    attr.tlength = pa_usec_to_bytes(AUDIO_RATE_MS * PA_USEC_PER_MSEC, &spec) * 8;

    pa_threaded_mainloop_lock(mloop);
    s = stream_open("X6100 GUI Local", sink, &attr);
    bt_stm = s;
    if (s) {
        loop_mute_ref(s, 1);
    }
    pa_threaded_mainloop_unlock(mloop);

    return s != NULL;
}

/* After audio_play_wait() / audio_play_flush() */
void audio_play_bt_end(void) {
    if (!bt_stm) {
        return;
    }
    pa_threaded_mainloop_lock(mloop);
    loop_mute_ref(bt_stm, -1);
    pa_stream_disconnect(bt_stm);
    pa_stream_unref(bt_stm);
    pa_threaded_mainloop_unlock(mloop);
    bt_stm = NULL;
}

/* ---- the apps' own streams and who has the speaker (audio_owner.h) ---- */

/* With owner_lock held: what s has queued dropped */
static void stm_flush(pa_stream *s) {
    if (!s) {
        return;
    }
    pa_threaded_mainloop_lock(mloop);
    pa_operation *op = pa_stream_flush(s, NULL, NULL);

    if (op) {
        pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(mloop);
}

/* With owner_lock held: what the listeners (the station, DMR) have queued dropped */
static void listeners_flush(void) {
    for (int u = 0; u < AUDIO_USERS; u++) {
        if (audio_owner_is_listener((audio_user_t)u)) {
            stm_flush(user_stm[u]);
        }
    }
}

/* With owner_lock held: the speaker's mode and the receiver in the headphones as the claims want them now */
static void owner_apply(void) {
    audio_owner_out_t out = audio_owner_out(&owner);

    if (out.rx_mute != owner_now.rx_mute) {
        pa_stream *s = NULL;

        for (int u = 0; u < AUDIO_USERS && !s; u++) {
            if (owner.phones[u] && owner.claims[u]) {
                s = user_stm[u];
            }
        }
        pa_threaded_mainloop_lock(mloop);
        if (!out.rx_mute) {
            loop_mute_ref(NULL, -1);
        } else if (s) {
            loop_mute_ref(s, 1);
        } else {
            out.rx_mute = false;    /* no stream on the headphones to find their sink by: tried again at the next */
        }
        pa_threaded_mainloop_unlock(mloop);
    }
    if (out.mode != owner_now.mode) {
        radio_set_play_mode(out.mode);
    }
    owner_now = out;
}

int audio_user_open(audio_user_t u) {
    static const char *const names[AUDIO_USERS] = {"X6100 GUI Station", "X6100 GUI Zello", "X6100 GUI SVXConnect",
                                                    "X6100 GUI DMR", "X6100 GUI Speech", "X6100 GUI SDR",
                                                    "X6100 GUI Mic Shy"};
    pa_sample_spec spec = { .format = PA_SAMPLE_S16NE, .rate = AUDIO_PLAY_RATE, .channels = 1 };
    pa_buffer_attr attr;
    char           sink[128];
    pa_stream      *s;
    bool           phones;

    if (u >= AUDIO_USERS || !mloop) {
        return -1;
    }
    audio_user_close(u);    /* one stream a user */
    phones = btaudio_hp_sink(sink, sizeof(sink));
    memset(&attr, 0xff, sizeof(attr));
    attr.tlength = pa_usec_to_bytes(AUDIO_RATE_MS * PA_USEC_PER_MSEC, &spec) * 8;     /* 800 ms, as the speaker's */

    pthread_mutex_lock(&owner_lock);
    pa_threaded_mainloop_lock(mloop);
    s = stream_open(names[u], phones ? sink : play_device, &attr);
    if (!s && phones) {
        phones = false;     /* the headphones refused it: the speaker, as without them */
        s = stream_open(names[u], play_device, &attr);
    }
    pa_threaded_mainloop_unlock(mloop);
    user_stm[u] = s;
    audio_owner_place(&owner, u, phones);
    pthread_mutex_unlock(&owner_lock);
    return s ? phones : -1;
}

void audio_user_close(audio_user_t u) {
    if (u >= AUDIO_USERS) {
        return;
    }
    pthread_mutex_lock(&owner_lock);
    audio_owner_release_all(&owner, u);
    owner_apply();              /* while its stream is still there */
    pa_stream *s = user_stm[u];

    user_stm[u] = NULL;
    if (s) {
        pa_threaded_mainloop_lock(mloop);
        if (user_drain[u]) {
            pa_operation_unref(user_drain[u]);
            user_drain[u] = NULL;
        }
        pa_stream_disconnect(s);
        pa_stream_unref(s);
        pa_threaded_mainloop_unlock(mloop);
    }
    pthread_mutex_unlock(&owner_lock);
}

void audio_user_claim(audio_user_t u) {
    if (u >= AUDIO_USERS) {
        return;
    }
    pthread_mutex_lock(&owner_lock);
    if (audio_owner_claim(&owner, u)) {
        listeners_flush();      /* a voice link's message: the listeners' queues out at once */
    }
    owner_apply();
    pthread_mutex_unlock(&owner_lock);
}

void audio_user_release(audio_user_t u) {
    if (u >= AUDIO_USERS) {
        return;
    }
    pthread_mutex_lock(&owner_lock);
    audio_owner_release(&owner, u);
    owner_apply();
    pthread_mutex_unlock(&owner_lock);
}

void audio_user_rec(audio_user_t u, bool on) {
    if (u >= AUDIO_USERS) {
        return;
    }
    pthread_mutex_lock(&owner_lock);
    if (audio_owner_rec(&owner, u, on)) {
        listeners_flush();
    }
    owner_apply();
    pthread_mutex_unlock(&owner_lock);
}

size_t audio_user_write(audio_user_t u, const int16_t *buf, size_t samples) {
    size_t took = 0;

    if (u >= AUDIO_USERS) {
        return 0;
    }
    pthread_mutex_lock(&owner_lock);
    pa_stream *s = user_stm[u];

    if (s && audio_owner_held(&owner, u)) {
        took = samples;     /* a voice link has the speaker: dropped */
    } else if (s) {
        pa_threaded_mainloop_lock(mloop);
        size_t room  = pa_stream_writable_size(s);
        size_t bytes = (room == (size_t)-1 ? 0 : LV_MIN(room, samples * 2)) & ~(size_t)1;

        if (bytes && pa_stream_write(s, buf, bytes, NULL, 0, PA_SEEK_RELATIVE) == 0) {
            took = bytes / 2;
        }
        pa_threaded_mainloop_unlock(mloop);
    }
    pthread_mutex_unlock(&owner_lock);
    return took;
}

bool audio_user_drained(audio_user_t u) {
    bool done = true;
    if (u >= AUDIO_USERS) return true;
    pthread_mutex_lock(&owner_lock);
    if (user_stm[u]) {
        pa_threaded_mainloop_lock(mloop);
        if (!user_drain[u]) user_drain[u] = pa_stream_drain(user_stm[u], NULL, NULL);
        done = !user_drain[u] || pa_operation_get_state(user_drain[u]) != PA_OPERATION_RUNNING;
        pa_threaded_mainloop_unlock(mloop);
    }
    pthread_mutex_unlock(&owner_lock);
    return done;
}

void audio_user_flush(audio_user_t u) {
    if (u >= AUDIO_USERS) {
        return;
    }
    pthread_mutex_lock(&owner_lock);
    stm_flush(user_stm[u]);
    pthread_mutex_unlock(&owner_lock);
}

/* The listeners: the station, DMR */

void audio_listen_begin(audio_user_t u) {
    if (u >= AUDIO_USERS) {
        return;
    }
    pthread_mutex_lock(&owner_lock);
    listen_cut[u] = false;
    pthread_mutex_unlock(&owner_lock);
}

int audio_listen_open(audio_user_t u) {
    int r = audio_user_open(u);

    pthread_mutex_lock(&owner_lock);
    if (r >= 0 && !listen_cut[u]) {     /* a key that came meanwhile: no claim */
        audio_owner_claim(&owner, u);
        owner_apply();
    }
    pthread_mutex_unlock(&owner_lock);
    return r;
}

/* A cut that came less than quiet_ms ago may be a key on its way, which the radio's state does not show yet: the cut
 * stays then */
bool audio_listen_resume(audio_user_t u, int quiet_ms) {
    bool ok;

    if (u >= AUDIO_USERS) {
        return false;
    }
    pthread_mutex_lock(&owner_lock);
    if (listen_cut[u] && get_time() - cut_ms[u] >= (uint64_t)quiet_ms) {
        listen_cut[u] = false;
    }
    ok = !listen_cut[u];
    pthread_mutex_unlock(&owner_lock);
    return ok;
}

/* Each piece written with owner_lock held from the check of the cut on, so a key's cut comes either before it (no
 * write) or after it (the piece flushed with the rest) */
int audio_listen_play(audio_user_t u, const int16_t *buf, size_t samples, bool (*go_on)(void), int timeout_ms) {
    if (u >= AUDIO_USERS) {
        return -3;
    }
    while (samples) {
        size_t n      = samples > LISTEN_PIECE ? LISTEN_PIECE : samples;
        int    waited = 0;

        while (true) {
            if (!go_on()) {
                return -1;
            }
            pthread_mutex_lock(&owner_lock);
            pa_stream *s = user_stm[u];

            if (listen_cut[u]) {
                pthread_mutex_unlock(&owner_lock);
                return -1;
            }
            if (!s) {
                pthread_mutex_unlock(&owner_lock);
                return -3;
            }
            if (audio_owner_held(&owner, u)) {
                pthread_mutex_unlock(&owner_lock);
                usleep(n * 1000000 / AUDIO_PLAY_RATE);     /* a voice link's message: dropped, at the listener's pace */
                break;
            }
            pa_threaded_mainloop_lock(mloop);
            size_t room = pa_stream_writable_size(s);

            /* what fits of the piece: a stream whose room never reaches a whole piece (a small buffer PulseAudio fits
             * to the headphones' latency) took nothing, never started, and the station stopped with "the speaker
             * took no audio" (#353) */
            if (room != (size_t)-1 && room >= 2) {
                n = LV_MIN(n, room / 2);

                int res = pa_stream_write(s, buf, n * 2, NULL, 0, PA_SEEK_RELATIVE);

                pa_threaded_mainloop_unlock(mloop);
                pthread_mutex_unlock(&owner_lock);
                if (res < 0) {
                    return -3;
                }
                break;
            }
            pa_threaded_mainloop_unlock(mloop);
            pthread_mutex_unlock(&owner_lock);
            if (waited >= timeout_ms) {
                return -2;
            }
            usleep(2000);
            waited += 2;
        }
        buf += n;
        samples -= n;
    }
    return 0;
}

/* The stream asked for 800 ms in all (audio_user_open), of which PulseAudio keeps part in the sink and the rest in the
 * stream's queue, whose room is what is left of it: so what was written last is heard about 800 ms less that room
 * from now. An estimate, near enough for a meter that follows the music (#360) */
int audio_listen_delay_ms(audio_user_t u) {
    int ms = -1;

    if (u >= AUDIO_USERS) {
        return -1;
    }
    pthread_mutex_lock(&owner_lock);
    pa_stream *s = user_stm[u];

    if (s && !listen_cut[u] && !audio_owner_held(&owner, u)) {
        pa_threaded_mainloop_lock(mloop);
        size_t room = pa_stream_writable_size(s);

        pa_threaded_mainloop_unlock(mloop);
        ms = AUDIO_RATE_MS * 8 - (room == (size_t)-1 ? 0 : (int)(room / 2 * 1000 / AUDIO_PLAY_RATE));
        ms = LV_CLAMP(0, ms, AUDIO_RATE_MS * 8);
    }
    pthread_mutex_unlock(&owner_lock);
    return ms;
}

/* Its stream closes: what is still queued goes with it, so a stop is heard at once */
void audio_listen_end(audio_user_t u) {
    audio_user_close(u);
}

void audio_listen_cut(void) {
    if (!mloop) {
        return;
    }
    pthread_mutex_lock(&owner_lock);
    for (int u = 0; u < AUDIO_USERS; u++) {
        if (audio_owner_is_listener((audio_user_t)u)) {
            listen_cut[u] = true;
            cut_ms[u]     = get_time();
            stm_flush(user_stm[u]);
            audio_owner_release_all(&owner, (audio_user_t)u);
        }
    }
    owner_apply();      /* the speaker the receiver's again before the key, unless a voice link still has it */
    pthread_mutex_unlock(&owner_lock);
}

void audio_gain_db(int16_t *buf, size_t samples, float gain, int16_t *out) {
    float scale = exp10f(gain / 20.0f);

    for (uint16_t i = 0; i < samples; i++) {
        int32_t x = buf[i] * scale;

        if (x > 32767) {
            x = 32767;
        }

        if (x < -32767) {
            x = -32767;
        }

        out[i] = x;
    }
}

void audio_gain_db_transition(int16_t *buf, size_t samples, float gain1, float gain2, int16_t *out) {
    float scale1 = exp10f(gain1 / 20.0f);
    float scale2 = exp10f(gain2 / 20.0f);
    float scale;
    for (uint16_t i = 0; i < samples; i++) {
        scale = scale1 + i * (scale2 - scale1) / samples;
        int32_t x = buf[i] * scale;

        if (x > 32767) {
            x = 32767;
        }

        if (x < -32767) {
            x = -32767;
        }

        out[i] = x;
    }
}

/* The codec's playback or capture level through its ALSA mixer element (board.h); what it
 * took, or db when the board has no such element (a PC) */
static float mixer_db(const char *elem_name, bool capture, float db) {
    snd_mixer_t          *handle;
    snd_mixer_selem_id_t *sid;
    long                  got = (long)(db * 100.0f);

    if (!elem_name || snd_mixer_open(&handle, 0) < 0) {
        return db;
    }
    snd_mixer_attach(handle, "default");
    snd_mixer_selem_register(handle, NULL, NULL);
    snd_mixer_load(handle);

    snd_mixer_selem_id_alloca(&sid);
    snd_mixer_selem_id_set_index(sid, 0);
    snd_mixer_selem_id_set_name(sid, elem_name);
    snd_mixer_elem_t *elem = snd_mixer_find_selem(handle, sid);

    if (!elem) {
        LV_LOG_WARN("No mixer element \"%s\"", elem_name);
    } else if (capture) {
        snd_mixer_selem_set_capture_dB_all(elem, got, 0);
        snd_mixer_selem_get_capture_dB(elem, SND_MIXER_SCHN_MONO, &got);
    } else {
        snd_mixer_selem_set_playback_dB_all(elem, got, 0);
        snd_mixer_selem_get_playback_dB(elem, SND_MIXER_SCHN_MONO, &got);
    }
    snd_mixer_close(handle);
    return (float)got / 100.0f;
}

float audio_set_play_vol(float db) {
    return mixer_db(BOARD_MIXER_PLAY, false, db);
}

float audio_set_rec_vol(float db) {
    return mixer_db(BOARD_MIXER_REC, true, db);
}

float audio_get_peak_db() {
    return peak_db;
}

/* PulseAudio does the peak detection: float32 peaks, AUDIO_RATE_MS a second, instead of
 * scanning the 44.1 kHz S16 samples here. From Dyuldin's upstream 592aadcc */
static void monitor_cb(pa_stream *stream, size_t nbytes, void *udata) {
    const void *data;

    if (pa_stream_peek(stream, &data, &nbytes) < 0) {
        return;
    }
    if (!data || nbytes < sizeof(float)) {
        /* No data (a hole, or the stream is corked) */
        if (nbytes) {
            pa_stream_drop(stream);
        }
        return;
    }
    float peak = *(const float *)data;
    pa_stream_drop(stream);

    /* -90 dB floor, as the S16 scan had */
    peak_db = 20.0f * log10f(LV_CLAMP(1.0f / ((1UL << 15) - 1), peak, 1.0f));
}

/* The meter stream ended: disconnected first if the server has it, and let go (libpulse frees it once it is gone) */
static void monitor_drop(void) {
    pa_stream_set_state_callback(monitor_stm, NULL, NULL);
    pa_stream_set_read_callback(monitor_stm, NULL, NULL);
    if (pa_stream_get_state(monitor_stm) == PA_STREAM_READY) {
        pa_stream_disconnect(monitor_stm);
    }
    pa_stream_unref(monitor_stm);
    monitor_stm = NULL;
}

/* A stream cannot be disconnected before the server has answered it: one closed before that is dropped when the
 * answer comes, else it would read on unseen, and one that failed is dropped so the next opening makes a new one */
static void monitor_state_cb(pa_stream *stream, void *udata) {
    pa_stream_state_t st = pa_stream_get_state(stream);

    if (stream == monitor_stm && st != PA_STREAM_CREATING && (!monitor_wanted || st != PA_STREAM_READY)) {
        monitor_drop();
    }
}

/* The level for the Recorder window's meter, only while the window is open. The stream's fragment is one peak, 10 ms,
 * and PulseAudio runs the codec's capture at the shortest fragment any stream on it asks for: with this stream always
 * there, every other stream's 100 ms (the decoders') or 20 ms (Winlink's) was read in 10 ms pieces, and a hundred
 * peaks a second came to the GUI that only that window shows */
void audio_peak_watch(bool on) {
    if (!mloop || !ctx) {
        return;
    }
    pa_threaded_mainloop_lock(mloop);
    monitor_wanted = on;
    if (on && !monitor_stm) {
        pa_sample_spec spec = {
            .format = PA_SAMPLE_FLOAT32,
            .channels = 1,
            .rate = AUDIO_RATE_MS,
        };
        pa_buffer_attr attr = {
            .maxlength = (uint32_t) -1,
            .fragsize = sizeof(float),      /* one peak per fragment */
        };

        monitor_stm = pa_stream_new(ctx, "X6100 GUI Monitor", &spec, NULL);
        if (monitor_stm) {
            pa_stream_set_state_callback(monitor_stm, monitor_state_cb, NULL);
            pa_stream_set_read_callback(monitor_stm, monitor_cb, NULL);
            if (pa_stream_connect_record(monitor_stm, capture_device, &attr,
                                         PA_STREAM_PEAK_DETECT | PA_STREAM_DONT_MOVE | PA_STREAM_ADJUST_LATENCY) < 0) {
                monitor_drop();
            }
        }
    } else if (!on && monitor_stm && pa_stream_get_state(monitor_stm) != PA_STREAM_CREATING) {
        monitor_drop();
    }
    if (!on) {
        peak_db = -60.0f;   /* the next opening does not start from this one's last peak */
    }
    pa_threaded_mainloop_unlock(mloop);
}
