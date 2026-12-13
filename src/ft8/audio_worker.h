/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - FT8 audio / decode worker
 *
 *  Copyright (c) 2026
 */

/*
 *  Owns the FT8 decoder thread and the realtime audio ring buffer that
 *  feeds it. Uses cooperative shutdown via an atomic stop flag plus a
 *  condition variable - never pthread_cancel. When audio_worker_stop()
 *  returns, all DSP state (ftx_worker, firdecim, spgramcf) is in a
 *  consistent state, so ftx_worker_free() is safe.
 *
 *  Business logic hooks are pure callbacks with value-semantic payloads:
 *
 *      on_message   - one FT8/FT4 decode (may fire 0..N times per iteration)
 *      on_psd       - one waterfall PSD frame
 *      on_slot_end  - slot boundary crossed, RX window closed, decoder reset
 *      on_tick      - end-of-iteration hook, caller may perform blocking TX
 *
 *  All callbacks run on the worker thread. Handlers that need to touch LVGL
 *  must scheduler_put() into the UI thread instead of poking LVGL directly.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <complex.h>

#include <ft8lib/constants.h>

#include "slot_diag.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Per-RX-slot metadata exposed to callbacks. Kept minimal on purpose. */
typedef struct {
    bool odd;
    bool answer_generated;
    /* on_message: the decoder's audio began at rx_start_ns by CLOCK_REALTIME, rx_start_mono_ns by CLOCK_MONOTONIC
     * (the same moment), its time_sec counted from there; 0 not known. That is not the slot's start: the audio of a
     * new slot starts after the last decode of the slot before, and in the fragment PulseAudio delivers then */
    int64_t rx_start_ns;
    int64_t rx_start_mono_ns;
} slot_info_t;

typedef struct audio_worker_s audio_worker_t;

typedef struct {
    /* time_sec: where the signal starts in the decoder's audio (info's rx_start_ns) */
    void (*on_message)(const char *text, int snr, float freq_hz,
                       float time_sec,
                       const slot_info_t *info, void *ctx);
    void (*on_psd)(const float *psd, uint16_t nfft,
                   float sec_since_slot_start,
                   const slot_info_t *info, void *ctx);
    void (*on_slot_end)(const slot_info_t *info, void *ctx);
    /* End-of-iteration hook. Fires after rx processing and slot-end handling.
     * The caller may perform a blocking TX here; on return, the worker loops
     * back around and the stale audio accumulated during TX will be drained
     * at the next slot boundary. */
    void (*on_tick)(const slot_info_t *info,
                    bool new_slot,
                    float sec_since_slot_start,
                    void *ctx);
    void *ctx;
} audio_worker_cb_t;

/* Create + configure the worker. Does NOT start the thread. */
audio_worker_t *audio_worker_create(int audio_sample_rate,
                                    ftx_protocol_t proto,
                                    int32_t filter_low_hz,
                                    int32_t filter_high_hz,
                                    const audio_worker_cb_t *cb);

/* Start the decode thread. -1: it could not be created, or one started is not stopped yet. */
int audio_worker_start(audio_worker_t *w);

/* Cooperative shutdown: set stop flag, signal cv, join the thread started, whether it has run
 * yet or not. No pthread_cancel. Again, or with none started, it does nothing. */
void audio_worker_stop(audio_worker_t *w);

/* Release all resources. Calls audio_worker_stop() first if still running. */
void audio_worker_destroy(audio_worker_t *w);

/* Push audio samples from the radio audio callback (any thread). */
void audio_worker_feed(audio_worker_t *w, unsigned int n, float *samples);

/* Waterfall FFT size chosen from filter bandwidth at create time. */
uint16_t audio_worker_nfft(const audio_worker_t *w);

/* ---- The record of each slot (slot_diag.h, #228), off unless turned on ---- */

/* On, as run (the decoder's start, slot_diag.h's "run"): after create, before audio_worker_start(), not again */
void audio_worker_diag_start(audio_worker_t *w, uint32_t run);

/* The oldest record not taken yet into out; false: none (or the record is off). One thread takes them: the GUI's */
bool audio_worker_diag_take(audio_worker_t *w, ft8_slot_diag_t *out);

/* After audio_worker_stop(): the run's number, the records made and those dropped (no room); false: the record is off */
bool audio_worker_diag_totals(const audio_worker_t *w, uint32_t *run, uint32_t *made, uint32_t *dropped);

/* The app's part of the slot's record, from its callbacks on the decoder thread; elsewhere, or with the record off,
 * they do nothing. A decode's row offered to the GUI's queue, taken or not; a waterfall row the same; a wait for room
 * in the GUI's queue of ns, dropped after it or not */
void audio_worker_diag_row(bool taken);
void audio_worker_diag_wf(bool taken);
void audio_worker_diag_wait(int64_t ns, bool dropped);

/* True on a decoder thread whose record is on: a wait is worth a clock read */
bool audio_worker_diag_on(void);

#ifdef __cplusplus
}
#endif
