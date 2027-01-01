/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6200 broadcast FM on GPS / Clock. The base supplies the last UTC minute and its age.
 */
#pragma once

#include "clock_sync.h"
#include "radio_types.h"
#include "rds_report.h"

bool rds_clock_tuned(radio_mode_t mode, int32_t freq);

typedef struct {
    int32_t                freq;
    uint16_t               pi;
    uint32_t               groups;
    uint8_t                received;
    time_t                 utc;
    time_station_reading_t last;
    double                 clock_set;   /* realtime minus monotonic */
    bool                   agree;
} rds_clock_t;

/* Zero the state at Listen/Stop. Feed each report with both host clocks in seconds at the read.
 * A new agreeing pair gives one decision, with the correction in seconds. */
clock_station_rc_t rds_clock_update(rds_clock_t *s, const rds_report_t *r, int32_t freq, double now, double up,
                                    clock_by_t keeper, double *step);
