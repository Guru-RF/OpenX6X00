// SPDX-License-Identifier: LGPL-2.1-or-later
#include "dialog_wspr.c"
#include <assert.h>

bool fixture_wspr(time_t start) {
    table = lv_table_create(lv_scr_act());
    lv_table_set_col_cnt(table, 10);
    lv_obj_set_height(table, 80);
    rows_n = 20;
    rows[0].cycle = start;
    table_fill();
    bool ok = !strcmp(lv_table_get_cell_value(table, 1, 0), "6:05 PM");
    lv_obj_update_layout(table);
    lv_obj_scroll_to_y(table, 180, LV_ANIM_OFF);
    assert(lv_obj_get_scroll_y(table) > 0);
    lv_obj_add_event_cb(table, key_cb, LV_EVENT_CLICKED, NULL);
    uint32_t key = LV_KEY_ENTER;
    lv_event_send(table, LV_EVENT_CLICKED, &key);
    if (lv_obj_get_scroll_y(table)) {
        fprintf(stderr, "FAIL WSPR newest spot\n");
        ok = false;
    }
    lv_obj_del(table);
    table = NULL;
    return ok;
}
