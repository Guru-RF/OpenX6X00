/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2024 Georgy Dyuldin aka R2RFE
 */

#include "worker.h"
#include "../board.h"

#include "../util.h"
#include "gfsk.h"
#include "ft2.h"
#include "hound.h"
#include "msg_encode.h"

#include "lvgl/lvgl.h"
#include <ft8lib/constants.h>
#include <ft8lib/decode.h>
#include <ft8lib/encode.h>
#include <ft8lib/hashtable.h>
#include <ft8lib/message.h>
#include <liquid/liquid.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>

#define MAX_CANDIDATES 200
#define MAX_DECODED_MESSAGES 50
#define LDPC_ITERATIONS 25
#define TIME_OSR 4               // Time oversampling rate (symbol subdivision)
#define FREQ_OSR 2               // Frequency oversampling rate (bin subdivision)
#define FTXLIB_MIN_SCORE_DEFAULT 10
#define FTXLIB_MIN_SCORE_PATH BOARD_DATA "/ft8lib_min_score.txt"
#define DECODE_BLOCK_STRIDE 2    // Try to decode each N block
#define EARLY_LDPC_ITERATIONS 25 // LDPC iterations on early decoding

static float complex *time_buf;
static float complex *freq_buf;
static fftplan        fft;
static windowf        frame_window;
static float         *rx_window = NULL;

static float symbol_period;
static int   block_size;
static int   subblock_size;
static int   nfft;

static uint8_t n_tones;  // Number of tones for generate message and check minimal length for rx
static uint8_t sync_num; // Length of sync

/* Decode score threshold (minimum candidate score). Initialised from
 * FTXLIB_MIN_SCORE_PATH on first ftx_worker_init() so a power user can
 * tweak sensitivity vs false-positive rate without a rebuild. The file is
 * (re)created with the default value when missing or unparsable. */
static int             ft8lib_min_score = FTXLIB_MIN_SCORE_DEFAULT;

static void ftx_min_score_write_default(void) {
    FILE *wf = fopen(FTXLIB_MIN_SCORE_PATH, "w");
    if (!wf) return;
    fprintf(wf, "%d\n", FTXLIB_MIN_SCORE_DEFAULT);
    fclose(wf);
}

static void ftx_min_score_load_or_create(void) {
    FILE *f = fopen(FTXLIB_MIN_SCORE_PATH, "r");
    if (!f) {
        if (errno == ENOENT) {
            ftx_min_score_write_default();
        }
        ft8lib_min_score = FTXLIB_MIN_SCORE_DEFAULT;
        return;
    }
    int val = FTXLIB_MIN_SCORE_DEFAULT;
    if (fscanf(f, "%d", &val) != 1)
        val = FTXLIB_MIN_SCORE_DEFAULT;
    fclose(f);
    ft8lib_min_score = val;
    if (val == FTXLIB_MIN_SCORE_DEFAULT)
        ftx_min_score_write_default();
}

static int             num_candidates;
static ftx_candidate_t candidate_list[MAX_CANDIDATES];
static ftx_message_t   decoded[MAX_DECODED_MESSAGES];
static ftx_message_t  *decoded_hashtable[MAX_DECODED_MESSAGES];
static ftx_waterfall_t wf;
static int             find_candidates_at;
static char            own_call[12];   /* kept in the hash table: remember_own_call() */
static ftx_worker_stats_t stats;       /* ftx_worker_take_stats() */

static void decode_messages(const ftx_waterfall_t *wf, int *num_candidates, ftx_candidate_t *candidate_list,
                            ftx_message_t *decoded, ftx_message_t **decoded_hashtable, int ldpc_iterations,
                            decoded_msg_cb msg_cb, void *user_data);

static int get_message_snr(const ftx_waterfall_t *wf, const ftx_candidate_t *candidate, ftx_message_t *msg);

/* A station answering a non-standard call of ours (KF0QGT/6Y) sends it as a hash, "<KF0QGT/6Y> W1ABC -05", which
 * decodes only with the hash in the table; the table had it only from our own transmissions and drops a call after
 * 10 quiet slots, so a call to us read "<...> W1ABC -05", not to us, before our first transmission and after a pause.
 * Encoding "CQ <our call>" puts it there; done at each slot (SP2KMO's upstream d10ae10) */
