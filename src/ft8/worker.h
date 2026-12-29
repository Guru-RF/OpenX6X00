/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2024 Georgy Dyuldin aka R2RFE
 */

#pragma once

#include <ft8lib/constants.h>
#include <ft8lib/message.h>

#include <complex.h>
#include <stdbool.h>
#include <stdint.h>

/// @brief Callback for decoded message
typedef void (*decoded_msg_cb)(const char *text, int snr, float freq_hz, float time_sec, void *user_data);

/// @brief Init worker structures
/// @param[in] sample_rate Input audio sample rate
/// @param[in] protocol protocol (FT8/FT4)
void ftx_worker_init(int sample_rate, ftx_protocol_t protocol);

/// @brief Free internal structures
void ftx_worker_free();

/// @brief Reset state before receiving new time slot
void ftx_worker_reset();

/// @brief Our callsign, kept in the callsign hash table so that a reply to a non-standard one ("<KF0QGT/6Y> W1ABC
/// -05") decodes. Set before ftx_worker_init()
void ftx_worker_set_own_call(const char *call);

/* A packed FT8 message, also for TX without a running decoder (Field Ops). */
int16_t *ftx_worker_ft8_samples(const ftx_message_t *msg, uint16_t signal_freq, uint32_t sample_rate,
                                uint32_t *n_samples);

/// @brief Generate audio samples for TX
/// @param[in] text message to send
/// @param[in] signal_freq base signal frequency
/// @param[in] sample_rate output sample rate
/// @param[out] samples pointer to generated audio samples
/// @param[out] n_samples count of samples
/// @return success flag
bool ftx_worker_generate_tx_samples(const char *text, const uint16_t signal_freq, const uint32_t sample_rate,
                                    int16_t **samples, uint32_t *n_samples);

/// @brief Process RX audio samples
/// @param[in] samples audio samples
/// @param[in] n_samples count of samples
void ftx_worker_put_rx_samples(float *samples, uint32_t n_samples);

/// @brief Decode messages
/// @param[in] msg_cb callback for decoded messages
/// @param[in] last flag to perform more heavy search of messages
/// @param[in] user_data pointer to any information to pass to `msg_cb`
void ftx_worker_decode(decoded_msg_cb msg_cb, bool last, void *user_data);

/// @brief Return block size
int ftx_worker_get_block_size();

/// @brief Check that wf is full
bool ftx_worker_is_full();

/// @brief What the decoder did since the last ftx_worker_take_stats() or ftx_worker_init(), counted always (no clock):
/// the FT8 decoder's record of a slot (slot_diag.h, #228) takes them. delivered: messages handed to msg_cb; decoded
/// is duplicates + table_full + unpack_errors + delivered
typedef struct {
    uint32_t searches, candidates;          /* ftx_find_candidates calls, the candidates they found */
    uint32_t last_searches, last_dropped;   /* of them made by a last pass: its candidates are not decoded */
    uint32_t tried, decoded;                /* candidates decoded, of which passed LDPC and CRC */
    uint32_t duplicates, table_full, unpack_errors, delivered;
} ftx_worker_stats_t;

/// @brief Copy the counts into out and start them again from 0
void ftx_worker_take_stats(ftx_worker_stats_t *out);

