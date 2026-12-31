// SPDX-License-Identifier: LGPL-2.1-or-later
// Exercise the real TX Cal dropdown, confirmation and player on a private host database.
// No radio thread, audio, PTT or modem.
#include "settings_window.cpp"
#include "tx_player.h"
#include "button_bar.h"
#include <cassert>
extern "C" {
#include "gui_wake.h"
#include "lv_tick_mono.h"
#include "gui_events.h"
#include "scheduler.h"
}

static lv_obj_t *power_choice(lv_obj_t *obj) {
    if (lv_obj_check_type(obj, &lv_dropdown_class) && !strcmp(lv_dropdown_get_options(obj), "5 W\n7 W\n10 W"))
        return obj;
    for (unsigned i = 0; i < lv_obj_get_child_cnt(obj); i++) {
        if (auto *dd = power_choice(lv_obj_get_child(obj, i))) return dd;
    }
    return nullptr;
}

// Let LVGL deliver the full press and release, including Enter after VALUE_CHANGED.
static int detents;
static bool pressed;

static void read_mfk(int turn, bool down) {
    detents = turn;
    pressed = down;
    lv_tick_mono_now += 50;
    lv_timer_handler();
    lv_timer_handler();   // pending async calls
}

static void press_mfk() {
    read_mfk(0, true);
    read_mfk(0, false);
}

static void choose(lv_obj_t *dd, int index) {
    lv_dropdown_set_selected(dd, index);
    lv_event_send(dd, LV_EVENT_VALUE_CHANGED, nullptr);
}

extern "C" int __wrap_main(int argc, char **argv) {
    gui_wake_init();
    scheduler_init();
    lv_init();
    event_init();
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t display;
    static lv_color_t pixels[800 * 8];
    lv_disp_draw_buf_init(&draw, pixels, nullptr, 800 * 8);
    lv_disp_drv_init(&display);
    display.draw_buf = &draw;
    display.flush_cb = [](lv_disp_drv_t *d, const lv_area_t *, lv_color_t *) { lv_disp_flush_ready(d); };
    display.hor_res = 800;
    display.ver_res = 480;
    lv_disp_drv_register(&display);
    keyboard_group = lv_group_create();
    static lv_indev_drv_t mfk;
    lv_indev_drv_init(&mfk);
    mfk.type = LV_INDEV_TYPE_ENCODER;
    mfk.read_cb = [](lv_indev_drv_t *, lv_indev_data_t *data) {
        data->enc_diff = detents;
        detents = 0;
        data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    };
    lv_indev_set_group(lv_indev_drv_register(&mfk), keyboard_group);
    assert(database_init());
    cfg_api_init(nullptr);
    assert(argc == 2);
    styles_load(!strcmp(argv[1], "unconfirmed") ? "VISION" : "RF.Guru");
    dialog.obj = lv_scr_act();
    make_txcal_page();
    auto *dd = power_choice(dialog.obj);
    assert(dd);
    cfg_pwr_set(BOARD_PWR_MAX);
    if (strcmp(argv[1], "restart")) {
        assert(lv_dropdown_get_selected(dd) == 1 && tx_player_power() == 7);
        choose(dd, 0);
        assert(!wl_menu && tx_player_power() == 5 && cfg_sm.p_pwr.get() == BOARD_PWR_MAX);
#ifndef BOARD_X6200
        btn_dig_pwr.press(&btn_dig_pwr);
        assert(tx_player_power() == BOARD_PWR_MIN);
        cfg_pwr_set(BOARD_PWR_MAX);
#endif
        choose(dd, 1);
        assert(!wl_menu && tx_player_power() == 7);
        choose(dd, 0);
        lv_group_focus_obj(dd);
        press_mfk();
        assert(lv_dropdown_is_open(dd));
        read_mfk(2, false);
        press_mfk();
        assert(wl_menu && wl_sel == 0 && lv_dropdown_get_selected(dd) == 0 && tx_player_power() == 5);
        lv_obj_update_layout(wl_menu);
        auto *title = lv_obj_get_child(wl_menu, 0);
        const char *warning = lv_label_get_text(title);
        assert(title->coords.y2 < wl_item_rows[0]->coords.y1);
        assert(strstr(warning, "overheat") && strstr(warning, "usual 7 W digital cap"));
        press_mfk(); // Cancel
        assert(!wl_menu && tx_player_power() == 5);
        if (!strcmp(argv[1], "unconfirmed")) {
            choose(dd, 2);
            grid_delete(); // leave TX Cal before the deferred warning opens
            lv_timer_handler();
            assert(!wl_menu && tx_player_power() == 5);
            return 0;
        }
        assert(lv_group_get_focused(keyboard_group) == dd);
        press_mfk();
        read_mfk(2, false);
        press_mfk();
        assert(wl_menu && tx_player_power() == 5);
        read_mfk(1, false);
        assert(wl_sel == 1 && tx_player_power() == 5);
        press_mfk();
    }
    assert(!wl_menu && lv_dropdown_get_selected(dd) == 2);
    assert(tx_digital_power(12) == 10 && tx_player_power() == BOARD_PWR_MAX);
    assert(cfg_sm.p_pwr.get() == BOARD_PWR_MAX);
#ifndef BOARD_X6200
    cfg_pwr_set(7);
    btn_dig_pwr.press(&btn_dig_pwr);
    assert(tx_player_power() == 10);
#endif
    cfg_pwr_set(2);
    assert(tx_player_power() == 2);
    cfg_pwr_set(BOARD_PWR_MAX);
    cfg_pwr_max_set(5);
    assert(tx_player_power() == 5);
    return 0;
}
