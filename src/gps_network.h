/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include <stdbool.h>

/* Settings, GUI thread only. Both values live for this run of the GUI. */
bool gps_network_enabled(void);
int  gps_network_port(void);
bool gps_network_set(bool on, int port);

/* From the TCP reader to gps.c. Only position crosses this boundary. */
void gps_network_report(bool valid, double lat, double lon);
