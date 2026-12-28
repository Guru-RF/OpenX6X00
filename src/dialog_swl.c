// SPDX-License-Identifier: LGPL-2.1-or-later
// APP > SWL list, using the same timetable as the frequency strip and the nearby SWL panel.

#include "dialog_swl.h"

#include "app_frame.h"
#include "buttons.h"
#include "cfg/cfg_api.h"
#include "events.h"
#include "keyboard.h"
#include "msg_box.h"
#include "radio.h"
#include "screen_main.h"
#include "styles.h"
#include "swl_list.h"
#include "voice.h"
#include "voice_focus.h"

#include <stdio.h>

#define COLS 3
#define FREQ_W 180
#define TIME_W 155

static void construct_cb(lv_obj_t *parent);
static void destruct_cb(void);
static void tune_cb(button_data_t *b);
static void auto_cb(button_data_t *b);
static void page_cb(button_data_t *b);
static const char *auto_label(void);

static button_data_t btn_tune = {.type = BTN_TEXT, .label = "Tune", .press = tune_cb};
static button_data_t btn_auto = {.type = BTN_TEXT_FN, .label_fn = auto_label, .press = auto_cb};
static button_data_t btn_prev = {.type = BTN_TEXT, .label = "Page up", .press = page_cb, .ctrl = -1};
static button_data_t btn_next = {.type = BTN_TEXT, .label = "Page down", .press = page_cb, .ctrl = 1};
static buttons_page_t page = {.items = {&btn_tune, &btn_auto, &btn_prev, &btn_next}};

static dialog_t dialog = {
    .construct_cb = construct_cb,
    .destruct_cb  = destruct_cb,
    .btn_page     = &page,
};
dialog_t *dialog_swl = &dialog;

static app_frame_t frame;
static lv_obj_t   *table;
static lv_timer_t *timer;
static swl_list_t  list;
static int         first, visible;

static const char *auto_label(void) {
    return list.auto_tune ? "Auto-tune:\nOn" : "Auto-tune:\nOff";
}

static void auto_cb(button_data_t *b) {
    list.auto_tune = !list.auto_tune;
    buttons_refresh(b);
    voice_say_clean(auto_label(), false);
}

/* Only the visible rows live in LVGL. A table of the whole schedule can exceed its
 * coordinate range, and would copy hundreds of names at every change of minute. */
static void show_selection(bool refill) {
    int top = first;
    if (list.selected < top) top = list.selected;
    if (list.selected >= top + visible) top = list.selected - visible + 1;
    if (refill || top != first) {
        first = top;
        for (int r = 0; r < visible; r++) {
            if (first + r >= list.count) {
                for (int c = 0; c < COLS; c++) lv_table_set_cell_value(table, r, c, "");
                continue;
            }
            const broadcast_match_t *m = list.rows[first + r].station;
            int32_t hz = list.rows[first + r].hz;

            if (hz % 1000) lv_table_set_cell_value_fmt(table, r, 0, "%d.%03d kHz", hz / 1000, hz % 1000);
            else lv_table_set_cell_value_fmt(table, r, 0, "%d kHz", hz / 1000);
            lv_table_set_cell_value_fmt(table, r, 1, "%s", m->station);
            lv_table_set_cell_value_fmt(table, r, 2, "%02d:%02d-%02d:%02d", m->start_minute / 60,
                                        m->start_minute % 60, m->stop_minute / 60, m->stop_minute % 60);
        }
    }
    lv_label_set_text_fmt(frame.head_right, "%d / %d", list.count ? list.selected + 1 : 0, list.count);
    lv_obj_invalidate(table);
}

static void refresh(void) {
    int offset = list.count ? list.selected - first : visible / 2;
    time_t now = time(NULL);
    struct tm utc;

    if (!swl_list_refresh(&list, now, cparam_i_get(cfg_fg_freq), cfg_is_valid_hw_freq)) return;
    if (gmtime_r(&now, &utc))
        lv_label_set_text_fmt(frame.head_left, "SWL   %s   %02d:%02d UTC", _("On air"), utc.tm_hour, utc.tm_min);
    lv_label_set_text(frame.status, list.count ? "MFK: choose - press: tune" :
                      "No stations on air. Check the clock and Settings > Info > Broadcast list.");
    first = LV_MAX(0, LV_MIN(list.selected - offset, list.count - visible));
    show_selection(true);
}

static void timer_cb(lv_timer_t *t) {
    (void)t;
    refresh();
}

static void say_selection(bool opening) {
    char text[320], freq[32];

    if (!list.count) {
        voice_say_clean(lv_label_get_text(frame.status), false);
        return;
    }
    const swl_row_t *row = &list.rows[list.selected];

    voice_freq_text(row->hz, freq, sizeof(freq));
    snprintf(text, sizeof(text), "%s%s, %s, %d of %d",
             opening ? "SWL list. Small knob to choose, press to tune. F2 auto-tune off. " : "",
             row->station->station, freq, list.selected + 1, list.count);
    voice_say_clean(text, !opening);
}

