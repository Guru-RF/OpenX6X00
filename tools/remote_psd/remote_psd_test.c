/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the Panel's raw spectrum frame (src/remote_psd.c)
 *
 *  Copyright (c) 2026 K5PTB
 */

#include "remote_psd.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            fails++;                                                   \
        }                                                              \
    } while (0)

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int16_t  bin(const uint8_t *f, int i) { return (int16_t)get16(f + RPSD_HEADER + 2 * i); }

int main(void) {
    static uint8_t frame[RPSD_HEADER + 2 * RPSD_MAX_BINS];
    float          db[RPSD_MAX_BINS];

    /* An X6200 base packet: 512 bins of dBm, header in little endian */
    for (int i = 0; i < 512; i++)
        db[i] = -126.0f + (float)i * 0.25f;
    rpsd_info_t info = {.n = 512, .center_hz = 7074000, .span_hz = 192000, .seq = 0x01020304,
                        .kind = RPSD_KIND_BASE_DBM, .flags = RPSD_SETTLING, .zoom = 1};
    size_t len = rpsd_frame(frame, sizeof(frame), &info, db);
    CHECK(len == RPSD_HEADER + 2 * 512);
    CHECK(get16(frame) == 0xFFFC);
    CHECK(frame[0] == 0xFC && frame[1] == 0xFF);
    CHECK(get16(frame + 2) == 512);
    CHECK(get32(frame + 4) == 7074000);
    CHECK(get32(frame + 8) == 192000);
    CHECK(get32(frame + 12) == 0x01020304);
    CHECK(frame[16] == RPSD_KIND_BASE_DBM && frame[17] == RPSD_SETTLING && frame[18] == 1 && frame[19] == 0);
    CHECK(bin(frame, 0) == -1260);
    CHECK(bin(frame, 1) == -1258);              /* -125.75 dB -> -1257.5 rounds away from zero */
    CHECK(bin(frame, 511) == 18);               /* -126 + 127.75 = 1.75 dB -> 17.5 -> 18 */

    /* Rounding, the int16 clamp, and "not a number" */
    float odd[6] = {-0.04f, 0.05f, 4000.0f, -4000.0f, NAN, INFINITY};
    info.n = 6;
    CHECK(rpsd_frame(frame, sizeof(frame), &info, odd) == RPSD_HEADER + 12);
    CHECK(bin(frame, 0) == 0);
    CHECK(bin(frame, 1) == 1);
    CHECK(bin(frame, 2) == INT16_MAX);
    CHECK(bin(frame, 3) == INT16_MIN + 1);      /* clamped, never the no-data value */
    CHECK(bin(frame, 4) == RPSD_NO_DATA);
    CHECK(bin(frame, 5) == RPSD_NO_DATA);

    /* What does not fit, or has no bins, or too many, makes no frame */
    info.n = 512;
    CHECK(rpsd_frame(frame, RPSD_HEADER + 2 * 512 - 1, &info, db) == 0);
    info.n = 0;
    CHECK(rpsd_frame(frame, sizeof(frame), &info, db) == 0);
    info.n = RPSD_MAX_BINS + 1;
    CHECK(rpsd_frame(frame, sizeof(frame), &info, db) == 0);
    info.n = RPSD_MAX_BINS;
    for (int i = 0; i < RPSD_MAX_BINS; i++)
        db[i] = -50.0f;
    CHECK(rpsd_frame(frame, sizeof(frame), &info, db) == sizeof(frame));
    CHECK(rpsd_frame(NULL, sizeof(frame), &info, db) == 0);
    CHECK(rpsd_frame(frame, sizeof(frame), NULL, db) == 0);
    CHECK(rpsd_frame(frame, sizeof(frame), &info, NULL) == 0);

    printf(fails ? "remote_psd_test: %d failed\n" : "remote_psd_test: all passed\n", fails);
    return fails ? 1 : 0;
}
