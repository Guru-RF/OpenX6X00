// SPDX-License-Identifier: LGPL-2.1-or-later
// APP > SWL list. Zero-initialise on open, release on exit.

#pragma once

#include "broadcast_db.h"

typedef struct {
    const broadcast_match_t *station;
    int32_t hz;
} swl_row_t;

typedef struct {
    swl_row_t *rows;
    int count, selected;
    bool auto_tune;
    uint32_t revision;
    time_t minute;
} swl_list_t;

/* True when the displayed rows need redrawing. Refresh before reading the station pointers. */
bool swl_list_refresh(swl_list_t *list, time_t now, int32_t dial, bool (*can_tune)(int32_t));
void swl_list_free(swl_list_t *list);

/* The requested frequency in Hz, zero when browsing without a tune. */
int32_t swl_list_select(swl_list_t *list, int row, bool press);
