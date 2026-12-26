/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - Flights: the aircraft around the radio, on a plot and in a list (dialog_flights.c)
 */
#pragma once

#include "dialog.h"

#ifdef __cplusplus
extern "C" {
#endif

extern dialog_t *dialog_flights;

/* The north-up Flights plot, also used with offline HFDL reports. */
typedef struct {
    double distance, bearing, track;
    bool has_track, selected, emergency, marked, ground;
    const char *label;     /* NULL hides it */
} flight_point_t;

typedef bool (*flight_next_t)(void *state, flight_point_t *point);
void flights_plot_draw(lv_event_t *e, int km, bool mi, flight_next_t next, void *state);

#ifdef __cplusplus
}
#endif
