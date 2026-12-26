/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - QSO state for the keyboard digital modes
 *
 *  The correspondent's callsign and the RST reports that macro tokens
 *  (<CALL>, <RST>, <RSTR>) expand to. Kept outside any one mode, so a
 *  callsign picked up in one window is still there in another.
 *
 *  The callsign can be typed in or picked up automatically from the
 *  received text.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "qso_log.h"

const char *digi_qso_dx(void);
void        digi_qso_set_dx(const char *call);

/* Forget the callsign and put both reports back to 599. */
void        digi_qso_clear(void);

/* Set the whole report (readability 1-5, strength and tone 1-9). */
bool        digi_qso_set_rst(bool received, const char *rst);

/* Step only the strength digit. df > 0 steps up,
 * df < 0 down (wrapping 9 <-> 1), df == 0 only reads. Returns the
 * strength digit. */
uint8_t     digi_qso_change_rst_sent(int16_t df);
uint8_t     digi_qso_change_rst_rcvd(int16_t df);
const char *digi_qso_rst_sent(void);
const char *digi_qso_rst_rcvd(void);

/* Save the current fields to the worked list and day or activation log. */
void        digi_qso_log(qso_log_mode_t mode, uint32_t freq_hz);

/* Feed decoded characters on the GUI thread. With auto pickup enabled
 * a bare call fills an empty DX field and "DE <call>" sets it outright.
 * Only the latter returns a call for PSK Reporter, even with pickup off. */
const char *digi_qso_feed_rx(char c);
bool        digi_qso_autograb(void);
bool        digi_qso_toggle_autograb(void);

#ifdef __cplusplus
}
#endif
