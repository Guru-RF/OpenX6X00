/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Stand-ins for what src/cfg calls outside it (tools/iambic_default): LVGL's log (the test prints its own), its async
 *  calls (the delayed observers, none of them the test's, never run) and the GUI thread's check (the test is it). And
 *  for what the KEY button and its knob call: the texts, in English, and the names of the modes (params.c). The rest
 *  is src/radio_controls.cpp's for its other knobs, as other_knobs.c.
 */

#include "i18n.h"
#include "knob_info.h"
#include "lvgl.h"
#include "scheduler.h"
#include "params/params.h"

#include <cstdlib>

params_t params;

void knobs_set_mfk_param(cfg_ctrl_t) {
    abort();
}

extern "C" {

void _lv_log_add(lv_log_level_t level, const char *file, int line, const char *func, const char *format, ...) {
    (void)level;
    (void)file;
    (void)line;
    (void)func;
    (void)format;
}

lv_res_t lv_async_call(lv_async_cb_t async_xcb, void *user_data) {
    (void)async_xcb;
    (void)user_data;
    return LV_RES_OK;
}

lv_res_t lv_async_call_cancel(lv_async_cb_t async_xcb, void *user_data) {
    (void)async_xcb;
    (void)user_data;
    return LV_RES_OK;
}

bool scheduler_on_gui_thread() {
    return true;
}

const char *i18n_tr(const char *s) {
    return s;
}

char *params_iambic_mode_str_ger(radio_iambic_mode_t val) {
    static char names[][10] = {"A", "B", "Ultimatic"};

    return names[val];
}
}
