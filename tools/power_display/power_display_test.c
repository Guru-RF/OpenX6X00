/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Drive the clock's half-second refresh directly and inspect the four LVGL labels (#655).
 */
#include "clock.c"
#include "cfg/db.h"
#include "scheduler.h"
#include <assert.h>

params_t params;
theme_shape_t theme_shape;
uint32_t lv_tick_mono_now;

bool scheduler_on_gui_thread(void) { return true; }
lv_coord_t info_deck_power_end(void) { return 0; }
void info_deck_power_at(lv_coord_t x) { (void)x; }

uint32_t theme_hex(theme_color_t role) {
    return role == TC_tx ? 0xff0000 : role == TC_text_mute ? 0x888888 : 0xffffff;
}

static void check(int i, const char *text, theme_color_t color) {
    lv_obj_t *label = power_labels[i];
    assert(!strcmp(lv_label_get_text(label), text));
    assert(lv_color_to32(lv_obj_get_style_text_color(label, 0)) == lv_color_to32(lv_color_hex(theme_hex(color))));
}

static void reading(int ext, int bat, int cap) {
    clock_update_power(ext * 0.1f, bat * 0.1f, cap, false);
    show_time();
}

int main(int argc, char **argv) {
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t driver;
    static lv_color_t pixels[800];
    sqlite3 *db;

    lv_init();
    lv_disp_draw_buf_init(&draw, pixels, NULL, 800);
    lv_disp_drv_init(&driver);
    driver.draw_buf = &draw;
    driver.hor_res = 800;
    driver.ver_res = 480;
    lv_disp_drv_register(&driver);
    assert(argc == 2 && sqlite3_open(argv[1], &db) == SQLITE_OK);
    assert(cfg_db_init(db));
    cfg_api_init(NULL);
    pthread_mutex_init(&power_mux, NULL);
    time_label = lv_label_create(lv_scr_act());
    sec_label = lv_label_create(lv_scr_act());
    lv_obj_t *row = lv_obj_create(lv_scr_act());
    for (int i = 0; i < 4; i++) power_labels[i] = lv_label_create(row);

    assert(param_i_get(cfg_ext_volt_warn) == 0);
    param_i_set(cfg_power_display, 1);
    reading(0, 0, 0);
    check(3, "", TC_text_soft);
    reading(119, 78, 80);
    check(3, "11.9v", TC_text_soft);
    param_i_set(cfg_ext_volt_warn, 120);
    cfg_api_flush_all();
    sqlite3_stmt *st;
    assert(sqlite3_prepare_v2(db, "SELECT val FROM params WHERE name='ext_volt_warn'", -1, &st, NULL) == SQLITE_OK);
    assert(sqlite3_step(st) == SQLITE_ROW && sqlite3_column_int(st, 0) == 120);
    sqlite3_finalize(st);
    show_time();
    check(0, LV_SYMBOL_BATTERY_3, TC_text_soft);
    check(1, "7.8v", TC_text_soft);
    check(2, SYMBOL_PLUG, TC_text_soft);
    check(3, "11.9v", TC_tx);
    reading(120, 78, 80);
    check(3, "12.0v", TC_text_soft);
    reading(121, 78, 80);
    check(3, "12.1v", TC_text_soft);

    param_i_set(cfg_power_display, 3);
    clock_update_power(11.9f, 7.8f, 80, true);
    show_time();
    check(1, "80%", TC_text_soft);
    check(2, LV_SYMBOL_CHARGE, TC_text_soft);
    check(3, "11.9v", TC_tx);
    clock_update_estimate(75, false);
    param_i_set(cfg_power_display, 0);
    show_time();
    check(3, "1h15", TC_text_soft);

    /* With no pack both radios show DC IN, even in % + time. The X6200 can explicitly report no pack. */
    reading(119, 0, 0);
    check(3, "11.9v", TC_tx);
    reading(120, 0, 0);
    check(3, "12.0v", TC_text_soft);
    clock_update_no_battery(true);
    reading(119, 0, 0);
    check(0, LV_SYMBOL_CLOSE, TC_tx);
    check(3, "11.9v", TC_tx);
    param_i_set(cfg_ext_volt_warn, 0);
    show_time();
    check(0, LV_SYMBOL_CLOSE, TC_tx);
    check(3, "11.9v", TC_text_soft);
    clock_update_no_battery(false);

    /* Unplugged, the internal warning still follows charge and time left. */
    param_i_set(cfg_ext_volt_warn, 120);
    reading(0, 78, 80);
    check(1, "80%", TC_text_soft);
    check(3, "", TC_text_soft);
    reading(0, 72, 20);
    check(1, "20%", TC_tx);
    reading(0, 75, 35);
    clock_update_estimate(29, false);
    show_time();
    check(3, "0h29", TC_tx);
    param_i_set(cfg_power_display, 1);
    show_time();
    check(1, "7.5v", TC_tx);
    check(3, "", TC_tx);
    reading(120, 75, 35);
    check(1, "7.5v", TC_text_soft);
    check(3, "12.0v", TC_text_soft);

    cfg_db_shutdown();
    sqlite3_close(db);
    puts("PASS: external voltage colours, time, no pack and internal battery");
}
