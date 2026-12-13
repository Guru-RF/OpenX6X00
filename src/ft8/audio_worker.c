/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - FT8 audio / decode worker
 *
 *  Copyright (c) 2026
 */

#include "audio_worker.h"

#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <liquid/liquid.h>
#include "util.h"
#include <ft8lib/constants.h>

#include "worker.h"
#include "ft2.h"

/* Waterfall display width in pixels; used to size the FFT so each pixel maps
 * to one bin over the visible band. Matches dialog_ft8.c. */
#define WORKER_DISPLAY_WIDTH   771

#define DIAG_RING   16      /* slot records waiting for the GUI thread (slot_diag.h): 4 minutes of FT8 */

struct audio_worker_s {
    /* Configuration (const after create). */
    int            sample_rate;       /* audio_sample_rate */
    ftx_protocol_t proto;
    int32_t        filter_low_hz;
    int32_t        filter_high_hz;
    uint16_t       nfft;
    uint16_t       fps_ms;            /* min interval between PSD emissions */

    audio_worker_cb_t cb;

    /* Thread lifecycle. joinable is the caller's (start/stop/destroy), not the thread's: set once
     * pthread_create() succeeds, the thread joined while it is, run yet or not (audit C04) */
    pthread_t       thread;
    bool            joinable;
    atomic_bool     stop_req;
    pthread_mutex_t sleep_mux;
    pthread_cond_t  sleep_cv;

    /* Audio buffer (written by audio_worker_feed, read by worker). */
    pthread_mutex_t audio_mux;
    cbufferf        audio_buf;

    /* When the decoder's audio began (Auto Time Sync, time_sync.h), under audio_mux: the buffer emptied (created,
     * drained) marks the next feed as the first sample's, which is stamped as it comes, by the clocks of then less
     * the fragment's length (it is the fragment's first sample). A feed that does not fit loses samples: the time
     * of what follows is not known until the next drain */
    bool            stamp_next;
    bool            stamp_lost;
    int64_t         stamp_ns, stamp_mono_ns;

    /* DSP state (worker thread only). */
    spgramf         sg;
    float          *psd;
    float complex  *audio_frame_buf;
    size_t          audio_frame_buf_len;
    int             block_size;

    uint64_t        last_psd_time_ms;

    /* The decoder's audio (worker thread): when its first sample came, 0 not known; the blocks put into it since;
     * wf_first: the next block read is its first */
    int64_t         wf_ns, wf_mono_ns;
    uint32_t        wf_blocks;
    bool            wf_first;

    /* The record of each slot (slot_diag.h, #228). diag is set before the thread starts, never after; off, none of
     * this is touched and no clock is read for it. dg_fed, dg_fdrop, dg_sdrop: the feeds since the last drain, under
     * audio_mux. The rest is the worker thread's: dg the record being made, of the slot whose audio began at the
     * drain dg_open_ns (0: at the decoder's start), up to the end of the turn that runs its last pass; dg_drain_ns
     * the last drain, dg_wf_ns the waterfall's first sample after it by its stamp (0 not known). The ring: written by
     * the worker thread alone, read by one other thread (audio_worker_diag_take), never waited on: a record with no
     * room is dropped and counted, its number missing from the ones after */
    bool            diag;
    uint32_t        dg_fed, dg_fdrop, dg_sdrop;
    ft8_slot_diag_t dg;
    int64_t         dg_open_ns, dg_drain_ns, dg_wf_ns;
    uint32_t        dg_made, dg_dropped, dg_turns;
    ft8_slot_diag_t ring[DIAG_RING];
    atomic_uint     ring_put, ring_got;
};

/* The worker whose thread this is, when its record is on: where the app's calls from its callbacks go */
static _Thread_local audio_worker_t *diag_self;

/* ---------- small helpers ---------------------------------------------- */

static bool get_time_slot(ftx_protocol_t proto, struct timespec now, float *sec_since_start) {
    float sec = (now.tv_sec % 60) + now.tv_nsec / 1.0e9f;
    float slot_time = ftx_slot_time(proto);
    *sec_since_start = fmodf(sec, slot_time);
    return ((int)(sec / slot_time) % 2) != 0;
}

static void msleep_interruptible(audio_worker_t *w, long ms) {
    struct timespec abstime;
    clock_gettime(CLOCK_REALTIME, &abstime);
    abstime.tv_sec  += ms / 1000;
    abstime.tv_nsec += (ms % 1000) * 1000000L;
    if (abstime.tv_nsec >= 1000000000L) {
        abstime.tv_sec  += 1;
        abstime.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&w->sleep_mux);
    if (!atomic_load(&w->stop_req)) {
        pthread_cond_timedwait(&w->sleep_cv, &w->sleep_mux, &abstime);
    }
    pthread_mutex_unlock(&w->sleep_mux);
}

