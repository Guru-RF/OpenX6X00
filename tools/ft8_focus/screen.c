// SPDX-License-Identifier: LGPL-2.1-or-later
/* Use the real front-key dispatch and dialog focus handover on a minimal screen. */
#include "screen_main.c"

void fixture_screen(void) {
    obj = lv_scr_act();
    spectrum = lv_obj_create(obj);
    freq_lock = subject_i_create(false);
    lv_obj_add_event_cb(obj, front_key_cb, EVENT_KEYPAD, NULL);
    buttons_init(obj);
    knobs_init(obj);
    main_screen_keys_enable(true);
}