static void choose(int row, bool press) {
    int32_t hz = swl_list_select(&list, row, press);

    show_selection(false);
    say_selection(false);
    if (!hz) return;
    if (radio_get_state() != RADIO_RX) msg_update_text_fmt("SWL: not while transmitting");
    else if (main_screen_freq_locked()) msg_update_text_fmt("Frequency locked");
    else main_screen_set_freq(hz);
}

/* A minute change or a timetable update may replace the station under a tap. */
static void press_row(int offset) {
    if (offset < 0 || offset >= visible || first + offset >= list.count) return;
    int32_t hz = list.rows[first + offset].hz;

    refresh();
    if (first + offset < list.count && list.rows[first + offset].hz == hz)
        choose(first + offset, true);
}

static void move_selection(int delta) {
    refresh();
    if (!list.count) return;
    choose(LV_CLAMP(0, list.selected + delta, list.count - 1), false);
}

static void page_cb(button_data_t *b) {
    move_selection(b->ctrl * visible);
}

static void tune_cb(button_data_t *b) {
    (void)b;
    press_row(list.selected - first);
}

static void key_cb(lv_event_t *e) {
    switch (*(uint32_t *)lv_event_get_param(e)) {
        case LV_KEY_UP:
        case LV_KEY_LEFT:  move_selection(-1); break;
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT: move_selection(1); break;
        case LV_KEY_ENTER: tune_cb(NULL); break;
        case LV_KEY_ESC:   dialog_destruct(); break;
        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:  radio_change_vol(-1); break;
        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT: radio_change_vol(1); break;
        default: break;
    }
}

static void click_cb(lv_event_t *e) {
    (void)e;
    lv_indev_t *indev = lv_indev_get_act();

    if (indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_ENCODER) tune_cb(NULL);
}

static void tap_cb(lv_event_t *e) {
    (void)e;
    uint16_t r, c;

    lv_table_get_selected_cell(table, &r, &c);
    press_row(r);
}

static void draw_cb(lv_event_t *e) {
    lv_obj_draw_part_dsc_t *d = lv_event_get_draw_part_dsc(e);
    if (d->part != LV_PART_ITEMS) return;
    int row = first + d->id / COLS, col = d->id % COLS;
    bool selected = row < list.count && row == list.selected;

    d->rect_dsc->bg_opa = LV_OPA_COVER;
    d->rect_dsc->bg_color = selected ? TC(sel_bg) : TC(panel);
    d->label_dsc->color = selected ? TC(sel_text) : col == 0 ? TC(text_value) : col == 1 ? TC(text) : TC(text_dim);
    if (selected) {
        d->rect_dsc->border_color = TC(sel_border);
        d->rect_dsc->border_opa = LV_OPA_COVER;
        d->rect_dsc->border_width = 2;
        d->rect_dsc->border_side = LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_BOTTOM |
                                   (col == 0 ? LV_BORDER_SIDE_LEFT : col == COLS - 1 ? LV_BORDER_SIDE_RIGHT : 0);
    }
}

static void construct_cb(lv_obj_t *parent) {
    dialog.obj = dialog_init(parent);
    app_frame_create(&frame, dialog.obj);
    table = lv_table_create(dialog.obj);
    lv_obj_remove_style(table, NULL, LV_STATE_ANY | LV_PART_MAIN);
    app_frame_body(table);
    lv_obj_clear_flag(table, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_border_width(table, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_font(table, &sony_22, LV_PART_ITEMS);
    int line = lv_font_get_line_height(&sony_22);
    visible = (APP_FRAME_BODY_H - 2) / (line + 8);
    lv_obj_set_style_pad_ver(table, ((APP_FRAME_BODY_H - 2) / visible - line) / 2, LV_PART_ITEMS);
    lv_obj_set_style_pad_hor(table, 8, LV_PART_ITEMS);
    lv_table_set_col_cnt(table, COLS);
    lv_table_set_col_width(table, 0, FREQ_W);
    lv_table_set_col_width(table, 1, APP_FRAME_W - 2 - FREQ_W - TIME_W);
    lv_table_set_col_width(table, 2, TIME_W);
    lv_table_set_row_cnt(table, visible);
    for (int r = 0; r < visible; r++)
        for (int c = 0; c < COLS; c++) lv_table_add_cell_ctrl(table, r, c, LV_TABLE_CELL_CTRL_TEXT_CROP);
    lv_obj_add_event_cb(table, draw_cb, LV_EVENT_DRAW_PART_BEGIN, NULL);
    lv_obj_add_event_cb(table, tap_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_obj_add_event_cb(dialog.obj, key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(dialog.obj, click_cb, LV_EVENT_CLICKED, NULL);
    voice_focus_quiet(dialog.obj);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);

    refresh();
    say_selection(true);
    timer = lv_timer_create(timer_cb, 1000, NULL);
}

static void destruct_cb(void) {
    if (timer) lv_timer_del(timer);
    lv_group_remove_obj(dialog.obj);
    swl_list_free(&list);
}