static int64_t clock_ns(clockid_t id) {
    struct timespec t;

    clock_gettime(id, &t);
    return (int64_t)t.tv_sec * 1000000000LL + t.tv_nsec;
}

/* The decoder's audio starts again with the next sample fed */
static void drain_audio_buf(audio_worker_t *w) {
    pthread_mutex_lock(&w->audio_mux);
    if (w->audio_buf) {
        cbufferf_reset(w->audio_buf);
    }
    w->stamp_next = true;
    w->stamp_lost = false;
    if (w->diag) {      /* the next slot's audio from now; the feeds since the drain before are the slot's */
        w->dg_drain_ns = clock_ns(CLOCK_REALTIME);
        w->dg.fed     += w->dg_fed;
        w->dg.fdrop   += w->dg_fdrop;
        w->dg.sdrop   += w->dg_sdrop;
        w->dg_fed = w->dg_fdrop = w->dg_sdrop = 0;
    }
    pthread_mutex_unlock(&w->audio_mux);
    w->wf_ns = w->wf_mono_ns = 0;
    w->wf_blocks = 0;
    w->wf_first  = true;
}

/* ---------- PSD / waterfall ------------------------------------------- */

static void maybe_emit_psd(audio_worker_t *w, const slot_info_t *info,
                           float sec_since_slot_start) {
    uint64_t now = get_time();
    if ((now - w->last_psd_time_ms) < w->fps_ms) return;
    w->last_psd_time_ms = now;

    spgramf_get_psd(w->sg, w->psd);
    liquid_vectorf_addscalar(w->psd, w->nfft,
                             -10.f * log10f(sqrtf(w->nfft)),
                             w->psd);

    if (w->cb.on_psd) {
        w->cb.on_psd(w->psd, w->nfft, sec_since_slot_start, info, w->cb.ctx);
    }

    spgramf_reset(w->sg);
}

/* ---------- ftx_worker decode callback trampoline --------------------- */

typedef struct {
    audio_worker_t    *w;
    const slot_info_t *info;
} decode_ctx_t;

static void decode_cb(const char *text, int snr, float freq_hz, float time_sec, void *user) {
    decode_ctx_t *dc = (decode_ctx_t *)user;
    if (dc && dc->w && dc->w->cb.on_message) {
        slot_info_t info = *dc->info;
        int64_t     t0   = dc->w->diag ? clock_ns(CLOCK_MONOTONIC) : 0;

        info.rx_start_ns      = dc->w->wf_ns;
        info.rx_start_mono_ns = dc->w->wf_mono_ns;
        dc->w->cb.on_message(text, snr, freq_hz, time_sec, &info, dc->w->cb.ctx);
        if (dc->w->diag) dc->w->dg.cb_ns += clock_ns(CLOCK_MONOTONIC) - t0;
    }
}

/* ---------- the record of each slot (slot_diag.h, #228) ------------- */

typedef struct {
    int64_t mono, cpu;
} diag_mark_t;

static diag_mark_t diag_mark(void) {
    return (diag_mark_t){clock_ns(CLOCK_MONOTONIC), clock_ns(CLOCK_THREAD_CPUTIME_ID)};
}

/* A pass of the decoder; with the record on, its time, and for a last pass its CPU and its callbacks' time */
static void decode_pass(audio_worker_t *w, decode_ctx_t *dc, bool last) {
    if (!w->diag) {
        ftx_worker_decode(decode_cb, last, (void *)dc);
        return;
    }

    int64_t t0 = clock_ns(CLOCK_MONOTONIC), c0 = last ? clock_ns(CLOCK_THREAD_CPUTIME_ID) : 0, cb0 = w->dg.cb_ns;

    ftx_worker_decode(decode_cb, last, (void *)dc);

    int64_t t = clock_ns(CLOCK_MONOTONIC) - t0;

    w->dg.dec_ns += t;
    if (last) {
        w->dg.last_ns  += t;
        w->dg.lastc_ns += clock_ns(CLOCK_THREAD_CPUTIME_ID) - c0;
        w->dg.lcb_ns   += w->dg.cb_ns - cb0;
    }
}

/* The start of the slot the time t (CLOCK_REALTIME, ns) is in, slots counted from the minute as get_time_slot() */
static int64_t slot_start_ns(int64_t t, float slot) {
    int64_t slot_ns = llround(slot * 1e9);
    int64_t in_min  = t / 1000000000LL % 60 * 1000000000LL + t % 1000000000LL;

    return t - in_min % slot_ns;
}

