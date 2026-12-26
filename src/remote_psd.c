/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the Panel's raw spectrum frame (remote_psd.h)
 *
 *  Copyright (c) 2026 K5PTB
 */

#include "remote_psd.h"

#include <math.h>

static uint8_t *put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    return p + 2;
}

static uint8_t *put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
    return p + 4;
}

/* Tenths of a dB, clamped to what an int16 holds, RPSD_NO_DATA kept for "not a number" alone */
static int16_t tenths(float db) {
    if (!isfinite(db))
        return RPSD_NO_DATA;
    float t = roundf(db * 10.0f);
    if (t > (float)INT16_MAX)
        return INT16_MAX;
    if (t < (float)(INT16_MIN + 1))
        return INT16_MIN + 1;
    return (int16_t)t;
}

size_t rpsd_frame(uint8_t *out, size_t cap, const rpsd_info_t *info, const float *db) {
    if (!out || !info || !db || info->n == 0 || info->n > RPSD_MAX_BINS)
        return 0;
    size_t len = RPSD_HEADER + 2u * info->n;
    if (cap < len)
        return 0;

    uint8_t *p = out;
    p = put16(p, RPSD_MARK);
    p = put16(p, info->n);
    p = put32(p, info->center_hz);
    p = put32(p, info->span_hz);
    p = put32(p, info->seq);
    *p++ = info->kind;
    *p++ = info->flags;
    *p++ = info->zoom;
    *p++ = 0;
    for (uint16_t i = 0; i < info->n; i++)
        p = put16(p, (uint16_t)tenths(db[i]));
    return len;
}
