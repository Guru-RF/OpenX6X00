/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#include "info_bar.h"

#include "cfg/cfg_api.h"
#include "cfg/scope_zoom.h"
#include "gui_styles.h"
#include "radio.h"
#include "theme.h"
#include "params/params.h"
#include "pubsub_ids.h"
#include "wifi.h"
#include "gps.h"
#include "scheduler.h"
#include "cluster/client.h"
#include "main_call.h"
#include "bt_dev.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

/* Written by btcat: the number of connected Bluetooth CAT clients. */
#ifndef BTCAT_CLIENTS_FILE
#define BTCAT_CLIENTS_FILE "/tmp/btcat.clients"
#endif

#define STATUS_POLL_S   3

#define COLOR_ICON_OFF  theme_hex(TC_icon_off)
#define COLOR_ICON_IDLE theme_hex(TC_text_mute)
#define COLOR_ICON_BT   theme_hex(TC_info)
/* PRE, ATT, ATU on: half see-through focus colour, or solid where the theme says so */
#define PILL_ON_OPA     (theme_shape.focus_solid ? LV_OPA_COVER : LV_OPA_50)

/* The grid cells, six a row: the radio's state, then the status icons */
typedef enum {
    INFO_VFO, INFO_MODE, INFO_AGC, INFO_PRE, INFO_ATT, INFO_ATU,
    INFO_WIFI, INFO_BT, INFO_HEADPHONES, INFO_CAT, INFO_GPS, INFO_CLUSTER,
    INFO_NUM
} info_items_t;

#define ROW_CELLS 6

typedef enum {
    STATUS_OFF = 0,
    STATUS_IDLE,
    STATUS_ON
} status_t;

typedef struct {
    status_t bt;
    status_t headphones;
    status_t cat;
    status_t gps;
    status_t cluster;
} info_status_t;

static lv_obj_t     *obj;
static lv_obj_t     *items[INFO_NUM];

static SubjectInt   *mode_locked;     /* an app holds the mode: shown soft */

static void wifi_state_change_cb(void *s, lv_msg_t *m);
static void wifi_icon_update(void *arg);
static void status_update(void *arg);
static void *status_thread(void *arg);
static void vfo_update(Subject *subj, void *user_data);
static void mode_update(Subject *subj, void *user_data);
static void agc_update(Subject *subj, void *user_data);
static void pill_update(Subject *subj, void *user_data);
static void atu_update(Subject *subj, void *user_data);
static void deck_init(void);
static void deck_call_fit(void);

