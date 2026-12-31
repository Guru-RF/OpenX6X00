/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Field Ops, Competitions. The saved x6100-field contests list.
 */

#pragma once

#include <stdbool.h>
#include <stdio.h>
#include <time.h>

typedef struct {
    time_t start, end;
    char   name[129];
} field_contest_t;

/* Next session overlapping [now, now + 8 days). Set *change to zero before
 * the first row. After the last it holds the next change to the view, if any. */
bool field_contest_next(FILE *file, time_t now, field_contest_t *contest, time_t *change);
