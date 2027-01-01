/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#include "image_level.h"
#include "settings_window.h"
#include "board.h"
#include "voice.h"
#include "voice_focus.h"

#include "dsp.h"
#include "wifi.h"
#include "btaudio.h"
#include "bt_dev.h"
#include "bt_micgain.h"
#include "cfg/settings_manager.h"
#include "cfg/settings_manager_api.h"
#include "custom_markers.h"
#include "factory_reset.h"
#include <algorithm>
#include <array>
#include <deque>
#include <vector>
#include <thread>
#include <string>
#include <set>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <cstdarg>
#include <functional>

extern "C" {

    #include "app_window.h"
    #include "settings_place.h"
#ifdef BOARD_X6200
    #include "dialog_base_update.h"
#endif
    #include "gui_styles.h"
    #include "theme.h"
    #include "fonts/font_select.h"
    #include "params/params.h"
    #include "key_bindings.h"
    #include "params/db.h"
    #include "screen_idle.h"
    #include "screen_light.h"
    #include "screen_main.h"
    #include "radio.h"
    #include "tune_tx.h"
    #include "gui_events.h"
    #include "key_input.h"
    #include "paddle_keyer.h"
    #include "cfg/kbd_devices.h"
    #include "clock.h"
    #include "gps_network.h"
    #include "bat_est.h"
    #include "card_space.h"
    #include "load_stat.h"
    #include "apps_menu.h"
    #include "cfg/apps_list.h"
    #include "audio.h"
    #include "smeter.h"
    #include "main.h"
    #include "msg_box.h"
    #include "text_popup.h"
    #include "station.h"
    #include "band_plan.h"
    #include "countries.h"
    #include "meteo.h"
    #include "tci_server.h"
    #include "wfview.h"
    #include "node.h"
    #include "ctcss.h"
    #include "rigctl_server.h"
    #include "remote_server.h"
    #include "cluster/client.h"
    #include "cluster/spots.h"
    #include "broadcast_db.h"
    #include "boot_cw.h"

    #include "lvgl/lvgl.h"
    #include <sys/time.h>
    #include <time.h>
    #include <fcntl.h>
    #include <stdlib.h>
    #include <unistd.h>
    #include <sys/ioctl.h>
    #include <linux/rtc.h>
    #include <linux/input.h>
    #include <errno.h>
    #include <sys/stat.h>

}

#define ROW_H       44  /* option row and control height */
#define UPD_ROW_H   36  /* Info page: the Update button and its status line */
#define UPD_NOTE_H  20
#define INFO_ROW_H  36  /* Info page: a row of text */
/* Settings text two sizes over the sony_N it names (readability); VISION already scales it up */
#define SF(n)       font_down(&sony_##n, theme_shape.vision ? 0 : -2)

/* Right of the row label: six columns of 57 px, 5 px apart. SMALL_n spans n of them. */
#define SMALL_PAD   5
#define SMALL_1     57
#define SMALL_N(n)  (SMALL_1 * (n) + SMALL_PAD * ((n) - 1))
#define SMALL_2     SMALL_N(2)
#define SMALL_3     SMALL_N(3)
#define SMALL_4     SMALL_N(4)
#define SMALL_6     SMALL_N(6)

static void make_general_page();
static void make_display_page();
static void make_audio_page();
static void make_wireless_page();
static void make_bluetooth_page();
static void eth_draft_load();
static void wifi_drafts_load(const char *uuid = NULL);
static void make_info_page();
static void make_keys_page();
static void make_cluster_page();
static void make_txcal_page();
static uint8_t info_row(uint8_t row, const char *label, const char *val);

/* The X6100's test base (HW_CAP_TEST_BASE): beside its settings and its version */
#define TEST_BASE_NOTE "TEST ONLY, not validated on a radio"

static void make_walkie_page();
static void make_voice_page();
static void make_apps_page();
static lv_obj_t *wl_row_label(uint8_t row, const char *text);
static lv_obj_t *wl_note(uint8_t row);
static void nn_load(char *out, size_t size);     /* the network name (Wireless) */
static void ts_update();                         /* Tailscale (Wireless) */
static void ts_forget();

static lv_obj_t     *grid;
static lv_obj_t     *page;      /* scrolling column of cards */
static lv_coord_t   col_dsc[] = { LV_GRID_FR(1), SMALL_1, SMALL_1, SMALL_1, SMALL_1, SMALL_1, SMALL_1, LV_GRID_TEMPLATE_LAST };
static lv_coord_t   col_station[] = { LV_GRID_FR(1), SMALL_3, LV_GRID_TEMPLATE_LAST };   /* a label and one control */
static lv_coord_t   col_datetime[] = { LV_GRID_FR(1), 78, 78, 100, LV_GRID_TEMPLATE_LAST };
/* One per card of the page, made as the cards are: a fixed number was too small once two changes had each added a card.
 * A deque, as the grids keep pointers into it: it grows without moving the rows it has */
static std::deque<std::array<lv_coord_t, 64>> row_pool(1);
static lv_coord_t   *row_dsc = row_pool[0].data();
static int          card_n;

/* Controls that follow a setting changed elsewhere (band change) */
static std::vector<Subscription> observers;

/* Tabs: three pages of buttons, the first button of each turns the page. A tab's button (or its
 * line on the rail) builds the tab's page. */

static void tab_press(button_data_t *btn);
static void construct_cb(lv_obj_t *parent);
static void destruct_cb();
static void key_cb(lv_event_t *e);

/* The page button, and the APP key pressed again: the next page of buttons, and its first tab opens
 * (buttons_load_page_group presses the page button for the key) */
static bool tabs_said;      /* a hint naming the tabs is on its way: tab_press() leaves it */

/* "Settings tabs, page 2: F2 Bluetooth, F3 Keys, F4 Cluster, F5 TX Cal. F1 more tabs" */
static void tabs_hint(const char *head, buttons_page_t *pg, int num, button_data_t *open) {
    char   s[300];
    size_t n = (size_t)snprintf(s, sizeof(s), "%s, page %d of 3:", head, num);

    for (int i = 1; i < 5 && n + 8 < sizeof(s); i++) {
        if (pg->items[i] && pg->items[i]->label) {
            n += snprintf(s + n, sizeof(s) - n, "%s F%d %s", i == 1 ? "" : ",", i + 1, pg->items[i]->label);
        }
    }
    /* the tab that opens with it: named, then its row ("... F1 more tabs. Info tab. Version, ...") */
    if (open && open->label)
        snprintf(s + n, sizeof(s) - n, ". F1 more tabs. %s tab", open->label);
    else
        snprintf(s + n, sizeof(s) - n, ". F1 more tabs");
    voice_focus_hint(s);
    tabs_said = true;
}

static void page_press(button_data_t *btn) {
    button_next_page_cb(btn);
    if (btn->next && btn->next->items[1]) {
        int num = btn->next->items[0] && btn->next->items[0]->label ? btn->next->items[0]->label[10] - '0' : 0;

        tabs_hint("Settings tabs", btn->next, num, btn->next->items[1]);
        tab_press(btn->next->items[1]);
    }
}

/* Held: the page before, and its first tab (#317) */
static void page_hold(button_data_t *btn) {
    buttons_page_t *prev = buttons_page_before(btn);

    if (!prev) return;
    buttons_load_page(prev);
    if (prev->items[1]) tab_press(prev->items[1]);
}

static button_data_t btn_p1        = { .type = BTN_TEXT, .label = "(SETTINGS\n1:3)", .press = page_press, .hold = page_hold };
static button_data_t btn_p2        = { .type = BTN_TEXT, .label = "(SETTINGS\n2:3)", .press = page_press, .hold = page_hold };
static button_data_t btn_p3        = { .type = BTN_TEXT, .label = "(SETTINGS\n3:3)", .press = page_press, .hold = page_hold };
static button_data_t btn_general   = { .type = BTN_TEXT, .label = "General", .press = tab_press };
static button_data_t btn_display   = { .type = BTN_TEXT, .label = "Display", .press = tab_press };
static button_data_t btn_audio     = { .type = BTN_TEXT, .label = "Audio", .press = tab_press };
static button_data_t btn_wireless  = { .type = BTN_TEXT, .label = "Wireless", .press = tab_press };
static button_data_t btn_bluetooth = { .type = BTN_TEXT, .label = "Bluetooth", .press = tab_press };
static button_data_t btn_keys      = { .type = BTN_TEXT, .label = "Keys", .press = tab_press };
static button_data_t btn_cluster   = { .type = BTN_TEXT, .label = "Cluster", .press = tab_press };
static button_data_t btn_txcal     = { .type = BTN_TEXT, .label = "TX Cal", .press = tab_press };
static button_data_t btn_info      = { .type = BTN_TEXT, .label = "Info", .press = tab_press };
static button_data_t btn_walkie    = { .type = BTN_TEXT, .label = "Walkie", .press = tab_press };
static button_data_t btn_voice     = { .type = BTN_TEXT, .label = "Voice", .press = tab_press };
static button_data_t btn_apps      = { .type = BTN_TEXT, .label = "Apps", .press = tab_press };

static buttons_page_t btn_page   = {{&btn_p1, &btn_general, &btn_display, &btn_audio, &btn_wireless}};
static buttons_page_t btn_page_2 = {{&btn_p2, &btn_bluetooth, &btn_keys, &btn_cluster, &btn_txcal}};
static buttons_page_t btn_page_3 = {{&btn_p3, &btn_info, &btn_walkie, &btn_voice, &btn_apps}};
static buttons_page_t *btn_pages[] = {&btn_page, &btn_page_2, &btn_page_3};

static dialog_t dialog = {
    .construct_cb = construct_cb, .destruct_cb = destruct_cb, .audio_cb = NULL, .btn_page = &btn_page,
    .key_cb = key_cb, .run = false,
};

dialog_t *dialog_settings = &dialog;

/* The Ethernet card starts from the settings in use, not from a draft left on the tab. A WiFi scan as the tab
 * opens: while connected nothing else scans (the background scans are off, see dispatcher.d/20-wifi-steady), and
 * the networks last seen drop out of the list after a few minutes */
static void wifi_scan();

static void make_wireless_tab() {
    wifi_drafts_load();
    eth_draft_load();
    make_wireless_page();
    wifi_scan();
}

/* In the order of the buttons, four to a page */
static const struct {
    button_data_t *btn;
    void         (*make)();
    const char    *icon;    /* on the rail with icon menus (/usr/share/x6100/icons) */
} tabs[] = {
    {&btn_general, make_general_page, "general"},   {&btn_display, make_display_page, "display"},
    {&btn_audio, make_audio_page, "audio"},         {&btn_wireless, make_wireless_tab, "wireless"},
    {&btn_bluetooth, make_bluetooth_page, "bluetooth"}, {&btn_keys, make_keys_page, "keys"},
    {&btn_cluster, make_cluster_page, "cluster"},   {&btn_txcal, make_txcal_page, "txcal"},
    {&btn_info, make_info_page, "info"},            {&btn_walkie, make_walkie_page, "walkie"},
    {&btn_voice, make_voice_page, "audio"},         {&btn_apps, make_apps_page, "channels"},
};

/* Left rail: the tabs of all button pages, numbered, the current one marked */

#define RAIL_W      150
#define RAIL_N      (int)(sizeof(tabs) / sizeof(tabs[0]))

static lv_obj_t      *rail_items[RAIL_N];

static void rail_click_cb(lv_event_t *e) {
    int             i  = (int)(intptr_t)lv_event_get_user_data(e);
    buttons_page_t *pg = btn_pages[i / 4];

    if (buttons_get_cur_page() != pg) {
        buttons_unload_page();
        buttons_load_page(pg);
    }
    tab_press(tabs[i].btn);
}

static void rail_create() {
    lv_obj_t  *rail = lv_obj_create(dialog.obj);
    lv_coord_t h    = (DIALOG_H - 8) / RAIL_N;

    lv_obj_remove_style_all(rail);
    lv_obj_set_size(rail, RAIL_W, DIALOG_H - 8);
    lv_obj_align(rail, LV_ALIGN_LEFT_MID, 4, 0);
    lv_obj_set_flex_flow(rail, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_border_side(rail, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_width(rail, 1, 0);
    lv_obj_set_style_border_color(rail, TC(dialog_border), 0);
    lv_obj_clear_flag(rail, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < RAIL_N; i++) {
        lv_obj_t *item = lv_obj_create(rail);
        char      name[48];

        lv_obj_remove_style_all(item);
        lv_obj_set_size(item, RAIL_W - 4, h);
        lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(item, TC(sel_bg), 0);
        lv_obj_set_style_border_side(item, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_color(item, TC(accent), 0);
        lv_obj_add_event_cb(item, rail_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        /* child 0: the tab's icon (icon menus), else its number */
        lv_obj_t *num = params.icon_menus.x ? theme_icon_img(item, tabs[i].icon, 24, TC(text_dim)) : NULL;
        if (num) {
            lv_obj_align(num, LV_ALIGN_LEFT_MID, 7, 0);
        } else {
            num = lv_label_create(item);
            lv_obj_set_style_text_font(num, SF(14), 0);
            lv_label_set_text_fmt(num, "%02d", i + 1);
            lv_obj_align(num, LV_ALIGN_LEFT_MID, 10, 0);
        }

        i18n_upper(name, sizeof(name), i18n_tr(tabs[i].btn->label), true);   /* the language's, then capitals */
        lv_obj_t *lbl = lv_label_create(item);
        /* BLUETOOTH inside the rail: a size down, two in VISION */
        const lv_font_t *fonts[] = {SF(18), SF(16), SF(14)};
        lv_point_t       size;
        int              f = 0;

        do {
            lv_txt_get_size(&size, name, fonts[f], 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        } while (size.x > RAIL_W - 4 - 38 - 2 && ++f < 2);
        lv_obj_set_style_text_font(lbl, fonts[f], 0);
        lv_label_set_text(lbl, name);
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 38, 0);
        rail_items[i] = item;
    }
}

static void rail_mark(button_data_t *btn_data) {
    for (int i = 0; i < RAIL_N; i++) {
        lv_obj_t *item = rail_items[i];
        bool      on   = tabs[i].btn == btn_data;

        lv_obj_set_style_bg_opa(item, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(item, on ? 4 : 0, 0);
        lv_obj_t *mark = lv_obj_get_child(item, 0);
        if (lv_obj_check_type(mark, &lv_img_class))
            lv_obj_set_style_img_recolor(mark, on ? TC(sel_text) : TC(text_dim), 0);
        else
            lv_obj_set_style_text_color(mark, on ? TC(sel_text) : TC(text_faint), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(item, 1), on ? TC(sel_text) : TC(text_dim), 0);
    }
}

static void mark_tab(button_data_t *btn_data) {
    for (buttons_page_t *pg : btn_pages) {
        for (button_data_t *btn : pg->items) {
            buttons_mark(btn, false);
        }
    }
    buttons_mark(btn_data, true);
    rail_mark(btn_data);
}

static button_data_t *cur_tab;     /* the tab shown: Settings opens on it again (#362) */

/* A tab chosen (its button, its line on the rail, a page turned) opens at its top */
static void tab_press(button_data_t *btn) {
    if (!tabs_said && btn->label) {
        voice_focus_hint(btn->label);   /* "Wireless", then its first row */
    }
    tabs_said = false;
    for (auto &t : tabs) {
        if (t.btn == btn) {
            cur_tab = btn;
            t.make();
        }
    }
    mark_tab(btn);
}

/* Controls tied to a setting: the event's user data is the setting */

static void bool_param_cb(lv_event_t *e) {
    params_bool_set((params_bool_t *)lv_event_get_user_data(e), lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void int_param_cb(lv_event_t *e) {
    ((ParamInt *)lv_event_get_user_data(e))->set(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void uint8_choice_cb(lv_event_t *e) {
    params_uint8_set((params_uint8_t *)lv_event_get_user_data(e), lv_dropdown_get_selected(lv_event_get_target(e)));
}

static void int_choice_cb(lv_event_t *e) {
    ((ParamInt *)lv_event_get_user_data(e))->set(lv_dropdown_get_selected(lv_event_get_target(e)));
}

/* Themes and fonts are applied live: every window takes its colours and fonts when
 * built, so the main screen is built again (main_screen_set_theme()) */
static lv_obj_t *theme_dd;
static lv_obj_t *font_dd;
static lv_obj_t *lang_dd;

/* Settings goes with the rest of the screen, then opens again on Display, on the
 * dropdown that was changed (arg) */
static void theme_apply(void *arg) {
    lv_obj_t **dd = arg == (void *)2 ? &lang_dd : arg ? &font_dd : &theme_dd;

    main_screen_set_theme(params.theme_name.x);
    main_screen_start_app(ACTION_APP_SETTINGS);
    tab_press(&btn_display);
    lv_group_focus_obj(*dd);
}

static void font_update_cb(lv_event_t * e) {
    uint8_choice_cb(e);
    if (theme_shape.font >= 0) {
        msg_update_text_fmt("Font: this theme has its own");   /* Classic, Black Metal, Total Black, 1bit, Amber Trey, a file that sets one */
        return;
    }
    params_flush();
    lv_async_call(theme_apply, (void *)1);   /* not from inside the dropdown's own event */
}

static char theme_names[16][32];   /* the list as make_theme() made it: a name by its place, the shown one may be translated */
static int  n_theme_names;

static void theme_update_cb(lv_event_t * e) {
    uint16_t i = lv_dropdown_get_selected(lv_event_get_target(e));

    if (i >= n_theme_names)
        return;
    params_str_set(&params.theme_name, theme_names[i]);
    params_flush();
    cfg_api_flush_all();
    lv_async_call(theme_apply, NULL);   /* not from inside the dropdown's own event */
}

/* Row pieces. A row has its label in column 0 (wl_row_label()) and its controls in the six
 * columns at the right; card_end() moves a lone control to the right edge and flattens them. */

/* A frameless box over `span` columns, the control centred in it */
static lv_obj_t * row_cell(uint8_t row, uint8_t col, uint8_t span, lv_coord_t w) {
    lv_obj_t *cell = lv_obj_create(grid);

    lv_obj_set_size(cell, w, ROW_H);
    lv_obj_set_grid_cell(cell, LV_GRID_ALIGN_START, col, span, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(cell);
    return cell;
}

static lv_obj_t * switch_in(lv_obj_t *cell, bool on, lv_event_cb_t cb, void *user) {
    lv_obj_t *sw = lv_switch_create(cell);

    dialog_item(&dialog, sw);
    lv_obj_center(sw);
    /* The theme's colours, not LVGL's blue; the knob stays LVGL's white, which shows on every theme's accent */
    lv_obj_set_style_bg_color(sw, TC(track), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, TC(accent), (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, user);
    if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
    return sw;
}

static lv_obj_t * switch_bool(lv_obj_t *cell, params_bool_t *p) {
    return switch_in(cell, p->x, bool_param_cb, p);
}

/* A switch in a cell of its own, 15 px in from each side */
static lv_obj_t * row_switch(uint8_t row, uint8_t col, uint8_t span, lv_coord_t w, bool on, lv_event_cb_t cb, void *user) {
    lv_obj_t *sw = switch_in(row_cell(row, col, span, w), on, cb, user);

    lv_obj_set_width(sw, w - 30);
    return sw;
}

static lv_obj_t * bool_switch(uint8_t row, uint8_t col, uint8_t span, lv_coord_t w, params_bool_t *p) {
    return row_switch(row, col, span, w, p->x, bool_param_cb, p);
}

static lv_obj_t * param_switch(uint8_t row, uint8_t col, uint8_t span, lv_coord_t w, ParamInt &p) {
    return row_switch(row, col, span, w, p.get(), int_param_cb, &p);
}

/* A row of its own: the label and a switch */
static uint8_t make_param_switch(uint8_t row, const char *label, ParamInt &param) {
    wl_row_label(row, label);
    param_switch(row, 4, 3, SMALL_3, param);
    return row + 1;
}

static void slider_vtext(lv_obj_t *slider, const char *fmt, va_list ap) {
    char s[32];

    lv_vsnprintf(s, sizeof(s), fmt, ap);
    lv_label_set_text((lv_obj_t *)lv_obj_get_user_data(slider), s);
}

/* The value at the right of a slider */
static void slider_text(lv_obj_t *slider, const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    slider_vtext(slider, fmt, ap);
    va_end(ap);
}

/* A slider at the left of its cell counting steps from lo to hi, the value as text at the right
 * (the label is the slider's user data) */
static lv_obj_t * row_slider(lv_obj_t *cell, int32_t pos, int32_t lo, int32_t hi, lv_coord_t w,
                             lv_event_cb_t cb, void *user, const char *fmt, ...) {
    lv_obj_t *s = lv_slider_create(cell);
    lv_obj_t *label;
    va_list   ap;

    dialog_item(&dialog, s);
    lv_slider_set_mode(s, LV_SLIDER_MODE_NORMAL);
    lv_slider_set_range(s, lo, hi);
    lv_slider_set_value(s, pos, LV_ANIM_OFF);
    lv_obj_set_width(s, w);
    lv_obj_align(s, LV_ALIGN_LEFT_MID, 0, 0);   /* in the middle of the box, as its value */

    label = lv_label_create(cell);
    lv_obj_align(label, LV_ALIGN_RIGHT_MID, 12, 0);
    lv_obj_set_style_text_color(label, TC(text), 0);
    lv_obj_set_user_data(s, label);
    va_start(ap, fmt);
    slider_vtext(s, fmt, ap);
    va_end(ap);

    lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, user);
    return s;
}

/* Sliders over a float setting in fixed steps, the value as 0.0 */
typedef struct {
    float  step;
    void (*set)(float v);
} float_slider_t;

static void float_slider_cb(lv_event_t *e) {
    lv_obj_t       *s = lv_event_get_target(e);
    float_slider_t *f = (float_slider_t *)lv_event_get_user_data(e);
    float           v = lv_slider_get_value(s) * f->step;

    slider_text(s, "%0.1f", v);
    f->set(v);
}

/* The steps rounded, not cut off: 2.6 / 0.2 is 12.999999 in float, so a stored 2.6 opened on the step of 2.4 */
static lv_obj_t * float_slider(lv_obj_t *cell, float val, float lo, float hi, lv_coord_t w, float_slider_t *f) {
    return row_slider(cell, lroundf(val / f->step), lroundf(lo / f->step), lroundf(hi / f->step), w,
                      float_slider_cb, f, "%0.1f", val);
}

/* A spinbox of `digits` digits */
static lv_obj_t * row_spin(uint8_t row, uint8_t col, uint8_t span, lv_coord_t w, int32_t val, int32_t lo, int32_t hi,
                           uint8_t digits) {
    lv_obj_t *sb = lv_spinbox_create(grid);

    dialog_item(&dialog, sb);
    lv_spinbox_set_range(sb, lo, hi);   /* first: LVGL's own stops a value at 99999 */
    lv_spinbox_set_value(sb, val);
    lv_spinbox_set_digit_format(sb, digits, 0);
    lv_spinbox_set_digit_step_direction(sb, LV_DIR_LEFT);
    lv_obj_set_size(sb, w, ROW_H);
    lv_obj_set_grid_cell(sb, LV_GRID_ALIGN_START, col, span, LV_GRID_ALIGN_CENTER, row, 1);
    return sb;
}

/* A dropdown, `sel` chosen */
static lv_obj_t * row_choice(uint8_t row, uint8_t col, uint8_t span, lv_coord_t w, const char *options, uint16_t sel,
                             lv_event_cb_t cb, void *user) {
    lv_obj_t *dd = lv_dropdown_create(grid);

    dialog_item(&dialog, dd);
    styles_dropdown_list(lv_dropdown_get_list(dd));
    lv_dropdown_set_options(dd, options);
    lv_dropdown_set_symbol(dd, NULL);
    lv_dropdown_set_selected(dd, sel);
    lv_obj_add_event_cb(dd, cb, LV_EVENT_VALUE_CHANGED, user);
    lv_obj_set_size(dd, w, ROW_H);
    lv_obj_set_grid_cell(dd, LV_GRID_ALIGN_START, col, span, LV_GRID_ALIGN_CENTER, row, 1);
    return dd;
}

/* A row of its own: the label and a dropdown over three columns */
static uint8_t make_param_choice(uint8_t row, const char *label, const char *options, ParamInt &param) {
    wl_row_label(row, label);
    row_choice(row, 1, 3, SMALL_3, options, param.get(), int_choice_cb, &param);
    return row + 1;
}

/* Tuning steps from, to: the first and the last of the steps FST goes through (freq_steps.h). The label names both,
 * as the other rows of two controls do (Manual min, max): "Tuning steps" over two steps did not say which is which */
static uint8_t make_freq_steps(uint8_t row) {
    static const char *steps = " 10 Hz \n 100 Hz \n 500 Hz \n 1 kHz \n 5 kHz \n 10 kHz \n 25 kHz \n 100 kHz ";
    static_assert(FREQ_STEPS_N == 8, "the dropdowns name the steps of freq_steps[] one by one");

    wl_row_label(row, "Tuning steps from, to");
    row_choice(row, 1, 3, SMALL_3, steps, cfg_sm.p_freq_step_lo.get(), int_choice_cb, &cfg_sm.p_freq_step_lo);
    row_choice(row, 4, 3, SMALL_3, steps, cfg_sm.p_freq_step_hi.get(), int_choice_cb, &cfg_sm.p_freq_step_hi);
    return row + 1;
}

/* Spectrum and waterfall looks: while one of them is changed the window fades to 60% and the
 * main screen shows through. Not with a folder theme's window image: faded, it turns see-through. */
static void fade_exec(void *obj, int32_t opa) {
    lv_obj_set_style_bg_img_opa((lv_obj_t *)obj, opa, 0);
}

static void preview_fade_cb(lv_event_t *e) {
    lv_obj_t *obj  = lv_event_get_target(e);
    bool      edit = (lv_obj_check_type(obj, &lv_slider_class) || lv_obj_check_type(obj, &lv_spinbox_class)) &&
                     lv_obj_has_state(obj, LV_STATE_EDITED);
    bool      sw   = lv_obj_check_type(obj, &lv_switch_class) && lv_event_get_code(e) == LV_EVENT_FOCUSED;
    lv_opa_t  from = lv_obj_get_style_bg_img_opa(dialog.obj, 0);
    lv_opa_t  to   = edit || sw ? LV_OPA_60 : LV_OPA_COVER;
    lv_anim_t a;

    if (lv_obj_get_style_bg_img_src(dialog.obj, 0) || from == to) {
        return;
    }
    lv_anim_init(&a);
    lv_anim_set_exec_cb(&a, fade_exec);
    lv_anim_set_var(&a, dialog.obj);
    lv_anim_set_time(&a, 500);
    lv_anim_set_values(&a, from, to);
    lv_anim_start(&a);
}

static void preview_fade(lv_obj_t *obj) {
    lv_obj_add_event_cb(obj, preview_fade_cb, LV_EVENT_FOCUSED, NULL);
    lv_obj_add_event_cb(obj, preview_fade_cb, LV_EVENT_DEFOCUSED, NULL);
}

/* Date and time, local. A change sets the system clock at once, the RTC (in UTC) when the focus
 * comes back to a field after the edit. The fields hold the time the page was built: only what an
 * edit changed is applied, to the clock as it is now (clock_fields_set(), the first-start guide's too) */

static struct tm dt_tm;         /* the fields */
static bool      dt_changed;
static bool      zone_refresh;  /* spinboxes being reloaded: not a user edit */
static lv_obj_t *dt_spin[6];

/* Day, month, year, hour, min, sec (clock_fields): their widths, the columns of col_datetime */
static const lv_coord_t dt_w[6] = {78, 78, 100, 78, 78, 78};

static int * dt_field(int i) {
    return clock_field(&dt_tm, i);
}

/* The fields again from dt_tm */
static void dt_show() {
    zone_refresh = true;
    for (int i = 0; i < 6; i++) {
        lv_spinbox_set_value(dt_spin[i], *dt_field(i) + clock_fields[i].base);
    }
    zone_refresh = false;
}

static void dt_changed_cb(lv_event_t *e) {
    struct tm was = dt_tm;

    if (zone_refresh) return;
    for (int i = 0; i < 6; i++) {
        *dt_field(i) = lv_spinbox_get_value(dt_spin[i]) - clock_fields[i].base;
    }
    if (clock_fields_set(&was, &dt_tm)) {
        dt_changed = true;
    }
}

static void dt_rtc_cb(lv_event_t *e) {
    if (lv_obj_has_state(lv_event_get_target(e), LV_STATE_EDITED) || !dt_changed) {
        return;
    }
    if (clock_rtc_save()) {
        dt_changed = false;     /* else tried again at the next focus */
    }
}

/* Date (fields 0-2) or time (3-5) */
static uint8_t make_dt_row(uint8_t row, const char *label, int first) {
    wl_row_label(row, label);
    for (int i = first; i < first + 3; i++) {
        const clock_field_t *f = &clock_fields[i];

        static const char *const spoken[6] = {"Day", "Month", "Year", "Hour", "Minute", "Second"};

        dt_spin[i] = row_spin(row, 1 + i - first, 1, dt_w[i], *dt_field(i) + f->base, f->lo, f->hi, f->digits);
        voice_focus_set_name(dt_spin[i], spoken[i]);    /* "Day, 18", not "Date, 18" three times */
        lv_obj_add_event_cb(dt_spin[i], dt_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);
        lv_obj_add_event_cb(dt_spin[i], dt_rtc_cb, LV_EVENT_FOCUSED, NULL);
    }
    return row + 1;
}

/* Backlight: the timeout, the level in use and the dimmed one (a range slider), the key lights. With the timeout
 * Off (0) the screen never dims (#271): the slider has the one knob of the level in use, the idle level does not
 * stand in its way */

static lv_obj_t *bl_slider;

static void bl_slider_mode() {
    bool dims = params.brightness_timeout != SCREEN_DIM_OFF;

    lv_slider_set_mode(bl_slider, dims ? LV_SLIDER_MODE_RANGE : LV_SLIDER_MODE_NORMAL);
    lv_slider_set_left_value(bl_slider, params.brightness_idle, LV_ANIM_OFF);   /* with two knobs only */
}

/* 1-4 s go on to Off or 5: the spinbox shown so, its VALUE_CHANGED back here with that */
static void bl_timeout_cb(lv_event_t *e) {
    lv_obj_t *sb  = lv_event_get_target(e);
    int32_t   now = lv_spinbox_get_value(sb);
    int32_t   v   = screen_dim_set(params.brightness_timeout, now);

    if (v != now) {
        lv_spinbox_set_value(sb, v);
        return;
    }
    params_lock();
    params.brightness_timeout = v;
    params_unlock(&params.dirty.brightness_timeout);
    bl_slider_mode();
    backlight_tick();
}

static void bl_level_cb(lv_event_t *e) {
    lv_obj_t *s = lv_event_get_target(e);

    if (lv_slider_get_mode(s) == LV_SLIDER_MODE_RANGE) {
        params_lock();
        params.brightness_idle = lv_slider_get_left_value(s);
        params_unlock(&params.dirty.brightness_idle);
    }
    backlight_set_normal(lv_slider_get_value(s));
}

static void bl_blank_cb(lv_event_t *e) {
    params_lock();
    params.screen_off_min = lv_spinbox_get_value(lv_event_get_target(e));
    params_unlock(&params.dirty.screen_off_min);
    backlight_settings_changed();
}

static void bl_always_cb(lv_event_t *e) {
    params_lock();
    params.screen_off_always = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    params_unlock(&params.dirty.screen_off_always);
    backlight_settings_changed();
}

static void bl_keys_cb(lv_event_t *e) {
    backlight_set_buttons((buttons_light_t)lv_dropdown_get_selected(lv_event_get_target(e)));
}

/* The screensaver (screen_saver.c): its minutes row only with one, the page again after the choice as for the
 * waterfall's Mode */
static lv_obj_t *saver_dd;

static void saver_page(void *arg) {
    if (!page) {
        return;
    }
    make_display_page();
    lv_group_focus_obj(saver_dd);
}

static void saver_cb(lv_event_t *e) {
    params_uint8_set(&params.screen_saver, lv_dropdown_get_selected(lv_event_get_target(e)));
    backlight_settings_changed();
    lv_async_call(saver_page, NULL);
}

static void saver_min_cb(lv_event_t *e) {
    params_uint16_set(&params.screen_saver_min, lv_spinbox_get_value(lv_event_get_target(e)));
    backlight_settings_changed();
}

static void saver_speed_cb(lv_event_t *e) {
    params_uint8_set(&params.screen_saver_speed, lv_dropdown_get_selected(lv_event_get_target(e)));
}

static uint8_t make_backlight(uint8_t row) {
    lv_obj_t *obj;

    wl_row_label(row, "Timeout (0 off), Brightness");
    obj = row_spin(row, 1, 2, SMALL_2, params.brightness_timeout, SCREEN_DIM_OFF, SCREEN_DIM_MAX_S, 3);
    lv_obj_add_event_cb(obj, bl_timeout_cb, LV_EVENT_VALUE_CHANGED, NULL);
    voice_focus_set_name(obj, "Screen dims after, seconds, 0 never");

    bl_slider = obj = lv_slider_create(row_cell(row, 3, 4, SMALL_4));
    dialog_item(&dialog, obj);
    lv_slider_set_mode(obj, params.brightness_timeout != SCREEN_DIM_OFF ? LV_SLIDER_MODE_RANGE : LV_SLIDER_MODE_NORMAL);
    /* The levels go in before the range: an idle level of -1 shows as 0 */
    lv_slider_set_value(obj, params.brightness_normal, LV_ANIM_OFF);
    lv_slider_set_left_value(obj, params.brightness_idle, LV_ANIM_OFF);
    lv_slider_set_range(obj, SCREEN_BRIGHT_OFF, SCREEN_BRIGHT_MAX);
    lv_obj_set_width(obj, SMALL_4 - 30);
    lv_obj_center(obj);
    lv_obj_add_event_cb(obj, bl_level_cb, LV_EVENT_VALUE_CHANGED, NULL);
    voice_focus_set_name(obj, "Brightness, dimmed and normal");
    row++;

    wl_row_label(row, "Buttons brightness");
    row_choice(row, 1, 6, SMALL_6, " Always Off \n Always On \n Temporarily On ", params.brightness_buttons, bl_keys_cb, NULL);
    row++;

    /* The screensaver after so many minutes without use, until a key, a knob or TX */
    wl_row_label(row, "Screensaver");
    saver_dd = row_choice(row++, 1, 3, SMALL_3, " None \n Matrix rain ", params.screen_saver.x, saver_cb, NULL);
    if (params.screen_saver.x != SCREEN_SAVER_NONE) {
        wl_row_label(row, "Screensaver (min)");
        obj = row_spin(row++, 1, 2, SMALL_2, params.screen_saver_min.x, 1, SCREEN_MIN_MAX, 3);
        lv_obj_add_event_cb(obj, saver_min_cb, LV_EVENT_VALUE_CHANGED, NULL);
    }
    if (params.screen_saver.x == SCREEN_SAVER_MATRIX) {
        /* how fast it falls (#200), taken at the next start of the rain */
        wl_row_label(row, "Rain speed");
        row_choice(row++, 1, 3, SMALL_3, " Normal \n Slow \n Very slow ", params.screen_saver_speed.x, saver_speed_cb,
                   NULL);
    }

    /* The screen dark after so many minutes without use (0: never; a screensaver shows until then), or
     * always: the radio run from the knob or a browser, POWER shows the screen for a while. Two rows:
     * one label for both ran into the minutes */
    wl_row_label(row, "Screen off (min)");
    obj = row_spin(row, 1, 2, SMALL_2, params.screen_off_min, 0, 120, 3);
    lv_obj_add_event_cb(obj, bl_blank_cb, LV_EVENT_VALUE_CHANGED, NULL);
    row++;

    wl_row_label(row, "Screen always off");
    row_switch(row, 4, 3, SMALL_3, params.screen_off_always, bl_always_cb, NULL);
    return row + 1;
}

/* Line-in and Line-out: the codec's gains (user data 0: in, else out) */
static void line_gain_cb(lv_event_t *e) {
    lv_obj_t *s = lv_event_get_target(e);
    int32_t   v = lv_slider_get_value(s);

    if (lv_event_get_user_data(e)) {
        radio_set_line_out(v);
    } else {
        radio_set_line_in(v);
    }
    slider_text(s, "%d", v);
}

static uint8_t make_line_gain(uint8_t row) {
    wl_row_label(row, "Line-in, Line-out");
    row_slider(row_cell(row, 1, 3, SMALL_3), params.line_in, 0, 36, SMALL_3 - 90, line_gain_cb, NULL, "%d", params.line_in);
    row_slider(row_cell(row, 4, 3, SMALL_3), params.line_out, 0, 36, SMALL_3 - 90, line_gain_cb, (void *)1, "%d", params.line_out);
    return row + 1;
}

/* Play and Rec gain in dB: what the mixer took is saved. Not the Line-in, the base's own level on the row above: this
 * wrote the dB value there too, as a whole number (0 at 0 dB and below), and on the X6200 the apps then went out at
 * 0 W (#16; migration _12 puts it back). The stock X6200 GUI does not write it either */
static void play_rec_gain_cb(lv_event_t *e) {
    lv_obj_t *s   = lv_event_get_target(e);
    bool      rec = lv_event_get_user_data(e) != NULL;
    float     db  = rec ? audio_set_rec_vol(lv_slider_get_value(s)) : audio_set_play_vol(lv_slider_get_value(s));

    params_float_set(rec ? &params.rec_gain_db_f : &params.play_gain_db_f, db);
    slider_text(s, "%.1f", db);
}

static uint8_t make_audio_gain(uint8_t row) {
    float play = params.play_gain_db_f.x;
    float rec  = params.rec_gain_db_f.x;

    wl_row_label(row, "Play, Rec gain");
    /* rounded, not cut off: a codec level of -0.75 dB opens on -1 (as the TX Cal sliders, #67) */
    row_slider(row_cell(row, 1, 3, SMALL_3), lroundf(play), -10, 10, SMALL_3 - 95, play_rec_gain_cb, NULL, "%.1f", play);
    row_slider(row_cell(row, 4, 3, SMALL_3), lroundf(rec), -10, 10, SMALL_3 - 95, play_rec_gain_cb, (void *)1, "%.1f", rec);
    return row + 1;
}

/* Popups on the main screen: frequency, info, the TX panel (tx_meters.c; its key is still mag_alc) */
static uint8_t make_mag(uint8_t row) {
    params_bool_t *p[] = {&params.mag_freq, &params.mag_info, &params.mag_alc};

    wl_row_label(row, "Popups Freq/Info/TX");
    for (int i = 0; i < 3; i++) {
        bool_switch(row, 1 + 2 * i, 2, SMALL_2, p[i]);
    }
    return row + 1;
}

/* The live controls, cleared with their page. A change from the web or a reset
 * updates them in place, keeping the knob and scroll position. */
static std::vector<lv_obj_t *> key_choices;
static lv_obj_t *mic_updown_choice;

static unsigned key_selection(const key_binding_t *b) {
    size_t n;
    const key_action_t *list = key_actions(b->section, &n);

    for (size_t i = 0; i < n; i++)
        if (list[i].action == *b->value) return i + (b->initial == KEY_DEFAULT);
    return 0;
}

void settings_keys_refresh() {
    buttons_home_update();
    for (size_t i = 0; i < key_choices.size(); i++)
        lv_dropdown_set_selected(key_choices[i], key_selection(&key_bindings[i]));
    if (mic_updown_choice) lv_dropdown_set_selected(mic_updown_choice, cfg_sm.p_mic_updown.get());
}

void settings_keys_reset() {
    key_defaults(true);
    cfg_sm.p_mic_updown.set(0);
    settings_keys_refresh();
}

static void key_action_cb(lv_event_t *e) {
    const auto *b = (const key_binding_t *)lv_event_get_user_data(e);
    size_t n;
    const key_action_t *list = key_actions(b->section, &n);
    int index = lv_dropdown_get_selected(lv_event_get_target(e)) - (b->initial == KEY_DEFAULT);

    if (index >= (int)n) return;
    if (key_assign(b, index < 0 ? (int)KEY_DEFAULT : (int)list[index].action) && b->section == KEYS_MAIN)
        buttons_home_update();
}

static uint8_t make_key_rows(uint8_t row, key_section_t section) {
    size_t n;
    const key_action_t *list = key_actions(section, &n);
    std::string options;

    if (section == KEYS_SHORT || section == KEYS_MAIN) options = " Default ";
    for (size_t i = 0; i < n; i++) {
        if (!options.empty()) options += "\n";
        options += std::string(" ") + list[i].label + " ";
    }
    key_choices.resize(key_binding_count);
    for (size_t i = 0; i < key_binding_count; i++) {
        const auto *b = &key_bindings[i];
        if (b->section != section) continue;
        wl_row_label(row, b->label);
        key_choices[i] = row_choice(row++, 1, 6, SMALL_6, options.c_str(), key_selection(b), key_action_cb, (void *)b);
    }
    return row;
}

/* Transverters: the band they cover (from, to) and the shift, in MHz; a shift of 0 is off (the default) */
static void xvrt_cb(lv_event_t *e) {
    ((ParamInt *)lv_event_get_user_data(e))->set(lv_spinbox_get_value(lv_event_get_target(e)) * 1000000L);
}

/* And its TX power limit (#104), in steps of 0.1 W up to the radio's top, Off at 0: on its band nothing transmits
 * above it (radio.c) */
static const char * xvrt_pwr_text(int32_t tenths) {
    static char s[8];

    if (tenths == 0) return "Off";
    snprintf(s, sizeof(s), "%i.%i", (int)(tenths / 10), (int)(tenths % 10));
    return s;
}

static void xvrt_pwr_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    int32_t   v   = lv_slider_get_value(obj);

    lv_label_set_text((lv_obj_t *)lv_obj_get_user_data(obj), xvrt_pwr_text(v));
    ((Parameter<float, int32_t, 10> *)lv_event_get_user_data(e))->set(v / 10.0f);
}

static uint8_t make_transverters(uint8_t row) {
    ParamInt *p[2][3] = {
        {&cfg_sm.p_transverter_0_from, &cfg_sm.p_transverter_0_to, &cfg_sm.p_transverter_0_shift},
        {&cfg_sm.p_transverter_1_from, &cfg_sm.p_transverter_1_to, &cfg_sm.p_transverter_1_shift},
    };
    Parameter<float, int32_t, 10> *pwr[2] = {&cfg_sm.p_transverter_0_pwr, &cfg_sm.p_transverter_1_pwr};
    const int lo[3] = {70, 70, 0};

    for (auto &x : p) {
        char label[32];
        int  t = x[0]->context_id();

        snprintf(label, sizeof(label), "%i: from, to, shift (0 off)", x[0]->context_id() + 1);
        wl_row_label(row, label);
        for (int i = 0; i < 3; i++) {
            lv_obj_t *sb = row_spin(row, 1 + 2 * i, 2, SMALL_2, x[i]->get() / 1000000L, lo[i], 500, 3);

            lv_obj_add_event_cb(sb, xvrt_cb, LV_EVENT_VALUE_CHANGED, x[i]);
        }
        row++;

        int32_t tenths = lroundf(pwr[t]->get() * 10.0f);

        snprintf(label, sizeof(label), "%i: TX power limit, W", t + 1);
        wl_row_label(row, label);
        row_slider(row_cell(row, 4, 3, SMALL_3), tenths, 0, lroundf(BOARD_PWR_MAX * 10.0f), SMALL_3 - 120, xvrt_pwr_cb,
                   pwr[t], "%s", xvrt_pwr_text(tenths));
        row++;
    }
    return row;
}

/* The TX shift of the band the radio is on, kHz, 0 off: split comes on with it and the other VFO stays at the
 * active one + the shift (the input of an FM repeater, a QO-100 station's IF). Not on a band the radio cannot
 * transmit on */
static void tx_shift_cb(lv_event_t *e) {
    int32_t khz = lv_spinbox_get_value(lv_event_get_target(e));

    /* Moving the cursor also refreshes the spinbox. Only an edit should turn split back on. */
    if (khz != cfg_sm.p_band_tx_shift.get() / 1000) cfg_sm.tx_shift_set(khz * 1000);
}

/* Pausing a shift only switches split. With no offset, split belongs to the two independent VFOs. */
static void tx_shift_switch_cb(lv_event_t *e) {
    if (cfg_sm.p_band_tx_shift.get()) {
        cfg_sm.p_band_split.set(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
    }
}

static void tx_shift_switch_follow(Subject *, void *data) {
    lv_obj_t *sw = (lv_obj_t *)data;
    bool      shift = cfg_sm.p_band_tx_shift.get() != 0;

    if (shift) lv_obj_clear_state(sw, LV_STATE_DISABLED);
    else lv_obj_add_state(sw, LV_STATE_DISABLED);
    if (shift && cfg_sm.p_band_split.get()) lv_obj_add_state(sw, LV_STATE_CHECKED);
    else lv_obj_clear_state(sw, LV_STATE_CHECKED);
}

static uint8_t make_tx_shift(uint8_t row) {
    BandInfoLoadResult band = BandsTable::get_by_id(cfg_sm.current_band_id());
    char               label[48];

    if (band.rc != SUCCESS || cfg_sm.band_use(band.value.start_freq, band.value.stop_freq) != BAND_USE_TX) {
        return row;
    }
    snprintf(label, sizeof(label), "TX shift %s, kHz", band.value.name.c_str());
    wl_row_label(row, label);
    lv_obj_t *sb = row_spin(row, 1, 3, SMALL_3, cfg_sm.p_band_tx_shift.get() / 1000, -9999, 9999, 4);
    lv_obj_add_event_cb(sb, tx_shift_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *sw = row_switch(row, 4, 3, SMALL_3, false, tx_shift_switch_cb, NULL);
    observers.emplace_back(cfg_sm.p_band_tx_shift.subscribe_and_notify(tx_shift_switch_follow, sw));
    observers.emplace_back(cfg_sm.p_band_split.subscribe(tx_shift_switch_follow, sw));
    return row + 1;
}

/* QO-100 (qo100.h, #394): the satellite's frequencies on the screen and in the log while the dial is on the RX
 * converter's IF. Each IF is where its converter has the start of the narrowband transponder, in steps of 10 Hz: what
 * the LNB is off goes into the RX IF */
static void qo100_if_cb(lv_event_t *e) {
    ((ParamInt *)lv_event_get_user_data(e))->set(lv_spinbox_get_value(lv_event_get_target(e)) * 10);
}

/* Beside the switch: where the dial has the transponder, or why this radio cannot do these IFs */
static void qo100_note_follow(Subject *, void *data) {
    lv_obj_t   *note = (lv_obj_t *)data;
    const char *no   = radio_sat_no();
    int32_t     from = cfg_sm.p_qo100_rx_if.get(), to = from + 500000;

    if (no) {
        lv_label_set_text(note, no);
    } else {
        lv_label_set_text_fmt(note, "Dial %d.%03d\nto %d.%03d MHz", (int)(from / 1000000), (int)(from / 1000 % 1000),
                              (int)(to / 1000000), (int)(to / 1000 % 1000));
    }
    lv_obj_set_style_text_color(note, no ? TC(action) : TC(text_dim), 0);
}

static uint8_t make_qo100(uint8_t row) {
    static const char *const label[] = {"RX IF of 10489.500, MHz", "TX IF of 2400.000, MHz"};
    ParamInt *const          p[]     = {&cfg_sm.p_qo100_rx_if, &cfg_sm.p_qo100_tx_if};

    wl_row_label(row, "Satellite frequencies");
    param_switch(row, 1, 3, SMALL_3, cfg_sm.p_qo100);
    lv_obj_t *note = wl_note(row++);
    for (int i = 0; i < 2; i++) {
        wl_row_label(row, label[i]);
        lv_obj_t *sb = row_spin(row++, 4, 3, SMALL_3, p[i]->get() / 10, 10000, 99999999, 8);
        lv_spinbox_set_digit_format(sb, 8, 3);
        lv_obj_add_event_cb(sb, qo100_if_cb, LV_EVENT_VALUE_CHANGED, p[i]);
        observers.emplace_back(p[i]->subscribe(qo100_note_follow, note));
    }
    observers.emplace_back(cfg_sm.p_wr12.subscribe_and_notify(qo100_note_follow, note));
    return row;
}

static void cw_position_follow(Subject *, void *data) {
    lv_obj_t *choice = (lv_obj_t *)data;

    if (cfg_sm.p_cw_tune_place.get() || !cfg_sm.p_spectrum_show.get()) lv_obj_add_state(choice, LV_STATE_DISABLED);
    else lv_obj_clear_state(choice, LV_STATE_DISABLED);
}

/* Spectrum above the waterfall on/off; the waterfall takes its place */

/* The main screen follows it live (main_screen.c); the page again, with or without the spectrum
 * rows, after the event: the switch that got it is deleted */
static lv_obj_t *spectrum_show_sw;

static void spectrum_show_page(void *arg) {
    if (!page) {
        return;
    }
    make_display_page();
    lv_group_focus_obj(spectrum_show_sw);
}

static void spectrum_show_cb(lv_event_t *e) {
    lv_async_call(spectrum_show_page, NULL);
}

static uint8_t make_spectrum_show(uint8_t row) {
    wl_row_label(row, "Spectrum");
    spectrum_show_sw = param_switch(row, 1, 3, SMALL_3, cfg_sm.p_spectrum_show);
    lv_obj_add_event_cb(spectrum_show_sw, spectrum_show_cb, LV_EVENT_VALUE_CHANGED, NULL);
    return row + 1;
}

/* Waterfall Mode: Fixed has the rows Jump at and Jump to under it (#10), the page again after the
 * event as for the spectrum */
static lv_obj_t *wf_mode_dd;

static void wf_mode_page(void *arg) {
    if (!page) {
        return;
    }
    make_display_page();
    lv_group_focus_obj(wf_mode_dd);
}

static void wf_mode_cb(lv_event_t *e) {
    lv_async_call(wf_mode_page, NULL);
}

static uint8_t make_wf_mode(uint8_t row) {
    /* Centered: the VFO stays in the middle. Fixed: the span stays put, the VFO line moves */
    wl_row_label(row, "Mode");
    wf_mode_dd = row_choice(row++, 1, 3, SMALL_3, " Centered \n Fixed ", cfg_sm.p_wf_mode.get(), int_choice_cb,
                            &cfg_sm.p_wf_mode);
    lv_obj_add_event_cb(wf_mode_dd, wf_mode_cb, LV_EVENT_VALUE_CHANGED, NULL);
    if (cfg_sm.p_wf_mode.get()) {
        /* When the view moves on: the line 40% of the span out, or the passband or the line at the
         * screen's edge; and where the line goes then: back to the centre, to the other edge, or it
         * stays at the edge and the view scrolls along */
        row = make_param_choice(row, "Jump at", " 40% \n Passband \n Line ", cfg_sm.p_wf_fixed_jump);
        row = make_param_choice(row, "Jump to", " Center \n Other edge \n Scroll ", cfg_sm.p_wf_fixed_after);
    }
    return row;
}

/* Spectrum fill, peaks */
static uint8_t make_spectrum_fill_peak(uint8_t row) {
    wl_row_label(row, "Fill, peaks");
    preview_fade(bool_switch(row, 1, 3, SMALL_3, &params.spectrum_filled));
    preview_fade(bool_switch(row, 4, 3, SMALL_3, &params.spectrum_peak));
    return row + 1;
}

/* Sliders over an int setting: the slider counts steps, the label shows the value */
typedef struct {
    ParamInt   *param;
    int32_t     min;
    int32_t     max;
    int32_t     step;
    const char *fmt;
} param_slider_t;

static void param_slider_cb(lv_event_t *e) {
    lv_obj_t       *obj = lv_event_get_target(e);
    param_slider_t *p   = (param_slider_t *)lv_event_get_user_data(e);
    int32_t         val = lv_slider_get_value(obj) * p->step;

    lv_label_set_text_fmt((lv_obj_t *)lv_obj_get_user_data(obj), p->fmt, val);
    p->param->set(val);
}

static lv_obj_t * param_slider(lv_obj_t *cell, lv_coord_t w, param_slider_t *p) {
    int32_t val = p->param->get();

    return row_slider(cell, val / p->step, p->min / p->step, p->max / p->step, w, param_slider_cb, p, p->fmt, val);
}

/* Waterfall and spectrum levels: automatic with an offset, or a fixed min and max */

static float_slider_t auto_offset_fs = {0.5f, [](float v) { cfg_sm.p_auto_level_offset.set(v); }};
static param_slider_t grid_min_slider = {&cfg_sm.p_band_grid_min, S_MIN, S7, 1, "%d"};
static param_slider_t grid_max_slider = {&cfg_sm.p_band_grid_max, S8, S9_40, 1, "%d"};

static uint8_t make_auto_offset(uint8_t row) {
    wl_row_label(row, "Auto level, offset");
    param_switch(row, 1, 3, SMALL_3, cfg_sm.p_auto_level_enabled);
    preview_fade(float_slider(row_cell(row, 4, 3, SMALL_3), cfg_sm.p_auto_level_offset.get(), -15.0f, 15.0f,
                              SMALL_3 - 120, &auto_offset_fs));
    return row + 1;
}

static uint8_t make_grid_min_max(uint8_t row) {
    wl_row_label(row, "Manual min, max");
    preview_fade(param_slider(row_cell(row, 1, 3, SMALL_3), SMALL_3 - 120, &grid_min_slider));
    preview_fade(param_slider(row_cell(row, 4, 3, SMALL_3), SMALL_3 - 120, &grid_max_slider));
    return row + 1;
}

/* Waterfall centre line and zoom */
static uint8_t make_waterfall_line_zoom(uint8_t row) {
    wl_row_label(row, "Line, zoom");
    preview_fade(bool_switch(row, 1, 3, SMALL_3, &params.waterfall_center_line));
    bool_switch(row, 4, 3, SMALL_3, &params.waterfall_zoom);
    return row + 1;
}

/* Speaker mode: the switch is lit for spmode 0, a change steps the mode */
static void sp_mode_cb(lv_event_t *e) {
    radio_change_spmode(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED) ? -1 : 1);
}

static uint8_t make_sp_mode(uint8_t row) {
    wl_row_label(row, "Speaker mode");
    row_switch(row, 4, 3, SMALL_3, !params.spmode.x, sp_mode_cb, NULL);
    return row + 1;
}

/* TX audio: compressor threshold and makeup, the TX filter */

static float_slider_t comp_th_fs     = {0.5f, [](float v) { cfg_sm.p_comp_threshold_offset.set(v); }};
static float_slider_t comp_mk_fs     = {0.5f, [](float v) { cfg_sm.p_comp_makeup_offset.set(v); }};
static param_slider_t tx_low_slider  = {&cfg_sm.p_tx_filter_low, 50, 400, 10, "%d"};
static param_slider_t tx_high_slider = {&cfg_sm.p_tx_filter_high, 2000, 4000, 10, "%d"};

static uint8_t make_comp(uint8_t row) {
    wl_row_label(row, "Compressor, makeup");
    float_slider(row_cell(row, 1, 3, SMALL_3), cfg_sm.p_comp_threshold_offset.get(), -15.0f, 15.0f, SMALL_3 - 120,
                 &comp_th_fs);
    float_slider(row_cell(row, 4, 3, SMALL_3), cfg_sm.p_comp_makeup_offset.get(), -15.0f, 15.0f, SMALL_3 - 120,
                 &comp_mk_fs);
    return row + 1;
}

static uint8_t make_tx_filter(uint8_t row) {
#ifdef BOARD_X6200
    /* Only gdyuldin's base firmware takes them on the X6200 (hw_x6200.c): what it has by itself, until the GUI has
     * sent the two below (EXT_PAGE_TX_LOW_HZ and _HIGH_HZ, hw/x6200/ext_page.h) */
    row = info_row(row, "Base default", "180 to 2900 Hz at base start");
#endif
    wl_row_label(row, "Filter low");
    param_slider(row_cell(row, 1, 3, SMALL_6), SMALL_6 - 150, &tx_low_slider);
    row++;
    wl_row_label(row, "Filter high");
    param_slider(row_cell(row, 1, 3, SMALL_6), SMALL_6 - 150, &tx_high_slider);
    return row + 1;
}

#ifdef BOARD_X6200
/* The CW peak, a filter on the received CW at the key tone: on or off, its Q. Only gdyuldin's base firmware has it on
 * the X6200, and has it on by itself (EXT_PAGE_CW_PEAK_TENTHS, hw/x6200/ext_page.h) */
static float_slider_t cw_peak_q_fs = {0.1f, [](float v) { cfg_sm.p_cw_peak_q.set(lroundf(v * BOARD_CW_PEAK_Q_DIV)); }};

static uint8_t make_cw_peak(uint8_t row) {
    row = info_row(row, "Base default", "on, Q 2.0 at base start");
    wl_row_label(row, "CW peak on, Q");
    param_switch(row, 1, 2, SMALL_2, cfg_sm.p_cw_peak_on);
    float_slider(row_cell(row, 3, 4, SMALL_4), cfg_sm.p_cw_peak_q.get() / (float)BOARD_CW_PEAK_Q_DIV, 1.0f, 10.0f,
                 SMALL_3 - 40, &cw_peak_q_fs);
    return row + 1;
}
#endif

/* TX calibration, per band: the IQ offsets (in steps of 50), the band output gain; the codec gain */

#define TX_OFFSET_SCALE     50
#define OUTPUT_GAIN_STEP    0.2f

static float_slider_t dac_gain_fs   = {OUTPUT_GAIN_STEP, [](float v) { cfg_sm.p_band_dac_offset.set(v); }};
static float_slider_t codec_gain_fs = {OUTPUT_GAIN_STEP, [](float v) { cfg_sm.p_output_gain.set(v); }};
static float_slider_t cessb_fs      = {0.1f, [](float v) { cfg_sm.p_cessb_power_up.set(v); }};

static void iq_offset_cb(lv_event_t *e) {
    lv_obj_t *s = lv_event_get_target(e);
    int32_t   v = lv_slider_get_value(s);

    slider_text(s, "%d", v);
    ((ParamInt *)lv_event_get_user_data(e))->set(v * TX_OFFSET_SCALE);
}

/* Another band, other values: the sliders follow (their labels with the event) */
static void iq_offset_follow(Subject *subj, void *slider) {
    lv_slider_set_value((lv_obj_t *)slider, static_cast<SubjectInt *>(subj)->get() / TX_OFFSET_SCALE, LV_ANIM_OFF);
    lv_event_send((lv_obj_t *)slider, LV_EVENT_VALUE_CHANGED, NULL);
}

/* Rounded to the step: cut off, a step up to 2.6 dB came back as 12.999999, so 2.4 again, and the band gain
 * never got past +/-2.4 dB (issue #67) */
static void dac_gain_follow(Subject *subj, void *slider) {
    lv_slider_set_value((lv_obj_t *)slider, lroundf(cfg_sm.p_band_dac_offset.get() / OUTPUT_GAIN_STEP), LV_ANIM_OFF);
    lv_event_send((lv_obj_t *)slider, LV_EVENT_VALUE_CHANGED, NULL);
}

static uint8_t make_iq_offsets(uint8_t row) {
    ParamInt *p[2] = {&cfg_sm.p_band_tx_i_offset, &cfg_sm.p_band_tx_q_offset};

    wl_row_label(row, "IQ offsets");
    for (int i = 0; i < 2; i++) {
        int32_t   v = p[i]->get() / TX_OFFSET_SCALE;
        lv_obj_t *s = row_slider(row_cell(row, 1 + 3 * i, 3, SMALL_3), v, -10000 / TX_OFFSET_SCALE,
                                 10000 / TX_OFFSET_SCALE, SMALL_3 - 110, iq_offset_cb, p[i], "%d", v);

        observers.emplace_back(p[i]->subscribe(iq_offset_follow, s));
    }
    return row + 1;
}

static uint8_t make_band_gain(uint8_t row) {
    lv_obj_t *s;

    wl_row_label(row, "Band output gain");
    s = float_slider(row_cell(row, 1, 3, SMALL_6), cfg_sm.p_band_dac_offset.get(), -6.0f, 6.0f, SMALL_6 - 120,
                     &dac_gain_fs);
    observers.emplace_back(cfg_sm.p_band_dac_offset.subscribe(dac_gain_follow, s));
    return row + 1;
}

static uint8_t make_codec_gain(uint8_t row) {
    wl_row_label(row, "Codec gain");
    float_slider(row_cell(row, 1, 3, SMALL_6), cfg_sm.p_output_gain.get(), -25.0f, 25.0f, SMALL_6 - 120, &codec_gain_fs);
    return row + 1;
}

/* The level in dB, in 0.1 steps: 0 to 5 on the X6100, 0 to 6 on the X6200, which is what gdyuldin's base takes
 * (hw/x6200/ext_page.h) */
#ifdef BOARD_X6200
#define CESSB_LEVEL_MAX     6.0f
#else
#define CESSB_LEVEL_MAX     5.0f
#endif

static uint8_t make_cessb(uint8_t row) {
    wl_row_label(row, "CESSB on, level");
    param_switch(row, 1, 2, SMALL_2, cfg_sm.p_cessb_on);
    float_slider(row_cell(row, 3, 4, SMALL_4), cfg_sm.p_cessb_power_up.get(), 0.0f, CESSB_LEVEL_MAX, SMALL_3 - 40,
                 &cessb_fs);
    return row + 1;
}

/* Bluetooth CAT (btcat) */

#define BTCAT_CTL "/usr/sbin/btcat-ctl"

static lv_obj_t *bt_visible_sw = NULL;
static lv_obj_t *bt_visible_label;
static lv_timer_t *bt_visible_timer;
static uint32_t bt_visible_tick;     /* last tap: btcat-ctl gets 3 s to write the state */

static bool btcat_read(const char *key, bool def) {
    const char *files[] = { "/etc/default/btcat", BOARD_DATA "/btcat.conf" };
    bool val = def;
    size_t klen = strlen(key);

    for (auto f : files) {
        FILE *fp = fopen(f, "r");
        if (!fp) continue;
        char line[128];
        while (fgets(line, sizeof(line), fp)) {
            if (strncmp(line, key, klen) == 0 && line[klen] == '=') {
                const char *v = line + klen + 1;
                if (*v == '"') v++;
                val = strncmp(v, "yes", 3) == 0;
            }
        }
        fclose(fp);
    }
    return val;
}

static void btcat_run(const char *what, bool on) {
    std::string cmd = std::string(BTCAT_CTL " ") + what + (on ? " on" : " off") + " >/dev/null 2>&1";
    std::thread([cmd]() { system(cmd.c_str()); }).detach();
}

static void bt_power_update_cb(lv_event_t * e) {
    lv_obj_t *obj = lv_event_get_target(e);
    bool on = lv_obj_has_state(obj, LV_STATE_CHECKED);

    btcat_run("bt", on);
    if (bt_visible_sw) {
        if (on) lv_obj_clear_state(bt_visible_sw, LV_STATE_DISABLED);
        else    lv_obj_add_state(bt_visible_sw, LV_STATE_DISABLED);
    }
}

static void bt_visible_update_cb(lv_event_t * e) {
    lv_obj_t *obj = lv_event_get_target(e);
    btcat_run("discoverable", lv_obj_has_state(obj, LV_STATE_CHECKED));
    bt_visible_tick = lv_tick_get();
}

/* The pairing window (3 min) as it really is: btcat-ctl keeps its end, in s
 * of uptime, in /tmp/btcat-pairing while it is open */
static void bt_visible_timer_cb(lv_timer_t *t) {
    int left = bt_dev_visible_s();

    if (lv_tick_elaps(bt_visible_tick) < 3000) return;
    if (left > 0) {
        lv_label_set_text_fmt(bt_visible_label, "Pairing %i:%02i", left / 60, left % 60);
        lv_obj_add_state(bt_visible_sw, LV_STATE_CHECKED);
    } else {
        lv_label_set_text(bt_visible_label, "Pairing (3 min)");
        lv_obj_clear_state(bt_visible_sw, LV_STATE_CHECKED);
    }
}

static void bt_visible_delete_cb(lv_event_t * e) {
    bt_visible_sw = NULL;
    lv_timer_del(bt_visible_timer);
}

static lv_obj_t * bt_switch_cell(uint8_t row, uint8_t col, bool state, lv_event_cb_t cb) {
    return row_switch(row, col, 3, SMALL_3, state, cb, NULL);
}

static uint8_t make_bt_power(uint8_t row) {
    lv_obj_t *obj = lv_label_create(grid);

    lv_label_set_text(obj, "Bluetooth");
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, row, 1);
    bt_switch_cell(row, 1, btcat_read("BTCAT_BT", true), bt_power_update_cb);
    return row + 1;
}

static uint8_t make_bt_pairing(uint8_t row) {
    lv_obj_t *obj;
    bool      power = btcat_read("BTCAT_BT", true);

    obj = lv_label_create(grid);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, row, 1);
    bt_visible_label = obj;
    bt_visible_sw = bt_switch_cell(row, 1, false, bt_visible_update_cb);
    lv_obj_add_event_cb(bt_visible_sw, bt_visible_delete_cb, LV_EVENT_DELETE, NULL);
    bt_visible_tick = lv_tick_get() - 3000;
    bt_visible_timer = lv_timer_create(bt_visible_timer_cb, 1000, NULL);
    bt_visible_timer_cb(bt_visible_timer);
    if (!power) lv_obj_add_state(bt_visible_sw, LV_STATE_DISABLED);

    return row + 1;
}

/* The charger: the radio is told it is on with On only */
static void charger_cb(lv_event_t *e) {
    uint8_choice_cb(e);
    radio_set_charger(params.charger.x == RADIO_CHARGER_ON);
}

static uint8_t make_charger(uint8_t row) {
    wl_row_label(row, "Charger");
    row_choice(row, 1, 6, SMALL_6, " Off \n On \n Shadow", params.charger.x, charger_cb, &params.charger);
    return row + 1;
}


static uint8_t make_freq_accel(uint8_t row) {
    wl_row_label(row, "Freq acceleration");
    row_choice(row, 1, 6, SMALL_6, " None \n Lite \n Strong", params.freq_accel.x, uint8_choice_cb, &params.freq_accel);
    return row + 1;
}

/* Screen recordings: a new file after this long */
static uint8_t make_screen_rec_split(uint8_t row) {
    wl_row_label(row, "File length");
    row_choice(row, 1, 6, SMALL_6, " 1 hour \n 45 min \n 30 min \n 15 min \n 5 min ", params.screen_rec_split.x,
               uint8_choice_cb, &params.screen_rec_split);
    return row + 1;
}

/* The built-in themes and the files in /mnt/themes */
static uint8_t make_theme(uint8_t row) {
    char      (*names)[32] = theme_names;
    int         n = n_theme_names = theme_list(theme_names, 16);
    std::string options;
    uint16_t    sel = 0;

    for (int i = 0; i < n; i++) {
        options += std::string(i ? "\n" : "") + names[i];
        if (strcasecmp(names[i], params.theme_name.x) == 0) {
            sel = i;
        }
    }
    wl_row_label(row, "Theme");
    theme_dd = row_choice(row, 1, 6, SMALL_6, options.c_str(), sel, theme_update_cb, NULL);
    return row + 1;
}

/* The languages: English and each language file (i18n.h), by its own name, "(draft)" after one not done. A choice
 * builds the screen again, as the theme's does: the texts are taken as each window is built, and a language may
 * bring a font */
static i18n_lang_t langs[24];
static int         n_langs;

static void lang_update_cb(lv_event_t *e) {
    uint16_t i = lv_dropdown_get_selected(lv_event_get_target(e));

    if (i >= n_langs)   /* the same one again: its file read again (a translator's copy changed) */
        return;
    params_str_set(&params.language, langs[i].code);
    params_flush();
    if (!i18n_load(langs[i].code)) {
        msg_update_text_fmt("Language file not found: English");
    }
    lv_async_call(theme_apply, (void *)2);   /* not from inside the dropdown's own event */
}

static uint8_t make_language(uint8_t row) {
    std::string options;
    uint16_t    sel = 0;

    n_langs = i18n_list(langs, sizeof(langs) / sizeof(langs[0]));
    for (int i = 0; i < n_langs; i++) {
        char name[80];

        i18n_list_name(&langs[i], name, sizeof(name));   /* 中文 as "Chinese, simplified (zh_CN)" where it would be boxes */
        options += std::string(i ? "\n" : "") + name + (strcmp(langs[i].status, "draft") ? "" : " (draft)");
        if (!strcmp(langs[i].code, i18n_code())) {
            sel = i;
        }
    }
    wl_row_label(row, "Language");
    lang_dd = row_choice(row, 1, 6, SMALL_6, options.c_str(), sel, lang_update_cb, NULL);
    return row + 1;
}

static uint8_t make_font(uint8_t row) {
    wl_row_label(row, "Font");
    font_dd = row_choice(row, 1, 6, SMALL_6, " Sony Sketch \n Roboto \n DejaVu", params.font.x, font_update_cb, &params.font);
    return row + 1;
}

/* Wireless (WiFi, Ethernet) and Bluetooth. The MFK walks the rows; a press
 * on a network or device opens its action menu. */

#define WL_ROW_H    40
#define WIFI_ROWS   8
#define BT_ROWS     8

typedef struct {
    lv_obj_t *obj;
    lv_obj_t *name;
    lv_obj_t *pill_1;
    lv_obj_t *pill_2;
    lv_obj_t *note;
    lv_obj_t *bars[4];
    lv_obj_t *lock;
} wl_row_t;

typedef struct {
    std::string           label;
    std::string           note;
    std::function<void()> fn;
} wl_item_t;

static int                    wl_gen;       /* results for a deleted page are dropped */
static lv_timer_t            *wl_timer;
static bool                   wl_kbd;       /* password keyboard open */
static wifi_ap_info_t         wl_kbd_ap;

static lv_obj_t              *wl_menu;      /* action menu */
static lv_obj_t              *wl_menu_back; /* row focused again when it closes */
static std::vector<wl_item_t> wl_items;
static std::vector<lv_obj_t *> wl_item_rows;
static int                    wl_sel;
static const char            *wl_tab = "Wireless";  /* its button closes the menu */

static struct {
    lv_obj_t      *status_pill;
    lv_obj_t      *status_ssid;
    lv_obj_t      *hotspot;
    lv_obj_t      *hotspot_note;
    lv_obj_t      *networks;
    lv_obj_t      *password;
    lv_obj_t      *ip;
    lv_obj_t      *scan_btn;
    lv_obj_t      *scan_note;
    wl_row_t       rows[WIFI_ROWS];
    wifi_ap_info_t aps[WIFI_ROWS];
    bool           scanning;
    time_t         last_scan;
} wf;

static lv_timer_t *bt_timer;     /* Bluetooth page */
static int         bt_ticks;

static struct {
    lv_obj_t             *pill;     /* adapter */
    lv_obj_t             *state;
    lv_obj_t             *addr;
    lv_obj_t             *cat;
    lv_obj_t             *scan_btn;
    lv_obj_t             *scan_note;
    lv_obj_t             *rx;
    lv_obj_t             *vol;
    lv_obj_t             *mute;
    lv_obj_t             *dongle_note;  /* USB dongle: in use or not (bt-dongle) */
    lv_obj_t             *mic_pill;     /* a hands-free headset's mic, for the air (btaudio-ctl) */
    lv_obj_t             *mic;
    lv_obj_t             *mic_gain;
    lv_obj_t             *kept_pill;    /* the mic gain kept for each headset (bt_micgain.h): the others' gains */
    lv_obj_t             *kept;
    lv_obj_t             *btn_pill;     /* BUTTON PTT: the headset button's last press (bt_dev_button_last) */
    lv_obj_t             *btn_last;
    wl_row_t              rows[BT_ROWS];
    std::vector<bt_dev_t> devs;
    std::vector<bt_dev_t> found;    /* not paired, seen since the last Scan */
    std::string           note;     /* after a scan that found nothing */
    bool                  was_scanning;
    int                   vol_pending = -1;
    bool                  vol_busy;
} bt;

static lv_obj_t * wl_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, lv_coord_t x) {
    lv_obj_t *obj = lv_label_create(parent);

    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_align(obj, LV_ALIGN_LEFT_MID, x, 0);
    lv_label_set_text(obj, "");
    return obj;
}

static lv_obj_t * wl_pill_create(lv_obj_t *parent, lv_coord_t x) {
    lv_obj_t *obj = wl_label(parent, SF(18), theme_hex(TC_text), x);

    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 10, 0);
    lv_obj_set_style_pad_hor(obj, 8, 0);
    lv_obj_set_style_pad_ver(obj, 2, 0);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    return obj;
}

static void wl_pill(lv_obj_t *obj, const char *text, uint32_t bg, uint32_t fg) {
    if (!text) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(obj, text);
    lv_obj_set_style_bg_color(obj, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(fg), 0);
}

#define PILL_OK     "connected", theme_hex(TC_ok_bg), theme_hex(TC_ok)
#define PILL_HP     "headphones", theme_hex(TC_pill_hp), theme_hex(TC_accent)
#define PILL_MIC    "TX mic", theme_hex(TC_pill_hp), theme_hex(TC_accent)    /* a hands-free headset's */
#define PILL_CAT    "CAT", theme_hex(TC_pill_cat), theme_hex(TC_pill_cat_text)
#define PILL_PHONE  "phone", theme_hex(TC_pill_cat), theme_hex(TC_pill_cat_text)
#define PILL_KBD    "keyboard", theme_hex(TC_pill_kbd), theme_hex(TC_pill_kbd_text)
#define PILL_NEW    "new", theme_hex(TC_chip), theme_hex(TC_text_value)

/* Sections: a spaced title with a line to the right edge, then the rows on
 * their own grid. `grid` is the section being filled, the rows go from row 1. */

#define CARD_HEAD_H     30
#define ROW_LABEL       SETTINGS_ROW_LABEL     /* a row's label, with a dotted leader to its control */

static lv_coord_t *card_cols;

static uint8_t card_begin(const char *title, lv_coord_t *cols = col_dsc) {
    lv_obj_t *obj;

    grid = lv_obj_create(page);
    lv_obj_remove_style_all(grid);
    lv_obj_set_layout(grid, LV_LAYOUT_GRID);
    lv_obj_set_size(grid, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_clear_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_text_color(grid, TC(text), 0);
    lv_obj_set_style_pad_hor(grid, 4, 0);
    lv_obj_set_style_pad_column(grid, SMALL_PAD, 0);
    lv_obj_set_style_pad_row(grid, 5, 0);

    card_cols = cols;
    if (card_n == (int)row_pool.size()) row_pool.emplace_back();
    row_dsc = row_pool[card_n++].data();
    std::fill_n(row_dsc, 64, ROW_H - 1);
    row_dsc[0] = CARD_HEAD_H;

    int ncols = 0;
    while (cols[ncols] != LV_GRID_TEMPLATE_LAST) ncols++;

    obj = lv_obj_create(grid);
    lv_obj_remove_style_all(obj);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, 10, 0);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_STRETCH, 0, ncols, LV_GRID_ALIGN_STRETCH, 0, 1);

    lv_obj_t *lbl = lv_label_create(obj);
    lv_obj_set_style_text_font(lbl, SF(18), 0);
    lv_obj_set_style_text_color(lbl, TC(text_head), 0);
    lv_obj_set_style_text_letter_space(lbl, 3, 0);
    lv_label_set_text(lbl, title);

    lv_obj_t *line = lv_obj_create(obj);
    lv_obj_remove_style_all(line);
    lv_obj_set_height(line, 1);
    lv_obj_set_flex_grow(line, 1);
    lv_obj_set_style_bg_color(line, TC(card), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    return 1;
}

/* Dots every 7 px from each row label to the first thing on its right */
static void leader_draw_cb(lv_event_t *e) {
    lv_obj_t          *g   = lv_event_get_target(e);
    uint32_t           n   = lv_obj_get_child_cnt(g);
    lv_draw_rect_dsc_t dot;

    lv_draw_rect_dsc_init(&dot);
    dot.bg_color = TC(text_faint);

    for (uint32_t i = 1; i < n; i++) {
        lv_obj_t *lbl = lv_obj_get_child(g, i);

        if (!lv_obj_has_flag(lbl, ROW_LABEL)) continue;

        int        r  = lv_obj_get_style_grid_cell_row_pos(lbl, 0);
        lv_coord_t x2 = LV_COORD_MAX;

        for (uint32_t j = 1; j < n; j++) {
            lv_obj_t *c = lv_obj_get_child(g, j);

            if (lv_obj_get_style_grid_cell_row_pos(c, 0) == r && lv_obj_get_style_grid_cell_column_pos(c, 0) >= 1 &&
                !lv_obj_has_flag(c, LV_OBJ_FLAG_HIDDEN)) {
                x2 = LV_MIN(x2, c->coords.x1);
            }
        }
        if (x2 == LV_COORD_MAX) continue;

        lv_coord_t y = lbl->coords.y2 - 7;

        for (lv_coord_t x = lbl->coords.x2 + 10; x + 10 < x2; x += 7) {
            lv_area_t a;

            lv_area_set(&a, x, y, x + 1, y + 1);
            lv_draw_rect(lv_event_get_draw_ctx(e), &dot, &a);
        }
    }
}

/* Four corner brackets around the focused control, the choices with a triangle each side */
static void bracket_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);

    if (lv_event_get_code(e) == LV_EVENT_REFR_EXT_DRAW_SIZE) {
        lv_event_set_ext_draw_size(e, 6);
        return;
    }
    if (lv_event_get_code(e) != LV_EVENT_DRAW_POST_END || !lv_obj_has_state(obj, LV_STATE_FOCUSED)) {
        return;
    }
    lv_draw_ctx_t     *ctx = lv_event_get_draw_ctx(e);
    lv_area_t          o   = obj->coords;
    bool               choice = lv_obj_check_type(obj, &lv_dropdown_class);
    lv_draw_rect_dsc_t dsc;

    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = TC(accent);
    lv_area_increase(&o, 4, 2);

    if (choice) {   /* tight around the value, right-aligned */
        char       buf[64];
        lv_point_t size;

        lv_dropdown_get_selected_str(obj, buf, sizeof(buf));
        lv_txt_get_size(&size, buf, lv_obj_get_style_text_font(obj, 0), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        o.x1 = LV_MAX(o.x1, o.x2 - size.x - 2 * 26);
    } else if (lv_obj_check_type(obj, &lv_btn_class) && !lv_obj_has_flag(obj, LV_OBJ_FLAG_CHECKABLE) &&
               lv_obj_get_child_cnt(obj)) {
        o.x1 = LV_MAX(o.x1, lv_obj_get_child(obj, 0)->coords.x1 - 12);
    }

    const int L = 9;
    const int bars[8][4] = {
        {o.x1, o.y1, o.x1 + L, o.y1 + 1}, {o.x1, o.y1, o.x1 + 1, o.y1 + L},
        {o.x2 - L, o.y1, o.x2, o.y1 + 1}, {o.x2 - 1, o.y1, o.x2, o.y1 + L},
        {o.x1, o.y2 - 1, o.x1 + L, o.y2}, {o.x1, o.y2 - L, o.x1 + 1, o.y2},
        {o.x2 - L, o.y2 - 1, o.x2, o.y2}, {o.x2 - 1, o.y2 - L, o.x2, o.y2},
    };
    for (auto &b : bars) {
        lv_area_t a;

        lv_area_set(&a, b[0], b[1], b[2], b[3]);
        lv_draw_rect(ctx, &dsc, &a);
    }
    if (choice) {
        int y = (o.y1 + o.y2) / 2;

        for (int side : {-1, 1}) {
            int        x = side < 0 ? o.x1 + 7 : o.x2 - 7;
            lv_point_t t[3];

            t[0].x = x;                 t[0].y = y;
            t[1].x = x - side * 7;      t[1].y = y - 6;
            t[2].x = x - side * 7;      t[2].y = y + 6;
            lv_draw_polygon(ctx, &dsc, t, 3);
        }
    }
}

/* Controls flat on the row: no frames, values as bright text, brackets for the focus.
 * Sliders and switches keep their look, toggles a thin frame (off would vanish). */
static void flat_ctl(lv_obj_t *obj) {
    bool text = lv_obj_check_type(obj, &lv_dropdown_class) || lv_obj_check_type(obj, &lv_spinbox_class) ||
                lv_obj_check_type(obj, &lv_btn_class);

    if (!text && !lv_obj_check_type(obj, &lv_slider_class) && !lv_obj_check_type(obj, &lv_switch_class)) {
        if (lv_obj_check_type(obj, &lv_obj_class) && !lv_obj_get_group(obj)) {    /* a cell: look inside */
            lv_obj_set_style_border_width(obj, 0, 0);
            for (uint32_t i = 0; i < lv_obj_get_child_cnt(obj); i++) flat_ctl(lv_obj_get_child(obj, i));
        }
        return;
    }
    lv_obj_add_event_cb(obj, bracket_cb, LV_EVENT_ALL, NULL);
    lv_obj_refresh_ext_draw_size(obj);
    if (!text) {    /* their cell no longer frames them: a track of their own */
        lv_obj_set_style_bg_color(obj, TC(track), 0);
        lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
        return;
    }

    bool toggle = lv_obj_has_flag(obj, LV_OBJ_FLAG_CHECKABLE);

    lv_obj_set_style_border_width(obj, toggle ? 1 : 0, 0);
    lv_obj_set_style_border_color(obj, TC(card), 0);
    lv_obj_set_style_border_width(obj, toggle ? 1 : 0, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(obj, TC(accent), LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    lv_obj_set_style_text_color(obj, TC(accent), LV_STATE_FOCUSED);

    if (lv_obj_check_type(obj, &lv_dropdown_class)) {   /* the value at the right, room for the triangle */
        lv_dropdown_set_symbol(obj, LV_SYMBOL_DUMMY);
        lv_obj_set_style_base_dir(obj, LV_BASE_DIR_RTL, 0);
        lv_obj_set_style_pad_right(obj, 26, 0);
    } else if (lv_obj_check_type(obj, &lv_spinbox_class)) {
        lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_color(obj, TC(accent), (lv_style_selector_t)LV_PART_CURSOR | LV_STATE_FOCUSED);   /* no fill behind it now */
        lv_obj_set_style_text_color(obj, TC(focus_text), (lv_style_selector_t)LV_PART_CURSOR | LV_STATE_EDITED);
    } else if (!toggle && lv_obj_get_child_cnt(obj)) {
        lv_obj_align(lv_obj_get_child(obj, 0), LV_ALIGN_RIGHT_MID, -6, 0);
    }
}

/* Rows go up to `row` (exclusive): put a lone control at the right edge, a dotted
 * leader from each row label to its control, the controls flat on the row. */
static void card_end(uint8_t row) {
    uint8_t  ctl[64] = {};
    int      ncols = 0;
    uint32_t n = lv_obj_get_child_cnt(grid);

    while (card_cols[ncols] != LV_GRID_TEMPLATE_LAST) ncols++;
    row_dsc[row] = LV_GRID_TEMPLATE_LAST;
    lv_obj_set_grid_dsc_array(grid, card_cols, row_dsc);

    for (uint32_t i = 1; i < n; i++) {
        lv_obj_t *c = lv_obj_get_child(grid, i);

        if (lv_obj_get_style_grid_cell_column_pos(c, 0) >= 1) {
            ctl[lv_obj_get_style_grid_cell_row_pos(c, 0)]++;
        }
    }
    for (uint32_t i = 1; i < n; i++) {
        lv_obj_t *c    = lv_obj_get_child(grid, i);
        int       pos  = lv_obj_get_style_grid_cell_column_pos(c, 0);
        int       span = lv_obj_get_style_grid_cell_column_span(c, 0);
        int       r    = lv_obj_get_style_grid_cell_row_pos(c, 0);
        lv_style_value_t v;

        if (pos == 0 && span == 1 && lv_obj_check_type(c, &lv_label_class) &&
            lv_obj_get_local_style_prop(c, LV_STYLE_TEXT_COLOR, &v, 0) != LV_RES_OK) {
            lv_obj_add_flag(c, ROW_LABEL);
            lv_obj_set_style_text_color(c, TC(text_value), 0);
        } else if (pos >= 1 && ctl[r] == 1 && pos + span < ncols) {
            lv_coord_t w = lv_obj_get_style_width(c, 0);

            if (LV_COORD_IS_PX(w) && w > span * (SMALL_1 + SMALL_PAD) - SMALL_PAD) {
                span = ncols - 1;   /* wider than its cells */
            }
            lv_obj_set_grid_cell(c, (lv_grid_align_t)lv_obj_get_style_grid_cell_x_align(c, 0), ncols - span, span,
                                 (lv_grid_align_t)lv_obj_get_style_grid_cell_y_align(c, 0), r, 1);
        }
        flat_ctl(c);
    }
    lv_obj_add_event_cb(grid, leader_draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);
}

static lv_obj_t *wl_row_label(uint8_t row, const char *text) {
    lv_obj_t *obj = lv_label_create(grid);

    lv_label_set_text(obj, text);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, row, 1);
    return obj;
}

static lv_obj_t * wl_button(uint8_t row, const char *text, lv_event_cb_t cb, void *user = NULL) {
    lv_obj_t *obj = lv_btn_create(grid);

    lv_obj_remove_style_all(obj);
    dialog_item(&dialog, obj);
    lv_obj_set_style_radius(obj, 8, 0);
    lv_obj_set_style_border_width(obj, 2, 0);
    lv_obj_set_style_border_color(obj, TC(control_border), 0);
    lv_obj_set_size(obj, SMALL_3, ROW_H - 4);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 3, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_add_event_cb(obj, cb, LV_EVENT_CLICKED, user);

    lv_obj_t *label = lv_label_create(obj);
    lv_obj_set_style_text_font(label, SF(22), 0);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return obj;
}

/* The notes' font: two lines of it fill a row */
static const lv_font_t * wl_note_font() {
    return theme_shape.vision ? &sony_18 : &sony_20;   /* one size up: two would overflow */
}

/* Note to the right of a 3-column control: two lines in its own columns, a longer one ran off the card */
static lv_obj_t * wl_note(uint8_t row) {
    lv_obj_t *obj = wl_label(grid, wl_note_font(), theme_hex(TC_text_dim), 0);

    lv_obj_set_width(obj, SMALL_3);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 4, 3, LV_GRID_ALIGN_CENTER, row, 1);
    return obj;
}

/* A note of a list that may run long (the clients allowed, the paired browsers): its two lines, dots at the end of
 * the second. It was made 330 px wide in its 181 px cell, and ran off the screen instead (#311) */
static lv_obj_t * wl_note_list(uint8_t row) {
    lv_obj_t *obj = wl_note(row);

    lv_obj_set_height(obj, 2 * lv_font_get_line_height(wl_note_font()));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    return obj;
}

/* A list (all the columns) of hidden rows; the refresh fills and shows them */
static lv_obj_t * wl_list(uint8_t row) {
    lv_obj_t *obj = lv_obj_create(grid);

    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(obj, 2, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_STRETCH, 0, 7, LV_GRID_ALIGN_START, row, 1);
    row_dsc[row] = LV_GRID_CONTENT;
    return obj;
}

static void wl_row_create(wl_row_t *r, lv_obj_t *list, lv_event_cb_t cb, int i) {
    lv_obj_t *obj = lv_obj_create(list);

    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, lv_pct(100), WL_ROW_H);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);   /* a MFK press is a click */
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLL_ON_FOCUS | LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_radius(obj, 4, 0);
    lv_obj_set_style_bg_color(obj, TC(sel_bg), LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(obj, TC(sel_border), LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(obj, 2, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(obj, cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    lv_obj_add_event_cb(obj, key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(keyboard_group, obj);

    r->obj = obj;
    r->name = wl_label(obj, SF(22), theme_hex(TC_text), 0);      /* lined up with the row labels */
    lv_obj_set_size(r->name, 270, lv_font_get_line_height(SF(22)));   /* one line, then dots */
    lv_label_set_long_mode(r->name, LV_LABEL_LONG_DOT);
}

/* Hidden rows can't have the focus: move it before hiding the focused one */
static void wl_row_show(wl_row_t *r, bool show, lv_obj_t *fallback) {
    if (!show && lv_group_get_focused(keyboard_group) == r->obj) {
        lv_group_focus_obj(fallback);
    }
    if (show) {
        lv_obj_clear_flag(r->obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(r->obj, LV_OBJ_FLAG_HIDDEN);
    }
}

/* Action menu */

/* Spoken: the action chosen, its note and place; first: the menu's title before it */
static void wl_menu_say(const char *first) {
    if (wl_sel < 0 || wl_sel >= (int)wl_items.size()) {
        return;
    }
    const wl_item_t &it = wl_items[wl_sel];
    char             text[200];

    snprintf(text, sizeof(text), "%s%s%s%s%s, %i of %i", first ? first : "", first ? ", menu, " : "",
             it.label.c_str(), it.note.empty() ? "" : ", ", it.note.c_str(), wl_sel + 1, (int)wl_items.size());
    if (first) {
        voice_say_clean(text, false);
    } else {
        voice_say_clean(text, true);
    }
}

static void wl_menu_show_sel() {
    for (size_t i = 0; i < wl_item_rows.size(); i++) {
        bool on = (int)i == wl_sel;

        lv_obj_set_style_bg_opa(wl_item_rows[i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(wl_item_rows[i], on ? 2 : 0, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(wl_item_rows[i], 0), on ? TC(sel_text) : TC(text), 0);
    }
}

static void wl_menu_close() {
    if (!wl_menu) {
        return;
    }
    lv_obj_del(wl_menu);
    wl_menu = NULL;
    wl_item_rows.clear();
    if (wl_menu_back) {
        lv_group_focus_obj(wl_menu_back);
    }
    lv_group_set_editing(keyboard_group, false);
}

/* Run after the event: closing deletes the menu that got it */
static void wl_menu_pick_async(void *arg) {
    if (!wl_menu) {
        return;
    }
    int sel = (int)(intptr_t)arg;
    auto fn = sel >= 0 ? wl_items[sel].fn : nullptr;

    wl_menu_close();
    if (fn) {
        fn();
    }
}

static void wl_menu_key_cb(lv_event_t *e) {
    switch (*((uint32_t *)lv_event_get_param(e))) {
        case LV_KEY_LEFT:
        case LV_KEY_UP:
            if (wl_sel > 0) wl_sel--;
            wl_menu_show_sel();
            wl_menu_say(NULL);
            break;

        case LV_KEY_RIGHT:
        case LV_KEY_DOWN:
            if (wl_sel < (int)wl_items.size() - 1) wl_sel++;
            wl_menu_show_sel();
            wl_menu_say(NULL);
            break;

        case LV_KEY_ENTER:
            lv_async_call(wl_menu_pick_async, (void *)(intptr_t)wl_sel);
            break;

        case LV_KEY_ESC:
            lv_async_call(wl_menu_pick_async, (void *)(intptr_t)-1);
            break;

        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:
            radio_change_vol(-1);
            break;

        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT:
            radio_change_vol(1);
            break;
    }
}

static void wl_menu_click_cb(lv_event_t *e) {
    lv_obj_t   *target = lv_event_get_target(e);
    lv_indev_t *indev = lv_indev_get_act();

    /* On the menu itself only the MFK press counts, not a touch */
    if (target == wl_menu && !(indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_ENCODER)) {
        return;
    }

    for (size_t i = 0; i < wl_item_rows.size(); i++) {
        if (wl_item_rows[i] == target) {
            wl_sel = i;
        }
    }
    lv_async_call(wl_menu_pick_async, (void *)(intptr_t)wl_sel);
}

static void wl_menu_open(const std::string &title, std::vector<wl_item_t> items) {
    const lv_coord_t item_h = 40, hint_h = 30;
    const int        lines  = 1 + std::count(title.begin(), title.end(), '\n');
    const lv_coord_t head_h = lines == 1 ? 36 : 28 + 20 * lines;
    lv_coord_t       w      = theme_shape.vision ? 480 : 420;
    lv_point_t       size;

    if (lines > 1) {                    /* as wide as its longest line: a wrapped one would be in the first item */
        lv_txt_get_size(&size, title.c_str(), SF(18), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        w = LV_CLAMP(w, size.x + 34, 620);
    }
    wl_menu_close();
    wl_items = std::move(items);
    wl_menu_back = lv_group_get_focused(keyboard_group);

    wl_menu = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(wl_menu);
    lv_obj_set_size(wl_menu, w, head_h + wl_items.size() * item_h + hint_h + 8);
    lv_obj_center(wl_menu);
    lv_obj_add_style(wl_menu, &popup_style, 0);
    lv_obj_clear_flag(wl_menu, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *obj = wl_label(wl_menu, SF(18), theme_hex(TC_text_head), 16);
    lv_obj_set_width(obj, w - 32);
    if (lines == 1) lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    lv_label_set_text(obj, title.c_str());
    lv_obj_align(obj, LV_ALIGN_TOP_LEFT, 16, 8);

    for (size_t i = 0; i < wl_items.size(); i++) {
        lv_obj_t *row = lv_obj_create(wl_menu);

        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, w - 4, item_h);
        lv_obj_set_pos(row, 0, head_h + i * item_h);
        lv_obj_set_style_bg_color(row, TC(sel_bg), 0);
        lv_obj_set_style_border_color(row, TC(sel_border), 0);
        lv_obj_set_style_border_side(row, (lv_border_side_t)(LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_BOTTOM), 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, wl_menu_click_cb, LV_EVENT_CLICKED, NULL);

        obj = wl_label(row, SF(22), theme_hex(TC_text), 16);
        lv_label_set_text(obj, wl_items[i].label.c_str());

        obj = wl_label(row, SF(18), theme_hex(TC_text_dim), 0);
        lv_label_set_text(obj, wl_items[i].note.c_str());
        lv_obj_align(obj, LV_ALIGN_RIGHT_MID, -16, 0);

        wl_item_rows.push_back(row);
    }

    obj = wl_label(wl_menu, SF(16), theme_hex(TC_text_dim), 16);
    lv_label_set_text_fmt(obj, "MFK: choose - press: confirm - %s: close", wl_tab);
    lv_obj_align(obj, LV_ALIGN_BOTTOM_LEFT, 16, -8);

    wl_sel = 0;
    wl_menu_show_sel();

    lv_group_add_obj(keyboard_group, wl_menu);
    lv_obj_add_event_cb(wl_menu, wl_menu_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(wl_menu, wl_menu_click_cb, LV_EVENT_CLICKED, NULL);
    voice_focus_quiet(wl_menu);     /* wl_menu_say() speaks the choice */
    lv_group_focus_obj(wl_menu);
    lv_group_set_editing(keyboard_group, true);
    wl_menu_say(title.c_str());
}

/* WiFi */

static int wifi_compare_aps(const void *a, const void *b) {
    const wifi_ap_info_t *ap_a = (const wifi_ap_info_t *)a;
    const wifi_ap_info_t *ap_b = (const wifi_ap_info_t *)b;
    int score_a = ap_a->is_connected * 2 + ap_a->known;
    int score_b = ap_b->is_connected * 2 + ap_b->known;

    if (score_a != score_b) {
        return score_b - score_a;
    }
    return ap_b->strength - ap_a->strength;
}

static void wifi_update() {
    static const char *status_names[] = { "off", "starting", "disconnected", "connecting", "connected" };
    wifi_status_t status = wifi_get_status();
    const wifi_hotspot_t *ap_mode = wifi_hotspot();
    bool          hosting = ap_mode->state != HOTSPOT_OFF;
    bool          on = !hosting && status != WIFI_OFF && status != WIFI_STARTING;
    const char   *ssid = "";
    int           n = 0;

    const char *unavailable = hosting ? NULL : wifi_hotspot_unavailable();
    if (hosting) lv_obj_add_state(wf.hotspot, LV_STATE_CHECKED);
    else lv_obj_clear_state(wf.hotspot, LV_STATE_CHECKED);
    if (unavailable || ap_mode->state == HOTSPOT_STOPPING)
        lv_obj_add_state(wf.hotspot, LV_STATE_DISABLED);
    else
        lv_obj_clear_state(wf.hotspot, LV_STATE_DISABLED);
    lv_label_set_text(wf.hotspot_note, unavailable ? unavailable :
                      status == WIFI_CONNECTED && !hosting ? "Leaves current WiFi" : "Local WiFi only");

    if (hosting) {
        if (ap_mode->state == HOTSPOT_ON) {
            wl_pill(wf.status_pill, "hotspot", theme_hex(TC_ok_bg), theme_hex(TC_ok));
            ssid = ap_mode->ssid;
        } else {
            wl_pill(wf.status_pill, ap_mode->state == HOTSPOT_STARTING ? "starting hotspot" : "stopping hotspot",
                    theme_hex(TC_chip), theme_hex(TC_text_value));
        }
        if (lv_group_get_focused(keyboard_group) == wf.scan_btn) lv_group_focus_obj(wf.hotspot);
        lv_obj_add_flag(wf.scan_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(wf.scan_note, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(wf.password, LV_OBJ_FLAG_HIDDEN);
    } else {
        if (status == WIFI_CONNECTED)
            wl_pill(wf.status_pill, PILL_OK);
        else
            wl_pill(wf.status_pill, status_names[status], theme_hex(TC_chip), theme_hex(TC_text_value));
        lv_obj_clear_flag(wf.scan_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(wf.scan_note, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(wf.password, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(wf.networks, hosting ? "Password" : "Networks");
    lv_label_set_text(wf.password, ap_mode->state == HOTSPOT_ON ? ap_mode->password : "");

    if (on) {
        wifi_ap_arr_t aps = wifi_get_available_access_points();

        if (aps.count) {
            qsort(aps.ap_arr, aps.count, sizeof(wifi_ap_info_t), wifi_compare_aps);
        }
        for (; n < aps.count && n < WIFI_ROWS; n++) {
            wf.aps[n] = aps.ap_arr[n];
        }
        wifi_aps_info_delete(aps);
    }

    for (int i = 0; i < WIFI_ROWS; i++) {
        wl_row_t       *r = &wf.rows[i];
        wifi_ap_info_t *ap = &wf.aps[i];

        wl_row_show(r, i < n, hosting ? wf.hotspot : wf.scan_btn);
        if (i >= n) {
            continue;
        }
        lv_label_set_text(r->name, ap->ssid);
        for (int b = 0; b < 4; b++) {
            bool lit = b < (ap->strength + 24) / 25;

            lv_obj_set_style_bg_color(r->bars[b], lit ? TC(ok) : TC(off), 0);
        }
        if (ap->password_validator || ap->unsupported) {     /* WEP, enterprise, OWE: not open either */
            lv_obj_clear_flag(r->lock, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(r->lock, LV_OBJ_FLAG_HIDDEN);
        }
        if (ap->is_connected) {
            wl_pill(r->pill_1, PILL_OK);
            ssid = ap->ssid;
        } else {
            wl_pill(r->pill_1, NULL, 0, 0);
        }
        lv_label_set_text(r->note, ap->known ? "saved" : "");

        char said[240];

        char addr[96] = "";

        if (ap->is_connected) {
            char ipt[80];

            voice_ip_text(ipt, sizeof(ipt));
            if (ipt[0]) snprintf(addr, sizeof(addr), ", address %s", ipt);
        }
        snprintf(said, sizeof(said), "%s%s%s%s, %s, signal %u percent, %i of %i", ap->ssid,
                 ap->is_connected ? ", connected" : "", addr, ap->known ? ", saved" : "",
                 ap->unsupported ? ap->unsupported : ap->password_validator ? "secured" : "open",
                 (unsigned)ap->strength, i + 1, n);
        voice_focus_set_text(r->obj, said);
    }
    lv_label_set_text(wf.status_ssid, wifi_eth_active() ? "Ethernet in use" : ssid);

    char  ip[16] = "", gw[16] = "";
    char *ip_p = ip, *gw_p = gw;

    if ((!hosting || ap_mode->state == HOTSPOT_ON) && status == WIFI_CONNECTED && wifi_get_ipaddr(&ip_p, &gw_p)) {
        lv_label_set_text_fmt(wf.ip, "%s  /  %s", ip, gw[0] ? gw : "-");
    } else {
        lv_label_set_text(wf.ip, "-");
    }

    bool scanning = on && wifi_scanning();

    if (wf.scanning && !scanning) {
        wf.last_scan = time(NULL);
    }
    wf.scanning = scanning;
    if (scanning) {
        lv_label_set_text(wf.scan_note, "scanning...");
    } else if (on && wf.last_scan) {
        lv_label_set_text_fmt(wf.scan_note, "last scan %i s ago", (int)(time(NULL) - wf.last_scan));
    } else {
        lv_label_set_text(wf.scan_note, "");
    }
}

static void hotspot_cb(lv_event_t *e) {
    if (const char *why = wifi_hotspot_set(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED)))
        msg_update_text_fmt("%s", why);
    wifi_update();
}

static void wifi_power_cb(lv_event_t *e) {
    if (lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED)) {
        wifi_power_on();
        msg_update_text_fmt("Turning on");
    } else {
        wifi_power_off();
    }
    wifi_update();
}

static void wifi_scan() {
    wifi_status_t status = wifi_get_status();

    if (status == WIFI_OFF || status == WIFI_STARTING || wifi_scanning()) {
        return;
    }
    wifi_start_scan();
}

static void wifi_scan_cb(lv_event_t *e) {
    wifi_scan();
}

static bool wl_kbd_close() {
    wl_kbd = false;
    textarea_window_close();
    make_wireless_page();
    return true;
}

static bool wl_kbd_ok() {
    const char *password = textarea_window_get();

    if (wl_kbd_ap.password_validator && !wl_kbd_ap.password_validator(password)) {
        msg_update_text_fmt("A WPA password has 8 to 63 characters");
        return false;
    }
    if (wl_kbd_ap.known) {
        wifi_update_connection(wl_kbd_ap.uuid, password);
    } else {
        wifi_add_connection(&wl_kbd_ap, password);
    }
    return wl_kbd_close();
}

/* The keyboard gets all the keys: the page is built again when it closes */
static void wl_kbd_open(const wifi_ap_info_t &ap) {
    wl_kbd_ap = ap;
    wl_kbd = true;
    lv_group_remove_all_objs(keyboard_group);

    char hint[160];

    snprintf(hint, sizeof(hint), "Password for %s. Small knob: the keys, press: type, done: finish", ap.ssid);
    voice_focus_hint(hint);
    textarea_window_open(wl_kbd_ok, wl_kbd_close);
    lv_textarea_set_placeholder_text(textarea_window_text(), " Password");
}

static void wifi_ip_open(const char *uuid);

static void wifi_row_cb(lv_event_t *e) {
    wifi_ap_info_t         ap = wf.aps[(intptr_t)lv_event_get_user_data(e)];
    std::vector<wl_item_t> items;

    if (ap.is_connected) {
        items.push_back({"Disconnect", "", [] { wifi_disconnect(); }});
    } else {
        items.push_back({"Connect", "", [ap] {
            if (wifi_ap_refusal(&ap)) {
                msg_update_text_fmt("%s", wifi_ap_refusal(&ap));   /* WEP, enterprise, WPA3 only, hidden */
            } else if (ap.known) {
                wifi_connect(ap.uuid);
            } else if (!ap.password_validator) {
                wifi_add_connection(&ap, NULL);
            } else {
                wl_kbd_open(ap);
            }
        }});
    }
    if (ap.known && ap.password_validator) {
        items.push_back({"Change password", "", [ap] { wl_kbd_open(ap); }});
    }
    if (ap.known) {
        items.push_back({"IP settings", "", [ap] { wifi_ip_open(ap.uuid); }});
        items.push_back({"Delete", "", [ap] {
            wifi_delete_connection(ap.uuid);
            msg_update_text_fmt("Connection deleted");
        }});
    }
    wl_menu_open(ap.ssid, items);
}

static uint8_t make_wifi(uint8_t row) {
    lv_obj_t *obj;

    wl_row_label(row, "WiFi/BT power");
    bt_switch_cell(row, 1, params.wifi_enabled.x, wifi_power_cb);
    row++;

    wl_row_label(row, "Hotspot");
    wf.hotspot = bt_switch_cell(row, 1, false, hotspot_cb);
    wf.hotspot_note = wl_note(row);
    row++;

    wl_row_label(row, "Status");
    obj = lv_obj_create(grid);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, 12, 0);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    wf.status_pill = wl_pill_create(obj, 0);
    wf.status_ssid = wl_label(obj, SF(22), theme_hex(TC_text), 0);
    row++;

    obj = wl_label(grid, SF(22), theme_hex(TC_text_dim), 0);
    lv_label_set_text(obj, "IP / Gateway");
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, row, 1);
    wf.ip = wl_label(grid, SF(22), theme_hex(TC_text_dim), 0);
    lv_obj_set_grid_cell(wf.ip, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    row++;

    wf.networks = wl_row_label(row, "Networks");
    wf.password = wl_label(grid, SF(22), theme_hex(TC_text), 0);
    lv_obj_set_grid_cell(wf.password, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    wf.scan_btn = wl_button(row, "Scan", wifi_scan_cb);
    wf.scan_note = wl_note(row);
    row++;

    lv_obj_t *list = wl_list(row);

    for (int i = 0; i < WIFI_ROWS; i++) {
        wl_row_t *r = &wf.rows[i];

        wl_row_create(r, list, wifi_row_cb, i);
        for (int b = 0; b < 4; b++) {
            obj = lv_obj_create(r->obj);
            lv_obj_remove_style_all(obj);
            lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
            lv_obj_set_size(obj, 8, 6 + b * 5);
            lv_obj_align(obj, LV_ALIGN_BOTTOM_LEFT, 300 + b * 11, -9);
            r->bars[b] = obj;
        }
        /* padlock: shackle and body */
        r->lock = lv_obj_create(r->obj);
        lv_obj_remove_style_all(r->lock);
        lv_obj_set_size(r->lock, 14, 20);
        lv_obj_align(r->lock, LV_ALIGN_LEFT_MID, 380, 0);
        obj = lv_obj_create(r->lock);
        lv_obj_remove_style_all(obj);
        lv_obj_set_size(obj, 10, 12);
        lv_obj_align(obj, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_radius(obj, 5, 0);
        lv_obj_set_style_border_width(obj, 2, 0);
        lv_obj_set_style_border_color(obj, TC(lock), 0);
        obj = lv_obj_create(r->lock);
        lv_obj_remove_style_all(obj);
        lv_obj_set_size(obj, 14, 11);
        lv_obj_align(obj, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_radius(obj, 2, 0);
        lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(obj, TC(lock), 0);

        r->pill_1 = wl_pill_create(r->obj, 440);
        r->note = wl_label(r->obj, SF(20), theme_hex(TC_text_dim), 620);
    }
    return row + 1;
}

/* Bluetooth devices (bt_dev.c) and headphones (btaudio-ctl) */

static std::vector<std::string> split(const std::string &s, char sep) {
    std::vector<std::string> out;
    size_t                   start = 0, pos;

    while ((pos = s.find(sep, start)) != std::string::npos) {
        out.push_back(s.substr(start, pos - start));
        start = pos + 1;
    }
    out.push_back(s.substr(start));
    return out;
}

static void bt_update_view() {
    if (!bt.scan_btn) {
        return;     /* page gone */
    }
    size_t n = bt.devs.size();
    char   mic[18] = "";

    if (!bt_dev_mic(mic, sizeof(mic))) mic[0] = '\0';
    for (size_t i = 0; i < BT_ROWS; i++) {
        wl_row_t *r = &bt.rows[i];

        wl_row_show(r, i < n, bt.scan_btn);
        if (i >= n) {
            continue;
        }
        bt_dev_t *d = &bt.devs[i];
        bool      in_use = d->paired && d->connected && bt_addr_same(d->addr, mic);   /* its mic goes on the air */

        lv_label_set_text(r->name, d->name);
        if (!d->paired) {
            wl_pill(r->pill_1, PILL_NEW);
        } else if (in_use) {
            wl_pill(r->pill_1, PILL_MIC);
        } else if (d->audio) {
            wl_pill(r->pill_1, PILL_HP);
        } else if (d->input) {
            wl_pill(r->pill_1, PILL_KBD);
        } else if (d->serial) {
            wl_pill(r->pill_1, "Serial", theme_hex(TC_pill_cat), theme_hex(TC_pill_cat_text));
        } else if (d->phone) {
            wl_pill(r->pill_1, PILL_PHONE);
        } else {
            wl_pill(r->pill_1, PILL_CAT);
        }
        wl_pill(r->pill_2, d->connected ? "connected" : NULL, theme_hex(TC_ok_bg), theme_hex(TC_ok));
        if (!d->paired) {
            lv_label_set_text(r->note, "press to pair");
        } else if (!d->connected) {
            lv_label_set_text(r->note, "not connected");
        } else {
            lv_label_set_text(r->note, "");
        }
        lv_obj_align(r->note, LV_ALIGN_LEFT_MID, d->connected ? 580 : 430, 0);

        /* Spoken: the pills are pictures to the reader. "My headphones, headphones, connected, 1 of 3" */
        char said[200];

        snprintf(said, sizeof(said), "%s, %s%s, %i of %i", d->name,
                 !d->paired ? "new, press to pair" : in_use ? "headset" : d->audio ? "headphones"
                 : d->input ? "keyboard" : d->phone ? "phone" : d->serial ? "serial" : "CAT",
                 in_use ? ", connected, the mic for TX" : d->paired ? (d->connected ? ", connected" : ", not connected")
                 : "", (int)i + 1, (int)n);
        voice_focus_set_text(r->obj, said);
    }
}

/* Headphone volume and RX switch */
static void bt_status_done(const char *out, int status, void *user) {
    if ((intptr_t)user != wl_gen) {
        return;
    }
    for (auto &line : split(out, '\n')) {
        auto f = split(line, '\t');

        if (f[0] == "HP" && f.size() >= 3) {
            int vol = atoi(f[2].c_str());

            if (bt.vol && vol >= 0 && bt.vol_pending < 0 && !bt.vol_busy && !lv_obj_has_state(bt.vol, LV_STATE_EDITED)) {
                lv_slider_set_value(bt.vol, vol, LV_ANIM_OFF);
                lv_label_set_text_fmt((lv_obj_t *)lv_obj_get_user_data(bt.vol), "%i %%", vol);
            }
        } else if (bt.rx && f[0] == "RX" && f.size() >= 2) {
            if (f[1] == "yes") {
                lv_obj_add_state(bt.rx, LV_STATE_CHECKED);
            } else {
                lv_obj_clear_state(bt.rx, LV_STATE_CHECKED);
            }
        }
    }
}

/* Bluetooth page, every second: the list and what the worker does (bt_dev.c).
 * The note shows its activity, a keyboard's code to type included. */
static void bt_update() {
    bt_dev_t    d;
    char        activity[48];
    bool        scanning = bt_dev_scanning();
    std::string focused;    /* the list re-sorts while a scan finds devices: the focus stays on its device */

    for (size_t i = 0; i < bt.devs.size() && i < BT_ROWS; i++) {
        if (bt.scan_btn && lv_group_get_focused(keyboard_group) == bt.rows[i].obj) {
            focused = bt.devs[i].addr;
        }
    }
    bt.devs.clear();
    for (int i = 0; bt_dev_get(i, &d); i++) {
        bt.devs.push_back(d);
    }
    /* bluez forgets a scanned device ~30 s after the scan: it stays here until the next Scan */
    for (auto &f : bt.found) {
        bool listed = false;

        for (auto &p : bt.devs) {
            listed |= strcmp(p.addr, f.addr) == 0;
        }
        if (!listed) {
            bt.devs.push_back(f);
        }
    }
    bt.found.clear();
    for (auto &p : bt.devs) {
        if (!p.paired) {
            bt.found.push_back(p);
        }
    }
    if (bt.was_scanning && !scanning && bt.found.empty()) {
        bt.note = "no headphones, keyboards or serial devices found";
    }
    bt.was_scanning = scanning;

    bt_dev_activity(activity, sizeof(activity));
    if (bt.scan_note) {
        lv_label_set_text(bt.scan_note, activity[0] ? activity : bt.note.empty() ? "-" : bt.note.c_str());
    }
    bt_update_view();
    for (size_t i = 0; !focused.empty() && i < bt.devs.size() && i < BT_ROWS; i++) {
        if (focused == bt.devs[i].addr) {
            if (lv_group_get_focused(keyboard_group) != bt.rows[i].obj) lv_group_focus_obj(bt.rows[i].obj);
            break;
        }
    }
}

static void bt_scan_cb(lv_event_t *e) {
    if (bt_dev_busy() || bt_dev_scanning()) {
        return;
    }
    bt.found.clear();
    bt.note.clear();
    bt_dev_scan();
}

/* btaudio-ctl keeps keyboards separate so only they wait for external power. */
static bool bt_autoconn(const bt_dev_t &d) {
    const char *key = d.input ? "BTKBD_AUTOCONNECT=" : "BTAUDIO_AUTOCONNECT=";
    char  line[512];
    bool  on = false;
    FILE *f = fopen(BOARD_DATA "/btaudio.conf", "r");

    if (!f) {
        return false;
    }
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, key, strlen(key)) == 0) {
            on = strstr(line, d.addr) != NULL;
        }
    }
    fclose(f);
    return on;
}

static void bt_row_cb(lv_event_t *e) {
    size_t i = (intptr_t)lv_event_get_user_data(e);

    if (i >= bt.devs.size() || bt_dev_busy()) {
        return;
    }
    bt_dev_t d = bt.devs[i];

    bt.note.clear();
    if (!d.paired) {
        bt_dev_connect(d.addr);     /* pairs first */
        return;
    }

    std::vector<wl_item_t> items;

    if (d.connected) {
        items.push_back({"Disconnect", "", [d] { bt_dev_disconnect(d.addr); }});
    } else if (d.audio || d.input) {
        items.push_back({"Connect", "", [d] { bt_dev_connect(d.addr); }});
    }
    if (d.audio || d.input) {
        bool on = bt_autoconn(d);

        items.push_back({"Connect at startup", on ? "on" : "off", [d, on] {
            std::string args = std::string("autoconnect ") + d.addr + (on ? " off" : " on");
            if (d.input) args += " keyboard";
            btaudio_run(args.c_str(), NULL, NULL);
        }});
    }
    /* Forget asks once more, Cancel first */
    items.push_back({"Forget", "", [d] {
        wl_menu_open(std::string("Forget ") + d.name + "?", {
            {"Cancel", "", nullptr},
            {"Forget", "pair again to use it", [d] { bt_dev_forget(d.addr); }},
        });
    }});
    wl_menu_open(std::string(d.name) + " - " + d.addr, items);
}

static void bt_rx_cb(lv_event_t *e) {
    bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);

    btaudio_run(on ? "rx on" : "rx off", NULL, NULL);
}

static void bt_vol_send();

static void bt_vol_done(const char *out, int status, void *user) {
    bt.vol_busy = false;
    bt_vol_send();
}

/* One volume command at a time, the last value wins */
static void bt_vol_send() {
    if (bt.vol_busy || bt.vol_pending < 0) {
        return;
    }
    std::string args = "volume " + std::to_string(bt.vol_pending);

    bt.vol_pending = -1;
    bt.vol_busy = true;
    btaudio_run(args.c_str(), bt_vol_done, NULL);
}

static void bt_vol_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    int       vol = lv_slider_get_value(obj);

    lv_label_set_text_fmt((lv_obj_t *)lv_obj_get_user_data(obj), "%i %%", vol);
    bt.vol_pending = vol;
    bt_vol_send();
}

/* Read by audio.c at each block of the headset's mic: it changes on the air */
static void bt_mic_gain_cb(lv_event_t *e) {
    lv_obj_t *obj  = lv_event_get_target(e);
    int       gain = lv_slider_get_value(obj);

    lv_label_set_text_fmt((lv_obj_t *)lv_obj_get_user_data(obj), "%i dB", gain);
    param_i_set(cfg_bt_mic_gain, gain);
    micgain_keep();
}

/* The auto gain's time to follow the voice (audio.c), in tenths of a second */
static void bt_mic_agc_t_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    int       t   = lv_slider_get_value(obj);

    slider_text(obj, "%i.%i s", t / 10, t % 10);
    param_i_set(cfg_bt_mic_agc_t, t);
}

static void bt_mute_cb(lv_event_t *e) {
    btaudio_mute_set(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

/* USB dongle (from OlivLoze's fork, F4OLI): a USB Bluetooth dongle in place of the radio's own, on which a headset's
 * mic goes on the air with the side PTT key or its own button. btcat-ctl keeps it (BTCAT_DONGLE) and hands over:
 * bt-dongle lets the radio's own go for a dongle plugged in, or takes it back */
static void bt_dongle_cb(lv_event_t *e) {
    bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);

    bt_dev_dongle_set(on);
    btcat_run("dongle", on);
    bt_dev_refresh();
}

static uint8_t make_bt_dongle(uint8_t row) {
    wl_row_label(row, "USB dongle");
    bt_switch_cell(row, 1, bt_dev_dongle_get(), bt_dongle_cb);
    bt.dongle_note = wl_note(row);
    return row + 1;
}

static uint8_t make_bt_devices(uint8_t row) {
    lv_obj_t *obj;

    wl_row_label(row, "Headphones, keyboards");
    bt.scan_btn = wl_button(row, "Scan", bt_scan_cb);
    lv_label_set_text(wl_note(row), "16 s");
    row++;

    /* What the worker does, a keyboard's code to type included: the whole row */
    obj = wl_label(grid, SF(22), theme_hex(TC_text_dim), 0);   /* own colour: no leader dots */
    lv_label_set_text(obj, "Activity");
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, row, 1);
    bt.scan_note = wl_label(grid, theme_shape.vision ? &sony_18 : &sony_20, theme_hex(TC_text), 0);
    lv_obj_set_grid_cell(bt.scan_note, LV_GRID_ALIGN_END, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    lv_label_set_long_mode(bt.scan_note, LV_LABEL_LONG_DOT);
    lv_obj_set_width(bt.scan_note, SMALL_6);
    lv_obj_set_style_text_align(bt.scan_note, LV_TEXT_ALIGN_RIGHT, 0);
    row++;

    lv_obj_t *list = wl_list(row);

    for (int i = 0; i < BT_ROWS; i++) {
        wl_row_t *r = &bt.rows[i];

        wl_row_create(r, list, bt_row_cb, i);
        r->pill_1 = wl_pill_create(r->obj, 300);
        r->pill_2 = wl_pill_create(r->obj, 430);
        r->note = wl_label(r->obj, SF(20), theme_hex(TC_text_dim), 430);
    }
    return row + 1;
}

static lv_obj_t * bt_value_row(uint8_t row, const char *label, lv_obj_t **pill);

static uint8_t make_headphones(uint8_t row) {
    lv_obj_t *obj;

    wl_row_label(row, "RX to headphones");
    bt.rx = bt_switch_cell(row, 1, false, bt_rx_cb);
    row++;

    wl_row_label(row, "Volume");
    obj = lv_obj_create(grid);
    lv_obj_set_size(obj, SMALL_6, ROW_H);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    bt.vol = row_slider(obj, 50, 0, 100, SMALL_4, bt_vol_cb, NULL, "%i %%", 50);
    lv_obj_align(bt.vol, LV_ALIGN_LEFT_MID, 10, 0);
    row++;

    wl_row_label(row, "Mute speaker");
    bt.mute = bt_switch_cell(row, 1, btaudio_mute_get(), bt_mute_cb);
    lv_label_set_text(wl_note(row), "AF 0 while connected");
    row++;

    bt.mic = bt_value_row(row++, "Mic", &bt.mic_pill);

    int32_t gain = param_i_get(cfg_bt_mic_gain);

    wl_row_label(row, "Mic gain");
    obj = lv_obj_create(grid);
    lv_obj_set_size(obj, SMALL_6, ROW_H);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    bt.mic_gain = row_slider(obj, gain, -20, 20, SMALL_4, bt_mic_gain_cb, NULL, "%i dB", gain);
    lv_obj_align(bt.mic_gain, LV_ALIGN_LEFT_MID, 10, 0);
    row++;

    bt.kept = bt_value_row(row++, "Kept for", &bt.kept_pill);

    /* The auto gain follows the voice on the air, held in the pauses (audio.c); off until set */
    row = make_param_switch(row, "Auto gain", *cfg_bt_mic_agc);

    int32_t t = param_i_get(cfg_bt_mic_agc_t);

    wl_row_label(row, "Auto speed");
    obj = lv_obj_create(grid);
    lv_obj_set_size(obj, SMALL_6, ROW_H);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    obj = row_slider(obj, t, 3, 30, SMALL_4, bt_mic_agc_t_cb, NULL, "%i.%i s", t / 10, t % 10);
    lv_obj_align(obj, LV_ALIGN_LEFT_MID, 10, 0);
    row++;
    return row;
}

/* BUTTON PTT: the headset's own buttons key its mic (screen_main.c, btn_poll_cb): the call button and a
 * speaker-microphone's PTT button always, play/pause, and fast forward and rewind, each with its switch. The safety
 * stop in steps of 30 s; the last press, also with its switch off: what the headset sends is seen without going on the
 * air */
static void bt_btn_ptt_s_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    int       s   = lv_slider_get_value(obj) * 30;

    if (s % 60) {
        slider_text(obj, "%i:%02i min", s / 60, s % 60);
    } else {
        slider_text(obj, "%i min", s / 60);
    }
    param_i_set(cfg_bt_btn_ptt_s, s);
}

static uint8_t make_bt_button(uint8_t row) {
    lv_obj_t *obj;
    int       secs = param_i_get(cfg_bt_btn_ptt_s);

    lv_label_set_text(bt_value_row(row++, "Call or PTT button", NULL), "a headset's: always a PTT");
    row = make_param_switch(row, "PTT on play/pause", *cfg_bt_btn_ptt);
    row = make_param_switch(row, "PTT on fast-forward / rewind", *cfg_bt_btn_ffrew);

    wl_row_label(row, "Safety stop");
    obj = lv_obj_create(grid);
    lv_obj_set_size(obj, SMALL_6, ROW_H);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    obj = row_slider(obj, secs / 30, 1, 10, SMALL_4, bt_btn_ptt_s_cb, NULL, "%i min", secs / 60);
    if (secs % 60) {
        slider_text(obj, "%i:%02i min", secs / 60, secs % 60);
    }
    lv_obj_align(obj, LV_ALIGN_LEFT_MID, 10, 0);
    row++;

    bt.btn_last = bt_value_row(row++, "Last press", &bt.btn_pill);
    return row;
}

static void bt_button_update() {
    bt_heard_t heard;
    time_t     t = bt_dev_button_last(&heard);
    struct tm  tm;
    char       when[16];

    if (!bt.btn_last) {
        return;
    }
    if (t == 0) {
        wl_pill(bt.btn_pill, NULL, 0, 0);
        lv_label_set_text(bt.btn_last, "none yet");
        return;
    }
    localtime_r(&t, &tm);
    strftime(when, sizeof(when), "%H:%M:%S", &tm);
    wl_pill(bt.btn_pill, when, theme_hex(TC_chip), theme_hex(TC_text_value));
    lv_label_set_text(bt.btn_last, bt_heard_name(heard));
}

/* TCI server (tci_server.c): on/off, the port and the connected client */

static struct {
    lv_obj_t *sw;
    lv_obj_t *port;
    lv_obj_t *pill;
    lv_obj_t *client;    /* the row under the pill: every client's address */
    lv_obj_t *trust;     /* Operate / Listen only (R3) */
    lv_obj_t *ask;       /* a client on the network asks before it transmits */
    lv_obj_t *allowed;   /* the note beside Forget: the clients allowed always */
} wv;

/* Browser remote (remote_server.c): on/off, who is watching, the paired browsers (R3) */
static struct {
    lv_obj_t *sw;
    lv_obj_t *pill;
    lv_obj_t *info;
    lv_obj_t *pair;      /* the note beside Pair code */
    lv_obj_t *sess;      /* the note beside Forget all */
} rs;

static void rs_update() {
    const char *ip = remote_server_viewer();
    int         n  = remote_server_viewers();
    char        text[96];
    char        name[40];

    if (!rs.sw) return;
    if (remote_server_get_enabled() != lv_obj_has_state(rs.sw, LV_STATE_CHECKED)) {
        if (remote_server_get_enabled()) lv_obj_add_state(rs.sw, LV_STATE_CHECKED);
        else lv_obj_clear_state(rs.sw, LV_STATE_CHECKED);
    }
    wl_pill(rs.pill, n ? (n == 1 ? "1 viewer" : "viewers") : NULL, theme_hex(TC_ok_bg), theme_hex(TC_ok));
    nn_load(name, sizeof(name));
    /* a viewer's address alone: the port is the radio's, as without one, and beside the pill there is no room for
     * both (#311) */
    if (ip)
        snprintf(text, sizeof(text), "%s", ip);
    else
        snprintf(text, sizeof(text), "%s.local/remote, port %d", name, remote_server_port());
    lv_label_set_text(rs.info, text);
    lv_obj_set_style_text_color(rs.info, ip ? TC(text) : TC(text_faint), 0);

    if (rs.sess) {
        char names[160];
        int  k = remote_server_sessions(names, sizeof(names));
        if (k)
            snprintf(text, sizeof(text), "%d paired:\n%s", k, names);
        else
            snprintf(text, sizeof(text), "no browser paired yet");
        lv_label_set_text(rs.sess, text);
        lv_obj_set_style_text_color(rs.sess, k ? TC(text) : TC(text_faint), 0);
    }
}

static void rs_pair_cb(lv_event_t *e) {
    char code[8];

    remote_server_pair_code(code, sizeof(code));
    if (rs.pair) {
        char text[64];
        snprintf(text, sizeof(text), "code %s, two minutes", code);
        lv_label_set_text(rs.pair, text);
    }
}

static void rs_forget_cb(lv_event_t *e) {
    remote_server_forget_all();
    if (rs.sess)
        lv_label_set_text(rs.sess, "every browser forgotten");
}

static void rs_power_cb(lv_event_t *e) {
    remote_server_set_enabled(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
    rs_update();
}

static uint8_t make_remote(uint8_t row) {
    lv_obj_t *obj;

    wl_row_label(row, "Browser remote");
    rs.sw = bt_switch_cell(row, 1, remote_server_get_enabled(), rs_power_cb);
    row++;

    wl_row_label(row, "Address / Viewer");
    obj = lv_obj_create(grid);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, 12, 0);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_width(obj, SMALL_6);    /* the text takes what the pill leaves of the cell, dots at its end */
    rs.pill = wl_pill_create(obj, 0);
    rs.info = wl_label(obj, SF(22), theme_hex(TC_text), 0);
    lv_obj_set_height(rs.info, lv_font_get_line_height(SF(22)));
    lv_obj_set_flex_grow(rs.info, 1);
    lv_label_set_long_mode(rs.info, LV_LABEL_LONG_DOT);
    row++;

    /* A browser only watches until it is paired: the code appears here and on the screen */
    wl_row_label(row, "Pairing");
    wl_button(row, "Pair code", rs_pair_cb);
    rs.pair = wl_note(row);
    lv_label_set_text(rs.pair, "a browser types the code to operate");
    row++;

    wl_row_label(row, "Sessions");
    wl_button(row, "Forget all", rs_forget_cb);
    rs.sess = wl_note_list(row);
    return row + 1;
}

static lv_obj_t *wf_switch, *wf_user, *wf_password;

static void wf_update() {
    wf_conf_t c = wfview_read();
    if (c.enabled) lv_obj_add_state(wf_switch, LV_STATE_CHECKED);
    else lv_obj_clear_state(wf_switch, LV_STATE_CHECKED);
    lv_label_set_text(wf_user, c.user[0] ? c.user : "Not set");
    lv_label_set_text(wf_password, c.password[0] ? "Password set" : "Not set");
}

static void wf_power_cb(lv_event_t *e) {
    const char *err = wfview_set_enabled(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
    if (err) msg_update_text_fmt("%s", err);
    wf_update();
}

/* The SvxLink repeater (node.h, #193): off, or one of three, each named by what the radio does then. It turns itself
 * off as well (tuned off its bands, stopped by the radio): the list follows it, except while it is open (as TCI's) */
static lv_obj_t *rp_mode, *rp_text, *rp_ca;

static void rp_update() {
    node_status_t st;
    char          sha[NODE_SHA_LEN + 1];

    node_status(&st);
    if (!lv_dropdown_is_open(rp_mode) && lv_dropdown_get_selected(rp_mode) != st.mode)
        lv_dropdown_set_selected(rp_mode, st.mode);
    bool plain = st.mode == NODE_OFF && !st.text[0];        /* off because it was turned off */
    if (plain) snprintf(st.text, sizeof(st.text), "%s", _("Off: nothing is keyed, nothing is sent"));
    if (strcmp(lv_label_get_text(rp_text), st.text)) lv_label_set_text(rp_text, st.text);
    lv_obj_set_style_text_color(rp_text, plain ? TC(text_faint) : TC(text), 0);
    const char *ca = st.ca[0] ? _("Not confirmed") : node_ca(sha) ? _("Confirmed") : _("None yet");
    if (strcmp(lv_label_get_text(rp_ca), ca)) lv_label_set_text(rp_ca, ca);
    lv_obj_set_style_text_color(rp_ca, st.ca[0] ? TC(err) : TC(text_dim), 0);
}

/* The reflector's CA by its SHA-256: the one it shows now, to compare with the sysop's and confirm, else the one that
 * was. Cancel comes first, so a press too many confirms nothing */
static void rp_ca_cb(lv_event_t *e) {
    node_status_t st;
    char          sha[NODE_SHA_LEN + 1];

    node_status(&st);
    if (st.ca[0]) {
        strcpy(sha, st.ca);
    } else if (!node_ca(sha)) {
        if (st.mode == NODE_OFF) msg_update_text_fmt("Turn the repeater on first");
        else msg_update_text_fmt("The reflector showed no CA yet");
        return;
    }
    std::string title = st.ca[0] ? _("Does the sysop give this SHA-256?") : _("SHA-256 of the CA you confirmed");
    for (int i = 0; sha[i]; i++) {
        if (i % 4 == 0) title += i % 32 ? ' ' : '\n';
        title += sha[i];
    }
    wl_tab = "General";
    if (!st.ca[0]) {
        wl_menu_open(title, {{"Close", "", nullptr}});
        return;
    }
    wl_menu_open(title, {
        {"Cancel", "", nullptr},
        {"Yes, it is the same", "", [ca = std::string(sha)] {
            const char *why = node_confirm_ca(ca.c_str());

            if (why) msg_update_text_fmt("%s", _(why));
            rp_update();
        }},
    });
}

static void rp_mode_cb(lv_event_t *e) {
    const char *why = node_set_mode((node_mode_t)lv_dropdown_get_selected(lv_event_get_target(e)));

    if (why) msg_update_text_fmt("%s", _(why));
    rp_update();
}

/* The tone is the voice apps' links' too (ctcss.h): it belongs to the frequency */
static void rp_tone_cb(lv_event_t *e) {
    uint16_t i = lv_dropdown_get_selected(lv_event_get_target(e));

    cfg_sm.p_link_ctcss.set(i ? ctcss_tone(i - 1) : CTCSS_OFF);
}

static void wv_update() {
    wf_update();
    rp_update();
    const char      *name = tci_server_client();
    char             port[24], addrs[320];
    const lv_font_t *font = SF(22);

    rs_update();

    /* The web configurator may change the setting while the page is open */
    if (tci_server_get_enabled() != lv_obj_has_state(wv.sw, LV_STATE_CHECKED)) {
        if (tci_server_get_enabled()) lv_obj_add_state(wv.sw, LV_STATE_CHECKED);
        else lv_obj_clear_state(wv.sw, LV_STATE_CHECKED);
    }
    snprintf(port, sizeof(port), "TCP %d", tci_server_port());
    lv_label_set_text(wv.port, port);
    wl_pill(wv.pill, name ? "connected" : NULL, theme_hex(TC_ok_bg), theme_hex(TC_ok));
    /* The addresses in the row's size when they fit on one line, else on two in the notes', the first line ending
     * after the last address that fits: LVGL would break one at a dot */
    snprintf(addrs, sizeof(addrs), "%s", name ? name : _("no client"));
    if (name && lv_txt_get_width(addrs, strlen(addrs), font, 0, LV_TEXT_FLAG_NONE) > SMALL_6) {
        char *cut = NULL;

        font = wl_note_font();
        for (char *p = strstr(addrs, ", "); p; p = strstr(p + 2, ", ")) {
            if (lv_txt_get_width(addrs, p + 1 - addrs, font, 0, LV_TEXT_FLAG_NONE) > SMALL_6) break;
            cut = p;
        }
        if (cut) cut[1] = '\n';
    }
    if (strcmp(lv_label_get_text(wv.client), addrs)) {
        lv_obj_set_style_text_font(wv.client, font, 0);
        lv_label_set_text(wv.client, addrs);
    }
    lv_obj_set_style_text_color(wv.client, name ? TC(text) : TC(text_faint), 0);
    /* Not while the list is open: the knob moves the dropdown's selection before the press
     * confirms it, and putting it back to the setting every second turned a Listen only
     * being chosen back into Operate before the press could take it (#17) */
    if (wv.trust && !lv_dropdown_is_open(wv.trust)) {
        uint16_t want = tci_server_get_trust_operate() ? 0 : 1;
        if (lv_dropdown_get_selected(wv.trust) != want)
            lv_dropdown_set_selected(wv.trust, want);
    }
    if (wv.ask && tci_server_get_tx_confirm() != lv_obj_has_state(wv.ask, LV_STATE_CHECKED)) {
        if (tci_server_get_tx_confirm()) lv_obj_add_state(wv.ask, LV_STATE_CHECKED);
        else lv_obj_clear_state(wv.ask, LV_STATE_CHECKED);
    }
    if (wv.allowed) {
        char list[160], text[176];
        int  k = tci_server_allowed(list, sizeof(list));
        if (k)
            snprintf(text, sizeof(text), "%d allowed:\n%s", k, list);
        else
            snprintf(text, sizeof(text), "none allowed always");
        if (strcmp(lv_label_get_text(wv.allowed), text))
            lv_label_set_text(wv.allowed, text);
        lv_obj_set_style_text_color(wv.allowed, k ? TC(text) : TC(text_faint), 0);
    }
}

static void wv_ask_cb(lv_event_t *e) {
    tci_server_set_tx_confirm(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void wv_forget_cb(lv_event_t *e) {
    tci_server_forget(NULL);
    wv_update();
}

static void wv_trust_cb(lv_event_t *e) {
    tci_server_set_trust_operate(lv_dropdown_get_selected(lv_event_get_target(e)) == 0);
}

static void wv_power_cb(lv_event_t *e) {
    tci_server_set_enabled(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
    wv_update();
}

static uint8_t make_tci(uint8_t row) {
    lv_obj_t *obj;

    wl_row_label(row, "Server");
    wv.sw = bt_switch_cell(row, 1, tci_server_get_enabled(), wv_power_cb);
    row++;

    wl_row_label(row, "Port / Status");
    obj = lv_obj_create(grid);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, 12, 0);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    wv.port = wl_label(obj, SF(22), theme_hex(TC_text_dim), 0);
    wv.pill = wl_pill_create(obj, 0);
    row++;

    /* The clients' addresses under it, all of them: beside the port and the pill there was room for 9 characters
     * of one, and 192.168.8.123 ran off the screen (#311). On one line when they fit, else on two in the notes' size
     * (wv_update): four addresses, or one over Funnel with its IPv6 address */
    wl_row_label(row, "Connected from");
    wv.client = wl_label(grid, SF(22), theme_hex(TC_text), 0);
    lv_obj_set_width(wv.client, SMALL_6);
    lv_label_set_long_mode(wv.client, LV_LABEL_LONG_WRAP);
    lv_obj_set_grid_cell(wv.client, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    row++;

    /* What a client may do: tune and key as always, or only hear and follow */
    wl_row_label(row, "Clients");
    wv.trust = row_choice(row, 1, 3, SMALL_3, "Operate\nListen only", tci_server_get_trust_operate() ? 0 : 1, wv_trust_cb, NULL);
    obj = wl_note(row);
    lv_label_set_text(obj, "listen only: tune and key refused");
    row++;

    /* A client on the network asks on the screen before it transmits: Allow once, Always, No */
    wl_row_label(row, "Ask before TX");
    wv.ask = bt_switch_cell(row, 1, tci_server_get_tx_confirm(), wv_ask_cb);
    obj = wl_note(row);
    lv_label_set_text(obj, "not for programs on the radio");
    row++;

    /* Those it was answered Always for: by their address */
    wl_row_label(row, "Allowed");
    wl_button(row, "Forget all", wv_forget_cb);
    wv.allowed = wl_note_list(row);
    lv_label_set_text(wv.allowed, "");
    return row + 1;
}

static void rigctl_power_cb(lv_event_t *e) {
    lv_obj_t *sw = lv_event_get_target(e);

    if (!rigctl_server_set_enabled(lv_obj_has_state(sw, LV_STATE_CHECKED))) {
        lv_obj_clear_state(sw, LV_STATE_CHECKED);
        msg_update_text_fmt("Cannot start NET rigctl");
    }
}

/* One IPv4 draft per saved network. The keyboard rebuilds the page after every field. */
struct ip_editor_t {
    eth_cfg_t *draft;
    lv_obj_t  *mode;
    lv_obj_t  *fields[ETH_FIELDS];
};

static ip_editor_t eth_ip, wifi_ip;
static ip_editor_t *ip_kbd;
static int ip_kbd_field;
static std::vector<wifi_profile_t> wifi_drafts;
static size_t wifi_selected;
static eth_cfg_t eth_draft;
static struct {
    lv_obj_t *pill;
    lv_obj_t *iface;
    lv_obj_t *addr;
    lv_obj_t *gw;
} eth;
static bool eth_shown;      /* the card is only there with an adapter plugged in */

static void wifi_drafts_load(const char *uuid) {
    wifi_drafts = wifi_profiles();
    wifi_selected = 0;
    for (size_t i = 0; i < wifi_drafts.size(); i++) {
        if (uuid ? wifi_drafts[i].uuid == uuid : wifi_drafts[i].active) {
            wifi_selected = i;
            break;
        }
    }
}

static void wifi_ip_open(const char *uuid) {
    wifi_drafts_load(uuid);    /* also a network just joined on this page */
    make_wireless_page();
    if (!wifi_drafts.empty() && wifi_drafts[wifi_selected].uuid == uuid) {
        lv_group_focus_obj(wifi_ip.mode);
    } else {
        msg_update_text_fmt("WiFi network no longer saved");
    }
}

static void eth_draft_load() {
    eth_info_t in;

    eth_get_info(&in);
    eth_draft = in.cfg;
}

static void eth_update() {
    eth_info_t in;

    if (!eth.pill) {
        return;
    }
    eth_get_info(&in);
    if (in.connected) {
        wl_pill(eth.pill, PILL_OK);
    } else {
        wl_pill(eth.pill, in.state, theme_hex(TC_chip), theme_hex(TC_text_value));
    }
    lv_label_set_text(eth.iface, in.iface);
    lv_label_set_text(eth.addr, in.addr[0] ? in.addr : "-");
    lv_label_set_text(eth.gw, in.gw[0] ? in.gw : "-");
}

static bool ip_kbd_ok() {
    char        val[32];
    const char *err;

    snprintf(val, sizeof(val), "%s", textarea_window_get());
    if (strlen(val) >= sizeof(ip_kbd->draft->field[0])) {
        err = "Too long";
    } else {
        err = eth_check_field(ip_kbd_field, val);
    }
    if (err) {
        msg_update_text_fmt("%s", err);
        return false;
    }
    strcpy(ip_kbd->draft->field[ip_kbd_field], val);
    return wl_kbd_close();
}

static void ip_field_cb(lv_event_t *e) {
    static const char *names[ETH_FIELDS] = {"IP address", "Netmask, 255.255.255.0 or /24", "Gateway (optional)", "DNS (optional)"};

    ip_kbd = (ip_editor_t *)lv_event_get_user_data(e);
    ip_kbd_field = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e));
    wl_kbd = true;
    lv_group_remove_all_objs(keyboard_group);
    textarea_window_open(ip_kbd_ok, wl_kbd_close);
    lv_textarea_set_max_length(textarea_window_text(), 15);
    lv_textarea_set_accepted_chars(textarea_window_text(), "0123456789./");     /* digits: the 1# key */
    lv_textarea_set_placeholder_text(textarea_window_text(), names[ip_kbd_field]);
    textarea_window_set(ip_kbd->draft->field[ip_kbd_field]);
}

static void ip_mode_cb(lv_event_t *e) {
    auto *editor = (ip_editor_t *)lv_event_get_user_data(e);

    editor->draft->dhcp = lv_dropdown_get_selected(lv_event_get_target(e)) == 0;
}

static void ip_show(ip_editor_t &editor) {
    lv_dropdown_set_selected(editor.mode, editor.draft->dhcp ? 0 : 1);
    for (int i = 0; i < ETH_FIELDS; i++) {
        const char *val = editor.draft->field[i];

        lv_label_set_text(lv_obj_get_child(editor.fields[i], 0), *val ? val : "-");
    }
}

static void ip_apply_cb(lv_event_t *e) {
    auto *editor = (ip_editor_t *)lv_event_get_user_data(e);
    eth_cfg_t cfg = *editor->draft;
    const char *err = eth_check(&cfg);

    if (!err && editor == &wifi_ip) {
        if (cfg.dhcp) cfg = {true, {}};
        err = wifi_apply_ip(wifi_drafts[wifi_selected].uuid.c_str(), &cfg);
    }
    if (err) {
        msg_update_text_fmt("%s", err);
        return;
    }
    *editor->draft = cfg;
    ip_show(*editor);
    if (editor == &eth_ip) {
        eth_apply(&cfg);
        msg_update_text_fmt("Ethernet settings saved");
    }
}

static uint8_t make_ip(uint8_t row, ip_editor_t &editor, eth_cfg_t &draft) {
    static const char *labels[ETH_FIELDS] = {"IP address", "Netmask", "Gateway", "DNS"};
    lv_obj_t *obj;

    editor.draft = &draft;
    wl_row_label(row, "Mode");
    editor.mode = row_choice(row++, 1, 3, SMALL_3, " DHCP \n Static ", draft.dhcp ? 0 : 1, ip_mode_cb, &editor);
    for (int i = 0; i < ETH_FIELDS; i++) {
        wl_row_label(row, labels[i]);
        obj = wl_button(row, draft.field[i][0] ? draft.field[i] : "-", ip_field_cb, &editor);
        lv_obj_set_size(obj, SMALL_4, ROW_H - 4);
        lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 4, LV_GRID_ALIGN_CENTER, row, 1);
        lv_obj_set_user_data(obj, (void *)(intptr_t)i);
        editor.fields[i] = obj;
        row++;
    }

    obj = wl_label(grid, SF(22), theme_hex(TC_text), 0);   /* own colour: no leader dots */
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, row, 1);
    wl_button(row, "Apply", ip_apply_cb, &editor);
    return row + 1;
}

static void wifi_profile_cb(lv_event_t *e) {
    wifi_selected = lv_dropdown_get_selected(lv_event_get_target(e));
    wifi_ip.draft = &wifi_drafts[wifi_selected].cfg;
    ip_show(wifi_ip);
}

static uint8_t make_wifi_ip(uint8_t row) {
    std::string options;

    for (const auto &profile : wifi_drafts) {
        if (!options.empty()) options += '\n';
        for (char c : profile.name) options += c == '\n' ? ' ' : c;
    }
    wl_row_label(row, "Saved network");
    lv_obj_t *dd = row_choice(row++, 1, 6, SMALL_6, "-", 0, wifi_profile_cb, NULL);
    (lv_dropdown_set_options)(dd, options.c_str());    /* saved names bypass translation */
    lv_dropdown_set_selected(dd, wifi_selected);
    return make_ip(row, wifi_ip, wifi_drafts[wifi_selected].cfg);
}

static uint8_t make_ethernet(uint8_t row) {
    lv_obj_t *obj;

    wl_row_label(row, "Status");
    obj = lv_obj_create(grid);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, 12, 0);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    eth.pill = wl_pill_create(obj, 0);
    eth.iface = wl_label(obj, SF(22), theme_hex(TC_text), 0);
    row++;

    for (int i = 0; i < 2; i++) {
        obj = wl_label(grid, SF(22), theme_hex(TC_text_dim), 0);
        lv_label_set_text(obj, i ? "Gateway in use" : "Address in use");
        lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, row, 1);
        obj = wl_label(grid, SF(22), theme_hex(TC_text_dim), 0);
        lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
        *(i ? &eth.gw : &eth.addr) = obj;
        row++;
    }

    return make_ip(row, eth_ip, eth_draft);
}

/* An adapter plugged in or pulled out: the page again, with or without the card */
static void eth_rebuild(void *arg) {
    if (!wl_timer || wl_kbd || wl_menu) {
        return;     /* page gone, or busy: the keyboard and menu build it again when they close */
    }
    eth_draft_load();
    make_wireless_page();
}

static void wl_timer_cb(lv_timer_t *t) {
    eth_info_t in;

    eth_get_info(&in);
    if (in.present != eth_shown && !wl_kbd && !wl_menu) {
        lv_async_call(eth_rebuild, NULL);
    }
    wifi_update();
    eth_update();
    ts_update();
}

/* Objects die with the page: late callbacks must not touch them */
static void bt_forget_objs() {
    bt.pill = bt.state = bt.addr = bt.cat = NULL;
    bt.scan_btn = bt.scan_note = bt.rx = bt.vol = bt.mute = NULL;
    bt.dongle_note = bt.mic_pill = bt.mic = bt.mic_gain = NULL;
    bt.kept_pill = bt.kept = NULL;
    bt.btn_pill = bt.btn_last = NULL;
}

static void wl_delete_cb(lv_event_t *e) {
    wl_gen++;
    ts_forget();
    lv_timer_del(wl_timer);
    wl_timer = NULL;
    if (wl_kbd) {
        wl_kbd = false;
        textarea_window_close();
    }
}

static lv_obj_t *focus_label;   /* the focused row's label, bright */

static void focus_row_label(lv_obj_t *obj) {
    if (focus_label) {
        lv_obj_set_style_text_color(focus_label, TC(text_value), 0);
        focus_label = NULL;
    }
    focus_label = settings_row_label(obj);
    if (focus_label) {
        lv_obj_set_style_text_color(focus_label, TC(text), 0);
    }
}

/* The first or the last object the knob can reach: disabled and hidden ones are skipped, as
 * LVGL's group does (a disabled Log out under the Tailscale code kept the end out of view) */
static lv_obj_t *reachable_end(lv_group_t *g, bool last) {
    for (lv_obj_t **o = (lv_obj_t **)(last ? _lv_ll_get_tail(&g->obj_ll) : _lv_ll_get_head(&g->obj_ll)); o;
         o = (lv_obj_t **)(last ? _lv_ll_get_prev(&g->obj_ll, o) : _lv_ll_get_next(&g->obj_ll, o))) {
        if (settings_reachable(*o)) {
            return *o;
        }
    }
    return NULL;
}

/* How many objects the knob can be on in an object, itself included */
static int controls_in(lv_obj_t *obj) {
    int n = lv_obj_get_group(obj) ? 1 : 0;

    for (uint32_t i = 0; i < lv_obj_get_child_cnt(obj); i++) {
        n += controls_in(lv_obj_get_child(obj, i));
    }
    return n;
}

/* The bottom of a control's row and of the rows under it without a control, up to the next
 * control or the card's end: its status line and notes (Info's Update, the Cluster filters) */
static lv_coord_t notes_bottom(lv_obj_t *obj) {
    lv_area_t a;

    lv_obj_get_coords(obj, &a);
    while (obj && lv_obj_get_parent(obj) && lv_obj_get_style_layout(lv_obj_get_parent(obj), 0) != LV_LAYOUT_GRID) {
        obj = lv_obj_get_parent(obj);
    }
    if (!obj || !lv_obj_get_parent(obj)) return a.y2;
    /* A row of a list (the Wi-Fi networks, the Bluetooth devices): the rows under it are the list's, not its
     * notes: with them a step onto the list took the page down to that row at its top, the rows over it gone */
    if (controls_in(obj) > 1) return a.y2;

    lv_obj_t  *g      = lv_obj_get_parent(obj);
    int        first  = lv_obj_get_style_grid_cell_row_pos(obj, 0);
    int        last   = first + lv_obj_get_style_grid_cell_row_span(obj, 0) - 1;
    int        next   = 64;        /* the next row with a control; a card has at most 64 (row_pool) */
    lv_coord_t bottom = a.y2;

    for (uint32_t i = 0; i < lv_obj_get_child_cnt(g); i++) {
        lv_obj_t *c = lv_obj_get_child(g, i);
        int       r = lv_obj_get_style_grid_cell_row_pos(c, 0);

        if (r > last && r < next && controls_in(c)) next = r;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(g); i++) {
        lv_obj_t *c = lv_obj_get_child(g, i);
        int       r = lv_obj_get_style_grid_cell_row_pos(c, 0);
        lv_area_t ca;

        if (r >= first && r < next && !lv_obj_has_flag(c, LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_get_coords(c, &ca);
            bottom = LV_MAX(bottom, ca.y2);
        }
    }
    return bottom;
}

/* MFK focus: bring the whole row into view, with a margin (the default
 * scroll-on-focus left rows at the bottom edge half hidden), and its notes under it */
static void focus_cb(lv_group_t *g) {
    lv_obj_t *obj = lv_group_get_focused(g);

    voice_focus_cb(g);      /* spoken feedback: the row's name and value */
    focus_row_label(obj);
    if (!page || !obj || !lv_obj_has_flag(page, LV_OBJ_FLAG_SCROLLABLE)) {
        return;
    }
    lv_area_t  a, p;
    lv_coord_t margin = 24;

    lv_obj_update_layout(page);

    /* Rows without controls above the first or below the last one (status
     * lines, card ends) would never come into view: show the page ends */
    if (reachable_end(g, false) == obj) {   /* also the only one while the page is built */
        lv_obj_scroll_to_y(page, 0, LV_ANIM_OFF);
        return;
    }
    lv_obj_get_coords(obj, &a);
    lv_obj_get_coords(page, &p);

    lv_coord_t dy = 0;  /* how far the rows move, down when > 0 */

    if (reachable_end(g, true) == obj) {
        dy = -lv_obj_get_scroll_bottom(page);
    } else {
        /* The rows without a control under it come into view with it: 24 px under a control
         * left a status line in a font with tall lines (DejaVu, VISION's), or on two lines, cut
         * at the page's bottom edge (#82) */
        lv_coord_t bottom = LV_MAX(a.y2 + margin, notes_bottom(obj) + 4);

        if (bottom > p.y2) {
            dy = p.y2 - bottom;
        } else if (a.y1 - margin < p.y1) {
            dy = p.y1 - (a.y1 - margin);
        }
    }
    /* The control itself stays in view: Wireless ends more than a page under the Tailscale
     * switch, the last control the knob reaches while Tailscale is off (Funnel and Log out
     * disabled), and the page's end took the switch off the top */
    if (a.y1 + dy < p.y1 + 8) dy = p.y1 + 8 - a.y1;
    dy = LV_CLAMP(-LV_MAX(lv_obj_get_scroll_bottom(page), 0), dy, LV_MAX(lv_obj_get_scroll_top(page), 0));
    if (dy) lv_obj_scroll_by(page, 0, dy, LV_ANIM_OFF);
}

static void grid_delete() {
    if (page) {
        lv_group_focus_cb_t cb = lv_group_get_focus_cb(keyboard_group);

        observers.clear();     /* their controls go with the page */
        key_choices.clear();
        mic_updown_choice = NULL;
        lv_group_set_editing(keyboard_group, false);
        /* Not while the rows go: the focus steps back over them and focus_cb() would colour
         * a row label already deleted (Settings opened again on the theme, then a tab) */
        lv_group_set_focus_cb(keyboard_group, NULL);
        wl_menu_back = NULL;   /* the menu belongs to this page, including any pending confirmation */
        wl_menu_close();
        lv_obj_del(page);
        lv_group_set_focus_cb(keyboard_group, cb);
        page = NULL;
        grid = NULL;
        focus_label = NULL;
    }
}

/* The page again from nothing */
static void grid_create() {
    grid_delete();
    card_n = 0;
    page = lv_obj_create(dialog.obj);
    lv_obj_set_size(page, DIALOG_W - RAIL_W - 14, DIALOG_H - 8);
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_text_color(page, TC(text), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(page, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(page, 6, 0);
    lv_obj_set_style_pad_row(page, 8, 0);
    lv_obj_set_style_pad_bottom(page, 40, 0);   /* room under the last row */
    lv_obj_set_style_text_font(page, SF(22), 0);  /* dialogs use 36 */

    lv_obj_align(page, LV_ALIGN_RIGHT_MID, -4, 0);   /* right of the rail */
}

/* Station: callsign, QTH locator and the weather's place, edited with the on-screen keyboard */

#define ST_CALLSIGN 1
#define ST_QTH      2
#define ST_PLACE    3
#define ST_WF_USER  4
#define ST_WF_PASS  5
#define ST_RP       6       /* the repeater's: from here on, in node_item_t's order */

static bool readiness_open;   /* focus the requested row as the page is built */
static int st_kbd;  /* field being edited on General */
static int st_back; /* the repeater's field just edited: the page built again comes back to it, far down as it is */

/* The place typed for the weather: degrees or a locator (meteo_place_parse()), or nothing. A place typed is the one
 * the weather is for (Weather from: Typed); none typed, where the radio is again */
static void weather_place_edit(lv_obj_t *text) {
    char place[METEO_PLACE_MAX];

    /* the digits and signs of degrees, N S E W, the letters of a locator (A to X) */
    lv_textarea_set_accepted_chars(text, "0123456789.,;+- ABCDEFGHIJKLMNOPQRSTUVWXabcdefghijklmnopqrstuvwx");
    lv_textarea_set_max_length(text, METEO_PLACE_MAX - 1);
    lv_textarea_set_placeholder_text(text, "50.85, 4.35 or JO20ft");
    param_t_get(cfg_meteo_place, place, sizeof(place));
    textarea_window_set(place);
}

static bool weather_place_save(const char *val) {
    char   v[METEO_PLACE_MAX];
    double lat, lon;
    size_t n;

    snprintf(v, sizeof(v), "%s", val + strspn(val, " "));
    for (n = strlen(v); n && v[n - 1] == ' '; n--) v[n - 1] = 0;
    if (v[0] && !meteo_place_parse(v, &lat, &lon)) {
        msg_update_text_fmt("Not a place: degrees (50.85, 4.35) or a locator (JO20ft)");
        return false;
    }
    cfg_sm.p_meteo_place.set(v);
    if (v[0])
        cfg_sm.p_meteo_from.set(METEO_FROM_TYPED);
    else if (cfg_sm.p_meteo_from.get() == METEO_FROM_TYPED)
        cfg_sm.p_meteo_from.set(METEO_FROM_RADIO);
    return true;
}

/* The keyboard gets all the keys: the page is built again when it closes */
static bool st_kbd_close() {
    st_back = st_kbd >= ST_RP ? st_kbd : 0;
    st_kbd = 0;
    textarea_window_close();
    make_general_page();
    st_back = 0;
    return true;
}

static bool st_kbd_ok() {
    const char *val = textarea_window_get();
    if (st_kbd >= ST_RP) {
        const char *err = node_set((node_item_t)(st_kbd - ST_RP), val);
        if (err) {
            msg_update_text_fmt("%s", _(err));
            return false;
        }
        return st_kbd_close();
    }
    if (st_kbd == ST_WF_USER || st_kbd == ST_WF_PASS) {
        const char *err = wfview_set_login(st_kbd == ST_WF_PASS, val);
        if (err) {
            msg_update_text_fmt("%s", err);
            return false;
        }
        return st_kbd_close();
    }
    bool        ok  = st_kbd == ST_CALLSIGN ? station_callsign_save(val)
                    : st_kbd == ST_PLACE    ? weather_place_save(val)
                                            : station_qth_save(val);

    return ok && st_kbd_close();
}

/* The repeater's settings as they are, except the password, which is never shown: typed anew */
static void rp_edit(node_item_t item, lv_obj_t *field) {
    node_conf_t c;
    char        tg[16];

    node_settings(&c);
    switch (item) {
        case NODE_SET_REFLECTOR:
            lv_textarea_set_max_length(field, NODE_HOST_MAX);
            lv_textarea_set_placeholder_text(field, "Name or address, :port if not 5300");
            textarea_window_set(c.reflector);
            break;
        case NODE_SET_CALLSIGN:
            lv_textarea_set_max_length(field, NODE_CALL_MAX);
            lv_textarea_set_placeholder_text(field, "Empty: the station's callsign");
            textarea_window_set(c.callsign);
            break;
        case NODE_SET_TALKGROUP:
            textarea_window_digits();
            lv_textarea_set_max_length(field, 10);
            snprintf(tg, sizeof(tg), "%u", (unsigned)c.talkgroup);
            textarea_window_set(c.talkgroup ? tg : "");
            break;
        case NODE_SET_PASSWORD:
            lv_textarea_set_max_length(field, NODE_PASS_MAX);
            lv_textarea_set_password_mode(field, true);
            lv_textarea_set_placeholder_text(field, "Empty: a certificate");
            break;
    }
}

static void st_kbd_open_cb(lv_event_t *e) {
    st_kbd = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(e));
    lv_group_remove_all_objs(keyboard_group);
    textarea_window_open(st_kbd_ok, st_kbd_close);
    if (st_kbd >= ST_RP) {
        rp_edit((node_item_t)(st_kbd - ST_RP), textarea_window_text());
    } else if (st_kbd == ST_WF_USER || st_kbd == ST_WF_PASS) {
        lv_obj_t *field = textarea_window_text();
        lv_textarea_set_max_length(field, WF_MAX);
        if (st_kbd == ST_WF_PASS) {
            lv_textarea_set_password_mode(field, true);
            lv_textarea_set_placeholder_text(field, "Password (8-16)");
        } else {
            lv_textarea_set_placeholder_text(field, "User name (1-16)");
            textarea_window_set(wfview_read().user);
        }
    } else if (st_kbd == ST_CALLSIGN) {
        station_callsign_edit(textarea_window_text());
    } else if (st_kbd == ST_PLACE) {
        weather_place_edit(textarea_window_text());
    } else {
        station_qth_edit(textarea_window_text());
    }
}

static lv_timer_t *wv_timer;   /* the TCI client status on General */

static void wv_timer_cb(lv_timer_t *t) {
    wv_update();
}

static lv_obj_t *band_region_dd;     /* the band plan's row, while the page has it */

static void st_delete_cb(lv_event_t *e) {
    band_region_dd = NULL;
    if (st_kbd || wl_kbd) {
        st_kbd = 0;
        wl_kbd = false;
        textarea_window_close();
    }
    if (wv_timer) {
        lv_timer_del(wv_timer);
        wv_timer = NULL;
    }
}

static uint8_t make_station_row(uint8_t row, const char *label, const char *val, int which) {
    wl_row_label(row, label);

    lv_obj_t *obj = wl_button(row, val[0] ? val : "-", st_kbd_open_cb);
    lv_obj_set_size(obj, 150, ROW_H - 4);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_user_data(obj, (void *)(intptr_t)which);
    if ((readiness_open && which == ST_CALLSIGN) || which == st_back) lv_group_focus_obj(obj);
    return row + 1;
}

/* The band plan: IARU Region 1, 2 or 3, or the US sub-bands of a licence class; Auto names the region it takes.
 * Four cells wide, out to the left of the column (the dropdowns run right to left, flat_ctl()): "Auto (Region 2)"
 * was cut in three */
static std::string band_region_options() {
    std::string options = "Auto (" + std::string(band_plan_name(band_plan_auto(NULL, NULL, 0))) + ")";

    for (int i = BP_PLAN_AUTO + 1; i < BP_PLAN_COUNT; i++)
        options += std::string("\n") + band_plan_name(i);
    return options;
}

static uint8_t make_band_region(uint8_t row) {
    wl_row_label(row, "Band plan");
    band_region_dd = row_choice(row, 1, 1, SMALL_4, band_region_options().c_str(), cfg_sm.p_band_region.get(),
                                int_choice_cb, &cfg_sm.p_band_region);
    return row + 1;
}

/* The country the radio is used in (countries.h): "-" for none, then the countries in the language's alphabetical
 * order. Auto in the band plan goes by it when the GPS and the locator do not tell: the band plan's row names the
 * region it takes now. All six cells wide and at the zone's size: the longer names fit, and the list opens with room
 * to the right */
static void country_cb(lv_event_t *e) {
    uint16_t         i = lv_dropdown_get_selected(lv_event_get_target(e));
    const country_t *c = i ? country_sorted(i - 1) : NULL;

    country_save(c ? c->cc : "");
    if (band_region_dd) {
        lv_dropdown_set_options(band_region_dd, band_region_options().c_str());
        lv_dropdown_set_selected(band_region_dd, cfg_sm.p_band_region.get());
    }
}

static uint8_t make_country(uint8_t row) {
    std::string options = "-";
    char        cc[3];
    lv_obj_t   *dd;

    for (int i = 0; i < countries_n(); i++)
        options += std::string("\n") + country_name(country_sorted(i));
    wl_row_label(row, "Country");
    dd = row_choice(row, 1, 1, SMALL_6, "-", 0, country_cb, NULL);
    lv_obj_set_style_text_font(dd, &sony_22, 0);
    lv_obj_set_style_text_font(lv_dropdown_get_list(dd), SF(22), 0);
    (lv_dropdown_set_options)(dd, options.c_str());     /* the names are in the language already: past i18n_hook.h */
    lv_dropdown_set_selected(dd, country_sorted_index(country_code(cc)) + 1);
    return row + 1;
}

/* Where APP > Weather, its notices and the web Weather page ask the weather for (meteo.h): where the radio is (its GPS,
 * the phone's, the QTH locator), the QTH locator whatever the GPS says, or the place typed on the row below. Four cells
 * wide, out to the left as the band plan's. Then Units, metric or US for the whole radio (#442, #397), and Weather
 * units, the units the three show it in while Units is Per app (#315) */
static uint8_t make_weather(uint8_t row) {
    char place[METEO_PLACE_MAX];

    wl_row_label(row, "Weather from");
    row_choice(row++, 1, 1, SMALL_4, " Auto \n Locator \n Typed ", cfg_sm.p_meteo_from.get(), int_choice_cb,
               &cfg_sm.p_meteo_from);
    param_t_get(cfg_meteo_place, place, sizeof(place));
    wl_row_label(row, "Weather place");

    /* degrees take the band plan's width, out to the left of the column */
    lv_obj_t *obj = wl_button(row, place[0] ? place : "-", st_kbd_open_cb);
    lv_obj_set_size(obj, SMALL_4, ROW_H - 4);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_END, 1, 1, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_user_data(obj, (void *)(intptr_t)ST_PLACE);
    row++;

    wl_row_label(row, "Units");
    row_choice(row++, 1, 1, SMALL_4, " Per app \n Metric \n US ", cfg_sm.p_units.get(), int_choice_cb, &cfg_sm.p_units);
    wl_row_label(row, "Weather units");
    row_choice(row++, 1, 1, SMALL_4, " Metric \n US ", cfg_sm.p_meteo_units.get(), int_choice_cb,
               &cfg_sm.p_meteo_units);
    return row;
}

/* The first-start guide again (first_start.c): Settings gives way to it once this press is over, its window going with
 * the press's own object */
static void guide_open(void *arg) {
    main_screen_start_app(ACTION_APP_FIRST_START);
}

static void guide_cb(lv_event_t *e) {
    lv_async_call(guide_open, NULL);
}

// Only the built-ins have fixed positions. Keep user names out of the translation hook.
static constexpr struct BandGroupChoice {
    const char *label, *value;
} band_group_choices[] = {
    {N_("Default (no filter)"), ""},
    {N_("None"), BandParamsTable::GROUP_NONE},
    {N_("All"), BandParamsTable::GROUP_ALL},
};

static void band_key_group_cb(lv_event_t *e) {
    lv_obj_t *dd = lv_event_get_target(e);
    uint16_t index = lv_dropdown_get_selected(dd);
    if (index < std::size(band_group_choices)) {
        cfg_sm.p_band_key_group.set(band_group_choices[index].value);
        return;
    }
    char text[17] = {};
    lv_dropdown_get_selected_str(dd, text, sizeof(text));
    cfg_sm.p_band_key_group.set(text);
}

static uint8_t make_band_key_group(uint8_t row) {
    // Keep a selected name visible even after a web edit removes its last band.
    const std::string current = cfg_sm.p_band_key_group.get();
    std::set<std::string> groups{current};
    BandParamsTable::KeyRows saved;
    if (BandParamsTable::key_rows(saved)) {
        for (const auto &entry : saved) {
            const auto &s = entry.second.group;
            if (SettingsManager::band_key_group_validate(s) == s) groups.insert(s);
        }
    }
    std::string options;
    uint16_t index = 0, selected = 0;
    for (const auto &choice : band_group_choices) {
        groups.erase(choice.value);
        if (current == choice.value) selected = index;
        if (index) options += '\n';
        options += _(choice.label);
        ++index;
    }
    for (const auto &name : groups) {
        if (current == name) selected = index;
        options += "\n" + name;
        ++index;
    }
    wl_row_label(row, "Band group");
    lv_obj_t *dd = row_choice(row, 1, 1, SMALL_6, "-", 0, band_key_group_cb, NULL);
    lv_obj_set_style_text_font(dd, &sony_22, 0);
    lv_obj_set_style_text_font(lv_dropdown_get_list(dd), SF(22), 0);
    (lv_dropdown_set_options)(dd, options.c_str());
    lv_dropdown_set_selected(dd, selected);
    return row + 1;
}

static uint8_t make_station(uint8_t row) {
    wl_row_label(row, "First-start guide");

    lv_obj_t *obj = wl_button(row, "Start", guide_cb);   /* as wide as the callsign's, under it */
    lv_obj_set_size(obj, 150, ROW_H - 4);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, row++, 1);

    row = make_station_row(row, "Callsign", params.callsign.x, ST_CALLSIGN);
    row = make_station_row(row, "QTH locator", params.qth.x, ST_QTH);
    row = make_country(row);
    row = make_band_region(row);
    row = make_weather(row);
    /* The switches in the card's own second column: make_param_switch places them in the
     * seven-column template, past the end of this two-column one */
    /* A and B each on their own band: the VFO key brings the other one's band back */
    wl_row_label(row, "Independent VFOs");
    param_switch(row++, 1, 1, SMALL_3, cfg_sm.p_indep_vfo);
    /* The knob turned into another band plan segment: CW there, SSB in the phone part */
    wl_row_label(row, "Mode from band plan");
    param_switch(row++, 1, 1, SMALL_3, cfg_sm.p_mode_from_plan);
    row = make_band_key_group(row);
    wl_row_label(row, "Band keys follow current mode");
    param_switch(row++, 1, 1, SMALL_3, cfg_sm.p_band_key_mode);
    wl_row_label(row, "Main dial follows mode");
    param_switch(row++, 1, 1, SMALL_3, cfg_sm.p_dial_follow_mode);
    wl_row_label(row, "RTTY, WeFax, NavTex on current dial");
    param_switch(row++, 1, 1, SMALL_3, cfg_sm.p_decoder_open_here);
    lv_obj_add_event_cb(grid, st_delete_cb, LV_EVENT_DELETE, NULL);
    return row;
}

/* Audio: microphone, VOX, AGC */

static param_slider_t hmic_slider      = {&cfg_sm.p_hmic, 0, 50, 1, "%i"};
static param_slider_t imic_slider      = {&cfg_sm.p_imic, 0, 50, 1, "%i"};
static param_slider_t moni_slider      = {&cfg_sm.p_moni, 0, 100, BOARD_MONI_STEP, "%i"};
static param_slider_t vox_gain_slider  = {&cfg_sm.p_vox_gain, 0, 100, 1, "%i"};
static param_slider_t vox_ag_slider    = {&cfg_sm.p_vox_ag, 0, 100, 1, "%i"};
static param_slider_t vox_delay_slider = {&cfg_sm.p_vox_delay, 100, 2000, 50, "%i ms"};
static param_slider_t agc_knee_slider  = {&cfg_sm.p_agc_knee, -100, 0, 1, "%i dB"};
static param_slider_t agc_slope_slider = {&cfg_sm.p_agc_slope, 0, 10, 1, "%i dB"};
static param_slider_t smeter_cal_slider = {&cfg_sm.p_band_smeter_cal, -40, 40, 1, "%+i dB"};
static param_slider_t snap_hold_slider = {&cfg_sm.p_spot_snap_hold, 0, 5, 1, "%i"};
static param_slider_t snap_slow_slider = {&cfg_sm.p_spot_snap_slow, 1, 5, 1, "%i"};
static param_slider_t accel_onset_slider = {&cfg_sm.p_freq_accel_onset, 1, 5, 1, "%i"};
static param_slider_t wf_speed_slider = {&cfg_sm.p_waterfall_speed, 1, 5, 1, "%i"};
static param_slider_t spectrum_height_slider = {&cfg_sm.p_spectrum_height, 60, 160, 4, "%i px"};
static param_slider_t textlog_mb_slider = {&cfg_sm.p_textlog_mb, 1, 100, 1, "%i MB"};

/* The bands of smeter_parts by name, "40m CW and 40m SSB" on 40 m (#125) */
static std::string smeter_parts_names(const std::vector<BandInfo> &parts) {
    std::string names;

    for (size_t i = 0; i < parts.size(); i++) {
        names += i == 0 ? "" : i + 1 < parts.size() ? ", " : " and ";
        names += parts[i].name;
    }
    return names;
}

/* S-meter cal, when its editing starts: what it is for, before the reading drifts from the truth.
 * Built as the cluster alert (theme roles, popup radius, sony_18 title), framed in the error colour */
static lv_obj_t   *smeter_warn;
static lv_timer_t *smeter_warn_timer;

static void smeter_warn_close(lv_timer_t *t) {
    if (smeter_warn) {
        lv_obj_del(smeter_warn);
        smeter_warn = NULL;
    }
    smeter_warn_timer = NULL;
}

extern "C" void smeter_warn_show(void) {   /* not static: the UI harness shows it in every theme */
    lv_obj_t *l;

    if (smeter_warn) {
        return;
    }
    smeter_warn = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(smeter_warn);
    lv_obj_set_size(smeter_warn, 560, LV_SIZE_CONTENT);
    lv_obj_align(smeter_warn, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(smeter_warn, TC(popup), 0);
    lv_obj_set_style_bg_opa(smeter_warn, 240, 0);
    lv_obj_set_style_border_color(smeter_warn, TC(err), 0);
    lv_obj_set_style_border_width(smeter_warn, 3, 0);
    lv_obj_set_style_radius(smeter_warn, theme_shape.radius_popup, 0);
    lv_obj_set_style_pad_all(smeter_warn, 14, 0);
    lv_obj_set_style_pad_row(smeter_warn, 8, 0);
    lv_obj_set_flex_flow(smeter_warn, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(smeter_warn, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    l = lv_label_create(smeter_warn);
    lv_obj_set_style_text_font(l, &sony_18, 0);
    lv_obj_set_style_text_color(l, TC(err), 0);
    lv_label_set_text(l, "S-METER CALIBRATION");

    l = lv_label_create(smeter_warn);
    lv_obj_set_width(l, lv_pct(100));
    lv_obj_set_style_text_font(l, &sony_24, 0);
    lv_obj_set_style_text_color(l, TC(text), 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    /* On 40 m and 20 m the cal goes to both parts, and the panel names them, as Measure's line (#125) */
    std::vector<BandInfo> parts = SettingsManager::smeter_parts(cfg_sm.p_band_smeter_cal.context_id());
    std::string           band  = parts.size() > 1 ? smeter_parts_names(parts) : "this band";

    lv_label_set_text_fmt(l, "For %s only. Feed -73 dBm and set the reading to S9 on each band you use.",
                          band.c_str());

    smeter_warn_timer = lv_timer_create(smeter_warn_close, 5000, NULL);
    lv_timer_set_repeat_count(smeter_warn_timer, 1);
}

static void smeter_cal_warn_cb(lv_event_t *e) {
    lv_obj_t   *obj = lv_event_get_target(e);
    lv_indev_t *in  = lv_indev_get_act();
    bool        pointer = in && lv_indev_get_type(in) == LV_INDEV_TYPE_POINTER;
    lv_group_t *g   = (lv_group_t *)lv_obj_get_group(obj);

    /* Touch: pressing it changes it. Knob: the press that starts editing focuses it in edit
     * mode (it sends no PRESSED; the press that ends editing does) */
    if ((lv_event_get_code(e) == LV_EVENT_PRESSED && pointer) ||
        (lv_event_get_code(e) == LV_EVENT_FOCUSED && g && lv_group_get_editing(g))) {
        smeter_warn_show();
    }
}

static uint8_t make_param_slider(uint8_t row, const char *label, param_slider_t *p) {
    lv_obj_t *obj;

    wl_row_label(row, label);
    /* As the other sliders: the right half, value at the right */
    obj = param_slider(row_cell(row, 4, 3, SMALL_3), SMALL_3 - 134, p);
    if (p == &smeter_cal_slider) {
        lv_obj_add_event_cb(obj, smeter_cal_warn_cb, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(obj, smeter_cal_warn_cb, LV_EVENT_FOCUSED, NULL);
    }

    return row + 1;
}

/* Waterfall 3D: its settings under it while it is on, the page again after the switch as for Mode. Under Amber Trey,
 * whose display covers the waterfall and draws no 3D (waterfall_view.c), the switch off and greyed and nothing under
 * it; the setting is kept for the other themes */
static lv_obj_t *wf_3d_sw;
static param_slider_t wf_3d_depth_slider = {&cfg_sm.p_wf_3d_depth, 8, 64, 4, "%i traces"};
static param_slider_t wf_3d_tilt_slider  = {&cfg_sm.p_wf_3d_tilt, 0, 10, 1, "%i"};
static param_slider_t wf_3d_floor_slider = {&cfg_sm.p_wf_3d_floor, 0, 40, 2, "%i"};
static param_slider_t wf_3d_range_slider = {&cfg_sm.p_wf_3d_range, 20, 60, 5, "%i dB"};

static void wf_3d_page(void *arg) {
    if (!page) {
        return;
    }
    make_display_page();
    lv_group_focus_obj(wf_3d_sw);
}

static void wf_3d_cb(lv_event_t *e) {
    lv_async_call(wf_3d_page, NULL);
}

static uint8_t make_wf_3d(uint8_t row) {
    wl_row_label(row, "3D");
    wf_3d_sw = param_switch(row++, 4, 3, SMALL_3, cfg_sm.p_wf_3d);
    lv_obj_add_event_cb(wf_3d_sw, wf_3d_cb, LV_EVENT_VALUE_CHANGED, NULL);
    if (theme_amber) {
        lv_obj_clear_state(wf_3d_sw, LV_STATE_CHECKED);
        lv_obj_add_state(wf_3d_sw, LV_STATE_DISABLED);
    } else if (cfg_sm.p_wf_3d.get()) {
        row = make_param_choice(row, "3D colours", " Strength \n Waterfall \n Blue ", cfg_sm.p_wf_3d_colors);
        row = make_param_slider(row, "3D depth", &wf_3d_depth_slider);
        row = make_param_slider(row, "3D tilt", &wf_3d_tilt_slider);
        row = make_param_slider(row, "3D floor", &wf_3d_floor_slider);
        row = make_param_slider(row, "3D range", &wf_3d_range_slider);
        row = make_param_switch(row, "3D peaks", cfg_sm.p_wf_3d_peak);
        row = make_param_choice(row, "3D glide", " Off \n 30/s \n 20/s \n 15/s ", cfg_sm.p_wf_3d_glide);
        if (!(radio_caps() & HW_CAP_PSD)) {     /* the close-up needs the IQ: not on the X6200 */
            row = make_param_choice(row, "Close-up", " Off \n 2 kHz \n 5 kHz \n 10 kHz ", cfg_sm.p_wf_closeup);
        }
    }
    return row;
}

/* The microphone input: Audio > MICROPHONE (p_mic) and the walkie's own (p_walkie_mic).
 * Same order as radio_mic_builtin, radio_mic_handle, radio_mic_auto. */
static uint8_t make_mic(uint8_t row, const char *label, ParamInt &param) {
    wl_row_label(row, label);
    lv_obj_t *input = row_choice(row, 4, 3, SMALL_3, " Built-in \n Hand \n Auto ", param.get(), int_choice_cb, &param);
    if (readiness_open) lv_group_focus_obj(input);
    return row + 1;
}

/* Time zone: applied at once (clock_tz_set, clock_zones) */

static void zone_update_cb(lv_event_t *e) {
    time_t now = time(NULL);

    clock_tz_set(lv_dropdown_get_selected(lv_event_get_target(e)));
    localtime_r(&now, &dt_tm);
    dt_show();
}

static uint8_t make_zone(uint8_t row) {
    lv_obj_t    *obj;
    std::string  options;

    for (size_t i = 0; i < clock_zones_n; i++) {
        options += std::string(i ? "\n " : " ") + clock_zones[i].label + " ";
    }
    wl_row_label(row, "Zone");
    obj = row_choice(row, 1, 3, 270, options.c_str(), clock_zone_now(), zone_update_cb, NULL);
    lv_obj_set_style_text_font(obj, &sony_22, 0);   /* the long zone names fit at this size only */
    lv_obj_set_style_text_font(lv_dropdown_get_list(obj), SF(22), 0);

    return row + 1;
}

static void bat_10w_cb(lv_event_t *e) {
    lv_obj_t *sw = lv_event_get_target(e);

    if (!lv_obj_has_state(sw, LV_STATE_CHECKED)) {
        cfg_sm.p_bat_10w.set(false);
        return;
    }
    /* Leave both the switch and the saved value off until explicitly confirmed. */
    lv_obj_clear_state(sw, LV_STATE_CHECKED);
    wl_tab = "General";
    wl_menu_open("Only for a modified battery pack", {
        {"Cancel", "", nullptr},
        {"Enable 10 W", "", [sw] {
            cfg_sm.p_bat_10w.set(true);
            lv_obj_add_state(sw, LV_STATE_CHECKED);
        }},
    });
}

static void network_gps_cb(lv_event_t *e) {
    /* Port events carry the switch as user data. The switch itself uses the current port. */
    lv_obj_t *sw   = (lv_obj_t *)lv_event_get_user_data(e);
    lv_obj_t *obj  = lv_event_get_target(e);
    int       port = sw ? lv_spinbox_get_value(obj) : gps_network_port();

    if (!sw)
        sw = obj;

    if (!gps_network_set(lv_obj_has_state(sw, LV_STATE_CHECKED), port)) {
        lv_obj_clear_state(sw, LV_STATE_CHECKED);
        msg_update_text_fmt("Could not start network GPS");
    }
}

static param_slider_t rp_limit_slider = {&cfg_sm.p_repeater_limit, 30, 300, 30, "%i s"};
static param_slider_t rp_id_slider    = {&cfg_sm.p_repeater_id_min, 0, 120, 5, "%i min"};

/* One of the repeater's settings: its value beside the button that edits it, a long name on two lines */
static uint8_t make_repeater_row(uint8_t row, const char *label, node_item_t item, const char *val) {
    bool wide = lv_txt_get_width(val, strlen(val), wl_note_font(), 0, LV_TEXT_FLAG_NONE) > SMALL_3;

    make_station_row(row, label, "Edit", ST_RP + item);
    lv_label_set_text(wide ? wl_note_list(row) : wl_note(row), val);
    return row + 1;
}

static uint8_t make_repeater(uint8_t row) {
    std::string tones = _("Off");
    char        tg[16], hz[16];
    int         tone = 0;
    node_conf_t c;

    node_settings(&c);
    /* All six cells wide and at the zone's size: what the radio does is in the list itself */
    wl_row_label(row, "Repeater");
    rp_mode = row_choice(row++, 1, 6, SMALL_6,
                         "Off\nTransmit, from the reflector\nReceive, to the reflector\nSimplex, both in turn",
                         node_mode(), rp_mode_cb, NULL);
    lv_obj_set_style_text_font(rp_mode, &sony_22, 0);
    lv_obj_set_style_text_font(lv_dropdown_get_list(rp_mode), SF(22), 0);

    wl_row_label(row, "Status");
    rp_text = wl_label(grid, wl_note_font(), theme_hex(TC_text), 0);
    lv_obj_set_width(rp_text, SMALL_6);
    lv_label_set_long_mode(rp_text, LV_LABEL_LONG_WRAP);
    lv_obj_set_grid_cell(rp_text, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row++, 1);

    row = make_repeater_row(row, "Reflector", NODE_SET_REFLECTOR, c.reflector[0] ? c.reflector : "Not set");
    wl_row_label(row, "Reflector's CA");
    lv_obj_set_width(wl_button(row, "Show", rp_ca_cb), 150);      /* below the other rows' Edit */
    rp_ca = wl_note(row++);
    row = make_repeater_row(row, "Node callsign", NODE_SET_CALLSIGN, c.callsign[0] ? c.callsign : "The station's");
    snprintf(tg, sizeof(tg), "%u", (unsigned)c.talkgroup);
    row = make_repeater_row(row, "Talkgroup", NODE_SET_TALKGROUP, c.talkgroup ? tg : "Not set");
    row = make_repeater_row(row, "Password", NODE_SET_PASSWORD, c.password[0] ? "Password set" : "None: a certificate");

    row = make_param_slider(row, "TX time limit", &rp_limit_slider);
    row = make_param_slider(row, "CW ID every, 0 none", &rp_id_slider);
    for (int i = 0; i < ctcss_count(); i++) {
        snprintf(hz, sizeof(hz), "\n%d.%d Hz", ctcss_tone(i) / 10, ctcss_tone(i) % 10);
        tones += hz;
        if (ctcss_tone(i) == cfg_sm.p_link_ctcss.get()) tone = i + 1;
    }
    wl_row_label(row, "CTCSS tone, FM");
    row_choice(row, 1, 3, SMALL_3, tones.c_str(), tone, rp_tone_cb, NULL);
    return row + 1;
}

static void make_general_page() {
    time_t  now = time(NULL);
    uint8_t row;

    grid_create();
    dt_tm = *localtime(&now);

    row = card_begin("STATION", col_station);
    row = make_station(row);
    card_end(row);

    row = card_begin("DATE / TIME", col_datetime);
    row = make_dt_row(row, "Date", 0);
    row = make_dt_row(row, "Time", 3);
    row = make_zone(row);
    wl_row_label(row, "12-hour clock");     /* the clock at the top right as 1:05 PM (#54) */
    bool_switch(row++, 3, 1, 100, &params.clock_12h);    /* the 100 px column of col_datetime */
    card_end(row);

    row = card_begin("NETWORK GPS");
    wl_row_label(row, "GPS from network");
    lv_obj_t *sw = row_switch(row, 1, 3, SMALL_3, gps_network_enabled(), network_gps_cb, NULL);
    lv_label_set_text(wl_note(row++), "Position only");
    wl_row_label(row, "NMEA TCP port");
    lv_obj_t *port = row_spin(row++, 4, 3, SMALL_3, gps_network_port(), 1, 65535, 5);
    lv_obj_add_event_cb(port, network_gps_cb, LV_EVENT_VALUE_CHANGED, sw);
    card_end(row);

    row = card_begin("CONTROLS");
    row = make_freq_accel(row);
    row = make_param_slider(row, "Accel. onset", &accel_onset_slider);
    row = make_charger(row);
    wl_row_label(row, "10 W - modified pack only");
    row_switch(row++, 4, 3, SMALL_3, cfg_sm.p_bat_10w.get(), bat_10w_cb, NULL);
    row = make_param_slider(row, "Per band S-meter cal", &smeter_cal_slider);
    row = make_tx_shift(row);
    /* The Walkie Talkie portrait screen: on at once (walkie.c follows the setting), Settings closes */
    row = make_param_switch(row, "Walkie Talkie", cfg_sm.p_walkie);
    card_end(row);

    row = card_begin("TRANSVERTERS");
    row = make_transverters(row);
    card_end(row);

    row = card_begin("QO-100");
    row = make_qo100(row);
    card_end(row);

#ifdef BOARD_X6200
    /* Xiegu's WR12 on the HOST port: 54 MHz-1 GHz to receive; the band keys and the band plan follow it at once
     * (screen_main.c), and the radio drives the WR12 while it is on (wr12.c, radio.c, #134) */
    row = card_begin("WR12 RECEIVER");
    wl_row_label(row, "WR12 on HOST");
    param_switch(row, 1, 3, SMALL_3, cfg_sm.p_wr12);
    lv_label_set_text(wl_note(row), "54 MHz-1 GHz, receive only");
    card_end(row + 1);
#endif

    row = card_begin("TCI SERVER");
    row = make_tci(row);
    card_end(row);

    row = card_begin("WFVIEW SERVER");
    wl_row_label(row, "Server");
    wf_switch = bt_switch_cell(row, 1, wfview_read().enabled, wf_power_cb);
    lv_label_set_text(wl_note(row), "UDP 50001-50003\nTrusted LAN only");
    row = make_station_row(row + 1, "User name", "Edit", ST_WF_USER);
    wf_user = wl_note_list(row - 1);
    row = make_station_row(row, "Password", "Change", ST_WF_PASS);
    wf_password = wl_note(row - 1);
    card_end(row);

    row = card_begin("HAMLIB NET RIGCTL");
    wl_row_label(row, "Dial and mode");
    bt_switch_cell(row, 1, cfg_sm.p_rigctl.get(), rigctl_power_cb);
    lv_label_set_text_fmt(wl_note(row), "TCP %d\nNo login", RIGCTL_PORT);
    card_end(row + 1);

    row = card_begin("BROWSER REMOTE");
    row = make_remote(row);
    card_end(row);

    row = card_begin("SVXLINK REPEATER");
    row = make_repeater(row);
    card_end(row);
    wv_update();
    wv_timer = lv_timer_create(wv_timer_cb, 1000, NULL);   /* deleted by st_delete_cb */

    /* The keyboard modes' text on the card, a file a day (digi_textlog.c, #55); past the limit the oldest day goes */
    row = card_begin("TEXT LOG");
    wl_row_label(row, "Keyboard modes");
    param_switch(row, 1, 3, SMALL_3, cfg_sm.p_textlog);
    lv_label_set_text(wl_note(row), "PSK, Olivia, JTTY, RTTY: web Logs page");
    row = make_param_slider(row + 1, "Size limit", &textlog_mb_slider);
    card_end(row);
}

/* The Walkie Talkie screen: on (Settings closes, the portrait screen comes up), its knob, its mic, its scope */
static void make_walkie_page() {
    grid_create();

    uint8_t row = card_begin("WALKIE TALKIE");
    row = make_param_switch(row, "Walkie Talkie", cfg_sm.p_walkie);
    row = make_param_switch(row, "Main knob steps channels", cfg_sm.p_walkie_mem);
    row = make_mic(row, "Microphone", cfg_sm.p_walkie_mic);
    /* A small waterfall where the bandscope is (#302): walkie.c looks at it ten times a second */
    row = make_param_switch(row, "Mini waterfall", cfg_sm.p_walkie_wf);
    card_end(row);
}

/* Spoken feedback (voice.cpp). A change here is spoken whatever the voice mode (voice_sure()): turning
 * the mode to Off says so, the voice chosen says hello */
static void voice_mode_cb(lv_event_t *e) {
    int_choice_cb(e);
    voice_sure();
}

static void voice_choice_cb(lv_event_t *e) {
    int_choice_cb(e);
    voice_sure();
    voice_say_lang();
}

static void voice_slider_cb(lv_event_t *e) {
    voice_sure();
}

static param_slider_t voice_rate_slider   = {&cfg_sm.p_voice_rate, 50, 150, 5, "%i%%"};
static param_slider_t voice_pitch_slider  = {&cfg_sm.p_voice_pitch, 50, 150, 5, "%i%%"};
static param_slider_t voice_volume_slider = {&cfg_sm.p_voice_volume, 50, 150, 5, "%i%%"};
static param_slider_t voice_repeat_slider = {&cfg_sm.p_voice_repeat_count, 0, 20, 1, "%i"};
static param_slider_t voice_delay_slider  = {&cfg_sm.p_voice_interrupt_delay_ms, 0, 1000, 50, "%i ms"};
static param_slider_t voice_fdelay_slider = {&cfg_sm.p_voice_freq_interrupt_delay_ms, 0, 1000, 50, "%i ms"};

static void make_voice_page() {
    static char voices[VOICES_NUM * 24];

    voices[0] = '\0';
    for (int i = 0; i < VOICES_NUM; i++) {
        if (i) strcat(voices, "\n");
        strcat(voices, voice_item[i].label);
    }

    grid_create();

    uint8_t row = card_begin("VOICE");

    /* A card image from before speech (a radio updated in place): the settings are there and kept, nothing speaks */
    if (!voice_available()) {
        row = info_row(row, "Speech", "Needs a newer card image");
    }
    wl_row_label(row, "Voice mode");
    row_choice(row, 1, 3, SMALL_3, "Off\nScreen off only\nAlways", cfg_sm.p_voice_mode.get(), voice_mode_cb,
               &cfg_sm.p_voice_mode);
    row++;
    wl_row_label(row, "Voice");
    row_choice(row, 1, 3, SMALL_3, voices, cfg_sm.p_voice_lang.get(), voice_choice_cb, &cfg_sm.p_voice_lang);
    row++;
    for (param_slider_t *p : {&voice_rate_slider, &voice_pitch_slider, &voice_volume_slider}) {
        const char *name = p == &voice_rate_slider ? "Rate" : p == &voice_pitch_slider ? "Pitch" : "Volume";
        lv_obj_t   *s;

        wl_row_label(row, name);
        s = param_slider(row_cell(row, 4, 3, SMALL_3), SMALL_3 - 134, p);
        lv_obj_add_event_cb(s, voice_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
        row++;
    }
    card_end(row);

    row = card_begin("VOICE BEHAVIOUR");
    row = make_param_switch(row, "New speech interrupts", cfg_sm.p_voice_interrupt);
    row = make_param_switch(row, "Read decoded text", cfg_sm.p_voice_read_text);
    row = make_param_slider(row, "Interrupt delay", &voice_delay_slider);
    row = make_param_slider(row, "Tuning delay", &voice_fdelay_slider);
    row = make_param_slider(row, "Name repeats", &voice_repeat_slider);
    card_end(row);
}

/* USB paddle (paddle_keyer.c): what is plugged in, the codes of each source, Learn, Swap.
 * The keyer's mode, speed and ratio stay on the KEY buttons in CW. */

#define PD_TICK_MS      100
#define PD_LEARN_TICKS  100     /* 10 s for each press */

static struct {
    lv_timer_t *timer;
    lv_obj_t   *connected;
    lv_obj_t   *map[PADDLE_SRC_N];
    lv_obj_t   *learn_note;
    int         step;           /* Learn: 0 off, 1 waiting for DIT, 2 for DAH */
    int         dit;            /* (src << 16 | code) of the DIT press */
    int         ticks;
} pd;

static ParamInt *pd_param(int src) {   /* paddle_src_t order */
    ParamInt *p[] = {&cfg_sm.p_paddle_kbd, &cfg_sm.p_paddle_btn, &cfg_sm.p_paddle_midi, &cfg_sm.p_paddle_ser};

    return p[src];
}

static const char * pd_code_name(int src, int code, char *buf) {
    static const char *rows[] = {"1234567890-=", "qwertyuiop[]", "asdfghjkl;'", "zxcvbnm,./"};
    static const int   first[] = {KEY_1, KEY_Q, KEY_A, KEY_Z};

    switch (src) {
        case PADDLE_SRC_KBD:
            switch (code) {
                case KEY_LEFTCTRL:   return "Left Ctrl";
                case KEY_RIGHTCTRL:  return "Right Ctrl";
                case KEY_LEFTSHIFT:  return "Left Shift";
                case KEY_RIGHTSHIFT: return "Right Shift";
                case KEY_LEFTALT:    return "Left Alt";
                case KEY_RIGHTALT:   return "Right Alt";
                case KEY_SPACE:      return "Space";
            }
            for (int r = 0; r < 4; r++) {
                if (code >= first[r] && code < first[r] + (int)strlen(rows[r])) {
                    sprintf(buf, "%c", rows[r][code - first[r]]);
                    return buf;
                }
            }
            sprintf(buf, "key %i", code);
            return buf;
        case PADDLE_SRC_BTN:
            switch (code) {
                case BTN_LEFT:   return "left";
                case BTN_RIGHT:  return "right";
                case BTN_MIDDLE: return "middle";
            }
            sprintf(buf, "button %i", code);
            return buf;
        case PADDLE_SRC_MIDI:
            sprintf(buf, "%i", code);
            return buf;
        default:
            switch (code) {
                case TIOCM_CTS: return "CTS";
                case TIOCM_DSR: return "DSR";
                case TIOCM_CD:  return "DCD";
                case TIOCM_RI:  return "RI";
            }
            sprintf(buf, "line %i", code);
            return buf;
    }
}

/* Dit and dah codes of the map as they key now: KEY mode Auto-R and Swap flip them */
static bool pd_flip() {
    return (cfg_sm.p_key_mode.get() == radio_key_auto_right) != (bool)cfg_sm.p_paddle_swap.get();
}

static void pd_update() {
    static const char *src_name[] = {"keyboard", "mouse buttons", "MIDI", ""};
    const char        *tty;
    unsigned           s = paddle_keyer_sources(&tty);
    char               text[96] = "";
    char               a[16], b[16];

    for (int i = 0; i < PADDLE_SRC_N; i++) {
        if (s & 1u << i) {
            snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s%s", text[0] ? ", " : "",
                     i == PADDLE_SRC_SER                                ? tty
                     : i == PADDLE_SRC_MIDI && paddle_keyer_smartcw() ? "SmartCW (MIDI)"
                                                                      : src_name[i]);
        }
        int map = pd_param(i)->get();
        int lo = map & 0xffff, hi = map >> 16;

        if (pd_flip()) std::swap(lo, hi);
        lv_label_set_text_fmt(pd.map[i], "dit %s, dah %s", pd_code_name(i, lo, a), pd_code_name(i, hi, b));
    }
    lv_label_set_text(pd.connected, text[0] ? text : "nothing");
}

static void pd_learn_end(const char *note) {
    pd.step = 0;
    paddle_keyer_learn(false);
    lv_label_set_text(pd.learn_note, note);
}

static void pd_timer_cb(lv_timer_t *t) {
    static int tick;

    if (pd.step) {
        int got = paddle_keyer_learned();

        if (got >= 0 && pd.step == 1) {
            pd.dit   = got;
            pd.step  = 2;
            pd.ticks = 0;
            lv_label_set_text(pd.learn_note, "Press DAH");
        } else if (got >= 0) {
            int src = got >> 16;

            if (src != pd.dit >> 16 || got == pd.dit) {
                pd_learn_end("Not a second contact: Learn again");
            } else {
                pd_param(src)->set(paddle_learn_map(pd.dit & 0xffff, got & 0xffff, pd_flip()));
                pd_learn_end("Saved");
                pd_update();
            }
        } else if (++pd.ticks >= PD_LEARN_TICKS) {
            pd_learn_end("Nothing came in");
        }
    }
    if (++tick >= 1000 / PD_TICK_MS) {   /* the Serial port switch and anything plugged in */
        tick = 0;
        paddle_keyer_scan();
        pd_update();
    }
}

static void pd_learn_cb(lv_event_t *e) {
    pd.step  = 1;
    pd.ticks = 0;
    paddle_keyer_learn(true);
    lv_label_set_text(pd.learn_note, "Press DIT");
}

static void pd_delete_cb(lv_event_t *e) {
    if (pd.step) {
        pd.step = 0;
        paddle_keyer_learn(false);
    }
    if (pd.timer) {
        lv_timer_del(pd.timer);
        pd.timer = NULL;
    }
}

static lv_obj_t * pd_value(uint8_t row, const char *label) {
    wl_row_label(row, label);

    lv_obj_t *obj = wl_label(grid, SF(22), theme_hex(TC_text), 0);

    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_END, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    return obj;
}

static uint8_t make_paddle(uint8_t row) {
    pd.connected = pd_value(row++, "Connected");
    pd.map[PADDLE_SRC_KBD]  = pd_value(row++, "Keys ([ ] too)");
    pd.map[PADDLE_SRC_BTN]  = pd_value(row++, "Mouse buttons");
    pd.map[PADDLE_SRC_MIDI] = pd_value(row++, "MIDI notes");
    pd.map[PADDLE_SRC_SER]  = pd_value(row++, "Serial lines");

    wl_row_label(row, "Learn dit and dah");
    wl_button(row, "Start", pd_learn_cb);
    pd.learn_note = wl_note(row++);

    row = make_param_switch(row, "Swap dit and dah", cfg_sm.p_paddle_swap);   /* the timer shows the map again */
    row = make_param_switch(row, "Serial port (ttyUSB, ttyACM)", cfg_sm.p_paddle_serial);

    lv_label_set_text(pd_value(row++, "Mode, speed, ratio"), "KEY buttons in CW");

    pd.step = 0;
    pd_update();
    pd.timer = lv_timer_create(pd_timer_cb, PD_TICK_MS, NULL);
    lv_obj_add_event_cb(grid, pd_delete_cb, LV_EVENT_DELETE, NULL);
    return row;
}

/* Settings > Keys > KEYBOARD, a row for each USB or Bluetooth device with a keyboard's keys connected as the page
 * opens: what its [ ] are (kbd_devices.h, #306), the paddle in CW as on every keyboard, or the RX volume in every
 * window and mode (a volume knob, a macro pad), never keying */
#define KD_ROWS 6

static keyboard_dev_t kd_dev[KD_ROWS];

static void kd_choice_cb(lv_event_t *e) {
    keyboard_dev_t *d = (keyboard_dev_t *)lv_event_get_user_data(e);
    std::string     list = cfg_sm.p_kbd_dev_volume.get();
    char            out[KBD_DEV_LIST_LEN];

    kbd_dev_list_set(list.c_str(), d->id, lv_dropdown_get_selected(lv_event_get_target(e)) == 1, out, sizeof(out));
    cfg_sm.p_kbd_dev_volume.set(out);
}

static uint8_t make_kbd_devices(uint8_t row) {
    size_t      n    = keyboard_devices(kd_dev, KD_ROWS);
    std::string list = cfg_sm.p_kbd_dev_volume.get();

    for (size_t i = 0; i < n; i++) {
        char label[48];

        snprintf(label, sizeof(label), "%.16s%s", kd_dev[i].name, strlen(kd_dev[i].name) > 16 ? "..." : "");
        wl_row_label(row, label);
        row_choice(row, 1, 3, SMALL_3, " Paddle in CW \n Volume ", kbd_dev_listed(list.c_str(), kd_dev[i].id),
                   kd_choice_cb, &kd_dev[i]);
        lv_label_set_text(wl_note(row++), _("its [ ] keys"));
    }
    if (!n) {
        lv_label_set_text(pd_value(row++, _("[ ] keys by device")), _("none connected"));
    }
    return row;
}

static void make_keys_page() {
    grid_create();
    uint8_t row = card_begin("TOP/SIDE KEYS, SHORT PRESS");
    card_end(make_key_rows(row, KEYS_SHORT));

    row = card_begin("MAIN SCREEN SOFTKEYS");
    card_end(make_key_rows(row, KEYS_MAIN));

    row = card_begin("FRONT KEYS, LONG PRESS");
    card_end(make_key_rows(row, KEYS_LONG));

    row = card_begin("HAND MIC KEYS");
    wl_row_label(row, "Hand mic UP/DOWN");
    mic_updown_choice = row_choice(row++, 1, 3, SMALL_3, " Channels \n Tune ", cfg_sm.p_mic_updown.get(),
                                  int_choice_cb, &cfg_sm.p_mic_updown);
    card_end(make_key_rows(row, KEYS_MIC));

    row = card_begin("KEY ASSIGNMENTS");
    wl_row_label(row, "All keys and hand mic");
    wl_button(row++, "Reset defaults", [](lv_event_t *) { settings_keys_reset(); });
    card_end(row);

    row = card_begin("PADDLE");
    row = make_paddle(row);
    card_end(row);

    /* The USB or Bluetooth keyboard's layout (#236): key_input.c follows it at once */
    row = card_begin("KEYBOARD");
    row = make_param_choice(row, "Layout", kbd_layout_options(), cfg_sm.p_kbd_layout);
    row = make_kbd_devices(row);
    card_end(row);
}

/* Cluster: which spots the app, the column and the waterfall show. Saved in
 * cluster.conf next to the web configurator's filters and alerts. */

#define CF_MODES 4

static const uint8_t cf_mode_bit[CF_MODES]  = { CLUSTER_FM_CW, CLUSTER_FM_SSB, CLUSTER_FM_DIG, CLUSTER_FM_AMFM };
static const char   *cf_mode_name[CF_MODES] = { "CW", "SSB", "DIG", "AM/FM" };

static struct {
    lv_obj_t *mode[CF_MODES];
    lv_obj_t *band[16];
    int       band_n;
    lv_obj_t *act[CLUSTER_ACT_COUNT];
} cf;

static void cf_save() {
    uint8_t  modes = 0;
    uint16_t bands = 0;
    uint8_t  act   = 0;
    int      on    = 0;

    for (int i = 0; i < CF_MODES; i++) {
        if (lv_obj_has_state(cf.mode[i], LV_STATE_CHECKED)) modes |= cf_mode_bit[i];
    }
    for (int b = 0; b < cf.band_n; b++) {
        if (lv_obj_has_state(cf.band[b], LV_STATE_CHECKED)) {
            bands |= 1u << b;
            on++;
        }
    }
    if (on == cf.band_n) bands = 0;     /* all of them: no filter */
    for (int i = 0; i < CLUSTER_ACT_COUNT; i++) {
        if (lv_obj_has_state(cf.act[i], LV_STATE_CHECKED)) act |= 1u << i;
    }
    cluster_filter_save(modes, bands, act);
}

static void cf_toggle_cb(lv_event_t *e) {
    lv_obj_t  *obj  = lv_event_get_target(e);
    lv_obj_t **list = (lv_obj_t **)lv_event_get_user_data(e);
    int        n    = list == cf.mode ? CF_MODES : list == cf.act ? CLUSTER_ACT_COUNT : cf.band_n;
    bool       any  = list == cf.act;  /* activity: none lit is all spots */

    for (int i = 0; i < n; i++) any |= lv_obj_has_state(list[i], LV_STATE_CHECKED);
    if (!any) {
        lv_obj_add_state(obj, LV_STATE_CHECKED);    /* one at least: none would hide every spot */
        return;
    }
    cf_save();
}

static lv_obj_t * cf_toggle(uint8_t row, int col, const char *text, bool on, lv_obj_t **list) {
    lv_obj_t *obj = lv_btn_create(grid);

    lv_obj_remove_style_all(obj);
    dialog_item(&dialog, obj);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_style_radius(obj, 8, 0);
    lv_obj_set_style_border_width(obj, 2, 0);
    lv_obj_set_style_border_color(obj, TC(control_border), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(obj, TC(toggle_on), LV_STATE_CHECKED);
    lv_obj_set_style_text_color(obj, TC(text), LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(obj, TC(toggle_focus), LV_STATE_CHECKED | LV_STATE_FOCUSED);
    lv_obj_set_style_text_color(obj, TC(focus_text), LV_STATE_CHECKED | LV_STATE_FOCUSED);
    lv_obj_set_size(obj, SMALL_1, ROW_H - 4);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, col, 1, LV_GRID_ALIGN_CENTER, row, 1);
    if (on) lv_obj_add_state(obj, LV_STATE_CHECKED);
    lv_obj_add_event_cb(obj, cf_toggle_cb, LV_EVENT_VALUE_CHANGED, list);

    lv_obj_t *label = lv_label_create(obj);
    lv_obj_set_style_text_font(label, theme_shape.vision ? &sony_14 : &sony_18, 0);   /* VISION scales it to 20 */
    if (theme_shape.vision) lv_obj_set_style_text_letter_space(label, -2, 0);   /* AM/FM fits only closer together */
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return obj;
}

static void make_cluster_page() {
    const cluster_filter_t *f = cluster_filter();
    uint8_t                 row;
    lv_obj_t               *obj;

    grid_create();
    row = card_begin("CLUSTER FILTERS");

    wl_row_label(row, "Modes");
    for (int i = 0; i < CF_MODES; i++) {
        cf.mode[i] = cf_toggle(row, 3 + i, cf_mode_name[i], f->modes & cf_mode_bit[i], cf.mode);
    }
    row++;

    /* Six bands a row, 160-20 m and 17-6 m; the last row (4 m, 2 m, 70 cm) right-aligned */
    cf.band_n = 0;
    while (cf.band_n < 16 && cluster_band_name(cf.band_n)[0]) cf.band_n++;
    int band_rows = (cf.band_n + 5) / 6;

    wl_row_label(row, "Bands (m)");
    for (int b = 0; b < cf.band_n; b++) {
        const char *band = cluster_band_name(b);
        char        name[8];
        int         r    = b / 6;
        int         in_r = r < band_rows - 1 ? 6 : cf.band_n - 6 * r;    /* the bands on this row */

        if (strstr(band, "cm")) snprintf(name, sizeof(name), "%s", band);     /* 70cm */
        else snprintf(name, sizeof(name), "%d", atoi(band));                    /* 20 */
        cf.band[b] = cf_toggle(row + r, 1 + b % 6 + (6 - in_r), name, !f->bands || (f->bands & (1u << b)), cf.band);
    }
    row += band_rows;

    /* Two on a row, two columns each: WWBOTA is wider than a mode */
    wl_row_label(row, "Activity");
    for (int i = 0; i < CLUSTER_ACT_COUNT; i++) {
        cf.act[i] = cf_toggle(row + i / 2, 3 + i % 2 * 2, cluster_act_names[i], f->activity & (1u << i), cf.act);
        lv_obj_set_width(cf.act[i], SMALL_1 * 2 + SMALL_PAD);
        lv_obj_set_grid_cell(cf.act[i], LV_GRID_ALIGN_START, 3 + i % 2 * 2, 2, LV_GRID_ALIGN_CENTER, row + i / 2, 1);
    }
    row += (CLUSTER_ACT_COUNT + 1) / 2;

    obj = wl_label(grid, SF(18), theme_hex(TC_text_dim), 0);
    lv_label_set_text(obj, "For the app, the column and the waterfall. Alerts always show.\n"
                           "Activity: none lit = all spots. Max age, spotters, alerts: web Cluster page.");
    /* wrapped in the card: in DejaVu (VISION's size the more) the second line ran off its right edge */
    lv_obj_set_width(obj, lv_pct(100));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_STRETCH, 0, 7, LV_GRID_ALIGN_CENTER, row, 1);
    row_dsc[row] = LV_GRID_CONTENT;
    row++;

    card_end(row);

    /* The same settings as the Cluster app's Order and Band / All and the MFK items */
    row = card_begin("CLUSTER VIEW");
    row = make_param_switch(row, "Newest first", cfg_sm.p_cluster_order);
    row = make_param_switch(row, "All bands", cfg_sm.p_cluster_all_bands);
    row = make_param_slider(row, "Spot snap hold", &snap_hold_slider);
    row = make_param_slider(row, "Spot snap speed", &snap_slow_slider);
    card_end(row);

    /* The other way: what this radio decodes, reported to pskreporter.info */
    row = card_begin("PSK REPORTER");
    row = make_param_switch(row, "Report decodes", cfg_sm.p_pskreporter);   /* FT8 FT4 FT2 JS8 PSK31 PSK63 Olivia */
    card_end(row);
}

/* SWR protection: the most SWR a transmission keeps (tenths), 1.0 off; steps of 0.5 */
static void swr_protect_cb(lv_event_t *e) {
    lv_obj_t *obj   = lv_event_get_target(e);
    lv_obj_t *label = (lv_obj_t *)lv_obj_get_user_data(obj);
    int32_t   val   = lv_slider_get_value(obj) * 5;

    if (val <= 10) {
        lv_label_set_text(label, "Off");
    } else {
        lv_label_set_text_fmt(label, "%i.%i", val / 10, val % 10);
    }
    cfg_sm.p_swr_protect.set(val);
}

static uint8_t make_swr_protect(uint8_t row) {
    int32_t   val = cfg_sm.p_swr_protect.get();
    lv_obj_t *obj;

    wl_row_label(row, "SWR protection");
    obj = row_slider(row_cell(row, 4, 3, SMALL_3), val / 5, 2, 10, SMALL_3 - 120, swr_protect_cb, NULL, "%i", val);
    lv_event_send(obj, LV_EVENT_VALUE_CHANGED, NULL);   /* the label as 2.5 / Off */

    return row + 1;
}

/* TUNE for an external tuner (ext_tune.h): its own power and its time limit */
static float_slider_t tune_pwr_fs     = {0.1f, [](float v) { cfg_sm.p_tune_pwr.set(v); }};
static param_slider_t tune_time_slider = {&cfg_sm.p_tune_time, TUNE_TIME_MIN_S, TUNE_TIME_MAX_S, 1, "%d"};

static uint8_t make_ext_tune(uint8_t row) {
    wl_row_label(row, "TUNE power, W");
    float top = cfg_pwr_scale_max();
    float_slider(row_cell(row, 4, 3, SMALL_3), std::min(cfg_sm.p_tune_pwr.get(), top), TUNE_PWR_MIN_W, top,
                 SMALL_3 - 120, &tune_pwr_fs);
    row++;
    wl_row_label(row, "TUNE time limit, s");
    param_slider(row_cell(row, 4, 3, SMALL_3), SMALL_3 - 120, &tune_time_slider);   /* as wide as the power's */
    return row + 1;
}

static void ptr_clear_cb(lv_event_t *e);
static lv_obj_t * upd_line(uint8_t row);

/* S-METER: what PRE, ATT and each RF gain step do to the reading, taken off in smeter.c so the
 * reading stays put when they change. The defaults were measured on one radio; Measure sets them
 * for this one: on a steady signal (a generator at -73 dBm, or a broadcast carrier well over the
 * noise) the meter is read with everything off, then with PRE, with ATT, and at RF gain 40, 1.5 s
 * to settle and 1.5 s of readings each, and what was left over moves the three settings.
 * PRE, ATT and the RF gain go back as they were after, also when the page closes or on TX.
 * The X6200's attenuator takes 15 to about 62 dB off depending on the band, the radio and the power (#125): there
 * its figure is the band's, up to 70 dB, one on an external supply and one on the battery alone, which takes more
 * off; Measure sets the band's for the power the radio is on (meter_on_battery). And the signal has to be about S9
 * or more, so that it stays over the noise with ATT on: 3 dB under S9 passes, as its readings are whole dB
 * from the base and a generator set to S9, -73 dBm, reading a dB under it was refused. The X6100 has one
 * figure, up to 40 dB, and takes S5 or more. */
#ifdef BOARD_X6200
#define SM_ATT_MAX   SMETER_ATT_MAX
#define SMC_MIN      (S9 - 3)
#define SMC_MIN_S    "S9"
static param_slider_t sm_att_slider     = {&cfg_sm.p_band_smeter_att, 0, SM_ATT_MAX, 1, "%i dB"};
static param_slider_t sm_att_bat_slider = {&cfg_sm.p_band_smeter_att_bat, 0, SM_ATT_MAX, 1, "%i dB"};
#else
static ParamInt &sm_att = cfg_sm.p_smeter_att;
#define SM_ATT_MAX   40
#define SMC_MIN      S5
#define SMC_MIN_S    "S5"
static param_slider_t sm_att_slider = {&sm_att, 0, SM_ATT_MAX, 1, "%i dB"};
#endif
static param_slider_t sm_pre_slider = {&cfg_sm.p_smeter_pre, 0, 40, 1, "%i dB"};

#define SMC_SETTLE   15     /* ticks of 100 ms */
#define SMC_SAMPLE   15
#define SMC_RFG_LOW  40
#define SMC_STEPS    4

static lv_obj_t   *smc_sl[4];       /* the sliders: Preamp, Attenuator (X6200: on a supply), RF gain (hundredths a
                                     * step), and the X6200's Attenuator on battery */
static lv_obj_t   *smc_btn, *smc_note;
static lv_timer_t *smc_timer;
static int         smc_step;        /* 0 all off, 1 PRE, 2 ATT, 3 RF gain low */
static int         smc_tick;
static float       smc_sum, smc_min, smc_max;
static float       smc_read[SMC_STEPS];
static int32_t     smc_pre, smc_att, smc_rfg;     /* as they were */
static int32_t     smc_band;                       /* the band measured: PRE and ATT are per band */
#ifdef BOARD_X6200
static bool        smc_bat;                        /* measured on the battery alone: the attenuator's figure for it */
#endif

static void sm_rfg_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    int32_t   v   = lv_slider_get_value(obj) * 5;

    lv_label_set_text_fmt((lv_obj_t *)lv_obj_get_user_data(obj), "%i.%02i dB", v / 100, v % 100);
    cfg_sm.p_smeter_rfg.set(v);
}

static void smc_note_set(const char *text) {
    if (smc_note) lv_label_set_text(smc_note, text);
    voice_say_text_fmt("%s", text);
}

static void smc_btn_label(const char *text) {
    if (smc_btn) lv_label_set_text(lv_obj_get_child(smc_btn, 0), text);
}

static void smc_apply(int step) {
    cparam_i_set(cfg_cur_pre, step == 1);
    cparam_i_set(cfg_cur_att, step == 2);
    param_i_set(cfg_rfgain, step == 3 ? SMC_RFG_LOW : 100);
}

/* front_end false: PRE and ATT are not put back (they are the band's, and the band changed) */
static void smc_stop_fe(const char *text, bool front_end) {
    if (smc_timer) {
        lv_timer_del(smc_timer);
        smc_timer = NULL;
        if (front_end) {
            cparam_i_set(cfg_cur_pre, smc_pre);
            cparam_i_set(cfg_cur_att, smc_att);
        }
        param_i_set(cfg_rfgain, smc_rfg);
    }
    smc_btn_label("Measure");
    if (text) smc_note_set(text);
}

static void smc_stop(const char *text) {
    smc_stop_fe(text, true);
}

/* A slider to a value: its callback writes the setting and the label */
static void smc_slider_set(lv_obj_t *sl, int32_t v, int32_t step) {
    if (!sl) return;
    lv_slider_set_value(sl, v / step, LV_ANIM_OFF);
    lv_event_send(sl, LV_EVENT_VALUE_CHANGED, NULL);
}

#ifdef BOARD_X6200
/* Another band, its own attenuator figure: the slider follows */
static void sm_att_follow(Subject *subj, void *slider) {
    smc_slider_set((lv_obj_t *)slider, static_cast<SubjectInt *>(subj)->get(), 1);
}
#endif

static void smc_timer_cb(lv_timer_t *t) {
    static const char *const names[SMC_STEPS] = {"everything off", "PRE on", "ATT on", "RF gain 40"};
    char buf[128];

    if (radio_get_state() != RADIO_RX) {
        smc_stop("Stopped: the radio transmitted. Nothing changed.");
        return;
    }
    if (param_i_get(cfg_band_id) != smc_band) {
        /* PRE and ATT belong to the band: the readings would mix two bands, and the old band's
         * values cannot be written from here */
        smc_stop_fe("Stopped: band changed. Check PRE and ATT on the band you left.", false);
        return;
    }
#ifdef BOARD_X6200
    if (meter_on_battery() != smc_bat) {
        /* The attenuator takes off another figure on each power (#125): the readings would mix the two */
        smc_stop("Stopped: the supply came or went. Nothing changed.");
        return;
    }
#endif
    smc_tick++;
    if (smc_tick <= SMC_SETTLE) {
        if (smc_tick == 1) {
            smc_apply(smc_step);
            smc_sum = 0;
            smc_min = 1e9f;
            smc_max = -1e9f;
            snprintf(buf, sizeof(buf), "Measuring %d of %d, %s. Keep the signal steady.", smc_step + 1, SMC_STEPS, names[smc_step]);
            smc_note_set(buf);
        }
        return;
    }

    float v = meter_get_db();

    smc_sum += v;
    smc_min = LV_MIN(smc_min, v);
    smc_max = LV_MAX(smc_max, v);
    if (smc_tick < SMC_SETTLE + SMC_SAMPLE) return;

    smc_read[smc_step] = smc_sum / SMC_SAMPLE;
    if (smc_max - smc_min > 3.0f) {
        snprintf(buf, sizeof(buf), "Not steady: %.0f to %.0f dB with %s. Nothing changed.", smc_min, smc_max, names[smc_step]);
        smc_stop(buf);
        return;
    }
    if (smc_step == 0 && (smc_read[0] < SMC_MIN || smc_read[0] > S9_20)) {
        snprintf(buf, sizeof(buf), "The signal reads %.0f dB: feed one between " SMC_MIN_S " and S9+20. Nothing changed.", smc_read[0]);
        smc_stop(buf);
        return;
    }
    /* At the meter's floor the reading says nothing of the depth (an attenuator figure far too low) */
    if (smc_step == 2 && smc_read[2] < S1 + 1) {
        smc_stop("With ATT it read S1: raise Attenuator first. Nothing changed.");
        return;
    }
    if (++smc_step < SMC_STEPS) {
        smc_tick = 0;
        return;
    }

#ifdef BOARD_X6200
    /* The figure for the power it measured on, which the readings came through */
    ParamInt &sm_att = cfg_sm.smeter_att_for(smc_bat);
#endif
    /* The readings came through the present corrections: each moves by what was left over */
    int32_t pre = LV_CLAMP(0, lroundf(cfg_sm.p_smeter_pre.get() + (smc_read[1] - smc_read[0])), 40);
    int32_t att = LV_CLAMP(0, lroundf(sm_att.get() + (smc_read[0] - smc_read[2])), SM_ATT_MAX);
    int32_t rfg = LV_CLAMP(0, lroundf(cfg_sm.p_smeter_rfg.get() + 100.0f * (smc_read[0] - smc_read[3]) / (100 - SMC_RFG_LOW)), 200);

    rfg = (rfg + 2) / 5 * 5;    /* the slider's step */
    /* At its top the attenuator takes that much off or more, and the line says so (#125); the RF gain then only on
     * its slider, for the line to fit */
    bool att_top = att == SM_ATT_MAX;

    smc_stop(NULL);
    smc_slider_set(smc_sl[0], pre, 1);
#ifdef BOARD_X6200
    smc_slider_set(smc_sl[smc_bat ? 3 : 1], att, 1);
#else
    smc_slider_set(smc_sl[1], att, 1);
#endif
    smc_slider_set(smc_sl[2], rfg, 5);
    cfg_sm.p_smeter_pre.set(pre);   /* also without the sliders (the page may be gone) */
    sm_att.set(att);
    cfg_sm.p_smeter_rfg.set(rfg);
#ifdef BOARD_X6200
    /* The band's row also when Measure came out at the band's start, which set() does not write: so the band keeps
     * its measured figure when a later version changes the start (smeter_att.c) */
    sm_att.store();

    /* The band by its name: the page follows the band, so "this band" would be another one after a band change, and
     * a broadcast carrier next to a ham band sets the broadcast band's figure, not the ham band's. PRE and ATT as on
     * the keys, for the line to hold "Broadcast 41m". On 40 m and 20 m every part the figure went to, "40m CW and
     * 40m SSB" (smeter_parts, #125). And the power it was set for, "on the supply" or "on battery" (#125): the RF
     * gain then only on its slider, and at the top PRE too, for the line to fit */
    std::vector<BandInfo> parts  = SettingsManager::smeter_parts(smc_band);
    std::string           set_on = smeter_parts_names(parts);
    const char *on    = parts.empty() ? _("outside the bands") : _("on ");   /* the language's, before the line is made */
    const char *name  = set_on.c_str();
    const char *power = smc_bat ? _("on battery") : _("on the supply");

    if (att_top) {
        snprintf(buf, sizeof(buf), _("Done %s%s, %s: ATT %i, the top, so %i or more."), on, name, power, att, att);
    } else {
        snprintf(buf, sizeof(buf), _("Done %s%s, %s: PRE %i dB, ATT %i dB."), on, name, power, pre, att);
    }
#else
    if (att_top) {
        snprintf(buf, sizeof(buf), _("Done: preamp %i dB, attenuator %i, the top, so %i or more."), pre, att, att);
    } else {
        snprintf(buf, sizeof(buf), _("Done: preamp %i dB, attenuator %i dB, RF gain %i.%02i dB a step."), pre, att,
                 rfg / 100, rfg % 100);
    }
#endif
    smc_note_set(buf);
}

static void smc_btn_cb(lv_event_t *e) {
    if (smc_timer) {
        smc_stop("Stopped. Nothing changed.");
        return;
    }
    if (radio_get_state() != RADIO_RX) {
        smc_note_set("Not while transmitting.");
        return;
    }
    smc_pre  = cparam_i_get(cfg_cur_pre);
    smc_att  = cparam_i_get(cfg_cur_att);
    smc_rfg  = param_i_get(cfg_rfgain);
    smc_band = param_i_get(cfg_band_id);
#ifdef BOARD_X6200
    smc_bat  = meter_on_battery();
#endif
    smc_step = 0;
    smc_tick = 0;
    smc_timer = lv_timer_create(smc_timer_cb, 100, NULL);
    smc_btn_label("Stop");
    smc_note_set("Keep the signal steady: about 12 s.");
}

/* The page goes (another tab, Settings closed): the measurement stops and the front end goes back */
static void smc_delete_cb(lv_event_t *e) {
    smc_note = NULL;
    smc_stop(NULL);
}

/* Power off: the settings are saved right after (radio_poweroff), and the timer's own stop came too late for them,
 * so the step's PRE, ATT or RF gain 40 stayed on at the next start. The front end goes back first */
void settings_window_poweroff(void) {
    if (smc_timer) smc_stop("Stopped: power off. Nothing changed.");
}

static uint8_t make_smeter_fe(uint8_t row) {
    int32_t rfg = cfg_sm.p_smeter_rfg.get();

    wl_row_label(row, "Preamp");
    smc_sl[0] = param_slider(row_cell(row, 4, 3, SMALL_3), SMALL_3 - 134, &sm_pre_slider);
    lv_obj_add_event_cb(smc_sl[0], ptr_clear_cb, LV_EVENT_DELETE, &smc_sl[0]);
    row++;
#ifdef BOARD_X6200
    /* The band's two figures, each following a band change: the one for the power the radio is on is the one in use
     * (#125) */
    wl_row_label(row, "Attenuator on supply");
    smc_sl[1] = param_slider(row_cell(row, 4, 3, SMALL_3), SMALL_3 - 134, &sm_att_slider);
    lv_obj_add_event_cb(smc_sl[1], ptr_clear_cb, LV_EVENT_DELETE, &smc_sl[1]);
    observers.emplace_back(cfg_sm.p_band_smeter_att.subscribe(sm_att_follow, smc_sl[1]));
    row++;
    wl_row_label(row, "Attenuator on battery");
    smc_sl[3] = param_slider(row_cell(row, 4, 3, SMALL_3), SMALL_3 - 134, &sm_att_bat_slider);
    lv_obj_add_event_cb(smc_sl[3], ptr_clear_cb, LV_EVENT_DELETE, &smc_sl[3]);
    observers.emplace_back(cfg_sm.p_band_smeter_att_bat.subscribe(sm_att_follow, smc_sl[3]));
    row++;
#else
    wl_row_label(row, "Attenuator");
    smc_sl[1] = param_slider(row_cell(row, 4, 3, SMALL_3), SMALL_3 - 134, &sm_att_slider);
    lv_obj_add_event_cb(smc_sl[1], ptr_clear_cb, LV_EVENT_DELETE, &smc_sl[1]);
    row++;
#endif
    wl_row_label(row, "RF gain, a step");
    smc_sl[2] = row_slider(row_cell(row, 4, 3, SMALL_3), rfg / 5, 0, 40, SMALL_3 - 134, sm_rfg_cb, NULL,
                           "%i.%02i dB", rfg / 100, rfg % 100);
    lv_obj_add_event_cb(smc_sl[2], ptr_clear_cb, LV_EVENT_DELETE, &smc_sl[2]);
    row++;

    wl_row_label(row, "On a steady signal");
    smc_btn = wl_button(row, smc_timer ? "Stop" : "Measure", smc_btn_cb);
    lv_obj_add_event_cb(smc_btn, ptr_clear_cb, LV_EVENT_DELETE, &smc_btn);
    row++;
    smc_note = upd_line(row);
    lv_obj_add_event_cb(smc_note, smc_delete_cb, LV_EVENT_DELETE, NULL);
    lv_label_set_text(smc_note, "Steady carrier in, " SMC_MIN_S " to S9+20. PRE, ATT and RF gain are tried, then put back.");
    row++;
    return row;
}

/* TX ranges (#247): Ham bands (the amateur bands, the default), South Korea's ranges, or the own list read from its
 * file on the DATA partition. The note under it says what is in force, for the own list its ranges as read or why
 * there are none (an empty list transmits nowhere). Choosing Own list reads the file as it is now, as Read again does
 * after an edit over SSH; the choice is saved at once, so a radio switched off right after keeps it. "Amateur bands"
 * did not fit the dropdown */
static lv_obj_t *txr_note;

static void txr_note_show(void) {
    char            text[160], mhz[24];
    tx_ranges_own_t st = tx_ranges_own_state();
    int             l  = 0;

    if (!txr_note) {
        return;
    }
    switch (cfg_sm.p_tx_ranges.get()) {
        case TX_RANGES_KR:
            lv_label_set_text(txr_note, "South Korea's ranges only, 160 to 6 m: the switch below goes no further");
            return;
        case TX_RANGES_OWN:
            break;
        default:
            lv_label_set_text(txr_note, "Every region's amateur bands; past them only with the switch below");
            return;
    }
    /* What matters first: the line cut with ... keeps it */
    if (!st.count) {
        if (st.bad) {
            l += snprintf(text + l, sizeof(text) - l, _("No TX anywhere: line %d not read%s,"), st.first_bad,
                          st.bad > 1 ? _(" (and more)") : "");   /* the pieces in the language: the line is made of them */
        } else {
            l += snprintf(text + l, sizeof(text) - l, "%s", _("No TX anywhere:"));
        }
        snprintf(text + l, sizeof(text) - l, _(" no %s%s"), st.missing ? "" : _("range in "), cfg_tx_ranges_path());
    } else {
        if (st.bad) {
            l += snprintf(text + l, sizeof(text) - l, _("Line %d not read%s. "), st.first_bad,
                          st.bad > 1 ? _(" (and more)") : "");
        }
        l += snprintf(text + l, sizeof(text) - l, _("%d range%s, MHz:"), st.count, st.count > 1 ? "s" : "");
        for (int i = 0; i < st.count && l < (int)sizeof(text) - 1; i++) {
            int32_t lo, hi;
            char    to[24], *unit;

            if (!tx_ranges_own_get(i, &lo, &hi)) {
                break;
            }
            cfg_tx_mhz(lo, mhz, sizeof(mhz));
            cfg_tx_mhz(hi, to, sizeof(to));
            if ((unit = strchr(mhz, ' '))) *unit = '\0';    /* "7.000 MHz": the number */
            if ((unit = strchr(to, ' '))) *unit = '\0';
            l += snprintf(text + l, sizeof(text) - l, "%s %s-%s", i ? "," : "", mhz, to);
        }
    }
    lv_label_set_text(txr_note, text);
}

static void txr_choice_cb(lv_event_t *e) {
    int32_t v = lv_dropdown_get_selected(lv_event_get_target(e));

    if (v == TX_RANGES_OWN) {
        cfg_tx_ranges_load();
        cfg_tx_ranges_changed();
    }
    cfg_sm.p_tx_ranges.set(v);
    cfg_api_flush_all();
    txr_note_show();
}

static void txr_read_cb(lv_event_t *e) {
    (void)e;
    cfg_tx_ranges_load();
    cfg_tx_ranges_changed();
    txr_note_show();
}

/* TX outside the amateur bands (#121): off by default, for operators licensed outside them. The receive-only ranges
 * stay so. The note on a line of its own: beside the switch, VISION's type ran the label into it. The TX ranges
 * before it: South Korea's and the own list win over it (#247) */
static uint8_t make_tx_bands(uint8_t row) {
    wl_row_label(row, "TX ranges");
    row_choice(row, 1, 3, SMALL_3, "Ham bands\nSouth Korea\nOwn list", cfg_sm.p_tx_ranges.get(), txr_choice_cb, NULL);
    row++;
    txr_note = upd_line(row);
    lv_obj_add_event_cb(txr_note, ptr_clear_cb, LV_EVENT_DELETE, &txr_note);
    txr_note_show();
    row++;
    wl_row_label(row, "Own list file");
    wl_button(row, "Read again", txr_read_cb);
    row++;
    row = make_param_switch(row, "TX outside ham bands", cfg_sm.p_tx_outside_bands);
    lv_label_set_text(upd_line(row), "Only if licensed outside the amateur bands: MARS, CAP");
    return row + 1;
}

static uint16_t digital_cap_index() {
    int watts = cfg_sm.p_digi_cap.get();
    return watts == 5 ? 0 : watts == 10 ? 2 : 1;
}

static void digital_cap_warning(void *arg) {
    auto *dd = static_cast<lv_obj_t *>(arg);
    wl_tab = "TX Cal";
    wl_menu_open("Above the usual 7 W digital cap\nThe radio can overheat", {
        {"Cancel", "", nullptr},
        {"Enable 10 W", "", [dd] {
            cfg_sm.p_digi_10w_confirmed.set(1);
            cfg_sm.p_digi_cap.set(10);
            cfg_api_flush_all();
            lv_dropdown_set_selected(dd, digital_cap_index());
        }},
    });
}

static void digital_cap_cb(lv_event_t *e) {
    lv_obj_t *dd = lv_event_get_target(e);
    static constexpr int watts[] = {5, 7, 10};
    uint16_t index = lv_dropdown_get_selected(dd);
    if (index >= std::size(watts)) return;
    int choice = watts[index];

    lv_async_call_cancel(digital_cap_warning, dd);
    wl_menu_close();
    if (choice != 10 || cfg_sm.p_digi_10w_confirmed.get()) {
        cfg_sm.p_digi_cap.set(choice);
        cfg_api_flush_all();
        return;
    }
    // Leave the previous ceiling in effect and on screen until the operator accepts.
    lv_dropdown_set_selected(dd, digital_cap_index());
    // The encoder still sends Enter to the focused object after VALUE_CHANGED.
    lv_async_call(digital_cap_warning, dd);
}

/* TX CAL: the transmitter's calibration and CESSB, per band where the base keeps them per band */
static void make_txcal_page() {
    uint32_t caps = radio_caps();
    uint8_t  row;

    grid_create();
    if (caps & (HW_CAP_TX_IQ_OFFSET | HW_CAP_BAND_GAIN | HW_CAP_CODEC_GAIN)) {
        row = card_begin("TX CALIBRATION");
        if (caps & HW_CAP_TX_IQ_OFFSET) {
            row = make_iq_offsets(row);
        }
        if (caps & HW_CAP_BAND_GAIN) {
            row = make_band_gain(row);
        }
        if (caps & HW_CAP_CODEC_GAIN) {
            row = make_codec_gain(row);
        }
        card_end(row);
    }

    if (caps & HW_CAP_CESSB) {
        row = card_begin("CESSB");
        if (caps & HW_CAP_TEST_BASE) {
            row = info_row(row, "Test base", TEST_BASE_NOTE);
        }
#ifdef BOARD_X6200
        /* Only gdyuldin's base firmware has CESSB on the X6200 (hw_x6200.c), and it has it on by itself: what the
         * switch and the level below start from, and what the base goes back to at each start of its own until the
         * GUI has sent its settings again */
        row = info_row(row, "Base default", "on, +2.0 dB at base start");
#endif
        row = make_cessb(row);
        card_end(row);
    }

    row = card_begin("TX PROTECTION");
    row = make_swr_protect(row);
    wl_row_label(row, "Digital power cap");
    auto *cap = row_choice(row++, 1, 3, SMALL_3, "5 W\n7 W\n10 W", digital_cap_index(), digital_cap_cb, NULL);
    lv_obj_add_event_cb(cap, [](lv_event_t *e) {
        lv_async_call_cancel(digital_cap_warning, lv_event_get_target(e));
    }, LV_EVENT_DELETE, nullptr);
    row = make_tx_bands(row);
    card_end(row);

    row = card_begin("EXTERNAL TUNER");
    row = make_ext_tune(row);
    card_end(row);

    row = card_begin("S-METER");
    row = make_smeter_fe(row);
    card_end(row);
}

/* The Display tab's marker editor. New starts at the dial, changing a
 * field edits the draft only. A keyboard round trip rebuilds the controls
 * from the same draft, including the snapshot taken before the edit. */
static struct : MarkerSelection {
    bool keyboard, editing_hz, confirm;
    int32_t dial_step_hz;
    unsigned options, row_for_option[MARKER_LIMIT + 1];  // zero is New at dial
    lv_obj_t *view, *picker, *name, *hz, *region, *colour, *save, *remove;
} marker_editor;

static void marker_page();
static lv_obj_t *marker_edit_btn;

static void marker_delete_page(lv_event_t *e) {
    marker_editor.view = nullptr;
    if (marker_editor.keyboard) {
        marker_editor.keyboard = false;
        textarea_window_close();
    }
}

static void marker_button_text(lv_obj_t *button, const char *text) {
    lv_label_set_text(lv_obj_get_child(button, 0), text);
}

static void marker_cancel_delete() {
    marker_editor.confirm = false;
    marker_button_text(marker_editor.remove, "Delete");
}

static void marker_fields() {
    auto &m = marker_editor;
    marker_cancel_delete();
    char hz[16];
    snprintf(hz, sizeof hz, "%d", (int)m.draft.hz);
    marker_button_text(m.hz, hz);
    if (m.draft.name[0]) (lv_label_set_text)(lv_obj_get_child(m.name, 0), m.draft.name);
    else marker_button_text(m.name, "Enter name");
    marker_button_text(m.save, m.selected ? "Save" : "Add");
    lv_dropdown_set_selected(m.region, m.draft.region);
    lv_dropdown_set_selected(m.colour, m.draft.colour);
    if (m.selected) lv_obj_clear_state(m.remove, LV_STATE_DISABLED);
    else lv_obj_add_state(m.remove, LV_STATE_DISABLED);
}

static void marker_choose(unsigned index) {
    auto &m = marker_editor;
    m.selected = index;
    m.draft = index ? m.before.rows[index - 1] : custom_marker_t{};
    if (!index) {
        m.draft.hz = cfg_sm.cp_fg_freq.get();
        m.draft.region = m.active_region;
    }
    marker_fields();
}

static void marker_options() {
    auto &m = marker_editor;
    std::string options = "New at dial";
    // Keep the full snapshot for the conflict check and edits. The picker
    // indexes only this region's rows and those shared with all regions.
    unsigned selected = 0;
    m.options = 1;
    for (unsigned i = 0; i < m.before.count; i++) {
        const auto &r = m.before.rows[i];
        if (r.region && r.region != m.active_region) continue;
        if (i + 1 == m.selected) selected = m.options;
        m.row_for_option[m.options++] = i + 1;
        options += "\n" + std::to_string(r.hz) + "  " + (r.region ? "R" + std::to_string(r.region) : "All") + "  " + r.name;
    }
    (lv_dropdown_set_options)(m.picker, options.c_str());
    lv_dropdown_set_selected(m.picker, selected);
    if (m.selected && !selected) marker_choose(0);  // saved in a different region
    else marker_fields();
}

static bool marker_close_keyboard() {
    marker_editor.keyboard = false;
    textarea_window_close();
    marker_page();
    lv_group_focus_obj(marker_editor.editing_hz ? marker_editor.hz : marker_editor.name);
    return true;
}

static bool marker_read_field() {
    auto &m = marker_editor;
    const char *value = textarea_window_get();
    if (m.editing_hz) {
        int32_t hz = MarkerSelection::field_hz(value);
        if (!hz) {
            msg_update_text_fmt("Enter a positive frequency in Hz");
            return false;
        }
        m.draft.hz = hz;
    } else {
        if (!*value || strlen(value) > MARKER_NAME_BYTES) {
            msg_update_text_fmt("Use 1 to 24 UTF-8 bytes");
            return false;
        }
        strcpy(m.draft.name, value);
    }
    return true;
}

static bool marker_accept_text() {
    return marker_read_field() && marker_close_keyboard();
}

static void marker_text_cb(lv_event_t *e) {
    auto &m = marker_editor;
    marker_cancel_delete();
    m.editing_hz = lv_event_get_current_target(e) == m.hz;
    m.keyboard = true;
    lv_group_remove_all_objs(keyboard_group);
    textarea_window_open_w_label(marker_accept_text, marker_close_keyboard, m.editing_hz ? "Hz" : "Name");
    lv_obj_t *text = textarea_window_text();
    lv_textarea_set_max_length(text, m.editing_hz ? 10 : MARKER_NAME_BYTES);
    if (m.editing_hz) {
        lv_textarea_set_accepted_chars(text, "0123456789");
        textarea_window_set(std::to_string(m.draft.hz).c_str());
    } else {
        textarea_window_set(m.draft.name);
    }
}

static void marker_choice_cb(lv_event_t *e) {
    auto &m = marker_editor;
    lv_obj_t *dd = lv_event_get_current_target(e);
    unsigned index = lv_dropdown_get_selected(dd);
    marker_cancel_delete();
    if (dd == m.picker && index < m.options) marker_choose(m.row_for_option[index]);
    else if (dd == m.region) m.draft.region = index;
    else if (dd == m.colour) m.draft.colour = index;
}

static void marker_dial_cb(lv_event_t *e) {
    marker_editor.draft.hz = cfg_sm.cp_fg_freq.get();
    marker_fields();
}

static void marker_write_cb(lv_event_t *e) {
    auto &m = marker_editor;
    if (m.active_region != band_plan_region()) {
        marker_cancel_delete();
        msg_update_text_fmt("Region changed. Reopen markers");
        return;
    }
    bool remove = lv_event_get_current_target(e) == m.remove;
    if (remove && !m.confirm) {
        if (!m.selected) return;
        m.confirm = true;
        marker_button_text(m.remove, "Confirm?");
        return;
    }
    marker_cancel_delete();
    if (const char *error = m.commit(band_plan_region(), remove)) {
        msg_update_text_fmt("%s", error);
        return;
    }
    if (remove) marker_choose(0);
    marker_options();
    msg_update_text_fmt("%s", remove ? "Marker deleted" :
                         cfg_sm.p_custom_marks.get() ? "Marker saved" : "Saved. Custom markers off");
}

static void marker_reload_cb(lv_event_t *e) {
    const auto *list = custom_markers_current();
    if (!list) {
        msg_update_text_fmt("Cannot read saved markers");
        return;
    }
    marker_editor.before = *list;
    marker_editor.active_region = band_plan_region();
    marker_choose(0);
    marker_options();
}

static void marker_back_cb(lv_event_t *e) {
    lv_async_call([](void *old) {
        if (page != old || !page) return;
        make_display_page();
        lv_group_focus_obj(marker_edit_btn);
    }, page);
}

static void marker_right(lv_obj_t *button, uint8_t row) {
    lv_obj_set_grid_cell(button, LV_GRID_ALIGN_START, 4, 3, LV_GRID_ALIGN_CENTER, row, 1);
}

static void marker_page() {
    auto &m = marker_editor;
    grid_create();
    m.view = page;
    uint8_t row = card_begin("CUSTOM MARKERS");
    lv_obj_add_event_cb(grid, marker_delete_page, LV_EVENT_DELETE, NULL);
    wl_row_label(row, "Marker");
    m.picker = row_choice(row++, 1, 6, SMALL_6, "New at dial", 0, marker_choice_cb, NULL);
    wl_row_label(row, "Name");
    m.name = wl_button(row, "Enter name", marker_text_cb);
    lv_obj_set_width(m.name, SMALL_6);
    lv_obj_set_grid_cell(m.name, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row++, 1);
    lv_obj_t *label = lv_obj_get_child(m.name, 0);
    lv_obj_set_width(label, SMALL_6 - 16);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    wl_row_label(row, "Frequency (Hz)");
    m.hz = wl_button(row, "", marker_text_cb);
    marker_right(wl_button(row, "Use dial", marker_dial_cb), row);
    row++;
    wl_row_label(row, "Show in");
    m.region = row_choice(row++, 1, 3, SMALL_3, "All regions\nRegion 1\nRegion 2\nRegion 3", 0, marker_choice_cb, NULL);
    wl_row_label(row, "Colour");
    m.colour = row_choice(row++, 1, 3, SMALL_3, "Yellow\nGreen\nOrange\nPink\nBlue\nWhite", 0, marker_choice_cb, NULL);
    m.save = wl_button(row, "Add", marker_write_cb);
    m.remove = wl_button(row, "Delete", marker_write_cb);
    marker_right(m.remove, row++);
    wl_button(row, "Back", marker_back_cb);
    marker_right(wl_button(row, "Reload", marker_reload_cb), row);
    card_end(row + 1);
    marker_options();
}

static bool marker_prepare(bool shortcut) {
    marker_editor = {};
    if (const char *error = marker_editor.open(cfg_sm.cp_fg_freq.get(), band_plan_region(), shortcut)) {
        msg_update_text_fmt("%s", error);
        return false;
    }
    return true;
}

static void marker_open_cb(lv_event_t *e) {
    lv_async_call([](void *old) {
        if (page && page == old && marker_prepare(false)) marker_page();
    }, page);
}

// The VOL shortcut owns a single dialog over the dial. The keyboard edits one
// field of the draft at a time. Only Save or a confirmed deletion changes a row.
static void marker_prompt_open(lv_obj_t *parent);
static void marker_prompt_close();
static void marker_popup_edit(bool focus_hz);
static void marker_popup_actions(bool confirm);
static dialog_t marker_prompt = {
    .construct_cb = marker_prompt_open, .destruct_cb = marker_prompt_close, .key_cb = key_cb,
};

bool settings_window_marker_dial(int32_t detents) {
    auto &m = marker_editor;
    if (!dialog_type_is_run(&marker_prompt) || !m.keyboard || !m.editing_hz) return false;

    // Consume every turn here, even with an empty field. Falling through
    // would tune the receiver. Only OK copies the text into the draft.
    if (detents && textarea_window_is_open() && !main_screen_freq_locked() && radio_get_state() == RADIO_RX) {
        int32_t hz = MarkerSelection::field_hz(textarea_window_get(), detents, m.dial_step_hz);
        if (hz) textarea_window_set(std::to_string(hz).c_str());
    }
    return true;
}

static std::string marker_mhz(int hz) {
    int places = 6, fraction = hz % 1000000;
    while (places > 3 && fraction % 10 == 0) {
        fraction /= 10;
        places--;
    }
    char mhz[24];
    snprintf(mhz, sizeof mhz, "%d.%0*d MHz", hz / 1000000, places, fraction);
    return mhz;
}

static void marker_prompt_close() {
    if (marker_editor.keyboard) textarea_window_close();
    marker_editor.keyboard = false;
}

static void marker_close_cb(lv_event_t *) {
    dialog_destruct();
}

static bool marker_finish(const char *error, bool deleted) {
    if (error) {
        msg_update_text_fmt("%s", error);
        return false;
    }
    dialog_destruct();
    msg_update_text_fmt("%s", deleted ? "Marker deleted" :
                        cfg_sm.p_custom_marks.get() ? "Marker saved" : "Marker saved. Custom markers off");
    return true;
}

static bool marker_keyboard_back() {
    auto &m = marker_editor;
    if (!m.selected) {
        dialog_destruct();
    } else {
        marker_prompt_close();
        marker_popup_edit(m.editing_hz);
    }
    return true;
}

static bool marker_keyboard_ok() {
    auto &m = marker_editor;
    if (!m.selected) return marker_finish(m.save_name(textarea_window_get(), band_plan_region()), false);
    return marker_read_field() && marker_keyboard_back();
}

static void marker_keyboard(bool hz) {
    auto &m = marker_editor;
    m.editing_hz = hz;
    m.keyboard = true;
    lv_obj_clean(marker_prompt.obj);
    lv_obj_t *window = textarea_window_open(marker_keyboard_ok, marker_keyboard_back);
    lv_obj_t *text = textarea_window_text();
    lv_textarea_set_max_length(text, hz ? 10 : MARKER_NAME_BYTES);
    lv_obj_set_style_bg_color(text, TC(panel), 0);
    lv_obj_set_style_bg_opa(text, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(text, 6, 0);
    if (hz) {
        m.dial_step_hz = cfg_sm.p_mode_freq_step.get();
        textarea_window_digits();
        textarea_window_set(std::to_string(m.draft.hz).c_str());
    } else {
        textarea_window_initial_capital();
        if (m.selected) textarea_window_set(m.draft.name);
    }

    // Leave the bottom padding for the external keyboard hint.
    lv_coord_t line = lv_font_get_line_height(&sony_26);
    lv_obj_set_style_pad_top(window, line + 18, 0);
    lv_obj_t *heading = lv_label_create(window);
    lv_obj_set_style_text_font(heading, &sony_26, 0);
    lv_obj_set_style_text_color(heading, TC(accent), 0);
    if (hz) {
        char step[16];
        lv_label_set_text_fmt(heading, "Frequency (Hz)    Dial step %s", cfg_freq_step_text(m.dial_step_hz, step, sizeof step));
    } else {
        (lv_label_set_text)(heading, marker_mhz(m.draft.hz).c_str());
    }
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, -line - 5);
}

// A 560 px content area, matching the keyboard popup. Only the controls on
// the current panel belong to the encoder group.
static lv_obj_t *marker_panel(int height) {
    lv_obj_clean(marker_prompt.obj);
    lv_group_set_editing(keyboard_group, false);
    lv_obj_t *box = lv_obj_create(marker_prompt.obj);
    lv_obj_remove_style_all(box);
    lv_obj_add_style(box, &msg_style, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(box, 604, height + 44);
    lv_obj_set_style_pad_all(box, 20, 0);
    lv_obj_set_style_border_width(box, 2, 0);
    lv_obj_center(box);
    return box;
}

static lv_obj_t *marker_label(lv_obj_t *parent, const char *text, const lv_font_t *font, int width) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_width(label, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    (lv_label_set_text)(label, text);  // translate captions at the call site, never the saved name
    return label;
}

static lv_obj_t *marker_button(lv_obj_t *box, const char *text, int x, int y, int width, lv_event_cb_t cb) {
    lv_obj_t *button = lv_btn_create(box);
    lv_obj_remove_style_all(button);
    dialog_item(&marker_prompt, button);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, 54);
    lv_obj_set_style_radius(button, 8, 0);
    lv_obj_set_style_border_width(button, 2, 0);
    lv_obj_set_style_border_color(button, TC(control_border), 0);
    lv_obj_set_style_bg_color(button, TC(btn), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(button, TC(focus), LV_STATE_FOCUSED);
    lv_obj_set_style_text_color(button, TC(focus_text), LV_STATE_FOCUSED);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_center(marker_label(button, text, &sony_26, width - 18));
    return button;
}

static void marker_popup_edit(bool focus_hz) {
    auto &m = marker_editor;
    lv_obj_t *box = marker_panel(224);
    lv_obj_t *heading = marker_label(box, _("Edit marker"), &sony_26, 560);
    lv_obj_set_style_text_color(heading, TC(accent), 0);
    auto field = [](lv_event_t *e) {
        marker_keyboard(lv_event_get_current_target(e) == marker_editor.hz);
    };
    lv_obj_t *name = marker_label(box, _("Name"), &sony_22, 184);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, -45);
    m.name = marker_button(box, m.draft.name, 192, 40, 368, field);
    lv_obj_t *hz = marker_label(box, _("Frequency (Hz)"), &sony_22, 184);
    lv_obj_set_style_text_align(hz, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(hz, LV_ALIGN_LEFT_MID, 0, 19);
    m.hz = marker_button(box, std::to_string(m.draft.hz).c_str(), 192, 104, 368, field);
    marker_button(box, _("Save"), 0, 170, 274, [](lv_event_t *) {
        marker_finish(marker_editor.commit(band_plan_region(), false), false);
    });
    marker_button(box, _("Cancel"), 286, 170, 274, marker_close_cb);
    lv_group_focus_obj(focus_hz ? m.hz : m.name);
}

static void marker_popup_actions(bool confirm) {
    const auto &row = marker_editor.draft;
    lv_obj_t *box = marker_panel(confirm ? 186 : 146);
    if (confirm) {
        lv_obj_t *warning = marker_label(box, _("Delete marker?"), &sony_26, 560);
        lv_obj_set_style_text_color(warning, TC(err), 0);
    }
    lv_obj_t *name = marker_label(box, row.name, &sony_32, 560);
    lv_obj_set_y(name, confirm ? 40 : 0);
    std::string detail = marker_mhz(row.hz) + "     " +
                         (row.region ? i18n_tr(band_plan_name(row.region)) : _("All regions"));
    lv_obj_t *hint = marker_label(box, detail.c_str(), &sony_24, 560);
    lv_obj_set_y(hint, confirm ? 86 : 46);
    lv_obj_set_style_text_color(hint, TC(accent), 0);
    if (confirm) {
        // A second tap at the same position cannot confirm a deletion.
        lv_obj_t *cancel = marker_button(box, _("Cancel"), 0, 132, 368, marker_close_cb);
        marker_button(box, _("Delete"), 380, 132, 180, [](lv_event_t *) {
            marker_finish(marker_editor.commit(band_plan_region(), true), true);
        });
        lv_group_focus_obj(cancel);
    } else {
        lv_obj_t *edit = marker_button(box, _("Edit"), 0, 92, 180, [](lv_event_t *) {
            marker_popup_edit(false);
        });
        marker_button(box, _("Delete"), 190, 92, 180, [](lv_event_t *) {
            marker_popup_actions(true);
        });
        marker_button(box, _("Cancel"), 380, 92, 180, marker_close_cb);
        lv_group_focus_obj(edit);
    }
}

static void marker_prompt_open(lv_obj_t *parent) {
    // Capture touches outside the panel so they cannot tune the waterfall.
    marker_prompt.obj = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(marker_prompt.obj);
    lv_obj_set_size(marker_prompt.obj, LV_PCT(100), LV_PCT(100));
    lv_obj_clear_flag(marker_prompt.obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(marker_prompt.obj, LV_OBJ_FLAG_CLICKABLE);
    if (marker_editor.selected) marker_popup_actions(false);
    else marker_keyboard(false);
}

void settings_window_marker(lv_obj_t *parent) {
    if (dialog_is_run() || textarea_window_is_open() || !marker_prepare(true)) return;
    dialog_construct(&marker_prompt, parent);
    if (marker_editor.selected && !cfg_sm.p_custom_marks.get()) msg_update_text_fmt("Custom markers hidden");
}

static void ext_volt_warn_cb(lv_event_t *e) {
    lv_obj_t *s = lv_event_get_target(e);
    int       v = lv_slider_get_value(s);

    slider_text(s, v ? "%.1f V" : "Off", v / 10.0);
    cfg_sm.p_ext_volt_warn.set(v);
}

static void make_display_page() {
    uint8_t row;

    grid_create();
    row = card_begin("BACKLIGHT");
    row = make_backlight(row);
    /* For panels with stripes in the darkest shades: the display engine's gamma table sends 8..31 out as 32 (#239) */
    row = make_param_switch(row, "Panel stripes fix", cfg_sm.p_panel_stripes);
    card_end(row);

    row = card_begin("SPECTRUM");
    row = make_spectrum_show(row);
    if (cfg_sm.p_spectrum_show.get()) {
        row = make_spectrum_fill_peak(row);
        row = make_param_switch(row, "Fill gradient", cfg_sm.p_spectrum_fill_gradient);
        row = make_param_switch(row, "Fill by level", cfg_sm.p_spectrum_fill_level);   /* over the gradient when on */
        /* Filter passband on the spectrum and waterfall: the theme's colour or a preset (theme_filter_color()) */
        row = make_param_choice(row, "Filter colour",
                                " Theme \n Blue \n Cyan \n Green \n Yellow \n Orange \n Red \n Violet \n White ",
                                cfg_sm.p_filter_color);
        row = make_param_choice(row, "Filter shade", " Edges \n 25 % \n 50 % \n 75 % \n Full ", cfg_sm.p_filter_shade);
        /* Where it goes (#250): over the passband, or outside it with the passband clear */
        row = make_param_choice(row, "Shaded part", " Passband \n Outside ", cfg_sm.p_filter_shade_where);
        row = make_param_slider(row, "Height", &spectrum_height_slider);   /* live, at each step */
    }
    card_end(row);

    row = card_begin("WATERFALL");
    row = make_param_switch(row, "Waterfall", cfg_sm.p_wf_show);
    row = make_wf_mode(row);
    if (radio_caps() & HW_CAP_IF_SHIFT) {
        /* The LO stays while the dial turns (#243): not on the X6200, nor on an X6100 with a base before 1.1.9 */
        row = make_param_switch(row, "Cursor", cfg_sm.p_wf_cursor);
    }
    row = make_auto_offset(row);
    row = make_grid_min_max(row);
    row = make_waterfall_line_zoom(row);
    wl_row_label(row, "Smooth scroll");
    bool_switch(row++, 4, 3, SMALL_3, &params.waterfall_smooth_scroll);
    row = make_param_slider(row, "Speed", &wf_speed_slider);
    row = make_wf_3d(row);
    card_end(row);

    /* Overlays: shown with or without the spectrum */
    row = card_begin("MAIN SCREEN");
    row = make_param_switch(row, "Band plan", cfg_sm.p_band_plan);
    row = make_param_switch(row, "Calling marks", cfg_sm.p_call_marks);
    row = make_param_switch(row, "Custom markers", cfg_sm.p_custom_marks);
    marker_edit_btn = wl_button(row - 1, "Edit markers", marker_open_cb);
    row = make_param_switch(row, "Hold VOL to mark", cfg_sm.p_marker_hold);
    row = make_param_switch(row, "Memory channels", cfg_sm.p_channel_marks);
    row = make_param_switch(row, "Cluster spots", cfg_sm.p_cluster_spots_wf);
    row = make_param_switch(row, "Cluster column", cfg_sm.p_cluster_column);
    row = make_param_switch(row, "Broadcast names", cfg_sm.p_broadcast_name);
    row = make_param_switch(row, "Band name from list", cfg_sm.p_band_list_name);
    row = make_param_choice(row, "S-meter type", " Bars \n Needle ", cfg_sm.p_smeter_needle);
    /* Theme: as the theme draws it. Scale: green, yellow, red along the scale. Level: the lit bars all
     * in the colour of the signal */
    row = make_param_choice(row, "S-meter colours", " Theme \n Scale \n Level ", cfg_sm.p_smeter_color);
    row = make_param_switch(row, "Needle lamp", cfg_sm.p_smeter_lamp);
    /* The radio's own carriers found by Birdie Cal (APP): on the waterfall, and out of the passband */
    row = make_param_choice(row, "Birdies", " Off \n Marks \n Marks + notch ", cfg_sm.p_birdie_marks);
    /* Off: one waterfall zoom and one tuning step for every mode, a mode change keeps them */
    row = make_param_switch(row, "Zoom and step per mode", cfg_sm.p_zoom_step_per_mode);
    /* On: each zoom keeps the last step chosen at it, and a zoom change brings it back (#132) */
    row = make_param_switch(row, "Step per zoom", cfg_sm.p_step_per_zoom);
    /* The steps FST, a keyboard's + and _ and a knob's Step go through: from, to (freq_steps.h) */
    row = make_freq_steps(row);
    /* The box at the top right: the charge and the time left or to full, the voltages, the two in turn, or
     * the charge and the supply's voltage */
    row = make_param_choice(row, "Power display", " % + time \n Volts \n Alternate \n % + V ", cfg_sm.p_power_display);
    wl_row_label(row, "Low external voltage");
    int warn = cfg_sm.p_ext_volt_warn.get();
    row_slider(row_cell(row++, 3, 4, SMALL_4), warn, 0, 255, SMALL_4 - 115, ext_volt_warn_cb, nullptr,
               warn ? "%.1f V" : "Off", warn / 10.0);
    /* The callsign of General > STATION small on the main screen (main_call.h) and on the boot logo (#292) */
    row = make_param_switch(row, "Callsign", cfg_sm.p_callsign_show);
    /* The frequency on the main screen with a point after the kHz too, or as one decimal number (#344) */
    row = make_param_choice(row, "Frequency", " 14.074.000 \n 14.074000 ", cfg_sm.p_freq_one_dot);
    /* In CW the CW Tuner's bars and the decoder's WPM over the spectrum, or in the frequency strip between the band
     * and the frequency (freq_strip.c, #308). Four columns: "Frequency strip" ran over the arrow at three */
    wl_row_label(row, "CW tune and WPM");
    row_choice(row++, 1, 4, SMALL_4, " Spectrum \n Frequency strip ", cfg_sm.p_cw_tune_place.get(), int_choice_cb,
               &cfg_sm.p_cw_tune_place);
    wl_row_label(row, "CW bar position");
    lv_obj_t *position = row_choice(row++, 1, 3, SMALL_3, " Top \n Middle \n Bottom ", cfg_sm.p_cw_tune_position.get(),
                                    int_choice_cb, &cfg_sm.p_cw_tune_position);
    observers.emplace_back(cfg_sm.p_cw_tune_place.subscribe_and_notify(cw_position_follow, position));
    observers.emplace_back(cfg_sm.p_spectrum_show.subscribe(cw_position_follow, position));
    card_end(row);

    row = card_begin("INTERFACE");
    row = make_mag(row);
    wl_row_label(row, "Icon menus");   /* APP, Modes and the rail as icons: the next time they open */
    bool_switch(row++, 1, 3, SMALL_3, &params.icon_menus);
    row = make_param_switch(row, "Knob info", cfg_sm.p_knob_info);
    /* The main screen's buttons and knob lines hidden after so long without a key, back at the next (screen_main.c) */
    row = make_param_choice(row, "Hide buttons", " Off \n After 3 s \n After 5 s \n After 10 s ",
                            cfg_sm.p_buttons_hide);
    row = make_param_switch(row, "Keep knob lines", cfg_sm.p_knob_lines_stay);   /* not hidden with the buttons */
    /* A short press of VOL or the MFK: the next control on its list, as the stock firmware does (#282) */
    row = make_param_switch(row, "Knob press: next control", cfg_sm.p_knob_press_next);
#ifdef BOARD_X6200
    /* The lower knob's two rings: Stock, the outer one is the MFK and the inner one steps its control; Swapped, the
     * other way round, at once (mfk_rings.h, #354). The X6100's MFK has one ring */
    row = make_param_choice(row, "MFK rings", " Stock \n Swapped ", cfg_sm.p_mfk_rings);
#endif
    row = make_theme(row);
    row = make_font(row);
    row = make_language(row);
    /* CW / RTTY decoder text: Large or Compact (more lines), from SP2KMO's upstream c2fbe40c */
    row = make_param_choice(row, "Decoder text", " Large \n Compact ", cfg_sm.p_digi_text_compact);
    /* FT8/FT4 table: distance, country or both, from SP2KMO's upstream 3074180e.
     * Four columns: "Country + km" ran over the arrow at three. */
    wl_row_label(row, "FT8/FT4 info");
    row_choice(row++, 1, 4, SMALL_4, " km \n mi \n Country \n Country + km \n Country + mi ", cfg_sm.p_ft8_info.get(),
               int_choice_cb, &cfg_sm.p_ft8_info);
    card_end(row);
}

/* Boot sound (#289): Off, CQ CQ (the switch's on up to v0.3.12), the callsign or an own text, in CW with the boot
 * logo (bootanim/bootanim.c, boot_cw.h). The own text's row only with Own text: the page again after the event, as
 * for the spectrum. The note says what it plays and how fast */
static lv_obj_t *boot_sound_dd;
static bool      boot_kbd;      /* the own text's keyboard open */

static void boot_note(lv_obj_t *note) {
    int         choice = cfg_sm.p_boot_sound.get();
    std::string own    = cfg_sm.p_boot_text.get();
    const char *text   = boot_cw_text(choice, params.callsign.x, own.c_str());
    boot_cw_t   cw;

    if (!text || !boot_cw_plan(text, &cw)) {
        lv_label_set_text(note, "");
    } else if (choice == BOOT_SOUND_CALL && !strcmp(text, BOOT_CW_CQ)) {
        lv_label_set_text(note, "No callsign set: CQ CQ");
    } else if (choice == BOOT_SOUND_TEXT && !strcmp(text, BOOT_CW_CQ)) {
        lv_label_set_text(note, "No text yet: CQ CQ");
    } else if (cw.used < strlen(text) && choice == BOOT_SOUND_CALL) {
        lv_label_set_text_fmt(note, "Only %.*s, %d WPM", (int)cw.used, text, 1200 / cw.dit_ms);
    } else if (cw.used < strlen(text)) {     /* the text is on the row under it: its part as a number, on two lines */
        lv_label_set_text_fmt(note, "First %d characters, %d WPM", (int)cw.used, 1200 / cw.dit_ms);
    } else if (choice == BOOT_SOUND_CALL) {
        lv_label_set_text_fmt(note, "%s, %d WPM", text, 1200 / cw.dit_ms);
    } else {
        lv_label_set_text_fmt(note, "%d WPM", 1200 / cw.dit_ms);
    }
}

static void boot_sound_page(void *arg) {
    if (!page) {
        return;
    }
    make_audio_page();
    lv_group_focus_obj(boot_sound_dd);
}

static void boot_sound_cb(lv_event_t *e) {
    lv_async_call(boot_sound_page, NULL);
}

static bool boot_kbd_close() {
    boot_kbd = false;
    textarea_window_close();
    make_audio_page();
    return true;
}

static bool boot_kbd_ok() {
    char      text[BOOT_CW_TEXT_MAX + 1];
    boot_cw_t cw;

    boot_cw_clean(textarea_window_get(), text);
    cfg_sm.p_boot_text.set(text);
    if (boot_cw_plan(text, &cw) && cw.used < strlen(text)) {
        msg_update_text_fmt("Boot sound: only \"%.*s\" fits", (int)cw.used, text);
    }
    return boot_kbd_close();
}

static void boot_text_cb(lv_event_t *e) {
    boot_kbd = true;
    lv_group_remove_all_objs(keyboard_group);
    textarea_window_open(boot_kbd_ok, boot_kbd_close);
    lv_textarea_set_max_length(textarea_window_text(), BOOT_CW_TEXT_MAX);
    lv_textarea_set_accepted_chars(textarea_window_text(), BOOT_CW_TEXT_CHARS "abcdefghijklmnopqrstuvwxyz");
    lv_textarea_set_placeholder_text(textarea_window_text(), "Boot text");
    textarea_window_set(cfg_sm.p_boot_text.get().c_str());
}

/* Settings closed with the keyboard open */
static void boot_delete_cb(lv_event_t *e) {
    if (boot_kbd) {
        boot_kbd = false;
        textarea_window_close();
    }
}

static uint8_t make_boot_sound(uint8_t row) {
    wl_row_label(row, "Boot sound");
    boot_sound_dd = row_choice(row, 1, 3, SMALL_3, " Off \n CQ CQ \n Callsign \n Own text ", cfg_sm.p_boot_sound.get(),
                               int_choice_cb, &cfg_sm.p_boot_sound);
    lv_obj_add_event_cb(boot_sound_dd, boot_sound_cb, LV_EVENT_VALUE_CHANGED, NULL);
    boot_note(wl_note(row++));
    if (cfg_sm.p_boot_sound.get() == BOOT_SOUND_TEXT) {
        std::string own = cfg_sm.p_boot_text.get();
        lv_obj_t   *btn;
        lv_obj_t   *label;

        wl_row_label(row, "Boot text");
        /* Four cells: 16 characters were cut at both ends in three */
        btn   = wl_button(row, "", boot_text_cb);
        label = lv_obj_get_child(btn, 0);
        lv_obj_set_size(btn, SMALL_4, ROW_H - 4);
        lv_obj_set_grid_cell(btn, LV_GRID_ALIGN_END, 3, 4, LV_GRID_ALIGN_CENTER, row++, 1);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_size(label, SMALL_4 - 16, lv_font_get_line_height(lv_obj_get_style_text_font(label, 0)));
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        (lv_label_set_text)(label, own.empty() ? "-" : own.c_str());   /* the user's, not translated */
    }
    lv_obj_add_event_cb(grid, boot_delete_cb, LV_EVENT_DELETE, NULL);
    return row;
}

static void make_audio_page() {
    uint32_t caps = radio_caps();
    uint8_t  row;

    grid_create();
    row = card_begin("RX AUDIO");
    row = make_sp_mode(row);
    row = make_line_gain(row);
    row = make_audio_gain(row);
    row = make_boot_sound(row);
    row = make_param_switch(row, "Speaker always off", cfg_sm.p_speaker_off);   /* a remote station */
    card_end(row);

#ifdef BOARD_X6200     /* the X6100's are on the KEY pages alone, as they were */
    if (caps & HW_CAP_CW_PEAK) {
        row = card_begin("CW PEAK");
        row = make_cw_peak(row);
        card_end(row);
    }
#endif

    row = card_begin("SCREEN REC");
    row = make_screen_rec_split(row);
    card_end(row);

    if (caps & (HW_CAP_COMP_SHAPE | HW_CAP_TX_FILTER | HW_CAP_FM_EMP)) {
        row = card_begin("TX AUDIO");
        if (caps & HW_CAP_TEST_BASE) {
            row = info_row(row, "Test base", TEST_BASE_NOTE);
        }
        if (caps & HW_CAP_COMP_SHAPE) {
            row = make_comp(row);
        }
        if (caps & HW_CAP_TX_FILTER) {
            row = make_tx_filter(row);
        }
        if (caps & HW_CAP_FM_EMP) {
            row = make_param_switch(row, "FM pre/de-emphasis", cfg_sm.p_fm_emphasis);
        }
        card_end(row);
    }

    row = card_begin("MICROPHONE");
    row = make_mic(row, "Input", cfg_sm.p_mic);
    row = make_param_slider(row, "Hand mic", &hmic_slider);
    row = make_param_slider(row, "Built-in", &imic_slider);
    /* The TX monitor: your own transmission on the speaker, muted with it (radio.c). On VOL 2:2 until #271 */
    row = make_param_slider(row, "Moni level", &moni_slider);
    card_end(row);

    row = card_begin("VOX");
    row = make_param_switch(row, "On", cfg_sm.p_vox_en);
    row = make_param_slider(row, "Gain", &vox_gain_slider);
    row = make_param_slider(row, "Anti-VOX", &vox_ag_slider);
    row = make_param_slider(row, "Delay", &vox_delay_slider);
    card_end(row);

    row = card_begin("AGC");
    row = make_param_switch(row, "Hang", cfg_sm.p_agc_hang);
    row = make_param_slider(row, "Knee", &agc_knee_slider);
    row = make_param_slider(row, "Slope", &agc_slope_slider);
    card_end(row);
}

/* The network name (x6100-hostname): the hostname, announced by mDNS as <name>.local, so the
 * web pages and the TCI server are found without an address. Saved on the DATA partition. */

#define NN_CONF BOARD_DATA "/hostname.conf"
#define NN_MAX  32

static void nn_load(char *out, size_t size) {
    FILE *f = fopen(NN_CONF, "r");

    out[0] = 0;
    if (f) {
        if (fgets(out, size, f)) {
            out[strcspn(out, " \r\n")] = 0;
        }
        fclose(f);
    }
    if (!out[0]) {
        snprintf(out, size, "%s", BOARD_NAME_LOWER);   /* x6100-hostname's default too */
    }
}

/* The first-start guide's last step names the web configurator by it */
extern "C" void settings_network_name(char *out, size_t size) {
    nn_load(out, size);
}

/* Letters, digits and '-', 1 to 32, not starting or ending with '-' (x6100-hostname checks too) */
static bool nn_valid(const char *s) {
    size_t n = strlen(s);

    if (n < 1 || n > NN_MAX || s[0] == '-' || s[n - 1] == '-') {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        if (!isalnum((unsigned char)s[i]) && s[i] != '-') {
            return false;
        }
    }
    return true;
}

static void nn_done_cb(const char *out, int status, void *user) {
    if (status != 0) {
        msg_update_text_fmt("Network name not set");
    } else {
        char name[NN_MAX + 1];

        nn_load(name, sizeof(name));
        msg_update_text_fmt("Reachable as %s.local", name);
    }
    if ((intptr_t)user == wl_gen && wl_tab && strcmp(wl_tab, "Wireless") == 0) {
        make_wireless_page();
    }
}

static bool nn_kbd_ok() {
    char val[64];
    char cmd[128];

    snprintf(val, sizeof(val), "%s", textarea_window_get());
    if (!nn_valid(val)) {
        msg_update_text_fmt("Letters, digits and '-', up to 32");
        return false;
    }
    snprintf(cmd, sizeof(cmd), "/usr/sbin/x6100-hostname set %s", val);
    sh_run(cmd, nn_done_cb, (void *)(intptr_t)wl_gen);
    return wl_kbd_close();
}

static void nn_edit_cb(lv_event_t *e) {
    char name[NN_MAX + 1];

    nn_load(name, sizeof(name));
    wl_kbd = true;
    lv_group_remove_all_objs(keyboard_group);
    textarea_window_open(nn_kbd_ok, wl_kbd_close);
    lv_textarea_set_max_length(textarea_window_text(), NN_MAX);
    lv_textarea_set_accepted_chars(textarea_window_text(), "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-");
    lv_textarea_set_placeholder_text(textarea_window_text(), "Network name");
    textarea_window_set(name);
}

static uint8_t make_network_name(uint8_t row) {
    char      name[NN_MAX + 1];
    char      local[NN_MAX + 8];
    lv_obj_t *obj;

    /* The card uses col_station: a label and one control, as the Station card */
    nn_load(name, sizeof(name));
    snprintf(local, sizeof(local), "%s.local", name);
    wl_row_label(row, "Name");
    obj = wl_button(row, name, nn_edit_cb);
    lv_obj_set_size(obj, 150, ROW_H - 4);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, row, 1);
    row++;
    wl_row_label(row, "Reachable as");
    obj = wl_label(grid, SF(22), theme_hex(TC_text_value), 0);
    lv_label_set_text(obj, local);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, row, 1);
    return row + 1;
}

/* Tailscale (x6100-tailscale): the switch and Log out run the helper, the rest follows the status file
 * its supervisor keeps, read with the page's timer (the helper itself takes a second of CPU to start) */
#define TS_CTL    "/usr/sbin/x6100-tailscale"
#define TS_STATUS "/run/tailscale/status"
#define TS_CONF   BOARD_DATA "/tailscale.conf"
#define TS_QR     150
#define TS_ARM_MS 5000      /* Log out: the second press within this */

struct ts_status_t {
    char state[16];
    char text[96];
    char url[160];
    char name[96];
    char ip[48];
    bool enabled;           /* the setting, as the web page shows it */
    /* Funnel (#58): the browser Panel on the internet */
    char funnel[12];        /* off, starting, enable, on, error */
    char funnel_text[160];
    char funnel_url[200];   /* the admin console's link that allows Funnel on the tailnet */
    char pub[128];          /* https://<name>/panel */
    bool funnel_on;         /* the setting */
};

static struct {
    lv_obj_t *sw, *text, *addr, *qr, *qr_note, *logout, *logout_note;
    lv_obj_t *fsw, *fnote, *pub;
    uint32_t  armed;        /* Log out pressed once, at this tick: 0 none */
    char      url[200];     /* the link the code shows: the login's, or the one that allows Funnel */
    bool      busy;         /* a command runs: the switch is not set back from the file meanwhile */
    bool      shown;        /* the page has had its first update: a login wanted after that scrolls to the code */
} ts;

/* The page is gone: late callbacks must not touch its objects */
static void ts_forget() {
    ts = {};
}

static void ts_load(ts_status_t *st) {
    char line[256];
    FILE *f = fopen(TS_STATUS, "r");

    *st = {};
    strcpy(st->state, "off");
    strcpy(st->text, "Off");
    if (!f) {
        return;
    }
    while (fgets(line, sizeof(line), f)) {
        char *v = strchr(line, '=');

        if (!v) continue;
        *v++ = '\0';
        v[strcspn(v, "\r\n")] = '\0';
        if (strcmp(line, "state") == 0) snprintf(st->state, sizeof(st->state), "%s", v);
        else if (strcmp(line, "text") == 0) snprintf(st->text, sizeof(st->text), "%s", v);
        else if (strcmp(line, "url") == 0) snprintf(st->url, sizeof(st->url), "%s", v);
        else if (strcmp(line, "name") == 0) snprintf(st->name, sizeof(st->name), "%s", v);
        else if (strcmp(line, "ip") == 0) snprintf(st->ip, sizeof(st->ip), "%s", v);
        else if (strcmp(line, "funnel") == 0) snprintf(st->funnel, sizeof(st->funnel), "%s", v);
        else if (strcmp(line, "funnel_text") == 0) snprintf(st->funnel_text, sizeof(st->funnel_text), "%s", v);
        else if (strcmp(line, "funnel_url") == 0) snprintf(st->funnel_url, sizeof(st->funnel_url), "%s", v);
        else if (strcmp(line, "public") == 0) snprintf(st->pub, sizeof(st->pub), "%s", v);
    }
    fclose(f);
    f = fopen(TS_CONF, "r");
    if (f) {
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "enabled=1", 9) == 0) st->enabled = true;
            if (strncmp(line, "funnel=1", 8) == 0) st->funnel_on = true;
        }
        fclose(f);
    }
}

static void ts_busy(bool on) {
    ts.busy = on;
    if (on) {
        lv_obj_add_state(ts.sw, LV_STATE_DISABLED);
        lv_obj_add_state(ts.logout, LV_STATE_DISABLED);
        lv_obj_add_state(ts.fsw, LV_STATE_DISABLED);
    } else {
        lv_obj_clear_state(ts.sw, LV_STATE_DISABLED);
    }
}

/* Funnel's rows (#58): the switch, which needs Tailscale connected (off it can always be turned), its note, and
 * Public: the address on the internet, or what Funnel waits for. Returns the link the code shows for it, NULL none */
static const char *ts_funnel_update(const ts_status_t *st, bool running) {
    bool on = strcmp(st->funnel, "on") == 0, enable = strcmp(st->funnel, "enable") == 0 && st->funnel_url[0];

    if (st->funnel_on != lv_obj_has_state(ts.fsw, LV_STATE_CHECKED)) {
        if (st->funnel_on) lv_obj_add_state(ts.fsw, LV_STATE_CHECKED);
        else lv_obj_clear_state(ts.fsw, LV_STATE_CHECKED);
    }
    if (running || st->funnel_on) lv_obj_clear_state(ts.fsw, LV_STATE_DISABLED);
    else lv_obj_add_state(ts.fsw, LV_STATE_DISABLED);
    if (st->funnel_on && !remote_server_get_enabled())
        lv_label_set_text(ts.fnote, "BROWSER REMOTE is off (General): turn it on");
    else
        lv_label_set_text(ts.fnote, running || st->funnel_on ? "the Panel alone; pair browsers at home"
                                                             : "needs Tailscale connected");
    if (on && st->pub[0])
        lv_label_set_text(ts.pub, st->pub);
    else if (st->funnel_on && st->funnel_text[0])
        lv_label_set_text(ts.pub, st->funnel_text);
    else if (st->funnel_on)
        lv_label_set_text(ts.pub, "Waiting for Tailscale...");
    else
        lv_label_set_text(ts.pub, "-");
    return enable ? st->funnel_url : NULL;
}

static uint32_t ts_tell_until;   /* lv_tick: new statuses spoken until then (a command was given) */
static char     ts_told[64];

static void ts_update() {
    ts_status_t st;

    if (!ts.text) {
        return;
    }
    ts_load(&st);
    bool running = strcmp(st.state, "running") == 0;
    bool login = strcmp(st.state, "login") == 0 && st.url[0];

    if (ts.busy) {
        return;             /* the command's own text stays until it is done */
    }
    if (st.enabled != lv_obj_has_state(ts.sw, LV_STATE_CHECKED)) {
        if (st.enabled) lv_obj_add_state(ts.sw, LV_STATE_CHECKED);
        else lv_obj_clear_state(ts.sw, LV_STATE_CHECKED);
    }
    lv_label_set_text(ts.text, st.text);
    if (ts_tell_until && (int32_t)(ts_tell_until - lv_tick_get()) > 0 && strcmp(ts_told, st.text)) {
        snprintf(ts_told, sizeof(ts_told), "%s", st.text);
        voice_say_text_fmt("Tailscale: %s", st.text);
    }
    if (running) {
        lv_label_set_text_fmt(ts.addr, "%s  %s", st.name, st.ip);
    } else {
        lv_label_set_text(ts.addr, "-");
    }
    /* The code: the login's link, or the one that allows Funnel on the tailnet (never both: Funnel waits for
     * Tailscale connected) */
    const char *enable = ts_funnel_update(&st, running);
    const char *code   = login ? st.url : enable;
    if (code) {
        lv_obj_clear_flag(ts.qr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(ts.qr_note, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(ts.qr_note, login ? "Scan with a phone and log in to Tailscale, or open the link on the web "
                                              "page: Remote > Tailscale"
                                            : "Scan with a phone and allow Funnel for your tailnet in Tailscale's admin "
                                              "console, or open the link on the web page: Remote > Tailscale");
    } else {
        lv_obj_add_flag(ts.qr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ts.qr_note, LV_OBJ_FLAG_HIDDEN);
    }
    if (code && strcmp(ts.url, code) != 0) {
        bool first = !ts.url[0];

        snprintf(ts.url, sizeof(ts.url), "%s", code);
        lv_qrcode_update(ts.qr, ts.url, strlen(ts.url));
        if (first && ts.shown) {   /* turned on here: the code comes into view (it is below the switch) */
            lv_obj_update_layout(ts.qr);
            lv_obj_scroll_to_view_recursive(ts.qr, LV_ANIM_ON);
        }
    }
    ts.shown = true;
    if (running || strcmp(st.state, "approval") == 0) lv_obj_clear_state(ts.logout, LV_STATE_DISABLED);
    else lv_obj_add_state(ts.logout, LV_STATE_DISABLED);
    if (ts.armed && lv_tick_elaps(ts.armed) > TS_ARM_MS) {
        ts.armed = 0;
        lv_label_set_text(ts.logout_note, "asks for a new login");
    }
}

static void ts_done_cb(const char *out, int status, void *user) {
    ts_tell_until = lv_tick_get() + 60000;
    ts_told[0] = 0;
    if ((intptr_t)user == wl_gen) {
        ts_busy(false);
    }
    if (status != 0) {
        const char *e = strstr(out, "error ");

        msg_update_text_fmt("Tailscale: %s", e ? e + 6 : "the helper failed");
    }
    if ((intptr_t)user == wl_gen) {
        ts_update();
    }
}

static void ts_switch_cb(lv_event_t *e) {
    bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);

    if (ts.busy) {
        return;
    }
    ts_busy(true);          /* one command at a time: off and on at once lost the on */
    lv_label_set_text(ts.text, on ? "Starting Tailscale..." : "Stopping Tailscale...");
    sh_run(on ? TS_CTL " on" : TS_CTL " off", ts_done_cb, (void *)(intptr_t)wl_gen);
}

/* Funnel (#58): only the setting; the supervisor sets tailscaled within its next poll, and Public follows */
static void ts_funnel_cb(lv_event_t *e) {
    bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);

    if (ts.busy) {
        return;
    }
    ts_busy(true);
    lv_label_set_text(ts.pub, on ? "Turning Funnel on..." : "Turning Funnel off...");
    sh_run(on ? TS_CTL " funnel on" : TS_CTL " funnel off", ts_done_cb, (void *)(intptr_t)wl_gen);
}

/* Two presses: worked through the browser remote over Tailscale, it cuts that very connection */
static void ts_logout_cb(lv_event_t *e) {
    if (ts.busy || lv_obj_has_state(ts.logout, LV_STATE_DISABLED)) {
        return;
    }
    if (!ts.armed || lv_tick_elaps(ts.armed) > TS_ARM_MS) {
        ts.armed = lv_tick_get() | 1;
        lv_label_set_text(ts.logout_note, "press again to log out");
        voice_say_text_fmt("Press again to log out");
        return;
    }
    ts.armed = 0;
    lv_label_set_text(ts.logout_note, "asks for a new login");
    ts_busy(true);
    lv_label_set_text(ts.text, "Logging out...");
    sh_run(TS_CTL " logout", ts_done_cb, (void *)(intptr_t)wl_gen);
}

static uint8_t make_tailscale(uint8_t row) {
    ts = {};
    wl_row_label(row, "Tailscale");
    ts.sw = bt_switch_cell(row, 1, false, ts_switch_cb);
    row++;

    wl_row_label(row, "Status");
    ts.text = wl_label(grid, SF(22), theme_hex(TC_text_value), 0);
    lv_obj_set_size(ts.text, SMALL_6, lv_font_get_line_height(SF(22)));   /* one line, then dots */
    lv_label_set_long_mode(ts.text, LV_LABEL_LONG_DOT);
    lv_obj_set_grid_cell(ts.text, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    row++;

    wl_row_label(row, "Address");
    ts.addr = wl_label(grid, SF(22), theme_hex(TC_text_dim), 0);
    lv_obj_set_size(ts.addr, SMALL_6, lv_font_get_line_height(SF(22)));
    lv_label_set_long_mode(ts.addr, LV_LABEL_LONG_DOT);
    lv_obj_set_grid_cell(ts.addr, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    row++;

    /* Funnel (#58): the browser Panel on the internet, at the address Public shows */
    wl_row_label(row, "Funnel");
    ts.fsw = bt_switch_cell(row, 1, false, ts_funnel_cb);
    ts.fnote = wl_note(row);
    lv_label_set_text(ts.fnote, "the Panel alone; pair browsers at home");
    row++;

    wl_row_label(row, "Public");
    ts.pub = wl_label(grid, SF(22), theme_hex(TC_text_value), 0);
    lv_obj_set_width(ts.pub, SMALL_6);
    lv_label_set_long_mode(ts.pub, LV_LABEL_LONG_WRAP);     /* the address whole: it is typed from here */
    lv_obj_set_style_pad_ver(ts.pub, (ROW_H - lv_font_get_line_height(SF(22))) / 2, 0);   /* one line: a row's height */
    lv_obj_set_grid_cell(ts.pub, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    lv_label_set_text(ts.pub, "-");
    row_dsc[row] = LV_GRID_CONTENT;
    row++;

    /* While a login is wanted, or Funnel waits to be allowed on the tailnet: the link as a code for a phone, with a
     * quiet zone round it */
    ts.qr = lv_qrcode_create(grid, TS_QR, lv_color_black(), lv_color_white());
    lv_obj_set_style_border_color(ts.qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(ts.qr, 8, 0);
    lv_obj_set_grid_cell(ts.qr, LV_GRID_ALIGN_START, 1, 3, LV_GRID_ALIGN_CENTER, row, 1);
    dialog_item(&dialog, ts.qr);   /* the knob reaches it while it shows: Log out below is off until a login */
    /* Focused, it keeps its white quiet zone (the theme's focus border would replace it): an outline round it */
    lv_obj_set_style_border_color(ts.qr, lv_color_white(), LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(ts.qr, 8, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_color(ts.qr, TC(focus), LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(ts.qr, 3, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(ts.qr, 2, LV_STATE_FOCUSED);
    ts.qr_note = wl_note(row);
    lv_label_set_text(ts.qr_note, "Scan with a phone and log in to Tailscale, or open the link on the web page: "
                                  "Remote > Tailscale");
    lv_obj_add_flag(ts.qr, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ts.qr_note, LV_OBJ_FLAG_HIDDEN);
    row_dsc[row] = LV_GRID_CONTENT;
    row++;

    wl_row_label(row, "Login");
    ts.logout = wl_button(row, "Log out", ts_logout_cb);
    ts.logout_note = wl_note(row);
    lv_label_set_text(ts.logout_note, "asks for a new login");
    return row + 1;
}

static void make_wireless_page() {
    grid_delete();
    grid_create();
    uint8_t row;

    wl_tab = "Wireless";
    row = card_begin("WIFI");
    row = make_wifi(row);
    card_end(row);

    if (!wifi_drafts.empty()) {
        row = card_begin("WIFI IP SETTINGS");
        row = make_wifi_ip(row);
        card_end(row);
    }

    row = card_begin("NETWORK NAME", col_station);
    row = make_network_name(row);
    card_end(row);

    row = card_begin("TAILSCALE");
    row = make_tailscale(row);
    card_end(row);
    ts_update();

    eth_info_t in;

    eth_get_info(&in);
    eth = {};
    eth_shown = in.present;
    if (eth_shown) {
        row = card_begin("ETHERNET");
        row = make_ethernet(row);
        card_end(row);
    }

    lv_obj_add_event_cb(grid, wl_delete_cb, LV_EVENT_DELETE, NULL);
    wl_timer = lv_timer_create(wl_timer_cb, 1000, NULL);
    wifi_update();
    eth_update();
}

/* Bluetooth: the adapter, the devices (bt_dev.c), the headphone audio
 * (btaudio-ctl) and the CAT bridge (btcat). Nothing here waits: bt_dev's
 * worker talks to BlueZ, the page reads what it saw. */

static void bt_adapter_update() {
    bt_adapter_t a;
    int          left = bt_dev_visible_s();
    const char  *text = "";

    bt_dev_adapter(&a);
    if (!a.seen) {
        wl_pill(bt.pill, NULL, 0, 0);
        text = "-";
    } else if (!a.bluez) {
        wl_pill(bt.pill, "off", theme_hex(TC_chip), theme_hex(TC_text_value));
        text = "Bluetooth service not running";
    } else if (!a.present) {
        wl_pill(bt.pill, "off", theme_hex(TC_chip), theme_hex(TC_text_value));
        text = params.wifi_enabled.x ? "no adapter" : "WiFi/BT chip off (Wireless)";
    } else if (!a.powered) {
        wl_pill(bt.pill, "off", theme_hex(TC_chip), theme_hex(TC_text_value));
    } else if (left > 0) {
        wl_pill(bt.pill, "pairing", theme_hex(TC_pill_hp), theme_hex(TC_accent));
        text = "visible and pairable";
    } else {
        wl_pill(bt.pill, "on", theme_hex(TC_ok_bg), theme_hex(TC_ok));
        text = "hidden";
    }
    lv_label_set_text(bt.state, text);
    lv_label_set_text(bt.addr, a.present && a.addr[0] ? a.addr : "-");

    bool dongle = false;
    bool in_use = bt_adapter_sys(NULL, 0, &dongle) && dongle;
    bool untold = !in_use && bt_adapter_untold();   /* one is there that may be the radio's own: no headset on it */
    char src[128];

    if (bt.dongle_note) {
        lv_label_set_text(bt.dongle_note, !bt_dev_dongle_get() ? "the radio's own in use" :
                                          in_use ? "in use, the radio's own off" :
                                          untold ? "not recognised, no mic" : "not plugged in");
    }

    /* The mic: hands-free on a dongle (btaudio-ctl names it), else headphones without one, else nothing */
    if (btaudio_mic_source(src, sizeof(src))) {
        wl_pill(bt.mic_pill, "hands-free", theme_hex(TC_ok_bg), theme_hex(TC_ok));
        lv_label_set_text(bt.mic, "side PTT or its button");
        lv_obj_clear_state(bt.mic_gain, LV_STATE_DISABLED);
        micgain_follow(src);
    } else {
        bool hp = access("/tmp/btaudio-hp", F_OK) == 0;

        wl_pill(bt.mic_pill, hp ? "none" : NULL, theme_hex(TC_chip), theme_hex(TC_text_value));
        lv_label_set_text(bt.mic, !bt_dev_dongle_get() ? "with a USB dongle only" :
                                  untold ? "dongle not recognised" : !in_use ? "no dongle plugged in" :
                                  hp ? "none: music only (A2DP)" : "no headset");
        lv_obj_add_state(bt.mic_gain, LV_STATE_DISABLED);
    }

    /* The gain shown is this headset's (micgain_follow) or the auto gain's after an over: the slider follows, but not
     * under a finger */
    int32_t gain = param_i_get(cfg_bt_mic_gain);

    if (lv_slider_get_value(bt.mic_gain) != gain && !lv_obj_has_state(bt.mic_gain, LV_STATE_PRESSED)
        && !lv_slider_is_dragged(bt.mic_gain)) {
        lv_slider_set_value(bt.mic_gain, gain, LV_ANIM_OFF);
        slider_text(bt.mic_gain, "%i dB", (int)gain);
    }

    char others[44];

    if (btaudio_mic_source(src, sizeof(src))) {
        wl_pill(bt.kept_pill, "this headset", theme_hex(TC_chip), theme_hex(TC_text_value));
        lv_label_set_text(bt.kept, micgain_others(others, sizeof(others)) ? others : "one per headset");
    } else {
        wl_pill(bt.kept_pill, NULL, 0, 0);
        lv_label_set_text(bt.kept, micgain_others(others, sizeof(others)) ? others : "-");
    }
}

/* btcat writes the number of its clients while it runs */
static void bt_cat_update() {
    int   n = -1;
    FILE *f = fopen("/tmp/btcat.clients", "r");

    if (f) {
        if (fscanf(f, "%d", &n) != 1) n = 0;
        fclose(f);
    }
    if (n < 0) {
        lv_label_set_text(bt.cat, "bridge not running");
    } else if (n == 0) {
        lv_label_set_text(bt.cat, "none connected");
    } else {
        lv_label_set_text_fmt(bt.cat, "%i connected", n);
    }
}

static void bt_timer_cb(lv_timer_t *t) {
    bt_update();
    bt_adapter_update();
    bt_button_update();
    bt_cat_update();
    if (++bt_ticks % 2 == 0) {
        bt_dev_refresh();
    }
}

static void bt_page_delete_cb(lv_event_t *e) {
    wl_gen++;
    bt_forget_objs();
    lv_timer_del(bt_timer);
    bt_timer = NULL;
}

/* A value after a row label, as WiFi's Status: a pill and a text, or a text */
static lv_obj_t * bt_value_row(uint8_t row, const char *label, lv_obj_t **pill) {
    lv_obj_t *obj = lv_obj_create(grid);

    wl_row_label(row, label);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, 12, 0);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_START, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    if (pill) *pill = wl_pill_create(obj, 0);
    return wl_label(obj, SF(22), theme_hex(TC_text), 0);
}

static void make_bluetooth_page() {
    grid_delete();
    grid_create();
    uint8_t row;

    wl_tab = "Bluetooth";
    bt.found.clear();
    bt.note.clear();
    bt.was_scanning = false;

    row = card_begin("ADAPTER");
    row = make_bt_power(row);
    bt.state = bt_value_row(row++, "Status", &bt.pill);
    bt.addr = bt_value_row(row++, "Address", NULL);
    row = make_bt_dongle(row);
    row = make_bt_pairing(row);
    card_end(row);

    row = card_begin("DEVICES");
    row = make_bt_devices(row);
    card_end(row);

    row = card_begin("HEADPHONES");
    row = make_headphones(row);
    card_end(row);

    row = card_begin("BUTTON PTT");
    row = make_bt_button(row);
    card_end(row);

    row = card_begin("BLUETOOTH CAT");
    bt.cat = bt_value_row(row++, "Clients", NULL);
    lv_label_set_text(bt_value_row(row++, "Port", NULL), "SPP, channel 1");
    card_end(row);

    lv_obj_add_event_cb(grid, bt_page_delete_cb, LV_EVENT_DELETE, NULL);
    bt_ticks = 0;
    bt_timer = lv_timer_create(bt_timer_cb, 1000, NULL);
    bt_dev_refresh();
    bt_update();
    bt_adapter_update();
    bt_button_update();
    bt_cat_update();
    /* Headphone volume and RX switch once; wl_gen drops the answer if the page is left */
    btaudio_run("status", bt_status_done, (void *)(intptr_t)wl_gen);
}

/* A row of text, as high as the Update rows: Version to Baseband in option rows left the Update
 * line under the first control half cut at the page's bottom edge as the page opened with the
 * taller buttons (62 px: DejaVu, VISION), and the knob does not scroll above the first control (#82) */
static uint8_t info_row(uint8_t row, const char *label, const char *val) {
    wl_row_label(row, label);
    lv_obj_t *obj = lv_label_create(grid);
    lv_label_set_text(obj, val);
    lv_obj_set_style_text_color(obj, TC(text), 0);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_END, 1, 6, LV_GRID_ALIGN_CENTER, row, 1);
    row_dsc[row] = INFO_ROW_H;
    /* With speech on, a stop of the knob: the row read as the knob passes ("Version, v0.3.12"); it has nothing
     * to change, the knob goes on to the next */
    if (voice_is_on()) {
        dialog_item(&dialog, obj);
    }
    return row + 1;
}

/* A page object went with the page: the pointer to it is cleared */
static void ptr_clear_cb(lv_event_t *e) {
    *(lv_obj_t **)lv_event_get_user_data(e) = NULL;
}

/* Status line under an Update button: one line, cut with ... so the page fits without scrolling */
static lv_obj_t * upd_line(uint8_t row) {
    lv_obj_t *obj = lv_label_create(grid);

    lv_obj_set_style_text_color(obj, TC(text_dim), 0);
    lv_obj_set_style_text_font(obj, SF(16), 0);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    lv_obj_set_size(obj, lv_pct(100), lv_font_get_line_height(SF(16)));   /* fixed height: DOT cuts instead of wrapping */
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_STRETCH, 0, 7, LV_GRID_ALIGN_CENTER, row, 1);
    row_dsc[row] = UPD_NOTE_H;
    return obj;
}

/* Broadcast list (Update): x6100-broadcast-update downloads EiBi's schedule for the SWL panel and
 * the broadcast name; a timer shows its progress file, at the end broadcast_db reads the new list. */
#define BC_CTL      "/usr/sbin/x6100-broadcast-update"
#define BC_INFO     BOARD_DATA "/broadcast.info"
#define BC_PROGRESS BOARD_DATA "/.broadcast.progress"

static lv_obj_t   *bc_note;
static lv_timer_t *bc_timer;
static bool        bc_busy;

/* on the screen only: the row's standing note and the download's progress */
static void bc_show(const char *s) {
    if (bc_note) lv_label_set_text(bc_note, s);
}

/* on the screen and spoken: what a press of Update brought */
static void bc_say(const char *s) {
    bc_show(s);
    voice_say_text_fmt("%s", s);
}

/* 9593 as "9,593" */
static void bc_thousands(char *out, size_t n, int v) {
    if (v >= 1000) snprintf(out, n, "%d,%03d", v / 1000, v % 1000);
    else snprintf(out, n, "%d", v);
}

static void bc_timer_cb(lv_timer_t *t) {
    FILE *f = fopen(BC_PROGRESS, "r");
    long got, total;
    char s[48];

    if (!f) return;
    if (fscanf(f, "%ld %ld", &got, &total) == 2) {
        if (total > 0) snprintf(s, sizeof(s), "Downloading %.1f of %.1f MB", got / 1e6, total / 1e6);
        else snprintf(s, sizeof(s), "Downloading %.1f MB", got / 1e6);
        bc_show(s);
    }
    fclose(f);
}

static void bc_note_del_cb(lv_event_t *e) {
    bc_note = NULL;
    if (bc_timer) {
        lv_timer_del(bc_timer);
        bc_timer = NULL;
    }
}

static void bc_done(const char *out, int status, void *user) {
    char kind[8] = "", reason[16] = "", season[8] = "", n[16], s[96];
    int stations = 0;

    bc_busy = false;
    if (bc_timer) {
        lv_timer_del(bc_timer);
        bc_timer = NULL;
    }
    if (sscanf(out, "%7s %d %7s", kind, &stations, season) == 3 && !strcmp(kind, "ok")) {
        broadcast_db_init();
        bc_thousands(n, sizeof(n), stations);
        snprintf(s, sizeof(s), "Broadcast list updated: %s stations, season %s.", n, season);
    } else {
        sscanf(out, "%7s %15s", kind, reason);
        if (!strcmp(reason, "offline")) strcpy(s, "No internet connection. Connect the radio to WiFi or Ethernet.");
        else if (!strcmp(reason, "busy")) strcpy(s, "An update of the broadcast list is already running.");
        else strcpy(s, "The download failed, the old list is still in use.");
    }
    if (bc_note) bc_say(s);
    else msg_update_text_fmt("%s", s);
}

static void bc_btn_cb(lv_event_t *e) {
    if (bc_busy) return;
    bc_busy = true;
    bc_say("Connecting to eibispace.de...");
    sh_run(BC_CTL, bc_done, NULL);
    if (!bc_timer) bc_timer = lv_timer_create(bc_timer_cb, 500, NULL);
}

/* Firmware update (x6100-update): Check asks GitHub for a newer release, Install downloads and
 * installs it (the GUI restarts at the end); the note follows the helper's progress file */
#define UPD_CTL      "/usr/sbin/x6100-update"
#define UPD_PROGRESS BOARD_DATA "/update/.progress"

static lv_obj_t   *upd_note, *upd_btn;
static lv_timer_t *upd_timer;
static bool        upd_busy;
static char        upd_latest[24];     /* a newer version found by Check, "" none */
static struct {
    struct stat previous;
    char        step[16];
    int         quarter;
} upd_speech;

/* on the screen only: the row's standing note, read with the row */
static void upd_show(const char *t) {
    if (upd_note) lv_label_set_text(upd_note, t);
}

/* on the screen and spoken: what a press of Check or Install brought */
static void upd_say(const char *t) {
    upd_show(t);
    voice_say_text_fmt("%s", t);
}

static void upd_btn_label(const char *t) {
    if (upd_btn) lv_label_set_text(lv_obj_get_child(upd_btn, 0), t);
}

static void upd_timer_cb(lv_timer_t *t) {
    FILE *f = fopen(UPD_PROGRESS, "r");
    char  step[16], s[64];
    long  got = 0, total = 0;

    if (!f) return;
    if (fscanf(f, "%15s %ld %ld", step, &got, &total) >= 1) {
        bool download = !strcmp(step, "download");
        bool verify   = !strcmp(step, "verify");
        bool install  = !strcmp(step, "install");

        if (download) {
            if (total > 0) snprintf(s, sizeof(s), "Downloading %.1f of %.1f MB", got / 1e6, total / 1e6);
            else snprintf(s, sizeof(s), "Downloading %.1f MB", got / 1e6);
        } else if (verify) {
            snprintf(s, sizeof(s), "Checking the files: %ld of %ld", got, total);
        } else if (install) {
            snprintf(s, sizeof(s), "Installing: %ld of %ld files", got, total);
        } else {
            snprintf(s, sizeof(s), "Finishing...");
        }
        upd_show(s);

        /* The helper replaces the progress file. Until then it can still describe an interrupted attempt. */
        if (!upd_speech.step[0]) {
            struct stat now;
            const struct stat &old = upd_speech.previous;
            if (fstat(fileno(f), &now) == 0 && now.st_ino == old.st_ino &&
                now.st_mtim.tv_sec == old.st_mtim.tv_sec && now.st_mtim.tv_nsec == old.st_mtim.tv_nsec) {
                fclose(f);
                return;
            }
        }
        int quarter = (download || verify || install) && total > 0 ? (int)(got * 4LL / total) : 0;
        if (strcmp(step, upd_speech.step)) {
            if (verify) {
                voice_say_text_fmt("%s", total > 0 ? s : "Checking the files");
            } else if (install) {
                if (total > 0) voice_say_text_fmt("Installing %ld files", total);
                else voice_say_text_fmt("Installing files");
            } else if (!strcmp(step, "done") && !strcmp(upd_speech.step, "install")) {
                voice_say_text_fmt("%s", s);
            }
            snprintf(upd_speech.step, sizeof(upd_speech.step), "%s", step);
            upd_speech.quarter = 0;
        } else if (quarter > upd_speech.quarter && quarter < 4) {
            upd_speech.quarter = quarter;
            if (download) voice_say_text_fmt("Downloaded %d percent", quarter * 25);
            else if (verify) voice_say_text_fmt("Checking, %d percent", quarter * 25);
            else voice_say_text_fmt("Installing, %d percent", quarter * 25);
        }
    }
    fclose(f);
}

static void upd_timer_stop(void) {
    if (upd_timer) {
        lv_timer_del(upd_timer);
        upd_timer = NULL;
    }
}

static void upd_del_cb(lv_event_t *e) {
    upd_note = NULL;
    upd_timer_stop();
}

/* "latest":"0.2.0" and "newer":true out of the helper's JSON line, without a parser */
static bool upd_json_str(const char *json, const char *key, char *out, size_t n) {
    char  k[32];
    snprintf(k, sizeof(k), "\"%s\": ", key);
    const char *p = strstr(json, k);
    if (!p) return false;
    p += strlen(k);
    if (*p != '"') return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < n) out[i++] = *p++;
    out[i] = 0;
    return true;
}

static void upd_check_done(const char *out, int status, void *user) {
    char latest[24] = "", s[280];

    upd_busy = false;
    upd_latest[0] = 0;
    if (strncmp(out, "error", 5) == 0) {
        snprintf(s, sizeof(s), "Check failed: %.70s", out + 6);
    } else if (strstr(out, "\"newer\": true") && upd_json_str(out, "latest", latest, sizeof(latest))) {
        char note[120] = "";

        snprintf(upd_latest, sizeof(upd_latest), "%s", latest);
        if (strstr(out, "\"image_needed\": true") && upd_json_str(out, "image_note", note, sizeof(note))) {
            /* the release also wants a newer card image for this radio (x6100-update reads its image-required); on a
               multiboot card through Xiegu Multi-Boot: written onto the card, it would erase the menu */
            if (strstr(out, "\"multiboot\": true"))
                snprintf(s, sizeof(s), _("v%s is out; for its card image rebuild the card with Multi-Boot: %s"), latest,
                         note[0] ? note : _("more"));
            else
                snprintf(s, sizeof(s), _("v%s is out; its card image brings %s"), latest, note[0] ? note : _("more"));
        } else {
            snprintf(s, sizeof(s), "v%s is available. Install downloads it and restarts the radio software.", latest);
        }
        upd_btn_label("Install");
    } else if (strstr(out, "\"building\": true") && upd_json_str(out, "latest", latest, sizeof(latest))) {
        /* published, its bundle for this radio not attached yet: that is done by hand after the release (#760) */
        snprintf(s, sizeof(s), _("v%s is out, its update for this radio is not there yet. Check again later."), latest);
    } else if (strstr(out, "\"missing\": true") && upd_json_str(out, "latest", latest, sizeof(latest))) {
        /* still no bundle for this radio a day after it was published: a release for the other radio only */
        snprintf(s, sizeof(s), _("v%s has no update for this radio."), latest);
    } else if (upd_json_str(out, "latest", latest, sizeof(latest))) {
        snprintf(s, sizeof(s), "Up to date: v%s is the latest release.", latest);
    } else {
        snprintf(s, sizeof(s), "No release on GitHub yet.");
    }
    if (upd_note) upd_say(s);
    else msg_update_text_fmt("%s", s);
}

static void upd_install_done(const char *out, int status, void *user) {
    char s[96];

    upd_busy = false;
    upd_timer_stop();
    if (strncmp(out, "ok", 2) == 0) snprintf(s, sizeof(s), "Installed. The radio software restarts now.");
    else snprintf(s, sizeof(s), "Update failed: %.70s. Nothing changed.", strncmp(out, "error", 5) == 0 ? out + 6 : out);
    upd_latest[0] = 0;
    upd_btn_label("Check");
    if (upd_note) upd_say(s);
    else msg_update_text_fmt("%s", s);
}

static void upd_btn_cb(lv_event_t *e) {
    if (upd_busy) return;
    upd_busy = true;
    if (upd_latest[0]) {
        upd_speech = {};
        stat(UPD_PROGRESS, &upd_speech.previous);
        upd_say("Downloading...");
        sh_run(UPD_CTL " upgrade", upd_install_done, NULL);
        if (!upd_timer) upd_timer = lv_timer_create(upd_timer_cb, 500, NULL);
    } else {
        upd_say("Asking GitHub for the latest release...");
        sh_run(UPD_CTL " check", upd_check_done, NULL);
    }
}

static uint8_t make_update(uint8_t row) {
    FILE *f = fopen("/var/lib/x6100-update/pending.json", "r");
    char  s[96], note[160], t[320];

    wl_row_label(row, "Update");
    upd_btn = wl_button(row, "Check", upd_btn_cb);
    lv_obj_add_event_cb(upd_btn, ptr_clear_cb, LV_EVENT_DELETE, &upd_btn);
    upd_latest[0] = 0;
    row++;
    upd_note = upd_line(row);
    lv_obj_add_event_cb(upd_note, upd_del_cb, LV_EVENT_DELETE, NULL);
    if (f) {   /* installed, not yet confirmed by a minute of running */
        fclose(f);
        upd_show("A new version was just installed: it is confirmed once the radio has run a minute.");
    } else if (upd_busy) {
        upd_show("Updating...");
        if (!upd_timer) upd_timer = lv_timer_create(upd_timer_cb, 500, NULL);
    } else if (image_newer_wanted(note, sizeof(note))) {
        /* the running version wants a newer card image than the one on the card; on a multiboot card through Xiegu
           Multi-Boot, which keeps the menu and the other systems (S01multiboot) */
        if (card_is_multiboot())
            snprintf(t, sizeof(t), _("New card image for this version, rebuild the card with Multi-Boot: %s"), note);
        else
            snprintf(t, sizeof(t), _("New card image for this version: %s"), note);
        upd_say(t);
    } else {
        snprintf(s, sizeof(s), "Check looks for a newer release on GitHub; installing takes a minute.");
        upd_show(s);
    }
    return row + 1;
}

static uint8_t make_broadcast_list(uint8_t row) {
    char s[96], n[16], season[8], day[12];
    int stations;
    struct stat st;
    FILE *f;

    wl_row_label(row, "Broadcast list");
    lv_obj_set_height(wl_button(row, "Update", bc_btn_cb), UPD_ROW_H - 2);
    row_dsc[row] = UPD_ROW_H;
    row++;
    bc_note = upd_line(row);
    lv_obj_add_event_cb(bc_note, bc_note_del_cb, LV_EVENT_DELETE, NULL);

    if (bc_busy) {
        bc_show("Downloading...");
        bc_timer = lv_timer_create(bc_timer_cb, 500, NULL);
        return row + 1;
    }
    f = fopen(BC_INFO, "r");
    if (f && fscanf(f, "%7s %11s %d", season, day, &stations) == 3) {
        bc_thousands(n, sizeof(n), stations);
        snprintf(s, sizeof(s), "In use: season %s, updated %s, %s stations.", season, day, n);
    } else if (stat(BOARD_DATA "/broadcast.csv", &st) == 0) {
        strftime(day, sizeof(day), "%Y-%m-%d", localtime(&st.st_mtime));
        snprintf(s, sizeof(s), "In use: the list that came with the firmware, from %s.", day);
    } else {
        strcpy(s, "In use: the list that came with the firmware.");
    }
    if (f) fclose(f);
    bc_show(s);
    return row + 1;
}

/* Factory reset: a panel says what goes and what stays, nothing happens until the MFK is held
 * down 3 s (a press, a turn or ESC can't do it). Then the files go and the GUI quits: x6100_daemon
 * starts it again with the defaults. */
static lv_obj_t   *fr_btn;
static lv_obj_t   *fr_panel;
static lv_obj_t   *fr_count;
static lv_timer_t *fr_timer;
static uint32_t    fr_held;     /* ms the MFK has been down, 0: up */
static bool        fr_armed;    /* the MFK was seen up since the panel opened */
static bool        fr_wifi;     /* the WiFi choice: the saved WiFi networks go too (#257); keep, each time it opens */
static lv_obj_t   *fr_wifi_lbl;

static void fr_close(void *arg) {
    if (fr_timer) {
        lv_timer_del(fr_timer);
        fr_timer = NULL;
    }
    if (!fr_panel) return;
    lv_obj_del(fr_panel);
    if (fr_btn) lv_group_focus_obj(fr_btn);
    lv_group_set_editing(keyboard_group, false);
}

static bool mfk_down(void) {
    for (lv_indev_t *i = lv_indev_get_next(NULL); i; i = lv_indev_get_next(i))
        if (lv_indev_get_type(i) == LV_INDEV_TYPE_ENCODER) return i->proc.state == LV_INDEV_STATE_PRESSED;
    return false;
}

static void fr_timer_cb(lv_timer_t *t) {
    if (!mfk_down()) {
        if (fr_held) lv_label_set_text(fr_count, "Released: reset cancelled");
        fr_held  = 0;
        fr_armed = true;
        return;
    }
    if (!fr_armed) return;
    fr_held += 100;
    if (fr_held < 3000) {
        lv_label_set_text_fmt(fr_count, "Keep holding: %u s", (unsigned)((3000 - fr_held + 999) / 1000));
        return;
    }
    lv_label_set_text(fr_count, "Resetting...");
    lv_refr_now(NULL);
    if (fr_wifi) factory_reset_wifi();   /* before the settings: it waits for NetworkManager and the copy on DATA */
    database_keep_drop();   /* the settings' last good copy too, before the reset's sync: nothing brings them back */
    factory_reset_dir(BOARD_DATA);
    _exit(0);   /* not exit(): no destructor may write the settings back */
}

/* The panel goes, whichever way (ESC, Settings closed with a front key, a theme change): the
 * timer goes with it, or its next tick writes a freed label and a held MFK resets the radio
 * with nothing on screen */
static void fr_delete_cb(lv_event_t *e) {
    if (fr_timer) {
        lv_timer_del(fr_timer);
        fr_timer = NULL;
    }
    fr_count    = NULL;
    fr_wifi_lbl = NULL;
}

/* The WiFi choice as it stands, and the turn that changes it */
static void fr_wifi_show(void) {
    if (!fr_wifi_lbl) return;
    lv_label_set_text(fr_wifi_lbl, fr_wifi ? "WiFi networks: deleted too. Turn MFK left: keep them"
                                           : "WiFi networks: kept. Turn MFK right: delete them too");
    lv_obj_set_style_text_color(fr_wifi_lbl, lv_color_hex(theme_hex(fr_wifi ? TC_text_head : TC_text_value)), 0);
}

static void fr_key_cb(lv_event_t *e) {
    switch (*((uint32_t *)lv_event_get_param(e))) {
        case LV_KEY_ESC:    lv_async_call(fr_close, NULL); break;
        /* The MFK's turn sets the WiFi choice by its direction (a quick spin can't leave it either way), never
         * while the MFK is held down for the reset: what the hold confirms is what was on the screen */
        case LV_KEY_RIGHT:
        case LV_KEY_LEFT:
            if (!fr_held) {
                fr_wifi = *((uint32_t *)lv_event_get_param(e)) == LV_KEY_RIGHT;
                fr_wifi_show();
            }
            break;
        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:   radio_change_vol(-1); break;
        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT:  radio_change_vol(1); break;
    }
}

static void fr_btn_cb(lv_event_t *e) {
    if (fr_panel) return;

    fr_panel = lv_obj_create(dialog.obj);
    lv_obj_add_event_cb(fr_panel, ptr_clear_cb, LV_EVENT_DELETE, &fr_panel);
    lv_obj_add_event_cb(fr_panel, fr_delete_cb, LV_EVENT_DELETE, NULL);
    lv_obj_remove_style_all(fr_panel);
    lv_obj_set_size(fr_panel, lv_pct(94), lv_pct(92));
    lv_obj_center(fr_panel);
    lv_obj_add_style(fr_panel, &popup_style, 0);
    lv_obj_set_style_pad_all(fr_panel, 12, 0);
    lv_obj_set_style_pad_row(fr_panel, 8, 0);
    lv_obj_set_flex_flow(fr_panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(fr_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *obj = wl_label(fr_panel, SF(22), theme_hex(TC_text_head), 0);
    lv_label_set_text(obj, "Factory reset");
    /* The hold line under the title: what overflows the panel (VISION's big type) is the text at the bottom,
     * never the line that says how to confirm. Below the lists, VISION cut it in half (#257) */
    fr_count = wl_label(fr_panel, SF(22), theme_hex(TC_text_head), 0);
    lv_label_set_text(fr_count, "Hold MFK down 3 s to reset - ESC: cancel");
    fr_wifi     = false;
    fr_wifi_lbl = wl_label(fr_panel, SF(18), theme_hex(TC_text_value), 0);
    lv_obj_set_width(fr_wifi_lbl, lv_pct(100));
    lv_label_set_long_mode(fr_wifi_lbl, LV_LABEL_LONG_WRAP);
    fr_wifi_show();

    obj = wl_label(fr_panel, SF(18), theme_hex(TC_text_value), 0);
    lv_obj_set_width(obj, lv_pct(100));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
    lv_label_set_text(obj, "Back to defaults: all settings with the band memory and CW messages, app frequencies, "
                           "DX cluster, FT8 UDP, PSK squelch, TCI server and allowed clients, browser remote, time zone, "
                           "headphone volume, Bluetooth CAT.");
    obj = wl_label(fr_panel, SF(18), theme_hex(TC_text_dim), 0);
    lv_obj_set_width(obj, lv_pct(100));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
    /* No longer than this: with VISION's big type the panel just holds the texts (#257) */
    lv_label_set_text(obj, "Kept: logs, memory channels, macros and texts, voice messages, pictures, recordings, themes, "
                           "CW trainer progress, pairings, SSH keys, network name, accounts. Then the radio software restarts.");

    fr_held  = 0;
    fr_armed = false;
    fr_timer = lv_timer_create(fr_timer_cb, 100, NULL);

    lv_group_add_obj(keyboard_group, fr_panel);
    lv_obj_add_event_cb(fr_panel, fr_key_cb, LV_EVENT_KEY, NULL);
    lv_group_focus_obj(fr_panel);
    lv_group_set_editing(keyboard_group, true);
}

static uint8_t make_factory_reset(uint8_t row) {
    wl_row_label(row, "Factory reset");
    fr_btn = wl_button(row, "Reset...", fr_btn_cb);
    lv_obj_add_event_cb(fr_btn, ptr_clear_cb, LV_EVENT_DELETE, &fr_btn);
    return row + 1;
}

#ifdef BOARD_X6200
/* The base's firmware written from the radio's own screen (dialog_base_update.c): its window takes Settings' place,
 * opened after this event, as Settings goes with it */
static void base_update_open(void *arg) {
    (void)arg;
    main_screen_open_dialog(dialog_base_update);
}

static void base_update_btn_cb(lv_event_t *e) {
    (void)e;
    lv_async_call(base_update_open, NULL);
}

static uint8_t make_base_update(uint8_t row) {
    char        st[24];
    std::string name = "Base firmware";

    base_update_status(st, sizeof(st));     /* the last check's word: "1.0.9 out", "latest" */
    if (st[0]) name += std::string(" (") + st + ")";
    wl_row_label(row, name.c_str());
    wl_button(row, "Open...", base_update_btn_cb);
    row++;

    /* The daily look at xiegu.eu and our releases on GitHub (S99basecheck): off until the owner turns it on; Check in
     * the Base firmware window asks whenever pressed, whatever this says */
    wl_row_label(row, "Daily base check");
    bool_switch(row, 4, 3, SMALL_3, &params.base_daily_check);
    return row + 1;
}
#endif

/* Apps (#351): the apps of the APP grid and the APP button pages, a switch each. Off takes the app out of both, the
 * others close up; a key given to it in Keys, a keyboard's key and whatever else opens it work as before, and an
 * app that runs goes on. What is hidden is kept (cfg/apps_list.h), so an app a later version brings is shown.
 * Settings has no switch: this page is in it. Show all brings every app back */
static lv_obj_t *apps_all_btn;

static void apps_page_again(void *arg) {
    if (!page) {
        return;
    }
    make_apps_page();
    if (apps_all_btn) lv_group_focus_obj(apps_all_btn);
}

static void apps_show_cb(lv_event_t *e) {
    int  id = (int)(intptr_t)lv_event_get_user_data(e);
    bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    char text[APPS_HIDDEN_LEN];

    apps_hidden_format(apps_hidden_set(apps_menu_hidden(), id, !on), text, sizeof(text));
    cfg_sm.p_apps_hidden.set(text);
}

static void apps_all_cb(lv_event_t *e) {
    cfg_sm.p_apps_hidden.set("");
    msg_update_text_fmt("All apps shown");
    lv_async_call(apps_page_again, NULL);   /* the switches again, not from inside the button's own event */
}

static void make_apps_page() {
    uint32_t hidden = apps_menu_hidden();
    uint8_t  row;

    grid_create();
    row = card_begin("APP MENU");
    wl_row_label(row, "Hidden apps");
    apps_all_btn = wl_button(row++, "Show all", apps_all_cb);
    lv_obj_add_event_cb(apps_all_btn, ptr_clear_cb, LV_EVENT_DELETE, &apps_all_btn);
    for (int id = 0; id < APPID_COUNT; id++) {
        if (!apps_list_can_hide(id)) continue;
        wl_row_label(row, apps_list_name(id));
        row_switch(row++, 4, 3, SMALL_3, !apps_hidden_has(hidden, id), apps_show_cb, (void *)(intptr_t)id);
    }
    row = info_row(row, "Settings", "always shown");
    card_end(row);
}

/* Info: cards and rows as the other tabs, in the same font */
static void make_info_page() {
    grid_create();
    uint8_t row;

    row = card_begin("FIRMWARE");
    row = info_row(row, "Version", strrchr(VERSION, ' ') + 1);
    row = info_row(row, "Project", "OpenX6X00 by RF.Guru");
    row = info_row(row, "Source", "github.com/Guru-RF/OpenX6X00");
    row = info_row(row, "Baseband", radio_base_ver_str());
    if (radio_caps() & HW_CAP_TEST_BASE) {
        row = info_row(row, "", TEST_BASE_NOTE);
    }
#ifdef BOARD_X6200
    char bias[48];
    radio_pa_bias_info(bias, sizeof(bias));
    row = info_row(row, "PA bias", bias);
    row = make_base_update(row);
#endif
    row = make_update(row);
    row = make_broadcast_list(row);
    row = make_factory_reset(row);
    card_end(row);

    /* The voltages the top right box leaves out for the time left */
    float   ext, bat;
    uint8_t cap;
    bool    chg;
    int     hours, charges;
    char    s[64];

    clock_power_get(&ext, &bat, &cap, &chg);
    bat_est_learned(&hours, &charges);
    row = card_begin("POWER");
    if (bat >= 3.0f) {
        snprintf(s, sizeof(s), "%.1f V  %i%%", bat, cap);
    } else {
        snprintf(s, sizeof(s), "not fitted");
    }
    row = info_row(row, "Battery", s);
    if (ext >= 3.0f) {
        snprintf(s, sizeof(s), chg ? "%.1f V  charging" : "%.1f V", ext);
    } else {
        snprintf(s, sizeof(s), "none");
    }
    row = info_row(row, "External", s);
    if (hours || charges) {
        snprintf(s, sizeof(s), "learned from %i h on battery, %i charges", hours, charges);
    } else {
        snprintf(s, sizeof(s), "starting values, learning");
    }
    row = info_row(row, "Time left", s);
    card_end(row);

    /* The room left where the recordings, pictures and logs go, and on the system's own partition (#341) */
    uint64_t room, size;

    row = card_begin("STORAGE");
    if (card_space_read(BOARD_DATA, &room, &size)) {
        card_space_line(room, size, s, sizeof(s));
    } else {
        snprintf(s, sizeof(s), "not known");
    }
    row = info_row(row, "DATA partition", s);
    if (card_space_read("/", &room, &size)) {
        card_space_line(room, size, s, sizeof(s));
        row = info_row(row, "System", s);
    }
    /* A start with less room on DATA says so once. Four columns: "Under 100 MB" ran over the arrow at three */
    wl_row_label(row, "Low space warning");
    lv_obj_t *warning = row_choice(row++, 1, 4, SMALL_4, CARD_WARN_CHOICES, cfg_sm.p_card_space_warn.get(),
                                   int_choice_cb, &cfg_sm.p_card_space_warn);
    if (readiness_open) lv_group_focus_obj(warning);
    card_end(row);

    /* The memory as the kernel counts it, and the Load meter (load_meter.h, #233): bars of the processor's, the GUI
     * thread's and the memory's load over every screen, to see whether a key that did nothing came at a busy moment */
    char       text[2048];
    load_mem_t mem;

    row = card_begin("SYSTEM");
    if (load_read("/proc/meminfo", text, sizeof(text)) && load_mem_parse(text, &mem)) {
        snprintf(s, sizeof(s), _("%u of %u MB in use"), (unsigned)((mem.total - mem.avail) / 1024),
                 (unsigned)(mem.total / 1024));
        row = info_row(row, "Memory", s);
        if (mem.swap_total) {
            snprintf(s, sizeof(s), _("%u of %u MB in use"), (unsigned)((mem.swap_total - mem.swap_free) / 1024),
                     (unsigned)(mem.swap_total / 1024));
            row = info_row(row, "Swap", s);
        } else {
            row = info_row(row, "Swap", "none");    /* the radios' images have none */
        }
    } else {
        row = info_row(row, "Memory", "not known");
    }
    row = make_param_switch(row, "Load meter", cfg_sm.p_load_meter);
    card_end(row);
}

/* Update: version, the new-release alert, the app update */

/* Where Settings was closed: its tab, the row the knob was on (settings_place.h, #362). Until the radio is off */
static button_data_t   *last_tab = &btn_general;
static settings_place_t last_place;

void settings_window_readiness(settings_target_t target) {
    last_tab = target == SETTINGS_STORAGE ? &btn_info : target == SETTINGS_MIC ? &btn_audio : &btn_general;
    last_place = {};
    readiness_open = true;
    main_screen_start_app(ACTION_APP_SETTINGS);
    readiness_open = false;
}

/* The tab opens on the row kept, scrolled as it was and the knob on it as if turned there; a row not found (gone,
 * hidden, disabled now) leaves the tab at its top */
static void place_restore() {
    lv_obj_t *obj = settings_place_find(&last_place, page, keyboard_group);

    if (obj) {
        lv_obj_update_layout(page);
        lv_obj_scroll_to_y(page, last_place.scroll_y, LV_ANIM_OFF);
        if (obj != lv_group_get_focused(keyboard_group)) {
            /* focus_cb() brings the row into view as for a knob's step. lv_group_focus_obj() runs it before the
             * FOCUSED event, whose scroll-on-focus then moved the page on by the page's bottom room (16 px under
             * Display's Spectrum); a step of the knob runs it after, and it has the last word */
            bool on_focus = lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLL_ON_FOCUS);

            lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
            lv_group_focus_obj(obj);
            if (on_focus) lv_obj_add_flag(obj, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
            return;
        }
    }
    if (lv_group_get_focused(keyboard_group)) {
        focus_cb(keyboard_group);
    }
}

static void construct_cb(lv_obj_t *parent) {
    int t = RAIL_N - 1;

    while (t > 0 && tabs[t].btn != last_tab) t--;     /* General when not found */

    buttons_page_t *pg = btn_pages[t / 4];

    dialog.obj = dialog_init(parent);
    for (int i = 0; i < 3; i++) {
        btn_pages[i]->items[0]->next = btn_pages[(i + 1) % 3];
    }
    rail_create();
    if (buttons_get_cur_page() != pg) {     /* the tab's own F-keys: open_window() gave the first page's */
        buttons_unload_page();
        buttons_load_page(pg);
    }
    tabs_hint("Settings. Tabs on the F-keys", pg, t / 4 + 1, tabs[t].btn);
    /* Built with no focus callback: the first row is not said, or scrolled to, on its way to the row kept */
    lv_group_set_focus_cb(keyboard_group, NULL);
    tab_press(tabs[t].btn);
    lv_group_set_focus_cb(keyboard_group, focus_cb);
    place_restore();
}

/* The tab and the row kept before the page goes: the knob's row, or the tab's top while something over the page (the
 * keyboard, a menu) has the knob */
static void destruct_cb() {
    if (page != marker_editor.view) {
        last_tab = cur_tab ? cur_tab : &btn_general;
        settings_place_get(&last_place, page, keyboard_group, lv_group_get_focused(keyboard_group));
    }
    lv_group_set_focus_cb(keyboard_group, NULL);
    grid_delete();
    lv_group_set_focus_cb(keyboard_group, voice_focus_cb);     /* the group's own again (key_input.c) */
}

/* FINP on the hand mic: in and out of editing, as a long MFK press. ESC closes. */
static void key_cb(lv_event_t *e) {
    switch (*((uint32_t *)lv_event_get_param(e))) {
        case HKEY_FINP:
            lv_group_set_editing(keyboard_group, !lv_group_get_editing(keyboard_group));
            break;

        case LV_KEY_ESC:
            dialog_destruct();
            break;

        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:   radio_change_vol(-1); break;
        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT:  radio_change_vol(1); break;
    }
}
