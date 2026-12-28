/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Spectrum and waterfall. Keep the saved spectrum_factor and Panel values 1..8
 * as divisors of 100 kHz. The two extra values are IDs, never divisors.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define X6200_PSD_FULL_HZ 384000    /* X6200 FFT_FULL_WIDTH at decimation 0 */

enum { ZOOM_192_KHZ = 9, ZOOM_384_KHZ = 10 };

#ifdef BOARD_X6200
#define ZOOM_WIDEST ZOOM_384_KHZ
#else
#define ZOOM_WIDEST 1
#endif

static inline bool zoom_wide(int32_t z) {
    return z == ZOOM_192_KHZ || z == ZOOM_384_KHZ;
}

static inline int32_t zoom_clamp(int32_t z) {
    /* A settings file from an X6200 on an X6100: use its widest span. */
#ifdef BOARD_X6200
    if (zoom_wide(z)) return z;
#else
    if (zoom_wide(z)) return 1;
#endif
    return z < 1 ? 1 : z > 8 ? 8 : z;
}

static inline int32_t zoom_span_hz(int32_t z) {
    if (z == ZOOM_384_KHZ) return X6200_PSD_FULL_HZ;
    if (z == ZOOM_192_KHZ) return X6200_PSD_FULL_HZ / 2;
    return 100000 / z;
}

/* "Line, zoom" off keeps the waterfall at least 100 kHz wide. */
static inline int32_t waterfall_zoom(int32_t z, bool follow) {
    return follow || zoom_wide(z) ? z : 1;
}

/* Positive detents zoom in. Preserve the intermediate factors the Panel accepts. */
static inline int32_t zoom_step(int32_t z, int diff) {
    while (diff > 0 && z != 8) {
        if (z == ZOOM_384_KHZ) z = ZOOM_192_KHZ;
        else if (z == ZOOM_192_KHZ) z = 1;
        else z = z >= 4 ? 8 : z * 2;
        diff--;
    }
    while (diff < 0 && z != ZOOM_WIDEST) {
        if (z == 1) z = ZOOM_192_KHZ;
        else if (z == ZOOM_192_KHZ) z = ZOOM_384_KHZ;
        else z /= 2;
        diff++;
    }
    return z;
}

/* CAT asks for a half span. Choose the narrowest step that covers it. */
static inline int32_t zoom_for_half_span(int32_t hz) {
    int32_t z = ZOOM_WIDEST;
    while (z != 8) {
        int32_t next = zoom_step(z, 1);
        if (zoom_span_hz(next) / 2 < hz) break;
        z = next;
    }
    return z;
}

/* HW_FFT_DEC is the exponent sent to the base. X6200 has 384/192/96/48 kHz.
 * Both 192 and 100 use the same packet, cropped only for 100. */
static inline uint8_t zoom_fft_dec(int32_t z) {
#ifdef BOARD_X6200
    if (z == ZOOM_384_KHZ) return 0;
    if (z == ZOOM_192_KHZ || z == 1) return 1;
    return z < 4 ? 2 : 3;
#else
    return z < 2 ? 0 : z < 4 ? 1 : z < 8 ? 2 : 3;
#endif
}
