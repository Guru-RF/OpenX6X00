/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

typedef struct {
    int         id;
    const char *name;
    double      lat, lon;
    uint16_t    khz[20]; /* USB dial frequencies, zero terminated */
} hfdl_station_t;

typedef struct {
    const hfdl_station_t *station;
    int                   hz;
} hfdl_channel_t;

/* Flat list in station order. A frequency shared by two stations has two rows. */
hfdl_channel_t hfdl_channel(int row);

#define HFDL_TRACKS 64
#define HFDL_HISTORY 64
#define HFDL_TTL 1800

typedef struct {
    char   name[16];
    double lat, lon;
    time_t seen;
} hfdl_track_t;

typedef struct {
    unsigned     frames, messages;
    char         log[HFDL_HISTORY][1024]; /* newest at (messages - 1) % HFDL_HISTORY */
    hfdl_track_t tracks[HFDL_TRACKS];
    int          count;
} hfdl_data_t;

void hfdl_expire(hfdl_data_t *data, time_t now);
bool hfdl_parse(hfdl_data_t *data, int hz, const char *line, time_t now);
