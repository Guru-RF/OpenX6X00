/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6200 baseband report on broadcast FM.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

typedef struct rds_report {
    uint16_t pi;
    uint32_t groups, age_ms;
    uint8_t  received;
    time_t   utc;           /* minute start, zero if absent or invalid */
    char     name[9];       /* programme service name, without padding */
} rds_report_t;

typedef bool (*rds_read_fn)(int fd, uint16_t reg, uint8_t *buf, uint16_t len);

/* False if the base has no readable layout 1 report. A supported report can be empty. */
bool rds_report_read(int fd, rds_read_fn read_reg, rds_report_t *report);
