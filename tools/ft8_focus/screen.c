// SPDX-License-Identifier: LGPL-2.1-or-later
/* Use the real front-key dispatch and dialog focus handover on a minimal screen. */
#include "screen_main.c"

void fixture_screen(void) {
    obj = lv_scr_act();
    spectrum = lv_obj_create(obj);
    freq_lock = subject_i_create(false);
    subject_subscribe_and_notify((Subject *)cfg_dial_lock, on_dial_lock, NULL);
    lv_obj_add_event_cb(obj, front_key_cb, EVENT_KEYPAD, NULL);
    buttons_init(obj);
    knobs_init(obj);
    main_screen_keys_enable(true);
}

void fixture_turn_dial(int diff) {
    knob_turn(diff, 0, true);
}

/* Exercise every event without actually invoking power-off or PTT. */
bool fixture_fixed_keys(void) {
    for (int state = KEYPAD_PRESS; state <= KEYPAD_REPEAT; state++) {
        if (assigned_press(&(event_keypad_t){KEYPAD_POWER, state}) ||
            assigned_press(&(event_keypad_t){KEYPAD_PTT, state})) return false;
    }
    return true;
}
