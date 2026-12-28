/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "../cluster/spots.h"

typedef struct {
    const char *type;
    char        ref[16];
    const char *mode;
    uint16_t    age_min;
} hunter_row_t;

/* The extra columns for one cluster spot. False for ordinary DX. */
bool hunter_row(const cluster_spot_t *spot, uint16_t now_min, hunter_row_t *row);
