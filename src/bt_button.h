/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - what the headset's play/pause button does as a PTT (Settings > Bluetooth > BUTTON PTT): from the
 *  presses counted since the GUI last looked (bt_dev_button_take, every 100 ms in screen_main.c's btn_poll_cb),
 *  whether the headset's mic is on the air and what keyed it, and the switch. Fail closed (#506):
 *  - a press lets go of a TX the button keyed, also with BUTTON PTT switched off since: it can always be stopped;
 *  - with BUTTON PTT on, a press lets go of the side PTT key's headset TX too, as before;
 *  - from receive one press alone keys: several seen at once (the GUI held up for a moment, a press to key and one to
 *    let go) leave unknown which came last, and they key nothing;
 *  - with BUTTON PTT off a press does nothing else.
 *  Whether the radio may key (CW, the hands-free mic, an app on the air, the band) screen_main.c says after it.
 *  Header only, for screen_main.c and its host test (tools/bt_button).
 */
#pragma once

#include <stdbool.h>

typedef enum {
    BT_BUTTON_NONE,         /* nothing: no press, or BUTTON PTT off */
    BT_BUTTON_STOP,         /* let go of the headset's TX */
    BT_BUTTON_KEY,          /* key the headset's mic, where the radio may */
    BT_BUTTON_UNSURE,       /* several presses at once from receive: nothing keyed */
} bt_button_act_t;

static inline bt_button_act_t bt_button_act(int presses, bool mic_tx, bool by_button, bool enabled) {
    if (presses <= 0) return BT_BUTTON_NONE;
    if (mic_tx) return (enabled || by_button) ? BT_BUTTON_STOP : BT_BUTTON_NONE;
    if (!enabled) return BT_BUTTON_NONE;
    return presses == 1 ? BT_BUTTON_KEY : BT_BUTTON_UNSURE;
}
