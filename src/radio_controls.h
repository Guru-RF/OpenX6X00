/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY
 */

#pragma once

#include "button_bar.h"

#ifdef __cplusplus

/* Turn what a knob controls by diff steps (0: leave it, the message only); msg (made with
 * room, e.g. std::string(64, '\0')) gets "Name: value" or an empty readout. False when a diagnostic replaces the readout. */
bool controls_encoder_update(cfg_ctrl_t ctrl, int32_t diff, std::string &msg);

extern "C" {
#endif

/* The control after current (dir > 0), before it (dir < 0) or current itself if it is
 * bound (dir 0) among those bound to the encoder (ENCODER_BIND_VOL or _MFK) */
cfg_ctrl_t controls_encoder_get_next(encoder_binds_t encoder, cfg_ctrl_t current, int16_t dir);

/* Restore a still-bound choice or use the knob's original starting control. */
cfg_ctrl_t controls_encoder_start(encoder_binds_t encoder);
/* A user selection from the main screen. App controls and temporary owners are skipped. */
void controls_encoder_remember(encoder_binds_t encoder, cfg_ctrl_t ctrl);

/* The band of m metres (40, 20...) as the hand mic's number keys choose it: the active band of that
 * name with the lowest start, with its own memory. Nothing when the current band is already it. */
void controls_set_band_m(int32_t m);

/* Button actions */
void controls_toggle_key_train(button_data_t *data);
void controls_cycle_key_iambic_mode(button_data_t *data);
void controls_cycle_cw_decoder(button_data_t *data);
/* Who reads CW on the main screen, as the Decoder button and the knob show it: "Off", "DeepCW", "Classic" */
const char *controls_cw_decoder_text(void);
void controls_toggle_cw_tuner(button_data_t *data);
void controls_toggle_cw_peak(button_data_t *data);

void controls_toggle_dnf(button_data_t *data);
void controls_toggle_dnf_auto(button_data_t *data);
void controls_toggle_nb(button_data_t *data);
void controls_toggle_nr(button_data_t *data);

void controls_toggle_vox(button_data_t *data);
void controls_toggle_wf_mode(button_data_t *data);
void controls_toggle_wf_3d(button_data_t *data);
void controls_span_wider(button_data_t *data);
void controls_span_narrower(button_data_t *data);

void controls_cw_zap(button_data_t *data);

#ifdef __cplusplus
}
#endif
