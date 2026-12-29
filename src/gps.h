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

void gps_init(void);

gps_status_t gps_status(void);

/* Only the selected receiver supplies positions. Ages are monotonic seconds. */
#define GPS_FRESH_S 10
typedef enum { GPS_FIX_NONE, GPS_FIX_GPSD, GPS_FIX_NETWORK, GPS_FIX_BLUETOOTH } gps_source_t;

/* Session settings. Zero baud leaves gpsd's speed detection alone. */
typedef struct {
    gps_source_t source;
    int baud, port;
    char peer[18];
    int channel;
} gps_config_t;

extern const int gps_baud_rates[10];
gps_config_t gps_config(void);
bool gps_configure(gps_config_t config);

typedef struct {
    double lat, lon;
    int quality, used;     /* GGA quality, satellites used (-1 if absent) */
    double hdop;           /* horizontal dilution of precision, zero if absent */
} gps_reading_t;

gps_source_t gps_reading(gps_reading_t *reading, int *age);
gps_source_t gps_position(double *lat, double *lon, int *age);
bool gps_last_fix(double *lat, double *lon, int *age);

/* The phone's position, sent by the Panel page ("pos"): kept apart from gpsd's, any thread; acc the phone's own
 * accuracy in metres. False before the first */
void gps_phone_set(double lat, double lon, int acc);
bool gps_phone_fix(double *lat, double *lon, int *age, int *acc);