lv_obj_t *info_init(lv_obj_t *parent) {
    /* The cells whose text never changes; VFO, mode and AGC come from their settings */
    static const char *const fixed[INFO_NUM] = {
        [INFO_PRE] = "PRE", [INFO_ATT] = "ATT", [INFO_ATU] = "ATU",
        [INFO_WIFI] = LV_SYMBOL_WIFI, [INFO_BT] = LV_SYMBOL_BLUETOOTH, [INFO_HEADPHONES] = LV_SYMBOL_AUDIO,
        [INFO_CAT] = LV_SYMBOL_KEYBOARD, [INFO_GPS] = LV_SYMBOL_GPS, [INFO_CLUSTER] = "DX",
    };
    bool again = mode_locked != NULL;   /* a theme change: the thread and the subscriptions stay */

    if (!again) mode_locked = subject_i_create(false);

    obj = lv_obj_create(parent);
    lv_obj_add_style(obj, &info_style, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, theme_shape.vision ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);

    /* Two rows on the same 6 column grid: radio state, then status icons */
    lv_coord_t col_w = lv_obj_get_style_width(obj, 0) - 2 * lv_obj_get_style_border_width(obj, 0)
        - lv_obj_get_style_pad_left(obj, 0) - lv_obj_get_style_pad_right(obj, 0);
    uint8_t cols = theme_shape.vision ? 5 : 6;   /* VISION: the mode is not in the row */
    col_w /= cols;

    lv_obj_t *row;

    for (uint8_t i = 0; i < INFO_NUM; i++) {
        if (i % ROW_CELLS == 0) {
            row = lv_obj_create(obj);
            lv_obj_add_style(row, &info_row_style, 0);
            lv_obj_set_size(row, col_w * cols - 1, theme_shape.vision ? 40 : i ? 26 : 30);
            if (theme_shape.vision && i)
                lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);   /* VISION: no status icons */
            lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        }
        lv_obj_t *item = lv_label_create(row);
        lv_obj_set_width(item, col_w - 1);   /* "USB-D" just fits */
        lv_obj_set_style_text_align(item, LV_TEXT_ALIGN_CENTER, 0);
        if (i < INFO_WIFI) {
            lv_obj_add_style(item, &info_item_style, 0);
            lv_obj_set_style_text_color(item, TC(text), 0);
        } else {
            lv_obj_set_style_text_font(item, &lv_font_montserrat_22, 0);
            lv_obj_set_style_text_color(item, lv_color_hex(COLOR_ICON_OFF), 0);
        }
        if (fixed[i]) lv_label_set_text(item, fixed[i]);
        items[i] = item;
    }

    if (theme_shape.vision)
        lv_obj_add_flag(items[INFO_MODE], LV_OBJ_FLAG_HIDDEN);   /* big in the frequency strip */
    lv_obj_set_style_text_font(items[INFO_CLUSTER], &sony_22, 0);
    lv_obj_set_style_text_color(items[INFO_WIFI], lv_color_hex(COLOR_ICON_IDLE), 0);

    /* Each cell follows its settings; the last subscription of each paints it now */
    subject_subscribe_delayed((Subject *)cfg_band_current_vfo, vfo_update, NULL);
    subject_subscribe_delayed((Subject *)cfg_band_tx_shift, vfo_update, NULL);
    subject_subscribe_delayed((Subject *)cfg_fg_freq, vfo_update, NULL);    /* where it transmits, for the colour */
    subject_subscribe_delayed((Subject *)cfg_bg_freq, vfo_update, NULL);
    subject_subscribe_delayed((Subject *)cfg_tx_outside_bands, vfo_update, NULL);
    subject_subscribe_delayed((Subject *)cfg_tx_ranges, vfo_update, NULL);          /* the TX ranges (#247) */
    subject_subscribe_delayed((Subject *)cfg_tx_ranges_read, vfo_update, NULL);
    subject_subscribe_delayed_and_notify((Subject *)cfg_band_split, vfo_update, NULL);
    subject_subscribe_delayed((Subject *)cfg_cur_mode, mode_update, NULL);
    subject_subscribe_delayed_and_notify((Subject *)mode_locked, mode_update, NULL);
    subject_subscribe_delayed_and_notify((Subject *)cfg_cur_agc, agc_update, NULL);
    subject_subscribe_delayed_and_notify((Subject *)cfg_cur_pre, pill_update, (void *)(intptr_t)INFO_PRE);
    subject_subscribe_delayed_and_notify((Subject *)cfg_cur_att, pill_update, (void *)(intptr_t)INFO_ATT);
    subject_subscribe_delayed((Subject *)cfg_fg_freq, atu_update, NULL);   /* transverter bands */
    cfg_atu_loaded_subscribe_delayed(atu_update, NULL);
    subject_subscribe_delayed_and_notify((Subject *)cfg_atu_enabled, atu_update, NULL);

    if (again) {
        wifi_icon_update(NULL);
        status_update(NULL);
    } else {
        lv_msg_subscribe(MSG_WIFI_STATE_CHANGED, wifi_state_change_cb, NULL);

        pthread_t thread;
        pthread_create(&thread, NULL, status_thread, NULL);
        pthread_detach(thread);
    }

    if (theme_shape.deck) deck_init();
    return obj;
}

/* Deck (Black Metal, Total Black): the box is the two rows on top. First row: ATT PRE | NR NB DNF |
 * AGC | SPL ATU | RIT XIT, grey when off, white when on, then the status icons (the clock is over
 * the box at the right). Second row: the mode, the filter, BW IF STEP, the callsign and the locator (#292, #343),
 * the voltages (clock.c) and the scope span at the right */
enum { D_ATT, D_PRE, D_NR, D_NB, D_DNF, D_AGC, D_SPL, D_ATU, D_RIT, D_XIT, D_NUM };

static lv_obj_t *deck_ind[D_NUM], *deck_mode, *deck_info, *deck_scope;
static lv_obj_t *deck_sep, *deck_call, *deck_dot, *deck_loc;    /* a bar, the callsign, the GPS dot, the locator */
static lv_font_t scope_font;     /* the plus-minus sign, the rest from sony_24 */

static void deck_set(int i, bool on) {
    lv_obj_set_style_text_color(deck_ind[i], on ? TC(text) : TC(text_mute), 0);
}

