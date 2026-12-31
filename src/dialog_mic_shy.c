// SPDX-License-Identifier: LGPL-2.1-or-later
#include "dialog_mic_shy.h"
#include "events.h"
#include "i18n.h"
#include "keyboard.h"
#include "mic_shy.h"
#include "radio.h"
#include "styles.h"

static dialog_t dialog;
dialog_t *dialog_mic_shy = &dialog;
static const mic_shy_t *practice;
static lv_timer_t *timer;
static lv_obj_t *title, *turn, *station, *reply, *status;
static mic_shy_state_t shown;
static const char *notice;

static void refresh(void);

static void press(button_data_t *b);
static button_data_t contact = {.type = BTN_TEXT, .label = "Contact", .press = press};
static button_data_t repeat = {.type = BTN_TEXT, .label = "Repeat", .press = press};
static button_data_t listen = {.type = BTN_TEXT, .label = "Listen", .press = press};
static button_data_t next = {.type = BTN_TEXT, .label = "Next", .press = press};
static button_data_t back = {.type = BTN_TEXT, .label = "Close", .press = press};
static buttons_page_t page = {{&contact, &repeat, &listen, &next, &back}};

static void press(button_data_t *b) {
    if (b == &back) {
        dialog_destruct();
        return;
    }
    if (b == &contact) mic_shy_change_contact();
    if (b == &repeat) mic_shy_repeat();
    if (b == &listen) mic_shy_listen();
    if (b == &next) mic_shy_next();
    refresh();
}

static void refresh(void) {
    const mic_shy_contact_t *c = practice->contact;
    const mic_shy_turn_t *line = &c->turns[practice->turn];
    mic_shy_state_t state = practice->state;
    bool review = state == MIC_REVIEW || state == MIC_PLAYING;
    bool busy = state == MIC_BUSY || state == MIC_RECORDING;
    const char *hint = practice->notice;
    if (!hint) {
        switch (state) {
            case MIC_STATION:   hint = N_("Listen to the other station"); break;
            case MIC_RECORDING: hint = N_("Recording... Release the radio PTT when done"); break;
            case MIC_REVIEW:    hint = N_("Listen, hold the radio PTT to try again, or press Next"); break;
            case MIC_PLAYING:   hint = N_("Playing your reply"); break;
            default:            hint = N_("Hold the radio PTT and speak into the hand mic"); break;
        }
    }

    shown = state;
    notice = practice->notice;
    lv_label_set_text_fmt(title, "%d/%d   %s", practice->number + 1, practice->total, _(c->title));
    lv_label_set_text_fmt(turn, "Turn %d/%d", practice->turn + 1, c->count);
    lv_label_set_text(station, state == MIC_BUSY ? "" : line->station ? line->station : _("You call first"));
    lv_label_set_text(reply, state == MIC_BUSY ? "" : line->reply);
    lv_label_set_text(status, hint);
    lv_obj_set_style_text_color(status, state == MIC_RECORDING ? TC(ok) : TC(text), 0);

    listen.label = state == MIC_PLAYING ? N_("Stop") : N_("Listen");
    buttons_disabled(&contact, busy);
    buttons_disabled(&repeat, busy || !line->station);
    buttons_disabled(&listen, !review);
    buttons_disabled(&next, !review);
}

static void tick(lv_timer_t *t) {
    (void)t;
    mic_shy_tick();
    if (shown != practice->state || notice != practice->notice) refresh();
}

static void key_cb(lv_event_t *e) {
    switch (*(uint32_t *)lv_event_get_param(e)) {
        case LV_KEY_ESC: dialog_destruct(); break;
        case KEY_VOL_LEFT_EDIT: case KEY_VOL_LEFT_SELECT: radio_change_vol(-1); break;
        case KEY_VOL_RIGHT_EDIT: case KEY_VOL_RIGHT_SELECT: radio_change_vol(1); break;
    }
}

static lv_obj_t *label(int x, int y, const lv_font_t *font, lv_color_t color) {
    lv_obj_t *l = lv_label_create(dialog.obj);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_width(l, DIALOG_W - x - 18);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    return l;
}

static void construct_cb(lv_obj_t *parent) {
    practice = mic_shy_open();
    dialog.obj = dialog_init(parent);
    title = label(18, 10, &sony_24, TC(text_head));
    turn = label(550, 12, &sony_20, TC(text_dim));
    lv_obj_set_style_text_align(turn, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_text(label(18, 56, &sony_20, TC(text_dim)), "Station");
    station = label(126, 54, &sony_22, TC(text));

    lv_obj_t *panel = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(panel);
    lv_obj_set_pos(panel, 6, 112);
    lv_obj_set_size(panel, DIALOG_W - 16, 92);
    lv_obj_set_style_bg_color(panel, TC(panel), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(panel, theme_shape.radius, 0);
    lv_label_set_text(label(18, 135, &sony_20, TC(accent)), "You");
    reply = label(126, 130, &sony_28, TC(text));
    status = label(18, 219, &sony_22, TC(text));
    lv_label_set_text(label(18, 261, &sony_20, TC(warn)), "Use only the radio PTT. The hand mic PTT can transmit.");
    lv_obj_add_event_cb(dialog.obj, key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);
    refresh();
    timer = lv_timer_create(tick, 25, NULL);
}

static void destruct_cb(void) {
    lv_timer_del(timer);
    lv_group_remove_obj(dialog.obj);
    mic_shy_close();
}

static dialog_t dialog = {.construct_cb = construct_cb, .destruct_cb = destruct_cb, .btn_page = &page};
