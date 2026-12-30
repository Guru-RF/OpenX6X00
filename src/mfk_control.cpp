/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY
 */

/* The MFK knob on the main screen: the control it turns (one of those bound to it, or one
 * a button or a screen gives it) and whether turning changes its value or chooses another. */

#include "mfk_control.h"

#include "cluster_column.h"
#include "radio_controls.h"
#include "knob_info.h"
#include "board.h"
#include "tx_player.h"

#include <algorithm>

extern "C" {
#include "msg_box.h"
}
#include "voice.h"

mfk_state_t mfk_state = MFK_STATE_EDIT;
cfg_ctrl_t  mfk_ctrl  = CTRL_SPECTRUM_FACTOR;

/* The knob line, and the cluster column's highlight while the MFK moves through it */
static void show_ctrl(void) {
    knobs_set_mfk_param(mfk_ctrl);
    cluster_column_set_active(mfk_ctrl == CTRL_CLUSTER);
}

void mfk_say_state() {
    if (!voice_is_on()) {
        return;
    }

    std::string msg(64, '\0');

    controls_encoder_update(mfk_ctrl, 0, msg);
    voice_say_knob_state("M F K", mfk_state == MFK_STATE_SELECT, msg.c_str());
}

void mfk_init() {
    mfk_ctrl = controls_encoder_start(ENCODER_BIND_MFK);
    show_ctrl();
}

/* Only the apps with btn_dig_pwr. RTTY runs on the spectrum, FT4 and FT2 in FT8. The MFK proper
 * keeps its control and its edit/choose state throughout. */
bool mfk_digital_power(int32_t steps) {
    switch (main_screen_digital_app_action()) {
        case ACTION_APP_FT8: case ACTION_APP_JS8: case ACTION_APP_RTTY:
        case ACTION_APP_SSTV: case ACTION_APP_WEFAX: case ACTION_APP_ALE:
            break;
        default:
            return false;
    }

    /* Step from the displayed power. A setting above the cap comes back on exit if the operator
     * only turns up against the stop. The setting rounds and applies the supply and transverter limits. */
    float watts = tx_player_power();
    float next = std::clamp(watts + steps * BOARD_PWR_STEP, BOARD_PWR_MIN, tx_digital_cap());
    if (next != watts) cfg_pwr_set(next);
    knobs_show_digital_power(tx_player_power());
    return true;
}

/* Turn by diff (0: no change) and say the value, on the message line when the knob
 * lines are not shown */
void mfk_update(int16_t diff) {
    std::string msg(64, '\0');

    bool show_readout = controls_encoder_update(mfk_ctrl, diff, msg);
    voice_trace("mfk_update diff %i ctrl %i: [%s]", diff, (int)mfk_ctrl, msg.c_str());
    if (!(mfk_ctrl == CTRL_VOL && diff)) {     /* a turned volume: radio_change_vol() says it */
        voice_say_ctrl(msg.c_str());
    }

    if (show_readout && !knobs_visible()) {
        msg_update_knob(ENCODER_BIND_MFK, msg.c_str(), mfk_state == MFK_STATE_EDIT);
    }
}

static void step_ctrl(int16_t dir) {
    mfk_ctrl = controls_encoder_get_next(ENCODER_BIND_MFK, mfk_ctrl, dir);
    show_ctrl();
    mfk_update(0);
}

void mfk_change_ctrl(int16_t dir) {
    if (dir == 0) {
        LV_LOG_ERROR("Unknown direction for change control (0)");
        return;
    }
    step_ctrl(dir);
    controls_encoder_remember(ENCODER_BIND_MFK, mfk_ctrl);
}

/* Without the popup: a control the screen takes and gives back, not one the user chose */
void mfk_set_ctrl_quiet(cfg_ctrl_t ctrl) {
    mfk_ctrl  = ctrl;
    mfk_state = MFK_STATE_EDIT;
    knobs_set_mfk_state(true);
    show_ctrl();
}

void mfk_set_ctrl(cfg_ctrl_t ctrl) {
    mfk_set_ctrl_quiet(ctrl);
    mfk_update(0);
}

/* The cluster column was switched off while one of its MFK items was the active one */
void mfk_cluster_gone() {
    if (mfk_ctrl == CTRL_CLUSTER || mfk_ctrl == CTRL_CLUSTER_ORDER || mfk_ctrl == CTRL_CLUSTER_BANDS ||
        mfk_ctrl == CTRL_CLUSTER_MODES) {
        step_ctrl(+1);
    }
}
