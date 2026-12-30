// SPDX-License-Identifier: LGPL-2.1-or-later
/* Exercise the power buttons and real log writers with a private host database, no transmitter or UDP socket. */
#include "ft8_window.c"
#include "cfg/settings_manager_api.h"
#include "digi_qso.h"
#include "dialog_psk.h"
#include "main_call.h"
#include "params/db.h"
#include <assert.h>
#include <sqlite3.h>
#include <sys/stat.h>

void fixture_screen(void);
void fixture_log_js8(const char *call);
static float udp_power;

void __wrap_ft8_udp_log_qso(time_t when, const char *dx, const char *grid, uint64_t hz, const char *mode,
                            int sent, int received, float watts, const char *me, const char *locator) {
    udp_power = watts;
}

void __wrap_ft8_udp_log_record(time_t when, const char *dx, const char *grid, uint64_t hz, const char *mode,
                               const char *sent, const char *received, const char *watts, const char *name,
                               const char *me, const char *locator, const char *adif) {
    udp_power = strtof(watts, NULL);
    char tag[32];
    snprintf(tag, sizeof(tag), "<TX_PWR:%zu>%s", strlen(watts), watts);
    assert(strstr(adif, tag));
}

static int visible(lv_obj_t *obj, const char *text) {
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return 0;
    if (lv_obj_check_type(obj, &lv_label_class) && !strcmp(lv_label_get_text(obj), text))
        return lv_obj_is_visible(obj);
    int count = 0;
    for (unsigned i = 0; i < lv_obj_get_child_cnt(obj); i++)
        count += visible(lv_obj_get_child(obj, i), text);
    return count;
}

static void enter(const char *watts) {
    buttons_press(4, true);
    assert(textarea_window_is_open());
    textarea_window_set(watts);
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    assert(!textarea_window_is_open());
    lv_obj_update_layout(lv_scr_act());
}

static void check_clear(void) {
    assert(log_power(2.5f) == 2.5f);
    assert(!visible(lv_scr_act(), "LOG 100 W"));
}

static void last_adif(const char *file, const char *call, float watts) {
    field_qso_t q;
    assert(field_log_read(file, &q, 1) > 0);
    assert(!strcmp(q.call, call) && q.tx_pwr == watts);
}

static void check_udp(float watts) {
    assert(udp_power == watts);
    udp_power = 0;
}

static void last_contact(const char *call, float watts) {
    sqlite3 *db;
    sqlite3_stmt *st;
    assert(sqlite3_open("qso_log.db", &db) == SQLITE_OK);
    assert(sqlite3_prepare_v2(db, "SELECT tx_pwr FROM qso_log WHERE remote_callsign=?", -1, &st, NULL) == SQLITE_OK);
    sqlite3_bind_text(st, 1, call, -1, SQLITE_STATIC);
    assert(sqlite3_step(st) == SQLITE_ROW && sqlite3_column_double(st, 0) == watts);
    sqlite3_finalize(st);
    sqlite3_close(db);
}

static void contacts(bool amp) {
    char day[64];
    time_t now = time(NULL);
    strftime(day, sizeof(day), "field/logs/%Y%m%d.adi", gmtime(&now));
    float expected = amp ? 100 : 2.5f;
    const char *call = amp ? "K1ABC" : "K2ABC";
    assert(dialog_field_qso_log_ref(call, NULL));
    last_adif(day, call, expected);
    check_udp(expected);

    const qso_log_mode_t modes[] = {MODE_RTTY, MODE_PSK31, MODE_PSK63};
    for (unsigned i = 0; i < 3; i++) {
        char dx[16];
        snprintf(dx, sizeof(dx), "K%uABC", (amp ? 1 : 2) * 10 + i);
        digi_qso_set_dx(dx);
        digi_qso_log(modes[i], 14085000);
        last_contact(dx, expected);
        last_adif(day, dx, expected);
        check_udp(expected);
    }

    call = amp ? "K5ABC" : "K6ABC";
    fixture_log_js8(call);
    last_contact(call, expected);
    last_adif("js8call_log.adi", call, expected);
    last_adif(day, call, expected);
    check_udp(expected);

    /* The report went out at 1.5 W before the operator changed the setting (#391). */
    const int protocols[] = {FTX_PROTOCOL_FT8, FTX_PROTOCOL_FT4, FTX_PROTOCOL_FT2};
    expected = amp ? 100 : 1.5f;
    ft8_log = adif_log_init("ft_log.adi");
    for (unsigned i = 0; i < 3; i++) {
        done_qso_t done = {.proto = protocols[i], .aside = true, .tx.watts = 1.5f, .at = radio_qso(14075123)};
        snprintf(done.call, sizeof(done.call), "W%uABC", (amp ? 1 : 2) * 10 + i);
        save_qso(&done);
        last_contact(done.call, expected);
        last_adif("ft_log.adi", done.call, expected);
        check_udp(expected);
        /* A clear between decoder and GUI must not change the day's copy. */
        if (amp && i == 2) buttons_press(4, true);
        scheduler_work();
        last_adif(day, done.call, expected);
    }
    adif_log_close(ft8_log);
    check_clear();
}

