/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <unistd.h>

#include "lvgl/lvgl.h"

lv_obj_t *waterfall_init(lv_obj_t *parent);
/* The height left under the spectrum: at start, and again when the spectrum changes */
void waterfall_set_height(lv_coord_t h);
void waterfall_set_visible(bool show);

/* A row from the DSP thread: size dB values over width_hz centred on base_freq (0: not known) */
void waterfall_data(float *db, uint16_t size, bool tx, uint32_t base_freq, uint32_t width_hz);

/* The colour scale: from the band's settings, or (auto levels) from the DSP */
void waterfall_min_max_reset();
void waterfall_update_min(float db);
void waterfall_update_max(float db);
/* Its limits (dB) for the rows, the reference level applied */
void waterfall_get_levels(bool tx, float *min, float *max);

/* The Walkie Talkie screen's mini waterfall (walkie.c, #302): the newest h rows, the newest at the top, as w x h
 * pixels in buf, over span Hz centred on center, in the waterfall's colours. Each call brings buf up to date: the new
 * rows scrolled in, or all of it when the view, the colours or the buffer changed. True when buf changed */
bool waterfall_mini_draw(lv_color_t *buf, lv_coord_t w, lv_coord_t h, uint32_t center, uint32_t span);

/* Fixed mode (cfg_wf_mode): the displayed span stays put and the VFO moves across it.
 * Returns how far (Hz) the centre of the received data is from the display centre;
 * always 0 in Centered mode. Moves the view on when the VFO line leaves its room on the
 * spectrum's span, as Settings > Display > WATERFALL Jump at and Jump to
 * say (cfg_wf_fixed_jump, cfg_wf_fixed_after, #10): by default back onto the received data
 * once they or the VFO are 40% of the span from the centre.
 * With Cursor (cfg_cursor_on, #243) in either mode: the display is centred on the LO's place, the received data there
 * to within 50 Hz. */
int32_t waterfall_view_shift(void);

/* LV_EVENT_DRAW_MAIN_END of an object drawn on the DRM primary plane (waterfall,
 * spectrum): its area of the GUI fully transparent, whatever is behind it */
void direct_hole_cb(lv_event_t *e);

/* Dialogs draw the waterfall one refresh in k, and back to every one */
void waterfall_refresh_period_set(uint8_t k);
void waterfall_refresh_reset();
/* Drawn again now, whole, at the next refresh even under a dialog: the screen seen again after the dark or the
 * screensaver (screen_light.c) */
void waterfall_redraw();
