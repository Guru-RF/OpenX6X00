/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - Units (#442, #397): Settings > General > STATION > Units over each app's own choice, and the numbers
 *  written in its units (units.h)
 */
#include "units.h"

#include "cfg/cfg_api.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>

units_t units_global(void) {
    int32_t v = cfg_units ? param_i_get(cfg_units) : UNITS_APP;

    return v == UNITS_METRIC || v == UNITS_US ? (units_t)v : UNITS_APP;
}

bool units_us(bool app_us) {
    units_t u = units_global();

    return u == UNITS_APP ? app_us : u == UNITS_US;
}

double units_dist(double km, bool mi) {
    return mi ? km / UNITS_KM_MI : km;
}

const char *units_dist_unit(bool mi) {
    return mi ? "mi" : "km";
}

const char *units_dist_word(bool mi) {
    return mi ? "miles" : "km";
}

int units_dist_num(char *buf, size_t size, double km, int dec, bool mi) {
    double v;

    if (!isfinite(km) || km < 0) {
        if (size) buf[0] = 0;
        return 0;
    }
    v = units_dist(km, mi);
    return snprintf(buf, size, "%.*f", v < 10 ? dec : 0, v);
}

int units_dist_fmt(char *buf, size_t size, double km, int dec, bool mi) {
    int n = units_dist_num(buf, size, km, dec, mi);

    if (n <= 0 || (size_t)n >= size) return n;
    return n + snprintf(buf + n, size - n, " %s", units_dist_unit(mi));
}

int units_speed_fmt(char *buf, size_t size, double kmh, bool us) {
    if (us) return snprintf(buf, size, "%ld mph", lround(kmh / UNITS_KM_MI));
    return snprintf(buf, size, "%d km/h", (int)kmh);
}

/* The height and the climb come from ADS-B in feet, on its steps of 25 ft and 64 ft/min, and the helper
 * (x6100-flights) gives them in whole metres: back on those steps they are the feet sent, FL370 37000 ft, not 37001 */
int units_alt_fmt(char *buf, size_t size, double m, bool us) {
    if (us) return snprintf(buf, size, "%ld ft", lround(m / UNITS_M_FT / 25) * 25);
    return snprintf(buf, size, "%d m", (int)m);
}

int units_climb_fmt(char *buf, size_t size, double m_min, bool us) {
    if (us) return snprintf(buf, size, "%+ld ft/min", lround(m_min / UNITS_M_FT / 64) * 64);
    return snprintf(buf, size, "%+d m/min", (int)m_min);
}

double units_scale_bar(int zoom, bool us, char *label, size_t size) {
    int m = zoom >= 17 ? 50 : zoom >= 15 ? 200 : 1000;

    if (us) {
        int ft = zoom >= 17 ? 200 : zoom >= 15 ? 1000 : 0;

        if (!ft) {
            snprintf(label, size, "1 mi");
            return UNITS_KM_MI * 1000;
        }
        snprintf(label, size, "%d ft", ft);
        return ft * UNITS_M_FT;
    }
    snprintf(label, size, m >= 1000 ? "%d km" : "%d m", m >= 1000 ? m / 1000 : m);
    return m;
}