static void remember_own_call(void) {
    ftx_message_t msg;
    char          text[20];

    if (!own_call[0]) return;
    snprintf(text, sizeof(text), "CQ %s", own_call);
    ftx_message_init(&msg);
    ftx_message_encode(&msg, &hash_if, text);
}

void ftx_worker_set_own_call(const char *call) {
    if (!call || strlen(call) >= sizeof(own_call)) {
        own_call[0] = '\0';
        return;
    }
    strcpy(own_call, call);
}

/**
 * Init worker
 */
void ftx_worker_init(int sample_rate, ftx_protocol_t protocol) {
    ftx_min_score_load_or_create();
    memset(&stats, 0, sizeof(stats));   /* nothing of a decoder before */
    float slot_period;

    switch ((int)protocol) {
    case FTX_PROTOCOL_FT2:
        /* FT4 at twice the speed (ft2.h) */
        slot_period = FT2_SLOT_TIME;
        symbol_period = FT2_SYMBOL_PERIOD;
        n_tones = FT4_NN;
        sync_num = FT4_NUM_SYNC;
        break;
    case FTX_PROTOCOL_FT8:
        slot_period = FT8_SLOT_TIME;
        symbol_period = FT8_SYMBOL_PERIOD;
        n_tones = FT8_NN;
        sync_num = FT8_NUM_SYNC;
        break;
    case FTX_PROTOCOL_FT4:
        slot_period = FT4_SLOT_TIME;
        symbol_period = FT4_SYMBOL_PERIOD;
        n_tones = FT4_NN;
        sync_num = FT4_NUM_SYNC;
        break;
    default:
        LV_LOG_ERROR("Unsupported protocol: %lu", protocol);
        return;
    }
    int num_samples = slot_period * sample_rate;

    hashtable_init(256);
    remember_own_call();

    /* FT8 decoder */

    block_size = (int)(sample_rate * symbol_period); // samples corresponding to one FSK symbol
    subblock_size = block_size / TIME_OSR;

    const int max_blocks = (int)(slot_period / symbol_period);
    // TODO: skip bins outside filter
    const int num_bins = sample_rate * symbol_period / 2;

    const size_t mag_stride = (size_t)TIME_OSR * (size_t)FREQ_OSR * (size_t)num_bins * sizeof(WF_ELEM_T);
    if (mag_stride == 0 || (size_t)max_blocks > SIZE_MAX / mag_stride) {
        LV_LOG_ERROR("FT8 worker: mag_size calculation overflow");
        goto error_cleanup;
    }

    size_t mag_size = (size_t)max_blocks * mag_stride;

    wf.max_blocks = max_blocks;
    wf.num_bins = num_bins;
    wf.time_osr = TIME_OSR;
    wf.freq_osr = FREQ_OSR;
    wf.block_stride = TIME_OSR * FREQ_OSR * num_bins;
    wf.mag = (uint8_t *)malloc(mag_size);
    if (!wf.mag) {
        LV_LOG_ERROR("FT8 worker: wf.mag malloc failed");
        goto error_cleanup;
    }
    wf.protocol = ftx_lib_protocol(protocol);   /* FT2 decodes as FT4 */

    find_candidates_at = n_tones - sync_num;

    /* FT8 DSP */
    nfft = block_size * FREQ_OSR;
    float fft_norm = 2.0f / nfft;
    time_buf = (float complex *)malloc(nfft * sizeof(float complex));
    freq_buf = (float complex *)malloc(nfft * sizeof(float complex));
    if (!time_buf || !freq_buf) {
        LV_LOG_ERROR("FT8 worker: time_buf/freq_buf malloc failed");
        goto error_cleanup;
    }
    fft = fft_create_plan(nfft, time_buf, freq_buf, LIQUID_FFT_FORWARD, 0);
    frame_window = windowf_create(nfft);

    rx_window = malloc(nfft * sizeof(float));
    if (!rx_window) {
        LV_LOG_ERROR("FT8 worker: rx_window malloc failed");
        goto error_cleanup;
    }
    float window_norm = 2.0f / nfft;

    for (uint16_t i = 0; i < nfft; i++) {
        rx_window[i] = liquid_hann(i, nfft) * window_norm;
    }

    ftx_worker_reset();
    return;

error_cleanup:
    ftx_worker_free();
}

