/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The codec playback path shared by TCI and wfview. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TX_SILENCE_MS 500
#define TX_LIMIT_MS (180 * 1000)

typedef struct {
    double  pos;
    int16_t prev;
} network_tx_t;

/* Begin and end on the GUI thread. The caller owns a successful start until end,
 * even if the radio drops the modem bit in the meantime (e.g. SWR protection). */
bool network_tx_begin(network_tx_t *tx);
void network_tx_end(network_tx_t *tx, bool drain);

/* On the owning socket thread, while keyed. Mono, 8 to 48 kHz, up to 2048 samples. */
void network_tx_play(network_tx_t *tx, const int16_t *pcm, size_t frames, uint32_t rate);
