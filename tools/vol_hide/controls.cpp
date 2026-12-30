// SPDX-License-Identifier: LGPL-2.1-or-later
#include "radio_controls.h"
#include "knob_info.h"

cfg_ctrl_t displayed, adjusted;
int readouts;

void knobs_set_vol_param(cfg_ctrl_t ctrl) { displayed = ctrl; }
bool controls_encoder_update(cfg_ctrl_t ctrl, int32_t diff, std::string &) {
    if (diff) adjusted = ctrl;
    ++readouts;
    return true;
}
