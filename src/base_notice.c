/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the X6200's notice at the start when its base is older than the one OpenX6X00 goes with (BASE_OURS_VER,
 *  base_ours.h): Xiegu's, or an older one of ours. A box over the main screen with both versions and three buttons.
 *    - Flash now opens the Base firmware screen with that release chosen (base_update_open_ours). Nothing is written
 *      from here: that screen's own Flash and its questions come first, as always;
 *    - Skip this version closes it for good, until OpenX6X00 goes with a later release (params.base_notice_skip). The
 *      Base firmware screen has the release all the same;
 *    - Cancel, or ESC, closes it for this start.
 *  The radio goes on under it as under any window: the main knob tunes, VOL is the volume, PTT and the band and mode
 *  keys work, and a key that opens something else (GEN, APP) closes it. When it comes up: base_notice_rule.h.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#include "base_notice.h"

#include "app_window.h"
#include "base_notice_rule.h"
#include "board.h"
#include "button_bar.h"
#include "dialog_base_update.h"
#include "gui_events.h"
#include "gui_styles.h"
#include "key_input.h"
#include "msg_box.h"
#include "params/params.h"
#include "radio.h"
#include "rtty.h"
#include "screen_main.h"
#include "theme.h"

#define FIRST_MS    5000    /* the first look after the first-start guide's (first_start.c, START_MS) */
#define TICK_MS     1000
#define BOX_Y       132     /* under the frequency; the start's messages come up below it (msg_box.c) */
#define PAD         24

static void construct_cb(lv_obj_t *parent);
static void destruct_cb(void);
static void skip_cb(button_data_t *b);
static void flash_cb(button_data_t *b);
static void cancel_cb(button_data_t *b);

static button_data_t btn_skip   = {.type = BTN_TEXT, .label = "Skip this\nversion", .press = skip_cb};
/* On the keys the Base firmware screen has its Flash and Close on */
static button_data_t btn_flash  = {.type = BTN_TEXT, .label = "Flash now", .press = flash_cb};
static button_data_t btn_cancel = {.type = BTN_TEXT, .label = "Cancel", .press = cancel_cb};

static buttons_page_t page = {.items = {NULL, NULL, &btn_skip, &btn_flash, &btn_cancel}};

static dialog_t dialog = {.construct_cb = construct_cb, .destruct_cb = destruct_cb, .btn_page = &page};

static base_notice_t notice;

static void skip_cb(button_data_t *b) {
    (void)b;
    params_str_set(&params.base_notice_skip, BASE_OURS_VER);
    dialog_destruct();
    msg_schedule_long_text_fmt("Base firmware %s stays in Settings > Info > Base firmware", BASE_OURS_VER);
}

static void flash_cb(button_data_t *b) {
    (void)b;
    base_update_open_ours();    /* this window closes for it */
}

static void cancel_cb(button_data_t *b) {
    (void)b;
    dialog_destruct();
}

static void key_cb(lv_event_t *e) {
    switch (*((uint32_t *)lv_event_get_param(e))) {
        case LV_KEY_ESC:
            dialog_destruct();
            break;
        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:
            radio_change_vol(-1);
            break;
        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT:
            radio_change_vol(1);
            break;
        default:
            break;
    }
}

static void construct_cb(lv_obj_t *parent) {
    const lv_coord_t w = theme_shape.vision ? 600 : 480;    /* a sentence a line */
    const char      *ver = radio_base_ver_str();
    lv_obj_t        *box = lv_obj_create(parent), *text;

    dialog.obj = box;
    lv_obj_remove_style_all(box);
    lv_obj_add_style(box, &popup_style, 0);
    lv_obj_set_pos(box, (BOARD_DISP_W - w) / 2, BOX_Y);
    lv_obj_set_size(box, w, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(box, PAD, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    text = lv_label_create(box);
    lv_obj_set_width(text, lv_pct(100));
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(text, &sony_28, 0);
    lv_obj_set_style_text_color(text, TC(text), 0);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    /* True of Xiegu's base and of an older one of ours alike: no word on whose it is, or on what it can't do */
    if (base_ver_known(ver)) {
        lv_label_set_text_fmt(text, "The base runs firmware %s.\nOpenX6X00 has %s for it.", ver, BASE_OURS_VER);
    } else {
        lv_label_set_text_fmt(text, "The base's version is not known.\nOpenX6X00 has %s for it.", BASE_OURS_VER);
    }

    lv_group_add_obj(keyboard_group, box);
    lv_obj_add_event_cb(box, key_cb, LV_EVENT_KEY, NULL);
    lv_group_focus_obj(box);
    lv_group_set_editing(keyboard_group, true);
}

static void destruct_cb(void) {
    lv_group_remove_obj(dialog.obj);
}

/* Each second until the notice was shown or can't be due any more. The first run only sets that pace: after a start so
 * slow that the guide's timer is due in the same pass, the guide still goes first (it does not come up over a window,
 * and would wait for the next start). Not while the radio transmits: speech is silent then, and would not read it */
static void tick_cb(lv_timer_t *t) {
    if (t->period != TICK_MS) {
        lv_timer_set_period(t, TICK_MS);
        return;
    }
    if (base_notice_due(&notice, radio_base_kind(), radio_base_ver_str(), params.base_notice_skip.x,
                        base_update_flashing(),
                        main_screen_has_keys() && rtty_get_state() == RTTY_OFF && radio_get_state() == RADIO_RX)) {
        main_screen_open_dialog(&dialog);
    }
    if (notice.over) {
        lv_timer_del(t);
    }
}

void base_notice_init(void) {
    lv_timer_create(tick_cb, FIRST_MS, NULL);
}
