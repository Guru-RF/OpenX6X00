// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Choose once per new contact, before it goes to any of the logs. Safe on the FT8 decoder thread. */
float log_power(float radio_watts);

/* GUI thread. The override lives only for this band and mode, in memory. */
void log_power_init(void);
void log_power_hold(void);
bool log_power_cancel_entry(void);
void log_power_clear(void);

#ifdef __cplusplus
}
#endif
