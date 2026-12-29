/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define POINTS_BAND 160
#define POINTS_ALL  32

typedef struct {
    const char *name;
    int32_t lo, hi;
} swr_band_t;

typedef struct {
    int32_t lo, hi;
    int points;
    int band;
} swr_span_t;

/* A pass starts at index zero and never wraps. The cursor can wrap independently. */
static inline bool swr_next_band(const swr_band_t *bands, const bool *allowed, int count,
                                 int start, swr_span_t *span) {
    for (int i = start; i < count; i++) {
        if (!allowed[i]) continue;
        *span = (swr_span_t){bands[i].lo, bands[i].hi, POINTS_ALL, i};
        return true;
    }
    return false;
}

static inline swr_span_t swr_band_span(const swr_band_t *bands, int i) {
    return (swr_span_t){bands[i].lo, bands[i].hi, POINTS_BAND, i};
}

static inline swr_span_t swr_segment_span(int32_t lo, int32_t hi) {
    return (swr_span_t){lo, hi, POINTS_BAND, -1};
}

static inline int32_t swr_frequency(int32_t lo, int32_t hi, int points, int index) {
    return lo + (int64_t)(hi - lo) * index / (points - 1);
}

typedef struct {
    float vswr, watts;
} swr_sample_t;

/* A keyed base can report 1.0 with no RF. Filter before settling or averaging. */
static inline bool swr_sample(bool tx, int vswr_tenths, int power_tenths, swr_sample_t *sample) {
    if (!tx || power_tenths <= 0) return false;
    *sample = (swr_sample_t){vswr_tenths * 0.1f, power_tenths * 0.1f};
    return true;
}

static inline int swr_band_of(const swr_band_t *bands, int count, int32_t freq) {
    for (int i = 0; i < count; i++)
        if (freq >= bands[i].lo && freq <= bands[i].hi) return i;
    return -1;
}

/* The header follows the sweep point, including in split. Only an idle overview
 * follows the MFK cursor. An empty label suppresses the dial band outside ham bands. */
static inline const char *swr_header_band(const swr_band_t *bands, int count, int32_t freq,
                                          int cursor, bool scanning) {
    int band = !scanning && cursor >= 0 ? cursor : swr_band_of(bands, count, freq);
    return band >= 0 && band < count ? bands[band].name : "";
}
