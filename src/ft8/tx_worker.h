/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - FT8 TX player
 *
 *  Copyright (c) 2026
 */

/*
 *  Synthesises an FT8/FT4 TX waveform from tx_text and pushes it to the
 *  audio output with per-block ALC-based gain correction. Blocks for the
 *  duration of one slot, so it is invoked from the decode thread between
 *  RX frames.
 *
 *  The caller supplies an abort-check callback that the worker polls each
 *  block, so dialog state (e.g. dialog_ft8.c's ft8_state_t) can preempt
 *  TX without this module owning that state itself.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <ft8lib/message.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "../tx_player.h"   /* tx_abort_fn_t, the caller's stop */

typedef enum {
    TX_WORKER_SENT,     /* to its end */
    TX_WORKER_STOPPED,  /* aborted, no audio made, or the player did not key */
    TX_WORKER_LATE,     /* FT8/FT4 not keyed: so late into its slot that more than a fifth would be left out */
} tx_worker_rc_t;

/* Latest FT8 selection the player can still accept, seconds from the slot boundary.
 * slot_run checks the actual sample count and time again before keying. */
float tx_worker_ft8_limit(void);

/* One FT8 slot from an already packed message, independent of the FT8 app's selected protocol. */
tx_worker_rc_t tx_worker_ft8(const ftx_message_t *msg, tx_abort_fn_t abort_check, void *ctx);

/* Transmit tx_text */
tx_worker_rc_t tx_worker_run(const char    *tx_text,
                             int32_t        offset_hz,
                             int32_t        audio_sample_rate,
                             float          base_gain_offset,
                             tx_abort_fn_t  abort_check,
                             void          *abort_check_ctx);

#ifdef __cplusplus
}
#endif
