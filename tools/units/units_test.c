/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of Units (#442, #397, src/units.c), built for both radios by the Makefile:
 *  - the choice, Settings > General > STATION > Units: Per app (no setting, a radio updated from before, or a value
 *    that is none of the choices) leaves each app its own choice, Metric and US are over it;
 *  - what the screens write, in metric as before and in US units: a distance from km with its decimals under 10 of
 *    the unit shown (JS8, Field Ops, Flights, WSPR, Propagation, Winlink), unknown ones empty; Flights' speed, height
 *    and climb (an ADS-B receiver's feet, whole metres from the helper: in feet again on ADS-B's own steps, 25 ft and
 *    64 ft/min, so FL370 is 37000 ft, not 37001); Field Ops' map scale;
 *  - each number converted once, from km: an app whose own choice is US under US is not converted again.
 */
#include "units.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct ParamInt {
    int32_t v;
};

static struct ParamInt global;
struct ParamInt       *cfg_units = &global;

int32_t param_i_get(const struct ParamInt *p) {
    return p->v;
}

static int fails, checks;

static void check(bool ok, const char *what) {
    checks++;
    if (!ok) {
        fails++;
        printf("FAIL %s\n", what);
    }
}

static void check_str(const char *got, const char *want, const char *what) {
    checks++;
    if (strcmp(got, want)) {
        fails++;
        printf("FAIL %s: \"%s\", not \"%s\"\n", what, got, want);
    }
}

static void test_choice(void) {
    static const int32_t no_choice[] = {3, -1, 99, INT32_MIN, INT32_MAX};

    cfg_units = NULL;
    check(units_global() == UNITS_APP, "no setting: Per app");
    check(!units_us(false) && units_us(true), "no setting: each app its own");
    cfg_units  = &global;
    global.v = UNITS_APP;
    check(units_global() == UNITS_APP, "Per app, the default");
    check(!units_us(false), "Per app: an app without its own choice metric (km, as before)");
    check(units_us(true), "Per app: an app's own US kept (Weather units US, FT8/FT4 info mi)");
    global.v = UNITS_METRIC;
    check(units_global() == UNITS_METRIC, "Metric");
    check(!units_us(true) && !units_us(false), "Metric over an app's own US");
    global.v = UNITS_US;
    check(units_global() == UNITS_US, "US");
    check(units_us(false) && units_us(true), "US over an app's own metric");
    for (size_t i = 0; i < sizeof(no_choice) / sizeof(no_choice[0]); i++) {
        char what[64];

        global.v = no_choice[i];
        snprintf(what, sizeof(what), "%ld, no choice: Per app", (long)no_choice[i]);
        check(units_global() == UNITS_APP && !units_us(false) && units_us(true), what);
    }
    global.v = UNITS_APP;
}

static void test_dist(void) {
    static const struct {
        double      km;
        int         dec;
        bool        mi;
        const char *want, *what;
    } cases[] = {
        {1234, 0, false, "1234 km", "metric: whole km, as before"},
        {1234, 0, true, "767 mi", "766.8 mi rounded"},
        {1200, 0, true, "746 mi", "JS8's 1200 km"},
        {20000, 0, true, "12427 mi", "the far side of the world"},
        {9.97, 1, false, "10.0 km", "metric: a tenth while under 10 before rounding, as before"},
        {9.97, 1, true, "6.2 mi", "a tenth of a mile under 10 miles"},
        {16.09344, 1, true, "10 mi", "10 miles exactly: whole"},
        {16.0, 1, true, "9.9 mi", "9.94 miles"},
        {0, 1, false, "0.0 km", "metric nought"},
        {0, 1, true, "0.0 mi", "US nought"},
        {5.5, 2, false, "5.50 km", "Field Ops' map: hundredths under 10, as before"},
        {5.5, 2, true, "3.42 mi", "Field Ops' map in miles"},
        {25, 0, true, "16 mi", "Flights' 25 km range"},
        {50, 0, true, "31 mi", "Flights' 50 km range"},
        {100, 0, true, "62 mi", "Flights' 100 km range"},
        {200, 0, true, "124 mi", "Flights' 200 km range"},
        {400, 0, true, "249 mi", "Flights' 400 km range"},
        {-1, 0, false, "", "unknown (-1): nothing"},
        {-1, 0, true, "", "unknown (-1) in miles: nothing"},
        {NAN, 1, true, "", "not a number: nothing"},
        {INFINITY, 0, false, "", "infinite: nothing"},
    };
    char b[32];

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        units_dist_fmt(b, sizeof(b), cases[i].km, cases[i].dec, cases[i].mi);
        check_str(b, cases[i].want, cases[i].what);
    }
    units_dist_num(b, sizeof(b), 3.7, 1, false);
    check_str(b, "3.7", "the number alone (Field Ops' list): metric");
    units_dist_num(b, sizeof(b), 3.7, 1, true);
    check_str(b, "2.3", "the number alone in miles");
    units_dist_num(b, sizeof(b), 12.4, 1, false);
    check_str(b, "12", "the number alone: whole from 10");
    units_dist_num(b, sizeof(b), -1, 1, true);
    check_str(b, "", "the number alone unknown");
    check(fabs(units_dist(160.9344, true) - 100) < 1e-9 && units_dist(100, false) == 100, "the value: miles or km");
    check_str(units_dist_unit(false), "km", "unit km");
    check_str(units_dist_unit(true), "mi", "unit mi");
    check_str(units_dist_word(false), "km", "said: km, as before");
    check_str(units_dist_word(true), "miles", "said: miles");
    units_dist_fmt(b, 4, 1234, 0, true);
    check_str(b, "767", "cut at its size");
}

