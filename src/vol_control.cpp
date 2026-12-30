/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY
 */

/* The VOL knob: as the MFK (mfk.cpp), with its state kept in its device (vol->state, the
 * keys it sends depend on it). In walkie mode it is the volume only. */

#include "vol_control.h"

#include "radio_controls.h"
#include "knob_info.h"

extern "C" {
#include "main.h"
#include "msg_box.h"
#include "walkie.h"
}
#include "voice.h"

static cfg_ctrl_t vol_ctrl = CTRL_VOL;

void vol_init() {
    vol_ctrl = controls_encoder_start(ENCODER_BIND_VOL);
    knobs_set_vol_param(vol_ctrl);
}

void vol_update(int16_t diff) {
    std::string msg(64, '\0');

    bool show_readout = controls_encoder_update(vol_ctrl, diff, msg);
    voice_trace("vol_update diff %i ctrl %i: [%s]", diff, (int)vol_ctrl, msg.c_str());
    if (!(vol_ctrl == CTRL_VOL && diff)) {     /* a turned volume: radio_change_vol() says it */
        voice_say_ctrl(msg.c_str());
    }

    if (show_readout && !knobs_visible()) {
        msg_update_knob(ENCODER_BIND_VOL, msg.c_str(), vol->state == VOL_STATE_EDIT);
    }
}

void vol_change_ctrl(int16_t dir) {
    if (dir == 0) {
        LV_LOG_ERROR("Unknown direction for change control (0)");
        return;
    }
    if (walkie_on()) {
        return;
    }
    vol_ctrl = controls_encoder_get_next(ENCODER_BIND_VOL, vol_ctrl, dir);
    controls_encoder_remember(ENCODER_BIND_VOL, vol_ctrl);
    knobs_set_vol_param(vol_ctrl);
    vol_update(0);
}

void vol_say_state() {
    if (!voice_is_on()) {
        return;
    }

    std::string msg(64, '\0');

    controls_encoder_update(vol_ctrl, 0, msg);
    voice_say_knob_state("VOL", vol->state == VOL_STATE_SELECT, msg.c_str());
}

cfg_ctrl_t vol_get_ctrl() {
    return vol_ctrl;
}

static void select_for_edit(cfg_ctrl_t ctrl) {
    vol_ctrl   = ctrl;
    vol->state = VOL_STATE_EDIT;
    knobs_set_vol_param(vol_ctrl);
    knobs_set_vol_state(true);
}

void vol_return_to_volume() {
    if (vol_ctrl != CTRL_VOL || vol->state != VOL_STATE_EDIT) {
        select_for_edit(CTRL_VOL);
    }
}

void vol_set_ctrl(cfg_ctrl_t ctrl) {
    select_for_edit(ctrl);
    vol_update(0);
}
