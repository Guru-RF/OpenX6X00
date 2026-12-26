// SPDX-License-Identifier: LGPL-2.1-or-later
#include "dialog_cluster.c"

bool fixture_cluster(void) {
    head_left = lv_label_create(lv_scr_act());
    head_right = lv_label_create(lv_scr_act());
    head_mid = lv_label_create(lv_scr_act());
    now_min = 23 * 60 + 5;
    update_header();
    bool ok = strstr(lv_label_get_text(head_right), "6:05 PM") != NULL;
    lv_obj_del(head_left);
    lv_obj_del(head_right);
    lv_obj_del(head_mid);
    return ok;
}
