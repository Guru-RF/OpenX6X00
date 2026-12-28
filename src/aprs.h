/* SPDX-License-Identifier: LGPL-2.1-or-later
 * APRS positions on Mercury's DATAC3 broadcast port. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

/* 126 bytes less Mercury's header and length. KISS command outside the AX.25 frame. */
#define APRS_MAX_FRAME 123
#define APRS_BEACON_SIZE 39
#define APRS_HEARD 24

typedef struct {
    char   call[10]; /* six characters, -15 and NUL */
    double lat, lon;
    time_t at;
} aprs_station_t;

typedef struct {
    aprs_station_t heard[APRS_HEARD]; /* most recent first, by call and SSID */
    int            count;
    uint8_t        bytes[1 + APRS_MAX_FRAME];
    size_t         used;
    bool           in_frame, escaped;
} aprs_rx_t;

#ifdef __cplusplus
extern "C" {
#endif

/* A complete KISS command 0, UI, no path or FCS. False for an invalid call or position. */
bool aprs_beacon(uint8_t out[APRS_BEACON_SIZE], const char *call, double lat, double lon);

/* Feed arbitrary chunks of the TCP stream. True if the station list changed. */
bool aprs_receive(aprs_rx_t *rx, const uint8_t *data, size_t len, time_t now);

#ifdef __cplusplus
}
#endif