/* The record of the slot that ended, at the end of the turn that ran its last pass (now_ns: that turn's clock):
 * into the ring, or dropped and counted. Then the next slot's, from the drain that began its audio */
static void diag_close(audio_worker_t *w, int64_t now_ns) {
    ft8_slot_diag_t *r       = &w->dg;
    int64_t          slot_ns = llround(ftx_slot_time(w->proto) * 1e9);
    int64_t          end     = slot_start_ns(now_ns, ftx_slot_time(w->proto));
    unsigned         put     = atomic_load_explicit(&w->ring_put, memory_order_relaxed);
    uint32_t         run     = r->run;

    r->seq      = ++w->dg_made;
    r->proto    = (int)w->proto;
    r->first    = r->seq == 1;
    r->utc_ns   = end - slot_ns;
    r->drain_ns = r->first || !w->dg_open_ns ? FT8_SLOT_DIAG_NONE : w->dg_open_ns - r->utc_ns;
    r->wf_ns    = w->dg_wf_ns ? w->dg_wf_ns - r->utc_ns : FT8_SLOT_DIAG_NONE;
    r->det_ns   = now_ns - end;
    r->end_ns   = w->dg_drain_ns - end;
    ftx_worker_take_stats(&r->dec);
    if (put - atomic_load_explicit(&w->ring_got, memory_order_acquire) < DIAG_RING) {
        r->drop                  = w->dg_dropped;
        w->ring[put % DIAG_RING] = *r;
        atomic_store_explicit(&w->ring_put, put + 1, memory_order_release);
    } else {
        w->dg_dropped++;
    }
    memset(r, 0, sizeof(*r));
    r->run        = run;
    w->dg_open_ns = w->dg_drain_ns;
    w->dg_wf_ns   = 0;
}

/* A turn's end: its time into the slot's record, closed when the turn ran the slot's last pass. The new slot of the
 * thread's first turn is the decoder's start, no slot's end */
static void diag_turn_end(audio_worker_t *w, diag_mark_t start, bool new_slot, int64_t now_ns) {
    diag_mark_t end  = diag_mark();
    int64_t     wall = end.mono - start.mono, cpu = end.cpu - start.cpu;

    w->dg.cpu_ns += cpu;
    if (wall > w->dg.turn_ns) {
        w->dg.turn_ns  = wall;
        w->dg.turnc_ns = cpu;
    }
    if (w->dg_turns++ && new_slot) diag_close(w, now_ns);
}

/* ---------- RX frame pump --------------------------------------------- */

static void rx_consume_frames(audio_worker_t *w, const slot_info_t *info,
                              float sec_since_slot_start) {
    decode_ctx_t dc = {.w = w, .info = info};

    for (;;) {
        if (atomic_load(&w->stop_req)) return;

        unsigned int   got       = 0;
        float         *block       = NULL;
        float          block_data[w->block_size];

        pthread_mutex_lock(&w->audio_mux);
        if (cbufferf_size(w->audio_buf) >= w->block_size) {
            cbufferf_read(w->audio_buf, w->block_size, &block, &got);
            // Copy data to external buffer
            memcpy((void*)block_data, (void*)block, got * sizeof(float));
            block = block_data;
            cbufferf_release(w->audio_buf, got);
            /* The first block since the drain: it begins with the sample stamped */
            bool first = w->wf_first;

            if (w->wf_first) {
                w->wf_first   = false;
                w->wf_ns      = w->stamp_next ? 0 : w->stamp_ns;
                w->wf_mono_ns = w->stamp_next ? 0 : w->stamp_mono_ns;
            }
            if (w->stamp_lost) w->wf_ns = w->wf_mono_ns = 0;
            if (w->diag) {
                if (first) w->dg_wf_ns = w->wf_ns;
                if (w->stamp_lost) w->dg.lost = true;
            }
        }
        pthread_mutex_unlock(&w->audio_mux);

        if (!block) {
            break;
        }

        spgramf_write(w->sg, block, w->block_size);
        maybe_emit_psd(w, info, sec_since_slot_start);

        ftx_worker_put_rx_samples(block, w->block_size);
        w->wf_blocks++;
        if (w->diag) w->dg.blk++;

        if (ftx_worker_is_full()) {
            decode_pass(w, &dc, true);
            if (w->diag) w->dg.full++;
            ftx_worker_reset();
            /* The decoder's audio goes on from the next block, this many samples on */
            if (w->wf_ns) {
                int64_t on = (int64_t)w->wf_blocks * w->block_size * 1000000000LL / w->sample_rate;

                w->wf_ns      += on;
                w->wf_mono_ns += on;
            }
            w->wf_blocks = 0;
        } else {
            decode_pass(w, &dc, false);
        }
    }
}

