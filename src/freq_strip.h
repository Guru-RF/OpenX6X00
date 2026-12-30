/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Frequency strip: a bar under the top bar with band, VFO frequency,
 *  locator and mode, always shown.
 */

#pragma once

#include "lvgl/lvgl.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

lv_obj_t *freq_strip_init(lv_obj_t *parent);

/* The point between the kHz and the Hz where the main screen writes a frequency, "." or "" (Settings > Display >
 * MAIN SCREEN > Frequency: 14.074.000 or 14.074000, #344): "%i.%03i%s%03i" with it between the two */
const char *freq_strip_dot(void);

void freq_strip_channels_changed(void);
void freq_strip_log_power(void);

/* Shows text instead of the band while the VFO stays on freq_hz. */
void      freq_strip_set_label(const char *text, int32_t freq_hz);

/* Shows dial + offset_hz (FT8 TX audio offset) as the frequency; offset_hz < 0 = plain dial. */
void      freq_strip_set_offset(int32_t offset_hz);
/* Name of the open app, shown before the band (NULL: none) */
void      freq_strip_set_app(const char *name);
/* Static band name for an app sweeping off the dial. NULL restores the dial label. */
void      freq_strip_set_app_band(const char *name);
/* An app window opens (true) or closes: the deck's frequency moves up, out from under it */
void      freq_strip_set_dialog(bool open);
/* The frequency lock changed: LOCK shown while the user's is on (true) */
void      freq_strip_set_lock(bool user_lock);
/* The X6200's WR12 in use (WR12 on HOST, set up: radio.c): WR12 left of NR NB DNF, in the theme's info colour */
void      freq_strip_set_wr12(bool in_use);
/* The CW decoder's speed (WPM), for the strip's CW group (#308); LVGL thread */
void      freq_strip_set_wpm(int wpm);
/* The CW Tuner's bars and the decoder's speed are in the strip now (Settings > Display > MAIN SCREEN > CW tune and
 * WPM, in CW, the strip with the room): the panel over the waterfall leaves them out */
bool      freq_strip_holds_cw(void);

#ifdef __cplusplus
}
#endif
