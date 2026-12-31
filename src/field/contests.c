/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Field Ops, Competitions.
 */

#include "contests.h"

#define WINDOW (8 * 86400)

bool field_contest_next(FILE *file, time_t now, field_contest_t *contest, time_t *change) {
    char      line[192];
    long long start, end;

    while (fgets(line, sizeof(line), file)) {
        if (sscanf(line, "%lld\t%lld\t%128[^\r\n]", &start, &end, contest->name) != 3 ||
            start < 0 || start >= end || end <= now || (time_t)end != end)
            continue;
        bool   later = start - now >= WINDOW;
        time_t next  = later ? start - WINDOW + 1 : start > now ? start : end;

        if (!*change || next < *change)
            *change = next;
        if (later)   /* sorted by start */
            break;
        contest->start = start;
        contest->end   = end;
        return true;
    }
    return false;
}
