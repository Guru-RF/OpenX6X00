/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - Units (#442, #397): one choice of metric or US units for what the radio's screens show, Settings >
 *  General > STATION > Units, over the choices two apps have of their own: Weather units (#315) and FT8/FT4 info's
 *  km or mi (#227).
 *
 *  Per app, the default, and what a radio updated from a version without it has (no row in params.db): each app as
 *  before, Weather and FT8/FT4 by their own choice, the others in kilometres. Metric or US: every app that follows it
 *  in those units, whatever its own choice says; that choice is kept, and counts again when Units is Per app again.
 *  A value that is none of the three (a row written by hand, or by a later version) is Per app.
 *
 *  Only what is shown: what is stored, sent and worked with stays metric (the distances in km, the range Flights asks
 *  for, the weather's answer, the warnings' limits), each value converted once, where it is written. What has no
 *  metric and US form stays as it is: bearings and tracks in degrees, a squawk, an SNR, a locator.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UNITS_APP    = 0,   /* Per app */
    UNITS_METRIC = 1,
    UNITS_US     = 2,
} units_t;

#define UNITS_KM_MI 1.609344    /* km in a mile */
#define UNITS_M_FT  0.3048      /* metres in a foot */

/* The choice as it counts: UNITS_APP also without the setting and for a value that is no choice */
units_t units_global(void);

/* US units shown: Metric or US as chosen, else (Per app) the app's own choice, false for an app without one */
bool units_us(bool app_us);

/* A distance given in km: its value in miles or km, the unit written ("mi", "km") and said ("miles", "km") */
double      units_dist(double km, bool mi);
const char *units_dist_unit(bool mi);
const char *units_dist_word(bool mi);

/* A distance given in km written as the number alone (units_dist_num) or with its unit (units_dist_fmt, "767 mi"):
 * dec decimals while the number shown is under 10, else whole. Nothing ("") when it is unknown: below 0 or not a
 * finite number. As snprintf, the length it wanted */
int units_dist_num(char *buf, size_t size, double km, int dec, bool mi);
int units_dist_fmt(char *buf, size_t size, double km, int dec, bool mi);

/* Flights: a speed from km/h ("828 km/h", "514 mph"), a height from metres ("10668 m", "35000 ft"), a climb or
 * descent from metres a minute ("+312 m/min", "+1024 ft/min"). Metric cut to the unit as before; US rounded, the
 * height to 25 ft and the climb to 64 ft/min, ADS-B's own steps (units.c) */
int units_speed_fmt(char *buf, size_t size, double kmh, bool us);
int units_alt_fmt(char *buf, size_t size, double m, bool us);
int units_climb_fmt(char *buf, size_t size, double m_min, bool us);

/* Field Ops' map: the scale bar for a zoom, its length in metres and its label: 1 km, 200 m, 50 m; 1 mi, 1000 ft,
 * 200 ft */
double units_scale_bar(int zoom, bool us, char *label, size_t size);

#ifdef __cplusplus
}
#endif
