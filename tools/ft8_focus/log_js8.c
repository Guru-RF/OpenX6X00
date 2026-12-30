// SPDX-License-Identifier: GPL-3.0-only
#include "js8_window.c"

void fixture_log_js8(const char *call) {
    if (!qsos) {
        stations = js8_stations_create();
        qsos = js8_qsos_create();
        table = lv_table_create(lv_scr_act());
    }
    p3_log_fill(call);
    p3_log_save();
}