/* Still subscribed after a theme change to another layout: then there's nothing to update */
static void deck_atu_update(Subject *subj, void *user_data) {
    if (!theme_shape.deck) return;
    bool on = param_i_get(cfg_atu_enabled);

    lv_obj_set_style_text_color(deck_ind[D_ATU], !on ? TC(text_mute) : cfg_atu_is_loaded() ? TC(text) : TC(err), 0);
}

static void deck_update(Subject *subj, void *user_data) {
    static const char *const agc[] = {"AGC OFF", "AGC-S", "AGC-F", "AGC-A"};   /* radio_agc_t order */
    radio_agc_t a = cparam_i_get(cfg_cur_agc);
    int32_t     bw = cparam_i_get(cfg_cur_filter_bw), step = param_i_get(cfg_mode_freq_step);
    int32_t     half = zoom_span_hz(waterfall_zoom(param_i_get(cfg_mode_zoom), params.waterfall_zoom.x)) / 2;

    if (!theme_shape.deck) return;
    char        b[16], st[16];

    deck_set(D_ATT, cparam_i_get(cfg_cur_att));
    deck_set(D_PRE, cparam_i_get(cfg_cur_pre));
    deck_set(D_NR, param_i_get(cfg_nr));
    deck_set(D_NB, param_i_get(cfg_nb));
    deck_set(D_DNF, param_i_get(cfg_dnf));
    deck_set(D_SPL, param_i_get(cfg_band_split));
    deck_set(D_RIT, param_i_get(cfg_rit));
    deck_set(D_XIT, param_i_get(cfg_xit));
    lv_label_set_text(deck_ind[D_AGC], a <= radio_agc_auto ? agc[a] : "AGC");
    lv_obj_set_style_text_color(deck_ind[D_AGC], a == radio_agc_off ? TC(text_mute) : TC(ok), 0);
    lv_obj_set_style_bg_opa(deck_ind[D_AGC], a == radio_agc_off ? LV_OPA_TRANSP : LV_OPA_COVER, 0);

    lv_label_set_text(deck_mode, info_params_mode_label_get());
    if (bw >= 1000) snprintf(b, sizeof(b), "%d.%dk", (int)(bw / 1000), (int)(bw % 1000 / 100));
    else snprintf(b, sizeof(b), "%d", (int)bw);
    if (step < 1000) snprintf(st, sizeof(st), "%d Hz", (int)step);
    else if (step % 1000) snprintf(st, sizeof(st), "%d.%d kHz", (int)(step / 1000), (int)(step % 1000 / 100));
    else snprintf(st, sizeof(st), "%d kHz", (int)(step / 1000));
    lv_label_set_text_fmt(deck_info, "BW %s   IF %+d   STEP %s", b, (int)param_i_get(cfg_band_if_shift), st);
    if (half % 1000) lv_label_set_text_fmt(deck_scope, "SCOPE \xC2\xB1%d.%dk", (int)(half / 1000), (int)(half % 1000 / 100));
    else lv_label_set_text_fmt(deck_scope, "SCOPE \xC2\xB1%dk", (int)(half / 1000));
    deck_call_fit();
}

/* The callsign and the locator (#292, #343) in the second row, after BW IF STEP behind a thin bar as between the
 * groups of the first row: "ON6URE", a green dot while the locator is the GPS's, the locator. The battery follows
 * at the right: clock.c has it at the left of its box, CLOCK_W wide 10 px from the right (gui_styles.c,
 * deck_layout()), and moves it up to SCOPE while there is something to show here, which leaves this row the room
 * (the callsign was against the battery, #292). Where the row still does not fit (a wide filter, a big step, a long
 * callsign): the locator alone, then neither */
#define DECK_POWER_X    (BOARD_DISP_W - 10 - CLOCK_W)
#define DECK_CALL_GAP   16      /* as between BW, IF and STEP */

static lv_coord_t deck_power_x;     /* where the battery starts, as clock.c last said */

