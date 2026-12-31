/* SPDX-License-Identifier: GPL-3.0-only
 * The receive side of the JS8Call TCP API. All calls on the JS8 window's UI thread.
 */
#pragma once

#include "js8_receive.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Poll on opening and every 250 ms. Speed is the JS8Call submode number.
 * Returns whether at least one address is listening. */
bool js8_tcp_poll(const char *call, int speed, int64_t mono_ms, int64_t utc_ms);
void js8_tcp_message(const js8_rx_msg_t *msg, const char *grid, int64_t dial_hz, int64_t utc_ms);
void js8_tcp_stop(void);

#ifdef __cplusplus
}
#endif
