/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - QO-100 (#394): the satellite's frequencies and the converters' IFs. See qo100.h
 *
 *  Copyright (c) 2026 RF.Guru
 */

#include "qo100.h"

#include <inttypes.h>
#include <stdio.h>

/* How far a frequency on the RX IF is above the transponder's start */
static int64_t above(const qo100_t *q, int32_t vfo_hz) {
    return (int64_t)vfo_hz - q->rx_if;
}

int64_t qo100_down(const qo100_t *q, int32_t vfo_hz) {
    return QO100_DOWN_HZ + above(q, vfo_hz);
}

int64_t qo100_up(const qo100_t *q, int32_t vfo_hz) {
    return QO100_UP_HZ + above(q, vfo_hz);
}

int32_t qo100_tx_if(const qo100_t *q, int32_t vfo_hz) {
    int64_t up = above(q, vfo_hz);

    return up < 0 || up > QO100_WIDTH_HZ ? 0 : (int32_t)(q->tx_if + up);
}

int32_t qo100_dial(const qo100_t *q, int64_t sat_hz) {
    static const int64_t start[] = {QO100_DOWN_HZ, QO100_UP_HZ};

    for (int i = 0; i < 2; i++) {
        int64_t up = sat_hz - start[i];

        if (up >= -QO100_AROUND_HZ && up <= QO100_WIDTH_HZ + QO100_AROUND_HZ) {
            return (int32_t)(q->rx_if + up);
        }
    }
    return 0;
}

char *qo100_text(int64_t hz, const char *dot, char *buf, size_t size) {
    snprintf(buf, size, "%" PRId64 ".%03d%s%03d", hz / 1000000, (int)(hz / 1000 % 1000), dot, (int)(hz % 1000));
    return buf;
}