static void deck_show(lv_obj_t *o, bool show) {
    if (show) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static bool deck_row_fits(void) {
    lv_obj_t *row = lv_obj_get_parent(deck_info);

    lv_obj_update_layout(obj);
    return lv_obj_get_x(row) + lv_obj_get_width(row) + DECK_CALL_GAP <= deck_power_x;
}

static void deck_call_fit(void) {
    const char *call = main_call();
    bool        gps;
    const char *loc = main_locator(&gps);

    if (!theme_shape.deck || !deck_call) return;
    if (strcmp(lv_label_get_text(deck_call), call)) (lv_label_set_text)(deck_call, call);   /* not translated */
    if (strcmp(lv_label_get_text(deck_loc), loc)) (lv_label_set_text)(deck_loc, loc);
    deck_show(deck_dot, gps);
    deck_show(deck_sep, call[0] || loc[0]);
    deck_show(deck_call, call[0]);
    deck_show(lv_obj_get_parent(deck_loc), loc[0]);
    if (!call[0] && !loc[0]) return;
    if (deck_row_fits()) return;
    if (call[0] && loc[0]) {
        deck_show(deck_call, false);
        if (deck_row_fits()) return;
    }
    deck_show(deck_sep, false);
    deck_show(deck_call, false);
    deck_show(lv_obj_get_parent(deck_loc), false);
}

static void deck_call_cb(Subject *subj, void *user_data) {
    deck_call_fit();
}

lv_coord_t info_deck_power_end(void) {
    if (!theme_shape.deck || !deck_scope || !(main_call()[0] || main_locator(NULL)[0])) return 0;
    lv_obj_update_layout(obj);
    return lv_obj_get_x(deck_scope) - DECK_CALL_GAP;
}

void info_deck_power_at(lv_coord_t x) {
    if (x == deck_power_x) return;
    deck_power_x = x;
    deck_call_fit();
}

/* A thin bar between the groups of a row */
static lv_obj_t *deck_bar(lv_obj_t *row) {
    lv_obj_t *bar = lv_obj_create(row);

    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 1, 14);
    lv_obj_set_style_bg_color(bar, TC(btn_off_text), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    return bar;
}

static lv_obj_t *deck_row(lv_coord_t y) {
    lv_obj_t *row = lv_obj_create(obj);

    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 28);
    lv_obj_set_pos(row, 10, y);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_set_style_text_font(row, &sony_24, 0);
    lv_obj_set_style_text_color(row, TC(text), 0);
    return row;
}

