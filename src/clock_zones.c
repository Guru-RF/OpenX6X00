/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the time zones offered and the one kept: see clock_zones.h
 */

#include "clock_zones.h"
#include "countries.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

const clock_zone_t clock_zones[] = {
#include "clock_zones.inc"
};
const size_t clock_zones_n = sizeof(clock_zones) / sizeof(clock_zones[0]);

/* Between two places, for comparing only */
static float apart(const clock_zone_t *z, float lat, float lon) {
    float rad  = (float)M_PI / 180.0f;
    float dlat = sinf((z->lat - lat) * rad / 2);
    float dlon = sinf((z->lon - lon) * rad / 2);

    return dlat * dlat + cosf(z->lat * rad) * cosf(lat * rad) * dlon * dlon;
}

int clock_zone_find(const char *posix, float lat, float lon) {
    if (!posix || !posix[0]) {
        return -1;
    }
    for (int alike = 0; alike < 2; alike++) {
        int   best = -1;
        float d    = 0;

        for (size_t i = 0; i < clock_zones_n; i++) {
            const clock_zone_t *z = &clock_zones[i];
            float               a;

            if (alike ? !tz_alike(z->posix, posix) : strcmp(z->posix, posix) != 0) {
                continue;
            }
            a = lat > 90 ? 0 : apart(z, lat, lon);
            if (best < 0 || a < d) {
                best = (int)i;
                d    = a;
            }
        }
        if (best >= 0) {
            return best;
        }
    }
    return -1;
}

static bool read_line(FILE *f, char *line, size_t size) {
    line[0] = 0;
    if (!fgets(line, size, f)) {
        return false;
    }
    line[strcspn(line, "\r\n")] = 0;
    return line[0] != 0;
}

int clock_zone_load(const char *path, char *tz, size_t size, bool *stale) {
    char  posix[64], name[64] = "";
    int   z = -1;
    FILE *f = fopen(path, "r");

    *stale = false;
    snprintf(tz, size, "UTC0");
    if (!f) {
        return -1;
    }
    if (!read_line(f, posix, sizeof(posix))) {
        fclose(f);
        return -1;
    }
    read_line(f, name, sizeof(name));
    fclose(f);
    for (size_t i = 0; name[0] && i < clock_zones_n && z < 0; i++) {
        if (!strcmp(clock_zones[i].name, name)) {
            z = (int)i;
        }
    }
    if (z < 0) {
        z = clock_zone_find(posix, 91, 0);      /* kept before the name was, or a name no longer in the list */
    }
    snprintf(tz, size, "%s", z < 0 ? posix : clock_zones[z].posix);
    *stale = z >= 0 && (strcmp(posix, clock_zones[z].posix) || strcmp(name, clock_zones[z].name));
    return z;
}

bool clock_zone_save(const char *path, size_t i) {
    char  tmp[256];
    FILE *f;
    bool  ok;

    if (i >= clock_zones_n || snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)
        || !(f = fopen(tmp, "w"))) {
        return false;
    }
    ok = fprintf(f, "%s\n%s\n", clock_zones[i].posix, clock_zones[i].name) > 0 && fflush(f) == 0
         && fsync(fileno(f)) == 0;
    ok = fclose(f) == 0 && ok && rename(tmp, path) == 0;
    if (!ok) {
        unlink(tmp);
    }
    return ok;
}
