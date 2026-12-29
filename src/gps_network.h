/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include "gps.h"

/* The existing Settings switch and GPS / Clock share one selection. */
bool gps_network_enabled(void);
int  gps_network_port(void);
bool gps_network_set(bool on, int port);

/* GPS worker only. A change to settings interrupts connect, receive or retry. */
void gps_stream_read(const gps_config_t *config, int stop_fd);
typedef enum { NMEA_IGNORE, NMEA_LOST, NMEA_POSITION, NMEA_DATED } nmea_result_t;
nmea_result_t gps_parse_nmea(const char *line, gps_reading_t *reading);
bool gps_report(gps_source_t source, const gps_reading_t *reading);