/**
 * Cleanup worker. Safe to call multiple times or on a half-initialised
 * worker (partial allocations are skipped via NULL checks).
 */
void ftx_worker_free() {
    if (wf.mag) {
        free(wf.mag);
        wf.mag = NULL;
    }
    if (frame_window) {
        windowf_destroy(frame_window);
        frame_window = NULL;
    }
    if (fft) {
        fft_destroy_plan(fft);
        fft = NULL;
    }
    if (time_buf) {
        free(time_buf);
        time_buf = NULL;
    }
    if (freq_buf) {
        free(freq_buf);
        freq_buf = NULL;
    }
    if (rx_window) {
        free(rx_window);
        rx_window = NULL;
    }
    hashtable_delete();
}

/**
 * Reset worker
 */
void ftx_worker_reset() {
    hashtable_cleanup(10);
    remember_own_call();
    wf.num_blocks = 0;
    num_candidates = 0;
    // Initialize hash table pointers
    for (int i = 0; i < MAX_DECODED_MESSAGES; ++i) {
        decoded_hashtable[i] = NULL;
    }
}

int16_t *ftx_worker_ft8_samples(const ftx_message_t *msg, uint16_t signal_freq, uint32_t sample_rate,
                                uint32_t *n_samples) {
    uint8_t tones[FT8_NN];

    ft8_encode(msg->payload, tones);
    return gfsk_synth(tones, FT8_NN, signal_freq, FT8_SYMBOL_BT, FT8_SYMBOL_PERIOD, sample_rate, n_samples);
}

bool ftx_worker_generate_tx_samples(const char *text, const uint16_t signal_freq, const uint32_t sample_rate,
                                    int16_t **samples, uint32_t *n_samples) {
    ftx_message_t    msg;
    ftx_message_rc_t rc = ftx_encode_text(&msg, &hash_if, text);   /* zeroes msg; "<W1ABC> KF0QGT/6Y" as type 4 */

    if (rc != FTX_MESSAGE_RC_OK) {
        LV_LOG_ERROR("Cannot parse message %i", rc);
        return false;
    }

    int16_t *out;

    if (wf.protocol == FTX_PROTOCOL_FT8) {
        out = ftx_worker_ft8_samples(&msg, signal_freq, sample_rate, n_samples);
    } else {
        uint8_t tones[FT4_NN];
        ft4_encode(msg.payload, tones);
        out = gfsk_synth(tones, FT4_NN, signal_freq, FT4_SYMBOL_BT, symbol_period, sample_rate, n_samples);
    }
    if (!out) {
        LV_LOG_ERROR("gfsk_synth allocation failed");
        return false;
    }
    *samples = out;
    return true;
}

void ftx_worker_put_rx_samples(float *samples, uint32_t n_samples) {
    if (wf.num_blocks >= wf.max_blocks) {
        LV_LOG_ERROR("FT8 wf is full");
        return;
    }

    if (n_samples != block_size) {
        LV_LOG_ERROR("n_samples(%llu) is not equal expected block size(%llu)", n_samples, block_size);
        return;
    }

    float *frame_ptr;
    int    offset    = wf.num_blocks * wf.block_stride;
    int    frame_pos = 0;

    for (int time_sub = 0; time_sub < wf.time_osr; time_sub++) {
        windowf_write(frame_window, &samples[frame_pos], subblock_size);
        frame_pos += subblock_size;

        windowf_read(frame_window, &frame_ptr);

        for (size_t i = 0; i < nfft; i++) {
            time_buf[i] = rx_window[i] * frame_ptr[i];
        }

        fft_execute(fft);

        for (int freq_sub = 0; freq_sub < wf.freq_osr; freq_sub++)
            for (int bin = 0; bin < wf.num_bins; bin++) {
                int           src_bin = (bin * wf.freq_osr) + freq_sub;
                complex float freq = freq_buf[src_bin];
                float         mag2 = crealf(freq * conjf(freq));
                float         db = 10.0f * log10f(mag2);
                int           scaled = (int16_t)(db * 2.0f + 240.0f);

                if (scaled < 0) {
                    scaled = 0;
                } else if (scaled > 255) {
                    scaled = 255;
                }

                wf.mag[offset] = scaled;
                offset++;
            }
    }
    wf.num_blocks++;
}

