/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE on the air (#272): a frame at a time through tx_player.c, the way the other digital modes transmit. The one
 *  ALE file that keys the radio, and only between ale_tx_allow(true) and ale_tx_allow(false): while the window is open.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "ale.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ALE_TX_IDLE = 0,    /* nothing sent yet */
    ALE_TX_ON,          /* a frame is going out */
    ALE_TX_SENT,        /* the last one went out whole */
    ALE_TX_CUT          /* it was stopped, or never started */
} ale_tx_t;

/* Off when the GUI starts. Off: nothing is sent, and a frame on the air is stopped */
void ale_tx_allow(bool on);

/* False when it is not sent: not allowed, a frame is going out, or the operator has the PTT */
bool ale_tx_send(const ale_frame_t *f);
void ale_tx_stop(void);     /* at once: within a block of audio (46 ms), what the sound card has is not played */

ale_tx_t ale_tx_state(void);

#ifdef __cplusplus
}
#endif
