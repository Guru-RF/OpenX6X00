/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the clock's rule (clock_sync.h): which source keeps the clock, which may move it, ntpd's word, a
 *  learned value. Nothing here reads a clock or a file: the host test (tools/clock_sync) drives it.
 */

#include "clock_sync.h"

#include <math.h>

clock_by_t clock_sync_keeper_of(ntpd_source_t ntpd, bool kernel_synced) {
    if (ntpd == NTPD_GPS)
        return CLOCK_BY_GPS;
    if (ntpd == NTPD_SYNCED || (ntpd == NTPD_UNKNOWN && kernel_synced))
        return CLOCK_BY_NTP;
    return CLOCK_BY_NONE;
}

bool clock_sync_may_step(clock_by_t by, clock_by_t keeper, clock_by_t last_by, double step, bool auto_sync) {
    if (keeper == CLOCK_BY_GPS || keeper == CLOCK_BY_NTP)
        return false;       /* kept: the others only measure */
    switch (by) {
        case CLOCK_BY_HAND:
        case CLOCK_BY_STATION:
            return true;    /* asked for: Time Sync pressed, a time station listened to */
        case CLOCK_BY_FT8:
            return auto_sync && (last_by != CLOCK_BY_STATION || fabs(step) >= CLOCK_SYNC_STATION_TRUST_S);
        default:
            return false;
    }
}

clock_station_rc_t clock_sync_station(const time_station_state_t *st, unsigned *seen, double delay, clock_by_t keeper,
                                      double *step) {
    if (!st->on || !st->result || st->result_id == *seen)
        return CLOCK_STATION_NONE;
    *seen = st->result_id;
    *step = st->raw + delay;
    return clock_sync_station_decide(*step, keeper);
}

clock_station_rc_t clock_sync_station_decide(double step, clock_by_t keeper) {
    if (!clock_sync_may_step(CLOCK_BY_STATION, keeper, CLOCK_BY_NONE, step, false))
        return CLOCK_STATION_KEPT;
    return fabs(step) < CLOCK_SYNC_STATION_RIGHT_S ? CLOCK_STATION_RIGHT : CLOCK_STATION_STEP;
}

ntpd_source_t clock_sync_ntpd_reply(const uint8_t *r, size_t n) {
    /* Mode 6 READVAR reply, no error, system association (0). */
    if (n < 12 || (r[0] & 7) != 6 || (r[1] & 0xdf) != 0x82 || r[6] || r[7])
        return NTPD_UNKNOWN;

    int leap   = r[4] >> 6;     /* the system status word: leap bits, then the sync source */
    int source = r[4] & 0x3f;

    if (leap == 3 || source == 0 || source == 5)    /* alarm, unspecified or local clock */
        return NTPD_UNSYNCED;

    /* ntpd reports the SHM driver as sync_uhf_radio (4). The radio's only reference clock
     * is gpsd on SHM 0 (ntp.conf). A position alone says nothing about the selected peer. */
    return source == 4 ? NTPD_GPS : NTPD_SYNCED;
}

bool clock_sync_learn(clock_learned_t *l, float v, float far) {
    if (!isfinite(v))
        return false;
    if (l->n >= 10 && fabsf(v - l->value) > far)
        return false;
    l->value = l->n < 5 ? (l->value * l->n + v) / (l->n + 1) : l->value + 0.05f * (v - l->value);
    l->n++;
    return true;
}

const char *clock_sync_by_name(clock_by_t by) {
    switch (by) {
        case CLOCK_BY_GPS:     return "GPS";
        case CLOCK_BY_NTP:     return "NTP";
        case CLOCK_BY_STATION: return "time station";
        case CLOCK_BY_FT8:     return "FT8";
        case CLOCK_BY_HAND:    return "Time Sync";
        default:               return "clock chip";
    }
}