void ftx_worker_decode(decoded_msg_cb msg_cb, bool last, void *user_data) {
    if (wf.num_blocks >= find_candidates_at) {
        if (num_candidates == 0) {
            num_candidates = ftx_find_candidates(&wf, MAX_CANDIDATES, candidate_list, ft8lib_min_score);
            stats.searches++;
            stats.candidates += num_candidates;
            if (last) {     /* not decoded: the caller resets after its last pass */
                stats.last_searches++;
                stats.last_dropped += num_candidates;
            }
        } else if (last) {
            // Last decoding
            decode_messages(&wf, &num_candidates, candidate_list, decoded, decoded_hashtable, LDPC_ITERATIONS, msg_cb,
                            user_data);
        } else if (wf.num_blocks % DECODE_BLOCK_STRIDE == 0) {
            // incremental decoding
            decode_messages(&wf, &num_candidates, candidate_list, decoded, decoded_hashtable, EARLY_LDPC_ITERATIONS,
                            msg_cb, user_data);
        }
    }
}

int ftx_worker_get_block_size() {
    return block_size;
}

bool ftx_worker_is_full() {
    return wf.max_blocks <= wf.num_blocks;
}

void ftx_worker_take_stats(ftx_worker_stats_t *out) {
    *out = stats;
    memset(&stats, 0, sizeof(stats));
}

typedef struct {
    bool                ok;
    ftx_message_t       message;
    ftx_decode_status_t status;
} turbo_cand_res_t;

typedef struct {
    const ftx_waterfall_t *wf;
    const ftx_candidate_t *candidate_list;
    const int             *ready_idx;
    int                    n_ready;
    int                    ldpc_iterations;
    atomic_int             next;
    turbo_cand_res_t      *results;
} turbo_ft8_pool_t;

static void turbo_ft8_run_slice(turbo_ft8_pool_t *pool) {
    for (;;) {
        int k = atomic_fetch_add_explicit(&pool->next, 1, memory_order_relaxed);
        if (k >= pool->n_ready)
            break;
        const ftx_candidate_t *cand = &pool->candidate_list[pool->ready_idx[k]];
        pool->results[k].ok = ftx_decode_candidate(pool->wf, cand, pool->ldpc_iterations,
                                                   &pool->results[k].message, &pool->results[k].status);
    }
}

static void *turbo_ft8_helper(void *arg) {
    turbo_ft8_run_slice((turbo_ft8_pool_t *)arg);
    return NULL;
}

