/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the time zones offered (Settings > General > DATE / TIME, the first-start guide) and the one kept
 *
 *  The list (clock_zones.inc) is made by tools/clock_zones/zones.py from the time zone database, never by hand. The
 *  file kept has the zone's POSIX TZ string on its first line, as it always had (the web pages and older versions read
 *  that), and its name on the second: a zone whose rule changed in the database gets the new rule by its name with the
 *  GUI's next update. No LVGL here.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;       /* the database's: "America/Phoenix" */
    const char *label;      /* as shown: "America/Phoenix (MST)" */
    const char *posix;      /* its TZ string: "MST7" */
    float       lat, lon;   /* the city, degrees north and east */
} clock_zone_t;

/* UTC first, then west to east */
extern const clock_zone_t clock_zones[];
extern const size_t       clock_zones_n;

/* The zone for a TZ string at a place: of those with the string, else with the same offsets and rules under other
 * names (tz_alike), the nearest one. -1 none. Without a place (lat over 90) the first */
int clock_zone_find(const char *posix, float lat, float lon);

/* The zone kept in a file: its place in clock_zones, and the TZ string to use in tz: the list's own, or the file's when
 * the list has no such zone (-1 then); "UTC0" and -1 without a file. *stale: the file is not as clock_zone_save()
 * would write that zone now */
int clock_zone_load(const char *path, char *tz, size_t size, bool *stale);

/* Keep zone i: written beside the file and renamed over it, never a moment with half a file */
bool clock_zone_save(const char *path, size_t i);

#ifdef __cplusplus
}
#endif