/* ---------- thread body ---------------------------------------------- */

static void *worker_main(void *arg) {
    audio_worker_t *w = (audio_worker_t *)arg;
    slot_info_t     info = { .odd = false, .answer_generated = false };
    decode_ctx_t    dc   = { .w = w, .info = &info };

    diag_self = w->diag ? w : NULL;
    while (!atomic_load(&w->stop_req)) {
        struct timespec now;
        clock_gettime(CLOCK_REALTIME, &now);

        float sec_since_slot_start = 0.0f;
        bool  new_odd  = get_time_slot(w->proto, now, &sec_since_slot_start);
        bool  new_slot = (new_odd != info.odd);
        bool  tick_done = false;
        diag_mark_t turn = {0, 0};

        if (w->diag) turn = diag_mark();

        /* FT2: a transmission must start within 0.8 s of its slot and lasts
         * 2.52 s, but the last decode of the slot just ended takes up to
         * 0.5 s on the radio. So on_tick (which starts a pending TX) runs
         * first, the last decode after it (SP2KMO's upstream 76d98ce2). */
        if (new_slot && (int)w->proto == (int)FTX_PROTOCOL_FT2 && w->cb.on_tick) {
            slot_info_t next = info;

            next.odd = new_odd;
            w->cb.on_tick(&next, true, sec_since_slot_start, w->cb.ctx);
            tick_done = true;
        }

        rx_consume_frames(w, &info, sec_since_slot_start);

        if (new_slot) {
            /* Slot boundary: flush a final decode, drain stale audio that
             * accumulated during TX, and fire the slot_end handler. */
            decode_pass(w, &dc, true);
            if (w->diag) w->dg.bblk = w->wf_blocks;
            ftx_worker_reset();
            drain_audio_buf(w);

            if (w->cb.on_slot_end) {
                w->cb.on_slot_end(&info, w->cb.ctx);
            }
            info.odd = new_odd;
        }

        if (w->cb.on_tick && !tick_done) {
            w->cb.on_tick(&info, new_slot, sec_since_slot_start, w->cb.ctx);
        }

        if (w->diag) diag_turn_end(w, turn, new_slot, (int64_t)now.tv_sec * 1000000000LL + now.tv_nsec);

        if (!new_slot && !atomic_load(&w->stop_req)) {
            msleep_interruptible(w, 100);
        }
    }
    diag_self = NULL;
    return NULL;
}

/* ---------- public API ------------------------------------------------- */

audio_worker_t *audio_worker_create(int audio_sample_rate,
                                    ftx_protocol_t proto,
                                    int32_t filter_low_hz,
                                    int32_t filter_high_hz,
                                    const audio_worker_cb_t *cb) {
    if (audio_sample_rate <= 0) return NULL;
    int span = filter_high_hz - filter_low_hz;
    if (span <= 0) return NULL;

    audio_worker_t *w = (audio_worker_t *)calloc(1, sizeof(*w));
    if (!w) return NULL;

    w->sample_rate    = audio_sample_rate;
    w->proto          = proto;
    w->filter_low_hz  = filter_low_hz;
    w->filter_high_hz = filter_high_hz;
    w->nfft           = (uint16_t)(WORKER_DISPLAY_WIDTH * w->sample_rate / span);
    w->fps_ms         = (uint16_t)(1000 / 2.5);   /* 2.5 Hz: the 80 px above the log show two slots */
    if (cb) w->cb = *cb;

    pthread_mutex_init(&w->audio_mux, NULL);
    pthread_mutex_init(&w->sleep_mux, NULL);
    pthread_cond_init(&w->sleep_cv, NULL);

    w->audio_buf = cbufferf_create(audio_sample_rate * 3);
    if (!w->audio_buf) goto fail;

    w->sg = spgramf_create(w->nfft, LIQUID_WINDOW_HANN, w->nfft, w->nfft / 2);
    if (!w->sg) goto fail;

    w->psd = (float *)malloc(w->nfft * sizeof(float));
    if (!w->psd) goto fail;

    ftx_worker_init(w->sample_rate, proto);
    w->block_size          = ftx_worker_get_block_size();
    if (w->block_size <= 0) goto fail;

    atomic_store(&w->stop_req, false);
    atomic_store(&w->ring_put, 0);
    atomic_store(&w->ring_got, 0);
    w->stamp_next = true;   /* the first sample fed begins the decoder's audio */
    w->wf_first   = true;

    return w;

fail:
    audio_worker_destroy(w);
    return NULL;
}