static void deck_init(void) {
    static const char *const names[D_NUM] = {"ATT", "PRE", "NR", "NB", "DNF", "AGC", "SPL", "ATU", "RIT", "XIT"};
    extern const lv_font_t   rcond_pm_20;
    lv_obj_t                *row = deck_row(0), *icons = lv_obj_get_parent(items[INFO_WIFI]);

    /* The grid of the other themes: its state row hidden, the icons row before the clock */
    lv_obj_set_layout(obj, 0);
    lv_obj_add_flag(lv_obj_get_parent(items[INFO_VFO]), LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(icons, LV_SIZE_CONTENT, 28);
    lv_obj_set_style_pad_column(icons, 8, 0);
    lv_obj_align(icons, LV_ALIGN_TOP_RIGHT, -104, 0);
    for (int i = INFO_WIFI; i < INFO_NUM; i++) {
        lv_obj_set_width(items[i], LV_SIZE_CONTENT);
        lv_obj_set_style_text_font(items[i], i == INFO_CLUSTER ? &sony_20 : &lv_font_montserrat_16, 0);
    }

    for (int i = 0; i < D_NUM; i++) {
        if (i == D_NR || i == D_AGC || i == D_SPL || i == D_RIT) {
            deck_bar(row);
        }
        deck_ind[i] = lv_label_create(row);
        lv_label_set_text(deck_ind[i], names[i]);
    }
    lv_obj_set_style_bg_color(deck_ind[D_AGC], TC(ok_bg), 0);
    lv_obj_set_style_pad_hor(deck_ind[D_AGC], 4, 0);
    lv_obj_set_style_pad_ver(deck_ind[D_AGC], 1, 0);

    row = deck_row(28);
    deck_mode = lv_label_create(row);
    lv_obj_set_style_text_color(deck_mode, TC(mode_text), 0);
    lv_obj_set_style_bg_color(deck_mode, TC(mode_bg), 0);
    lv_obj_set_style_bg_opa(deck_mode, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(deck_mode, 4, 0);
    lv_obj_set_style_radius(deck_mode, 2, 0);

    static lv_point_t shape[] = {{0, 17}, {6, 1}, {44, 1}, {50, 17}};   /* the filter's passband */
    lv_obj_t         *filter = lv_line_create(row);

    lv_line_set_points(filter, shape, 4);
    lv_obj_set_style_line_color(filter, TC(info), 0);
    lv_obj_set_style_line_width(filter, 2, 0);
    lv_obj_set_style_pad_hor(filter, 6, 0);
    deck_info = lv_label_create(row);

    scope_font             = rcond_pm_20;
    scope_font.fallback    = &sony_24;
    scope_font.line_height = sony_24.line_height;
    scope_font.base_line   = sony_24.base_line;
    deck_scope = lv_label_create(obj);
    lv_obj_set_style_text_font(deck_scope, &scope_font, 0);
    lv_obj_set_style_text_color(deck_scope, TC(text), 0);
    lv_obj_align(deck_scope, LV_ALIGN_TOP_RIGHT, -10, 30);

    /* The callsign and the locator, after a bar: smaller than the row's values and in the theme's dim colour, as the
     * voltages after them; the dot as the other themes' frequency strip has it */
    deck_sep  = deck_bar(row);
    deck_call = lv_label_create(row);
    lv_obj_set_style_text_font(deck_call, &sony_20, 0);
    lv_obj_set_style_text_color(deck_call, TC(text_dim), 0);
    lv_label_set_text(deck_call, "");

    lv_obj_t *loc = lv_obj_create(row);

    lv_obj_remove_style_all(loc);
    lv_obj_set_size(loc, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(loc, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(loc, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(loc, 5, 0);
    deck_dot = lv_obj_create(loc);
    lv_obj_remove_style_all(deck_dot);
    lv_obj_set_size(deck_dot, 8, 8);
    lv_obj_set_style_radius(deck_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(deck_dot, TC(ok), 0);
    lv_obj_set_style_bg_opa(deck_dot, LV_OPA_COVER, 0);
    deck_loc = lv_label_create(loc);
    lv_obj_set_style_text_font(deck_loc, &sony_20, 0);
    lv_obj_set_style_text_color(deck_loc, TC(text_dim), 0);
    lv_label_set_text(deck_loc, "");
    deck_power_x = DECK_POWER_X;

    Subject *subj[] = {(Subject *)cfg_cur_att, (Subject *)cfg_cur_pre, (Subject *)cfg_nr, (Subject *)cfg_nb,
                       (Subject *)cfg_dnf, (Subject *)cfg_cur_agc, (Subject *)cfg_band_split, (Subject *)cfg_rit,
                       (Subject *)cfg_xit, (Subject *)cfg_cur_mode, (Subject *)cfg_cur_filter_bw,
                       (Subject *)cfg_band_if_shift, (Subject *)cfg_mode_freq_step, (Subject *)cfg_mode_zoom};
    for (size_t i = 0; i < sizeof(subj) / sizeof(subj[0]); i++) subject_subscribe_delayed(subj[i], deck_update, NULL);
    subject_subscribe_delayed((Subject *)cfg_fg_freq, deck_atu_update, NULL);
    subject_subscribe_delayed((Subject *)cfg_atu_enabled, deck_atu_update, NULL);
    cfg_atu_loaded_subscribe_delayed(deck_atu_update, NULL);
    subject_subscribe_delayed((Subject *)main_call_subject, deck_call_cb, NULL);
    deck_update(NULL, NULL);
    deck_atu_update(NULL, NULL);
}

/* names[i], "?" past the end of the table */
static const char *name_of(const char *const *names, size_t n, int32_t i) {
    return i >= 0 && (size_t)i < n ? names[i] : "?";
}

const char *info_params_mode_label_get(void) {
    static const char *const names[] = {"LSB", "LSB-D", "USB", "USB-D", "CW", "CW-R", "AM", "NFM", "SAM", "WFM"};   /* radio_mode_t order */

    return name_of(names, sizeof(names) / sizeof(names[0]), cparam_i_get(cfg_cur_mode));
}

const char *info_params_agc(void) {
    static const char *const names[] = {"OFF", "SLOW", "FAST", "AUTO"};   /* radio_agc_t order */

    return name_of(names, sizeof(names) / sizeof(names[0]), cparam_i_get(cfg_cur_agc));
}

const char *info_params_tx_shift_label(void) {
    static char s[8];
    int32_t     hz = param_i_get(cfg_band_tx_shift);
    int32_t     a  = hz < 0 ? -hz : hz;
    char        sign = hz < 0 ? '-' : '+';

    if (!hz || !param_i_get(cfg_band_split)) return NULL;
    if (param_i_get(cfg_band_current_vfo) != RADIO_VFO_A) return "REV";   /* listening on the input */
    /* as short as "SPL-A": MHz with one decimal from 1 MHz, kHz with one under 100 kHz */
    if (a >= 1000000 && a % 1000000 == 0) snprintf(s, sizeof(s), "%c%dM", sign, (int)(a / 1000000));
    else if (a >= 1000000) snprintf(s, sizeof(s), "%c%d.%dM", sign, (int)(a / 1000000), (int)(a / 100000 % 10));
    else if (a >= 100000 || a % 1000 == 0) snprintf(s, sizeof(s), "%c%dk", sign, (int)(a / 1000));
    else snprintf(s, sizeof(s), "%c%d.%dk", sign, (int)(a / 1000), (int)(a / 100 % 10));
    return s;
}

bool info_tx_blocked(void) {
    return param_i_get(cfg_band_split) && cfg_tx_refusal(radio_tx_freq());     /* outside the bands or ranges too (#121) */
}

const char *info_params_vfo_label_get(void) {
    bool        b     = param_i_get(cfg_band_current_vfo) != RADIO_VFO_A;
    const char *shift = info_params_tx_shift_label();

    if (shift) return shift;
    if (param_i_get(cfg_band_split)) return b ? "SPL-B" : "SPL-A";
    return b ? "VFO-B" : "VFO-A";
}

void info_lock_mode(bool lock) {
    subject_i_set(mode_locked, lock);
}

/* 1bit: a status icon that is on sits in an ink box (the mono layer draws it in paper): with one
 * colour, lit no longer shows by its colour. Off ones are paper, hidden; idle ones plain ink */
static void icon_box(lv_obj_t *o, bool on) {
    if (!theme_shape.mono) return;
    lv_obj_set_style_bg_color(o, TC(text), 0);
    lv_obj_set_style_bg_opa(o, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_hor(o, 2, 0);
}

/* The network cell: the WiFi symbol, or the USB one with a wired adapter plugged in (lit when
 * it is connected). A cable without a gateway leaves WiFi on: while WiFi is connected the cell is
 * WiFi's, which carries the internet then (wifi_get_status() says WIFI_OFF while a cable with a
 * gateway holds it off) */
static void wifi_icon_update(void *arg) {
    wifi_status_t st = wifi_get_status();
    lv_color_t    c  = st == WIFI_CONNECTED ? TC(ok) : st == WIFI_OFF ? TC(icon_off) : lv_color_hex(COLOR_ICON_IDLE);
    eth_info_t    eth;

    eth_get_info(&eth);
    bool usb = eth.present && (!eth.connected || st != WIFI_CONNECTED);

    if (usb) {
        c = eth.connected ? TC(ok) : lv_color_hex(COLOR_ICON_IDLE);
    }
    lv_label_set_text(items[INFO_WIFI], usb ? LV_SYMBOL_USB : LV_SYMBOL_WIFI);
    lv_obj_set_style_text_color(items[INFO_WIFI], c, 0);
    icon_box(items[INFO_WIFI], usb ? eth.connected : st == WIFI_CONNECTED);
}

/* Sent from NetworkManager's thread: the icon is set on the LVGL one (a theme change may be
 * making items[] again meanwhile) */
static void wifi_state_change_cb(void *s, lv_msg_t *m) {
    scheduler_put_noargs(wifi_icon_update);
}

static void set_icon(info_items_t item, status_t st, uint32_t on_color) {
    uint32_t color = st == STATUS_ON ? on_color : st == STATUS_IDLE ? COLOR_ICON_IDLE : COLOR_ICON_OFF;
    lv_obj_set_style_text_color(items[item], lv_color_hex(color), 0);
    icon_box(items[item], st == STATUS_ON);
}

static void status_update(void *arg) {
    /* A theme change rebuilds the icons, but the polling thread only sends changes. */
    static info_status_t displayed;
    if (arg) displayed = *(info_status_t *)arg;
    const info_status_t *st = &displayed;

    set_icon(INFO_BT, st->bt, COLOR_ICON_BT);
    set_icon(INFO_HEADPHONES, st->headphones, COLOR_ICON_BT);
    set_icon(INFO_CAT, st->cat, theme_hex(TC_warn));   /* amber: stands out from white text */
    set_icon(INFO_GPS, st->gps, theme_hex(TC_ok));
    set_icon(INFO_CLUSTER, st->cluster, theme_hex(TC_ok));
}

/* Linux HCI ioctls, so an idle adapter needs no shell or helper processes.
 * As in bt_avkey.h, the GUI builds without BlueZ headers. */
#define TURBO_AF_BLUETOOTH      31
#define TURBO_BTPROTO_HCI       1
#define TURBO_HCIGETDEVINFO     _IOR('H', 211, int)
#define TURBO_HCIGETCONNLIST    _IOR('H', 212, int)
#define TURBO_HCI_UP            (1u << 0)
#define TURBO_HCI_RUNNING       (1u << 2)
#define TURBO_ACL_LINK          1

struct turbo_hci_dev_info {
    uint16_t dev_id;
    char     name[8];
    uint8_t  bdaddr[6];
    uint32_t flags;
    uint8_t  type;
    uint8_t  features[8];
    uint32_t pkt_type;
    uint32_t link_policy;
    uint32_t link_mode;
    uint16_t acl_mtu;
    uint16_t acl_pkts;
    uint16_t sco_mtu;
    uint16_t sco_pkts;
    uint32_t stat[10];
};

struct turbo_hci_conn_info {
    uint16_t handle;
    uint8_t  bdaddr[6];
    uint8_t  type;
    uint8_t  out;
    uint16_t state;
    uint32_t link_mode;
};

struct turbo_hci_conn_list_req {
    uint16_t dev_id;
    uint16_t conn_num;
    struct turbo_hci_conn_info conn_info[16];
};

static bool poll_bt_hci_fast(const char *hci, int *up_out, int *con_out) {
    int dev_id = 0;
    if (strncmp(hci, "hci", 3) == 0)
        dev_id = atoi(hci + 3);
    int fd = socket(TURBO_AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, TURBO_BTPROTO_HCI);
    if (fd < 0)
        return false;

    struct turbo_hci_dev_info di = {.dev_id = (uint16_t)dev_id};
    if (ioctl(fd, TURBO_HCIGETDEVINFO, &di) != 0) {
        close(fd);
        return false;
    }

    const uint32_t mask = TURBO_HCI_UP | TURBO_HCI_RUNNING;
    int up = (di.flags & mask) == mask, con = 0;
    if (up) {
        struct turbo_hci_conn_list_req cl = {.dev_id = di.dev_id};
        const size_t capacity = sizeof(cl.conn_info) / sizeof(cl.conn_info[0]);

        cl.conn_num = capacity;
        if (ioctl(fd, TURBO_HCIGETCONNLIST, &cl) != 0 || cl.conn_num > capacity) {
            close(fd);
            return false;
        }
        for (uint16_t i = 0; i < cl.conn_num; i++) {
            if (cl.conn_info[i].type == TURBO_ACL_LINK)
                con++;
        }
    }
    close(fd);
    *up_out = up;
    *con_out = con;
    return true;
}

/* Return -1 on a failed command or read. The HCI tools always print a header,
 * even for a down adapter or an empty connection list. */
static int bt_tool_match(const char *cmd, const char *needle, bool allow_empty) {
    FILE *f = popen(cmd, "r");
    if (!f) return -1;

    char line[256];
    bool seen = false, match = false;
    while (fgets(line, sizeof(line), f)) {
        seen = true;
        if (strstr(line, needle)) match = true;
    }
    bool ok = !ferror(f) && (seen || allow_empty);
    return pclose(f) == 0 && ok ? match : -1;
}

/* Bluetooth: adapter up, any device connected, an A2DP headset among them (or one hands-free on a dongle).
 * The adapter in use: hci0, or a USB dongle that took over (bt_adapter_sys). */
static void poll_bluetooth(info_status_t *st) {
    int  up, con;
    char hci[16] = "hci0";

    bt_adapter_sys(hci, sizeof(hci), NULL);
    if (!poll_bt_hci_fast(hci, &up, &con)) {
        char cmd[64];
        snprintf(cmd, sizeof(cmd), "hciconfig %s 2>/dev/null", hci);
        up = bt_tool_match(cmd, "UP RUNNING", false);
        con = up > 0 ? bt_tool_match("hcitool con 2>/dev/null", "ACL", false) : 0;
    }

    /* Keep the last reading if the fallback also failed. */
    if (up >= 0 && con >= 0) {
        st->bt = !up ? STATUS_OFF : con ? STATUS_ON : STATUS_IDLE;
        int a2dp = con > 0 ? bt_tool_match("pactl list sinks short 2>/dev/null", "bluez_sink", true) : 0;
        if (a2dp >= 0) st->headphones = a2dp ? STATUS_ON : STATUS_OFF;
    }

    /* The file exists while btcat runs */
    int clients = 0;
    FILE *f = fopen(BTCAT_CLIENTS_FILE, "r");
    if (f) {
        if (fscanf(f, "%d", &clients) != 1) {
            clients = 0;
        }
        fclose(f);
        st->cat = clients > 0 ? STATUS_ON : st->bt != STATUS_OFF ? STATUS_IDLE : STATUS_OFF;
    } else {
        st->cat = STATUS_OFF;
    }
}

static void *status_thread(void *arg) {
    info_status_t st = {0}, posted;
    bool          any = false;     /* posted holds the last one the GUI was given */
    double lat, lon;
    int age;

    while (true) {
        poll_bluetooth(&st);

        if (gps_last_fix(&lat, &lon, &age) && age < 10) {
            st.gps = STATUS_ON;
        } else {
            st.gps = gps_status() == GPS_STATUS_WORKING ? STATUS_IDLE : STATUS_OFF;
        }

        switch (cluster_client_state(NULL, 0)) {
            case CLUSTER_CONNECTED:
                st.cluster = STATUS_ON;
                break;
            case CLUSTER_STOPPED:
                st.cluster = STATUS_OFF;
                break;
            default:
                st.cluster = STATUS_IDLE;
                break;
        }

        /* The icons again only when one changed: set every 3 s they were restyled and drawn again for nothing. A put
         * that found the queue full is tried again with the next poll */
        if (!any || memcmp(&st, &posted, sizeof(st))) {
            if (scheduler_put(status_update, &st, sizeof(st))) {
                posted = st;
                any    = true;
            }
        }
        sleep(STATUS_POLL_S);
    }
    return NULL;
}


/* The error colour in split when the radio cannot transmit on the other VFO: a TX shift that took it off the band */
static void vfo_update(Subject *subj, void *user_data) {
    lv_label_set_text(items[INFO_VFO], info_params_vfo_label_get());
    lv_obj_set_style_text_color(items[INFO_VFO], info_tx_blocked() ? TC(err) : TC(text), 0);
}

/* Digital modes in their own colour; a mode an app holds, soft */
static void mode_update(Subject *subj, void *user_data) {
    radio_mode_t m   = cparam_i_get(cfg_cur_mode);
    bool         dig = m == radio_mode_lsb_dig || m == radio_mode_usb_dig;

    lv_label_set_text(items[INFO_MODE], info_params_mode_label_get());
    lv_obj_set_style_text_color(items[INFO_MODE], dig ? TC(mode_dig) : subject_i_get(mode_locked) ? TC(text_soft) : TC(text), 0);
}

static void agc_update(Subject *subj, void *user_data) {
    lv_label_set_text(items[INFO_AGC], info_params_agc());
}

static void pill_paint(lv_obj_t *o, lv_color_t text, lv_color_t bg, lv_opa_t opa) {
    lv_obj_set_style_text_color(o, text, 0);
    lv_obj_set_style_bg_color(o, bg, 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
}

/* PRE, ATT, ATU: on, a pill in the focus colour; off, the plain text */
static void pill_set(lv_obj_t *o, bool on) {
    if (on) pill_paint(o, TC(focus_text), TC(focus), PILL_ON_OPA);
    else pill_paint(o, TC(pill_off_text), TC(panel), LV_OPA_0);
}

static void pill_update(Subject *subj, void *user_data) {
    info_items_t i = (intptr_t)user_data;

    pill_set(items[i], cparam_i_get(i == INFO_PRE ? cfg_cur_pre : cfg_cur_att));
}

/* ATU: faint on a transverter band (the tuner is not in the path), red when not tuned here */
static void atu_update(Subject *subj, void *user_data) {
    lv_obj_t *o = items[INFO_ATU];

    if (!param_i_get(cfg_atu_enabled))
        pill_set(o, false);
    else if (cfg_transverter_shift_for(cparam_i_get(cfg_fg_freq)))
        pill_paint(o, TC(text_soft), TC(focus), LV_OPA_20);
    else
        pill_paint(o, cfg_atu_is_loaded() ? TC(focus_text) : TC(err_strong), TC(focus), PILL_ON_OPA);
}
