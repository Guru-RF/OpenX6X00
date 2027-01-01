/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include <stdbool.h>

/* Expand {CALL} and {HIS} in a static buffer. A NULL his uses the CW page's DX call.
 * Strip {LOG} and, if requested, return the call to log (NULL if none). Expansion
 * itself never logs, so the duration preview can use it too. */
const char *cw_macro_expand(const char *text, const char *his, const char **log_call);

/* Send a stored MSG > CW message and log only if the keyer accepts it.
 * qrss is the dot length in seconds, or zero for normal CW. GUI thread. */
bool cw_macro_send(const char *text, bool beacon, int qrss);

/* From the MSG > CW timer, for a beacon with a delayed start. */
void cw_macro_poll(void);

/* CW Console and Keyboard each log against their own DX selection. The GUI
 * thread calls log_qso once on the first accepted key. Poll through the end,
 * including a stop, so a refused first key never logs the queued contact. */
unsigned cw_macro_send_queued(const char *text, const char *log_line, void (*log_qso)(const char *));
void cw_macro_poll_queued(void);
