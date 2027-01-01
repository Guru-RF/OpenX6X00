/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Compare independent RDS clock receptions using WWV's agreement rule.
 */
#include "rds_clock.h"

#include <math.h>

bool rds_clock_tuned(radio_mode_t mode, int32_t freq) {
    return mode == radio_mode_wfm && freq >= 88000000 && freq < 108000000;   /* airband starts at 108 */
}

clock_station_rc_t rds_clock_update(rds_clock_t *s, const rds_report_t *r, int32_t freq, double now, double up,
                                    clock_by_t keeper, double *step) {
    if (!r->utc || s->freq != freq || s->pi != r->pi || r->groups < s->groups || r->received < s->received)
        *s = (rds_clock_t){0};
    if (!r->utc)
        return CLOCK_STATION_NONE;

    /* Polls of one reception are one reading, even as the age and group count rise.
     * At saturation only a different UTC minute can identify another reception. */
    s->groups = r->groups;
    if (r->received == s->received) {
        if (r->utc == s->utc)
            return CLOCK_STATION_NONE;
        if (r->received < UINT8_MAX)
            s->utc = 0;    /* same count but a different minute: missed a reset */
    }

    /* Date the minute on the host clock. A clock move between receptions invalidates the first offset. */
    double                 at = now - r->age_ms / 1000.0;
    time_station_reading_t reading = {at, (double)r->utc - at};
    double                 previous = s->last.raw;

    s->agree     = s->utc && fabs(now - up - s->clock_set) < CLOCK_SYNC_STATION_RIGHT_S &&
                   time_station_agree(&s->last, &reading);
    s->last      = reading;
    s->freq      = freq;
    s->pi        = r->pi;
    s->received  = r->received;
    s->utc       = r->utc;
    s->clock_set = now - up;
    if (!s->agree)
        return CLOCK_STATION_NONE;
    *step = (previous + reading.raw) / 2;
    return clock_sync_station_decide(*step, keeper);
}
