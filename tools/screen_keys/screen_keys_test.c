// SPDX-License-Identifier: GPL-3.0-only
/* Exercise the radio's button pages, LVGL encoder and pointer without a radio or network. */
#include "screen_main.c"
#include "bt_dev.h"
#include "jtty_rx.h"
#include "olivia_app.h"
#include "psk_rx.h"
#include "gps.h"
#include "gui_wake.h"
#include "lv_tick_mono.h"
#include "params/db.h"
#include "scheduler.h"
#include "text_popup.h"

#include <assert.h>

static gps_config_t config = {.source = GPS_FIX_GPSD, .port = 50000, .channel = 1};
gps_config_t __wrap_gps_config(void) { return config; }
bool __wrap_gps_configure(gps_config_t c) { config = c; return true; }
void __wrap_bt_dev_refresh(void) {}
bool __wrap_bt_dev_get(int i, bt_dev_t *dev) {
    if (i) return false;
    *dev = (bt_dev_t){.addr = "00:11:22:33:44:55", .name = "GPS", .paired = true};
    return true;
}

bool __wrap_radio_listen_only(radio_listener_t who, bool on) { return true; }
bool __wrap_sdr_start(const sdr_entry_t *entry, int32_t hz, const char *mode) { return true; }
void __wrap_sdr_stop(void) {}
void __wrap_sdr_send(int32_t hz, const char *mode) {}

static int turns;
static bool down;

static void read_mfk(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    data->enc_diff = turns;
    data->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    turns = 0;
}

static void step(int n, bool pressed) {
    turns = n;
    down = pressed;
    lv_tick_mono_now += 50;
    lv_timer_handler();
}

static void press(void) {
    step(0, true);
    step(0, false);
}

static void turn(int n) { step(n, false); }
static lv_obj_t *focused(void) { return lv_group_get_focused(keyboard_group); }

static void choose(int n) {
    lv_obj_t *dd = focused();
    assert(lv_obj_check_type(dd, &lv_dropdown_class));
    press();
    assert(lv_dropdown_is_open(dd));
    turn(n);
    press();
    assert(!lv_dropdown_is_open(dd) && !lv_group_get_editing(keyboard_group));
}

#ifdef TEST_RDS
#include "rds_test.c"
#endif

static void gps_test(void) {
    dialog_construct(dialog_gps, obj);
    lv_obj_t *source = focused();
#ifndef TEST_RDS
    turn(-1);
    assert(focused() == source);   /* No RDS button before the source on the X6100. */
#endif
    turn(1);
    choose(2);
    assert(config.baud == 9600);
    turn(-1);
    assert(focused() == source);
    choose(1);
    turn(1);
    assert(config.source == GPS_FIX_NETWORK && focused() == source);
    choose(1);
    assert(config.source == GPS_FIX_BLUETOOTH);
    turn(1);
    choose(1);
    assert(!strcmp(config.peer, "00:11:22:33:44:55"));
    turn(1);
    choose(2);
    assert(config.channel == 3);
    lv_obj_t *channel = focused();
    press();
    turn(1);
    buttons_press(0, false);
    assert(!lv_dropdown_is_open(channel) && config.channel == 3);
    assert(focused() == dialog_gps->obj && lv_group_get_editing(keyboard_group));
    char before[256], after[256];
    buttons_page_text(before, sizeof(before));
    turn(1);
    buttons_page_text(after, sizeof(after));
    assert(strcmp(before, after));
    buttons_press(0, false);
    assert(focused() == source && !lv_group_get_editing(keyboard_group));
    assert(lv_dropdown_get_selected(channel) == 2);
    dialog_destruct();
}

static void on_button(const char *text) {
    assert(!lv_group_get_editing(keyboard_group));
    assert(strstr(lv_label_get_text(lv_obj_get_child(focused(), 0)), text));
}

static lv_indev_data_t pointer;

static void read_pointer(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    *data = pointer;
}

