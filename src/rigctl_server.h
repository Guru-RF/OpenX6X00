/* SPDX-License-Identifier: LGPL-2.1-or-later
 * OpenX6X00 - Hamlib NET rigctl over the network, independent of Winlink.
 */
#pragma once

#include <stdbool.h>

#define RIGCTL_PORT 4533

#ifdef __cplusplus
extern "C" {
#endif

/* GUI thread, at startup and from Settings. Saves the setting. False if the listener could not start. */
bool rigctl_server_set_enabled(bool on);

#ifdef __cplusplus
}
#endif
