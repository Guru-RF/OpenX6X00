/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the squelch in FM where the base has none (no HW_CAP_FM_SQL: Xiegu's X6100 bases, #727). SQL goes to the
 *  base's squelch register, which mutes every mode but FM, so FM's is done here from the S-meter's readings. The
 *  arithmetic alone: radio.c gives it the readings and mutes, tools/radio_wr12 checks both.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The S-meter's own scale: its readings start at S1 and end at S9+40, dBm */
#define FM_SQL_S1       (-121)
#define FM_SQL_TOP      (-33)
#define FM_SQL_HYST     2       /* dB under the level it opens at, */
#define FM_SQL_TAIL_MS  200     /* for this long: closed. A mobile's flutter does not chop the audio */

typedef struct {
    bool     closed;
    bool     low;       /* under the level since low_ms */
    uint64_t low_ms;
} fm_squelch_t;

/* The reading that opens it: S1 and one dB for each step of SQL, so 12 is S3, 24 S5, 48 S9. Not past what the S-meter
 * can read, or the strongest station would not open it */
static inline float fm_squelch_opens(int32_t sql) {
    int32_t level = FM_SQL_S1 + sql;

    return level < FM_SQL_TOP ? level : FM_SQL_TOP;
}

/* A reading of the S-meter at `ms`; whether FM is to be muted. SQL 0: never. It starts open, and opens at one reading */
static inline bool fm_squelch_step(fm_squelch_t *s, int32_t sql, float dbm, uint64_t ms) {
    float opens  = fm_squelch_opens(sql);
    float closes = opens - FM_SQL_HYST > FM_SQL_S1 ? opens - FM_SQL_HYST : FM_SQL_S1;

    if (sql <= 0 || dbm >= opens) {
        s->closed = s->low = false;
    } else if (dbm > closes) {
        s->low = false;         /* in between: as it is */
    } else if (!s->low) {
        s->low    = true;
        s->low_ms = ms;
    } else if (ms - s->low_ms >= FM_SQL_TAIL_MS) {
        s->closed = true;
    }
    return s->closed;
}
