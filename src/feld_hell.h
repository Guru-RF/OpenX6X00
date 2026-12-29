// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>

#define HELL_COLS 7
#define HELL_ROWS 14          /* half dots, bottom first */
#define HELL_TONE_HZ 1500
#define HELL_TX_RATE 44100
#define HELL_RX_RATE 11025

/* Number of columns, or zero for empty input or insufficient capacity.
 * Lower case folds to upper, unknown characters print as '?'. */
size_t hell_encode(const char *text, uint16_t *columns, size_t capacity);

/* Zero-initialise with the columns and their count. The caller owns the columns. */
typedef struct {
    const uint16_t *columns;
    size_t count;
    unsigned sample;
    double phase;
} hell_tx_t;

size_t hell_tx_fill(int16_t *audio, size_t n, void *ctx);

/* Start at any time with a zeroed receiver. Each complete column has 14
 * intensities from 0 (paper) to 255 (ink), independent of character phase. */
typedef struct {
    double phase;
    float i, q, peak;
    unsigned sample, row;
    uint8_t ink[HELL_ROWS];
} hell_rx_t;

typedef void (*hell_print_fn)(const uint8_t ink[HELL_ROWS], void *ctx);
void hell_rx_audio(hell_rx_t *rx, const float *audio, size_t n, hell_print_fn print, void *ctx);