int audio_worker_start(audio_worker_t *w) {
    if (!w || w->joinable) return -1;   /* a second thread would take the first one's handle */
    atomic_store(&w->stop_req, false);
    if (pthread_create(&w->thread, NULL, worker_main, w) != 0) {
        return -1;
    }
    w->joinable = true;
    return 0;
}

void audio_worker_stop(audio_worker_t *w) {
    if (!w) return;
    atomic_store(&w->stop_req, true);
    pthread_mutex_lock(&w->sleep_mux);
    pthread_cond_broadcast(&w->sleep_cv);
    pthread_mutex_unlock(&w->sleep_mux);

    /* Not "has it run yet": a thread not scheduled so far starts on a worker freed meanwhile */
    if (w->joinable) {
        pthread_join(w->thread, NULL);
        w->joinable = false;
    }
}

void audio_worker_destroy(audio_worker_t *w) {
    if (!w) return;
    audio_worker_stop(w);

    if (w->audio_frame_buf) {
        free(w->audio_frame_buf);
        w->audio_frame_buf = NULL;
    }
    if (w->psd) {
        free(w->psd);
        w->psd = NULL;
    }

    if (w->sg) {
        spgramf_destroy(w->sg);
        w->sg = NULL;
    }
    if (w->audio_buf) {
        cbufferf_destroy(w->audio_buf);
        w->audio_buf = NULL;
    }

    ftx_worker_free();

    pthread_mutex_destroy(&w->audio_mux);
    pthread_mutex_destroy(&w->sleep_mux);
    pthread_cond_destroy(&w->sleep_cv);

    free(w);
}

void audio_worker_feed(audio_worker_t *w, unsigned int n, float *samples) {
    if (!w || !samples || (n == 0)) return;

    /* The fragment's first sample came n samples before its last, which is now */
    int64_t back = (int64_t)n * 1000000000LL / w->sample_rate;
    int64_t now  = clock_ns(CLOCK_REALTIME), mono = clock_ns(CLOCK_MONOTONIC);

    pthread_mutex_lock(&w->audio_mux);
    if (w->audio_buf) {
        bool room = cbufferf_space_available(w->audio_buf) >= n;

        if (!room) w->stamp_lost = true;   /* cbufferf_write drops it all */
        else if (w->stamp_next) {
            w->stamp_ns      = now - back;
            w->stamp_mono_ns = mono - back;
            w->stamp_next    = false;
        }
        cbufferf_write(w->audio_buf, samples, n);
        if (w->diag && room) {
            w->dg_fed += n;
        } else if (w->diag) {
            w->dg_fdrop++;
            w->dg_sdrop += n;
        }
    }
    pthread_mutex_unlock(&w->audio_mux);
}

uint16_t audio_worker_nfft(const audio_worker_t *w) {
    return w ? w->nfft : 0;
}

/* ---------- the record of each slot: the API ------------------------- */

void audio_worker_diag_start(audio_worker_t *w, uint32_t run) {
    if (!w || w->joinable) return;
    pthread_mutex_lock(&w->audio_mux);      /* the feeds read it */
    w->diag = true;
    pthread_mutex_unlock(&w->audio_mux);
    w->dg.run = run;
}

bool audio_worker_diag_take(audio_worker_t *w, ft8_slot_diag_t *out) {
    if (!w || !w->diag || !out) return false;

    unsigned got = atomic_load_explicit(&w->ring_got, memory_order_relaxed);

    if (got == atomic_load_explicit(&w->ring_put, memory_order_acquire)) return false;
    *out = w->ring[got % DIAG_RING];
    atomic_store_explicit(&w->ring_got, got + 1, memory_order_release);
    return true;
}

bool audio_worker_diag_totals(const audio_worker_t *w, uint32_t *run, uint32_t *made, uint32_t *dropped) {
    if (!w || !w->diag || w->joinable) return false;
    *run     = w->dg.run;
    *made    = w->dg_made;
    *dropped = w->dg_dropped;
    return true;
}

void audio_worker_diag_row(bool taken) {
    audio_worker_t *w = diag_self;

    if (!w) return;
    w->dg.rows++;
    if (!taken) w->dg.rref++;
}

void audio_worker_diag_wf(bool taken) {
    if (diag_self && !taken) diag_self->dg.wfref++;
}

void audio_worker_diag_wait(int64_t ns, bool dropped) {
    audio_worker_t *w = diag_self;

    if (!w) return;
    w->dg.gpn++;
    w->dg.gpw_ns += ns;
    if (dropped) w->dg.gpd++;
}

bool audio_worker_diag_on(void) {
    return diag_self != NULL;
}