static void decode_messages(const ftx_waterfall_t *wf, int *num_candidates, ftx_candidate_t *candidate_list,
                            ftx_message_t *decoded, ftx_message_t **decoded_hashtable, int ldpc_iterations,
                            decoded_msg_cb msg_cb, void *user_data) {
    // Go over candidates and attempt to decode messages

    if (!num_candidates || *num_candidates <= 0) return;

    /* Use fixed-size array sized to MAX_CANDIDATES instead of a VLA based
     * on *num_candidates so a zero value cannot create a zero-length VLA
     * (undefined behaviour). The early-return guard above makes this safe. */
    int              to_delete_idx[MAX_CANDIDATES];
    int              to_delete_size = 0;
    turbo_cand_res_t results[MAX_CANDIDATES];

    for (int idx = 0; idx < *num_candidates; ++idx) {
        const ftx_candidate_t *cand = &candidate_list[idx];
        if ((cand->time_offset + n_tones - sync_num) >= wf->num_blocks) {
            continue;
        }
        to_delete_idx[to_delete_size++] = idx;
    }

    stats.tried += to_delete_size;

    /* Parallelize pure LDPC candidate decoding across two threads (~1.85x faster on busy bands) */
    turbo_ft8_pool_t pool = {
        .wf              = wf,
        .candidate_list  = candidate_list,
        .ready_idx       = to_delete_idx,
        .n_ready         = to_delete_size,
        .ldpc_iterations = ldpc_iterations,
        .results         = results,
    };
    atomic_init(&pool.next, 0);

    pthread_t helper;
    bool      spawned = false;
    if (to_delete_size >= 4) {
        spawned = (pthread_create(&helper, NULL, turbo_ft8_helper, &pool) == 0);
    }
    turbo_ft8_run_slice(&pool);
    if (spawned) {
        pthread_join(helper, NULL);
    }

    /* Serial hash-table dedup and callback delivery in exact deterministic candidate order */
    for (int k = 0; k < to_delete_size; ++k) {
        const ftx_candidate_t *cand = &candidate_list[to_delete_idx[k]];
        if (!results[k].ok) {
            if (results[k].status.ldpc_errors > 0) {
                LV_LOG_INFO("LDPC decode: %d errors", results[k].status.ldpc_errors);
            } else if (results[k].status.crc_calculated != results[k].status.crc_extracted) {
                LV_LOG_INFO("CRC mismatch!");
            }
            continue;
        }
        ftx_message_t message = results[k].message;
        stats.decoded++;

        float freq_hz = (cand->freq_offset + (float)cand->freq_sub / FREQ_OSR) / symbol_period;
        float time_sec = (cand->time_offset + (float)cand->time_sub / TIME_OSR) * symbol_period;

        LV_LOG_INFO("Checking hash table for %4.1fs / %4.1fHz [%d]...", time_sec, freq_hz, cand->score);
        int  idx_hash = message.hash % MAX_DECODED_MESSAGES;
        bool found_empty_slot = false;
        bool found_duplicate = false;
        int  probes = 0;
        do {
            if (decoded_hashtable[idx_hash] == NULL) {
                LV_LOG_INFO("Found an empty slot");
                found_empty_slot = true;
            } else if ((decoded_hashtable[idx_hash]->hash == message.hash) &&
                       (0 == memcmp(decoded_hashtable[idx_hash]->payload, message.payload, sizeof(message.payload)))) {
                LV_LOG_INFO("Found a duplicate!");
                found_duplicate = true;
            } else {
                LV_LOG_INFO("Hash table clash!");
                idx_hash = (idx_hash + 1) % MAX_DECODED_MESSAGES;
                probes++;
            }
        } while (!found_empty_slot && !found_duplicate && probes < MAX_DECODED_MESSAGES);
        if (found_duplicate) stats.duplicates++;
        else if (!found_empty_slot) stats.table_full++;     /* the slot's table of messages full: this one is lost */

        if (found_empty_slot) {
            // Fill the empty hashtable slot
            memcpy(&decoded[idx_hash], &message, sizeof(message));
            decoded_hashtable[idx_hash] = &decoded[idx_hash];

            char             text[FTX_MAX_MESSAGE_LENGTH];
            ftx_message_rc_t unpack_status = ftx_message_decode(&message, &hash_if, text);
            if (unpack_status == FTX_MESSAGE_RC_ERROR_TYPE && hound_unpack_dxpedition(&message, text))
                unpack_status = FTX_MESSAGE_RC_OK; /* a Fox's multi-stream message */
            if (unpack_status != FTX_MESSAGE_RC_OK) {
                LV_LOG_INFO("Error [%d] while unpacking!", (int)unpack_status);
                stats.unpack_errors++;
            } else {
                stats.delivered++;
                int snr = get_message_snr(wf, cand, &message);
                msg_cb(text, snr, freq_hz, time_sec, user_data);
            }
        }
    }
    // Remove decoded candidate;
    ftx_delete_candidates(to_delete_idx, to_delete_size, candidate_list, num_candidates);
}

static int get_message_snr(const ftx_waterfall_t *wf, const ftx_candidate_t *candidate, ftx_message_t *msg) {
    uint8_t n_tones = (wf->protocol == FTX_PROTOCOL_FT4) ? FT4_NN : FT8_NN;
    uint8_t tones[n_tones];

    if (wf->protocol == FTX_PROTOCOL_FT4) {
        ft4_encode(msg->payload, tones);
    } else {
        ft8_encode(msg->payload, tones);
    }
    return ftx_get_snr(wf, candidate, tones, n_tones);
}