static void test_flight(void) {
    char b[32];

    units_speed_fmt(b, sizeof(b), 828, false);
    check_str(b, "828 km/h", "speed metric, as before");
    units_speed_fmt(b, sizeof(b), 827.9, false);
    check_str(b, "827 km/h", "speed metric cut to the km/h, as before");
    units_speed_fmt(b, sizeof(b), 828, true);
    check_str(b, "514 mph", "speed US: 514.5 mph");
    units_speed_fmt(b, sizeof(b), 160.9344, true);
    check_str(b, "100 mph", "speed US: 100 mph");
    units_alt_fmt(b, sizeof(b), 10668, false);
    check_str(b, "10668 m", "height metric, as before");
    units_alt_fmt(b, sizeof(b), 10668, true);
    check_str(b, "35000 ft", "height US: feet");
    units_alt_fmt(b, sizeof(b), 11278, true);
    check_str(b, "37000 ft", "FL370 from the helper's whole metres (11277.6): 37000, not 37001");
    units_alt_fmt(b, sizeof(b), 30, true);
    check_str(b, "100 ft", "100 ft from 30 m, not 98");
    units_alt_fmt(b, sizeof(b), -30, true);
    check_str(b, "-100 ft", "below sea level");
    units_climb_fmt(b, sizeof(b), 300, false);
    check_str(b, "+300 m/min", "climb metric, as before");
    units_climb_fmt(b, sizeof(b), 312, true);
    check_str(b, "+1024 ft/min", "climb US: 1024 ft/min from the helper's 312 m/min");
    units_climb_fmt(b, sizeof(b), -600, false);
    check_str(b, "-600 m/min", "descent metric");
    units_climb_fmt(b, sizeof(b), -605, true);
    check_str(b, "-1984 ft/min", "descent US: -1984 ft/min from -605 m/min, not -1985");
}

static void test_scale(void) {
    static const struct {
        int         zoom;
        bool        us;
        double      m;
        const char *label;
    } cases[] = {
        {13, false, 1000, "1 km"}, {15, false, 200, "200 m"}, {16, false, 200, "200 m"}, {17, false, 50, "50 m"},
        {19, false, 50, "50 m"},   {13, true, 1609.344, "1 mi"}, {15, true, 304.8, "1000 ft"},
        {17, true, 60.96, "200 ft"},
    };
    char b[16];

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        char   what[48];
        double m = units_scale_bar(cases[i].zoom, cases[i].us, b, sizeof(b));

        snprintf(what, sizeof(what), "map scale at zoom %d, %s", cases[i].zoom, cases[i].us ? "US" : "metric");
        check(fabs(m - cases[i].m) < 1e-9, what);
        check_str(b, cases[i].label, what);
    }
}

/* Converted once: the screens hand km over and the choice is a yes or no, so an app whose own choice is miles under
 * US shows the miles of the km, not the miles of those miles */
static void test_once(void) {
    char b[32];

    global.v = UNITS_US;
    units_dist_fmt(b, sizeof(b), 1609.344, 0, units_us(true));
    check_str(b, "1000 mi", "US over an app's own mi: once");
    units_dist_fmt(b, sizeof(b), 1609.344, 0, units_us(false));
    check_str(b, "1000 mi", "US over an app without its own: once");
    global.v = UNITS_METRIC;
    units_dist_fmt(b, sizeof(b), 1609.344, 0, units_us(true));
    check_str(b, "1609 km", "Metric over an app's own mi: the km themselves");
    global.v = UNITS_APP;
}

int main(void) {
    test_choice();
    test_dist();
    test_flight();
    test_scale();
    test_once();
    printf("units (%s): %d checks, %d failed\n",
#ifdef BOARD_X6200
           "X6200",
#else
           "X6100",
#endif
           checks, fails);
    return fails != 0;
}
