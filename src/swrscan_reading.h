/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include "swrscan.h"
#include <math.h>

#define SWRSCAN_MIN_MS  850   /* tested on 40 and 80 m with the flat wait */
#define SWRSCAN_FLAT_MS 300   /* without the power going up */
#define SWRSCAN_WAIT_MS 3000  /* from the move, including packets without RF */
#define SWRSCAN_READS   3     /* average on the same point to preserve narrow dips */

typedef struct {
    uint64_t move_ms, ramp_ms, up_ms;
    int peak, n;
    swr_sample_t sum;
} swr_reading_t;

/* Called only on incoming packets. Silence still trips the radio's no-data stop.
 * No TX or zero power breaks an average, but must never restart the point's
 * deadline. Report a gap (both values NAN) if the base keeps sending no RF. */
static inline bool swr_reading(swr_reading_t *r, uint64_t now, bool carrier, bool tx,
                               int vswr, int power, swr_sample_t *out) {
    swr_sample_t sample;
    uint64_t elapsed = now - r->move_ms;

    if (!swr_sample(tx, vswr, power, &sample)) {
        *r = (swr_reading_t){.move_ms = r->move_ms, .ramp_ms = now};
        if (elapsed < SWRSCAN_WAIT_MS) return false;
        *out = (swr_sample_t){NAN, NAN};
        return true;
    }
    if (!carrier) {
        *out = sample;
        return true;
    }

    /* The X6200 FM carrier ramps after each move. SWR reads low on the way
     * up. The final power depends on the load, so wait for a plateau. */
    if (!r->n) {
        if (power > r->peak || power + 1 < r->peak) {
            r->peak = power;
            r->up_ms = now;
        }
        /* A dropout restarts the ramp wait, never the no-RF deadline. */
        if (elapsed < SWRSCAN_MIN_MS || now - r->ramp_ms < SWRSCAN_MIN_MS) return false;
        if (now - r->up_ms < SWRSCAN_FLAT_MS && elapsed < SWRSCAN_WAIT_MS) return false;
    }
    r->sum.vswr += sample.vswr;
    r->sum.watts += sample.watts;
    if (++r->n < SWRSCAN_READS) return false;
    *out = (swr_sample_t){r->sum.vswr / r->n, r->sum.watts / r->n};
    return true;
}
