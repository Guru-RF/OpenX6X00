/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#pragma once

#if HAVE_LIBGPS
#include <gps.h>          /* gpsd client library; optional for USB GPS */
#endif
#include <stdbool.h>      /* for the C files that include only this */

typedef enum {
    GPS_STATUS_WAITING=0,
    GPS_STATUS_WORKING,
    GPS_STATUS_RESTARTING,
    GPS_STATUS_EXITED,
} gps_status_t;

void gps_init();

gps_status_t gps_status();

/* Position only, any thread, age in seconds. Prefer a current gpsd fix, then live
 * network NMEA. Keep gpsd's last fix for callers that allow an older position. */
#define GPS_FRESH_S 10
typedef enum { GPS_FIX_NONE, GPS_FIX_GPSD, GPS_FIX_NETWORK } gps_source_t;

gps_source_t gps_position(double *lat, double *lon, int *age);
bool gps_last_fix(double *lat, double *lon, int *age);

/* The phone's position, sent by the Panel page ("pos"): kept apart from gpsd's, any thread; acc the phone's own
 * accuracy in metres. False before the first */
void gps_phone_set(double lat, double lon, int acc);
bool gps_phone_fix(double *lat, double *lon, int *age, int *acc);
