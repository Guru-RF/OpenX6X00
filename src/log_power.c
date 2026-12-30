// SPDX-License-Identifier: LGPL-2.1-or-later
#include "log_power.h"

#include "button_bar.h"
#include "cfg/cfg_api.h"
#include "freq_strip.h"
#include "key_input.h"
#include "msg.h"
#include "text_popup.h"

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>

static _Atomic float watts;
static lv_obj_t *entry;
static bool was_editing;

float log_power(float radio_watts) {
    float w = atomic_load(&watts);
    return w > 0 ? w : radio_watts;
}

static void set_watts(float w) {
    if (atomic_exchange(&watts, w) == w) return;
    buttons_refresh(&btn_tx_pwr);
    buttons_refresh(&btn_dig_pwr);
    freq_strip_log_power();
}

static bool accept_watts(void) {
    const char *text = textarea_window_get();
    char *end;
    float w = strtof(text, &end);
    if (*text && (*end || !isfinite(w) || w <= 0)) {
        msg_update_text_fmt("Enter watts");
        return false;
    }
    set_watts(w);
    return true;
}

static void entry_deleted(lv_event_t *e) {
    entry = NULL;
    /* FT8 Tiles gives the knob to a hidden list, which LVGL skips on automatic refocus. */
    lv_obj_t *back = lv_event_get_user_data(e);
    if (back && lv_obj_is_valid(back) && lv_obj_get_group(back) == keyboard_group) {
        lv_group_focus_obj(back);
        lv_group_set_editing(keyboard_group, was_editing);
    }
}

void log_power_hold(void) {
    if (log_power(0)) {
        log_power_clear();
    } else if (!textarea_window_is_open()) {
        lv_obj_t *back = lv_group_get_focused(keyboard_group);
        was_editing = lv_group_get_editing(keyboard_group);
        entry = textarea_window_open_w_label(accept_watts, NULL, "Log power (W) ");
        lv_obj_add_event_cb(entry, entry_deleted, LV_EVENT_DELETE, back);
        textarea_window_number(true);
    }
}

bool log_power_cancel_entry(void) {
    if (!textarea_window_is(entry)) return false;
    textarea_window_cancel();
    return true;
}

void log_power_clear(void) {
    log_power_cancel_entry();
    set_watts(0);
}

static void changed(Subject *subj, void *data) {
    log_power_clear();
}

void log_power_init(void) {
    subject_subscribe((Subject *)cfg_band_id, changed, NULL);
    subject_subscribe((Subject *)cfg_cur_mode, changed, NULL);
    subject_subscribe((Subject *)cfg_ft8_protocol, changed, NULL);
}