static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels) { lv_disp_flush_ready(drv); }

int __wrap_main(int argc, char **argv) {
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
    assert(database_init());
    cfg_api_init(NULL);
    styles_load("RF.Guru");
    msg_init(lv_scr_act());
    fixture_screen();
    main_call_init();
    lv_obj_t *strip = freq_strip_init(lv_scr_act());
    buttons_load_page(&buttons_page_vol_1);
    check_clear();
    if (argc == 2) {
        puts("Log power: main and digital buttons, logs, resets and restart passed");
        return 0;
    }
    assert(qso_log_init());
    assert(!mkdir("field", 0700) && !mkdir("field/logs", 0700));
    strcpy(params.callsign.x, "ON6URE");
    cparam_i_set(cfg_fg_freq, 14074000);
    cparam_i_set(cfg_cur_mode, radio_mode_usb);
    cfg_pwr_set(2.5f);
    float cap = tx_digital_cap();
    contacts(false);
    buttons_press(4, true);
    textarea_window_set("1.2.3");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    assert(textarea_window_is_open());
    textarea_window_set("");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    assert(!textarea_window_is_open());
    check_clear();
    enter("42.5");
    assert(log_power(0) == 42.5f && visible(strip, "LOG 42.5 W"));
    buttons_press(4, true);
    assert(!textarea_window_is_open() && !visible(strip, "LOG 42.5 W"));
    check_clear();
    enter("100");
    assert(visible(lv_scr_act(), "LOG 100 W") == 2 && visible(lv_scr_act(), "2.5 W"));
    cparam_i_set(cfg_fg_freq, 14075000);
    assert(log_power(0) == 100);
    cparam_i_set(cfg_cur_mode, radio_mode_usb_dig);
    check_clear();
    /* Make both bands USB-D so a mode reset cannot mask a missing band reset. */
    cparam_i_set(cfg_fg_freq, 7074000);
    cparam_i_set(cfg_cur_mode, radio_mode_usb_dig);
    cparam_i_set(cfg_fg_freq, 14074000);
    assert(cparam_i_get(cfg_cur_mode) == radio_mode_usb_dig);
    enter("100");
    cparam_i_set(cfg_fg_freq, 7074000);
    assert(cparam_i_get(cfg_cur_mode) == radio_mode_usb_dig);
    check_clear();

    cparam_i_set(cfg_fg_freq, 14074000);
    enter("100");
    dialog_psk_set_mode(!dialog_psk_is_63());
    check_clear();

    /* FT8 Tiles routes knob input through the hidden list. */
    lv_obj_t *list = lv_table_create(lv_scr_act());
    lv_group_add_obj(keyboard_group, list);
    lv_obj_add_flag(list, LV_OBJ_FLAG_HIDDEN);
    lv_group_focus_obj(list);
    lv_group_set_editing(keyboard_group, true);
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT8);
    freq_strip_set_app("FT8");
    buttons_load_page(&page_3);
    enter("100");
    assert(visible(lv_scr_act(), "LOG 100 W") == 2 && visible(lv_scr_act(), "2.5 W"));
    assert(lv_group_get_focused(keyboard_group) == list && lv_group_get_editing(keyboard_group));
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT4);
    check_clear();
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT8);
    enter("100");
    buttons_unload_page();
    assert(visible(strip, "LOG 100 W"));
    buttons_load_page(&page_3);
    assert(tx_player_power() == 2.5f && tx_digital_cap() == cap && param_f_get(cfg_pwr) == 2.5f);
    contacts(true);

    FILE *f = fopen("field/state", "w");
    assert(f);
    fputs("prog=P\nactive=1\nstart=123\nlog=activation.adi\nref=P\tBE-1234\tPark\t51\t4\t0\t0\n", f);
    fclose(f);
    assert(dialog_field_qso_log("@123:P:BE-1234|W1AW"));
    last_adif("activation.adi", "W1AW", 2.5f);
    check_udp(2.5f);
    enter("100");
    assert(dialog_field_qso_log("@123:P:BE-1234|W2AW"));
    last_adif("activation.adi", "W2AW", 100);
    check_udp(100);
    execl("/test", "/test", "restart", NULL);
    abort();
}