static void tap_shortcut(lv_obj_t *shortcut) {
    lv_area_t area;
    lv_obj_get_coords(shortcut, &area);
    pointer.point = (lv_point_t){(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    pointer.state = LV_INDEV_STATE_PRESSED;
    lv_tick_mono_now += 20;
    lv_timer_handler();
    pointer.state = LV_INDEV_STATE_RELEASED;
    lv_tick_mono_now += 20;
    lv_timer_handler();
}

static void tap_key(keypad_key_t key) {
    keypad_button(key, 1);
    keypad_button(key, 0);
}

static void app_frequency(void) {
    tap_key(KEYPAD_APP);
    assert(dialog_type_is_run(dialog_apps) == params.icon_menus.x);
    assert(buttons_get_cur_page() == buttons_group_app[0]);
    keypad_button(KEYPAD_F4, 1);
    lv_tick_mono_now += 1000;
    turn(0);
    keypad_button(KEYPAD_F4, 0);
    assert(!dialog_is_run() && sdr_ui_open());
    on_button("Radio");
}

static void receiver_back(void) {
    turn(-1);
    on_button("Back");
    press();
    assert(!sdr_ui_open());
}

static void receiver_test(void) {
    lv_obj_add_event_cb(obj, front_key_cb, EVENT_KEYPAD, NULL);
    sdr_load();
    sdr_ui_init(obj);
    lv_obj_t *shortcut = lv_obj_get_child(obj, -1);
    assert(lv_obj_has_flag(shortcut, LV_OBJ_FLAG_HIDDEN));
    buttons_load_home();
    lv_tick_mono_now += 100;
    turn(0);
    assert(main_screen_has_keys());
    params.icon_menus.x = false;
    app_frequency();
    receiver_back();
    lv_tick_mono_now += 100;
    turn(0);
    tap_key(KEYPAD_GEN);
    params.icon_menus.x = true;
    app_frequency();
    turn(-2);
    on_button("Add SDR");
    press();
    on_button("KiwiSDR");
    press();
    on_button("Web-888");
    turn(1);
    press();
    assert(textarea_window_on_screen_keys());
    textarea_window_cancel();
    on_button("Required");
    press();
    textarea_window_set("Local test");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    on_button("Local test");
    turn(-2);
    on_button("Cancel");
    press();
    turn(1);
    on_button("TEL");
    press();
    assert(sdr_selected() == 1);
    assert(!lv_obj_has_flag(shortcut, LV_OBJ_FLAG_HIDDEN));
    int hz = sdr_frequency();
    turn(2);
    on_button("Step");
    press();
    on_button("Step 1000 Hz");
    sdr_ui_turn(1);
    assert(sdr_frequency() == hz + 1000);
    turn(-3);
    on_button("Radio");
    press();
    assert(!sdr_selected() && !sdr_ui_open());
    assert(lv_obj_has_flag(shortcut, LV_OBJ_FLAG_HIDDEN));
    lv_tick_mono_now += 100;
    turn(0);
    assert(main_screen_has_keys());
    assert(key_assign(key_by_name("tap_fst"), ACTION_RX_SDR));
    tap_key(KEYPAD_FST);
    assert(sdr_ui_open());
    turn(-2);
    on_button("Add SDR");
    press();
    turn(1);
    press();
    textarea_window_set("Club");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    turn(1);
    press();
    textarea_window_set("http://club.invalid/");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    turn(-4);
    on_button("Save");
    press();
    receiver_back();
    lv_tick_mono_now += 100;
    turn(0);
    assert(!sdr_selected() && lv_obj_is_visible(shortcut));
    assert(!strcmp(lv_label_get_text(lv_obj_get_child(shortcut, 0)), "RX / SDR"));
    static lv_indev_drv_t mouse;
    lv_indev_drv_init(&mouse);
    mouse.type = LV_INDEV_TYPE_POINTER;
    mouse.read_cb = read_pointer;
    lv_indev_t *indev = lv_indev_drv_register(&mouse);
    tap_shortcut(shortcut);
    assert(sdr_ui_open());
    receiver_back();
    tap_key(KEYPAD_F4);       /* a short press still opens frequency entry */
    assert(dialog_type_is_run(dialog_freq));
    tap_shortcut(shortcut);
    assert(dialog_type_is_run(dialog_freq) && !sdr_ui_open());
    dialog_destruct();
    tap_shortcut(shortcut);   /* before the MFK goes back to the spectrum */
    assert(sdr_ui_open());
    turn(5);
    on_button("Club");
    turn(1);
    on_button("Delete");
    press();
    on_button("Confirm?");
    press();
    receiver_back();
    assert(sdr_count() == 2 && lv_obj_has_flag(shortcut, LV_OBJ_FLAG_HIDDEN));
    lv_tick_mono_now += 100;
    turn(0);
    tap_shortcut(shortcut);
    assert(!sdr_ui_open());
    lv_indev_delete(indev);

    for (int i = 0; i < 8; i++) {
        sdr_entry_t entry = {.url = "http://localhost/"};
        snprintf(entry.name, sizeof(entry.name), "Test %d", i);
        assert(sdr_add(&entry));
    }
    tap_key(KEYPAD_FST);
    assert(sdr_ui_open());
    on_button("Radio");
    turn(19);
    lv_tick_mono_now += 600;
    turn(0);
    on_button("Test 7");
    assert(lv_obj_is_visible(focused()));
    turn(1);
    on_button("Delete");
    press();
    on_button("Confirm?");
    press();
    assert(sdr_count() == 9);
    on_button("Radio");
    receiver_back();
    main_screen_keys_enable(false);
}

/* Feed each window its usual decoded input. The first label is the bottom line. */
static psk_rx_text_cb_t psk_char;
static olivia_app_text_cb_t olivia_text;
static jtty_rx_cb_t jtty_message;
void __wrap_psk_rx_set_text_cb(psk_rx_text_cb_t cb) { psk_char = cb; }
void __wrap_olivia_app_set_text_cb(olivia_app_text_cb_t cb) { olivia_text = cb; }
void __wrap_jtty_rx_start(jtty_rx_cb_t cb) { jtty_message = cb; }
void __wrap_jtty_rx_stop(void) { jtty_message = NULL; }

static void bottom_line(const char *text) {
    lv_tick_mono_now += 100;
    lv_timer_handler();
    lv_obj_t *line = lv_obj_get_child(focused(), 0);
    assert(lv_obj_is_visible(line) && strstr(lv_label_get_text(line), text));
}

static void scroll_test(dialog_t *app) {
    app->construct_cb(obj);
    for (int i = 1; i <= 20; i++) {
        jtty_rx_msg_t msg = {.id = i, .freq = 1500, .complete = true};
        snprintf(msg.text, sizeof(msg.text), "LINE %02d", i);
        if (app == dialog_jtty) jtty_message(&msg);
        else {
            strcat(msg.text, "\n");
            if (app == dialog_olivia) olivia_text(msg.text);
            else for (char *c = msg.text; *c; c++) psk_char(*c);
        }
        scheduler_work();
    }
    bottom_line("LINE 20");
    buttons_press(1, true);    /* hold Free Text */
    turn(-2);
    bottom_line("LINE 18");
    turn(1);
    bottom_line("LINE 19");
    buttons_press(1, true);
    bottom_line("LINE 20");
    buttons_press(1, true);
    turn(-1);
    bottom_line("LINE 19");
    lv_tick_mono_now += 8000;
    lv_timer_handler();
    bottom_line("LINE 20");
    app->destruct_cb();
    lv_obj_del(app->obj);
}

static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels) {
    lv_disp_flush_ready(drv);
}

int __wrap_main(void) {
    gui_wake_init();
    scheduler_init();
    lv_init();
    event_init();
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t display;
    static lv_color_t pixels[800 * 8];
    lv_disp_draw_buf_init(&draw, pixels, NULL, 800 * 8);
    lv_disp_drv_init(&display);
    display.draw_buf = &draw;
    display.flush_cb = flush;
    display.hor_res = 800;
    display.ver_res = 480;
    lv_disp_drv_register(&display);
    keyboard_group = lv_group_create();
    lv_group_set_wrap(keyboard_group, false);
    static lv_indev_drv_t encoder;
    lv_indev_drv_init(&encoder);
    encoder.type = LV_INDEV_TYPE_ENCODER;
    encoder.read_cb = read_mfk;
    lv_indev_set_group(lv_indev_drv_register(&encoder), keyboard_group);
    assert(database_init());
    cfg_api_init(NULL);
    styles_load("RF.Guru");
    obj = lv_scr_act();
    spectrum = lv_obj_create(obj);
    freq_lock = subject_i_create(0);
    msg_init(obj);
    info_init(obj);
    knobs_init(obj);
    panel_init(obj);
    buttons_init(obj);
    gps_test();
#ifdef TEST_RDS
    rds_test();
    puts("PASS: X6200 RDS search, clock agreement and radio restore");
    return 0;
#endif
    receiver_test();
    scroll_test(dialog_psk);
    scroll_test(dialog_olivia);
    scroll_test(dialog_jtty);
    puts("PASS: GPS, web SDR, PSK, Olivia and JTTY with front keys and MFK");
    return 0;
}
