// SPDX-License-Identifier: LGPL-2.1-or-later

#include "swl_list.h"

#include <math.h>
#include <stdlib.h>

void swl_list_free(swl_list_t *list) {
    free(list->rows);
    *list = (swl_list_t){0};
}

bool swl_list_refresh(swl_list_t *list, time_t now, int32_t dial, bool (*can_tune)(int32_t)) {
    uint32_t revision = broadcast_db_revision();
    bool reload = revision != list->revision;
    struct tm utc;

    if (!reload && list->minute == now / 60) return false;

    /* Keep the same schedule line if it is still on air, even with multiple stations
     * on one frequency. Otherwise stay near it. Opening starts near the dial. */
    const broadcast_match_t *keep = NULL;
    if (list->count) {
        dial = list->rows[list->selected].hz;
        if (!reload) keep = list->rows[list->selected].station;
    }

    size_t n = broadcast_db_count();
    if (reload) {
        free(list->rows);
        list->rows = n ? calloc(n, sizeof(*list->rows)) : NULL;
    }
    list->minute = now / 60;
    list->revision = revision;
    list->count = list->selected = 0;
    if (!list->rows || !gmtime_r(&now, &utc)) return true;

    int32_t nearest = INT32_MAX;
    for (size_t i = 0; i < n; i++) {
        const broadcast_match_t *m = broadcast_db_on_air_at(i, &utc);
        if (!m) continue;
        double hz = m->freq_khz * 1000.0;
        if (!(hz >= 1 && hz <= INT32_MAX)) continue;
        int32_t f = lround(hz);
        if (!can_tune(f)) continue;
        int32_t distance = abs(f - dial);
        if (m == keep || distance < nearest) {
            nearest = distance;
            list->selected = list->count;
        }
        list->rows[list->count++] = (swl_row_t){m, f};
    }
    return true;
}

int32_t swl_list_select(swl_list_t *list, int row, bool press) {
    if (row < 0 || row >= list->count || list->revision != broadcast_db_revision()) return 0;
    bool moved = row != list->selected;

    list->selected = row;
    return press || (moved && list->auto_tune) ? list->rows[row].hz : 0;
}
