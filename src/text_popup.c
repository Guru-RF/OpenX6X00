/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY
 */

/* A one-line text box in a popup, with the on-screen keyboard under it when no USB keyboard
 * is there. Enter (or F-INP, or the keyboard's tick) is OK, ESC cancels, VOL still sets the
 * volume. With a keyboard the MFK's hold cancels as well, and a line under the text says so:
 * a keyboard without an Esc key, or a user who never thought of it, found no way out but OK,
 * which sends, or closing the whole app (#280). */

#include "text_popup.h"
#include "voice_focus.h"
#include "gui_events.h"
#include "radio.h"
#include "key_input.h"
#include "gui_styles.h"
#include "theme.h"
#include <stdio.h>
#include <string.h>

#ifdef HOST_BUILD
/* The standalone keyboard tests link this window without the focus reader. */
#pragma weak voice_focus_hint
#endif

static lv_obj_t *window, *title, *field, *kbd;

static textarea_window_cb_t on_ok, on_cancel;

/* OK and Cancel arrive with their key still down. Deleting the focused window resets LVGL's
 * keypad with a press time of 0, so the key turned into a long press repeating into the object
 * focused next (an ESC here closed the whole app): it counts again only once released */
static void wait_key_up(void) {
    lv_indev_t *indev = lv_indev_get_act();

    if (indev) {
        lv_indev_wait_release(indev);
    }
}

static void accept(void) {
    wait_key_up();
    if (on_ok && on_ok()) {     /* false: the text is not right, the window stays */
        on_ok = NULL;
        textarea_window_close();
    }
}

static void dismiss(void) {
    wait_key_up();
    if (on_cancel) {
        on_cancel();
        on_cancel = NULL;
    }
    textarea_window_close();
}

/* The VOL knob, in both of its states */
static void volume_key(uint32_t key) {
    if (key == KEY_VOL_LEFT_EDIT || key == KEY_VOL_LEFT_SELECT) {
        radio_change_vol(-1);
    } else if (key == KEY_VOL_RIGHT_EDIT || key == KEY_VOL_RIGHT_SELECT) {
        radio_change_vol(1);
    }
}

static void field_key_cb(lv_event_t *e) {
    uint32_t key = *(uint32_t *)lv_event_get_param(e);

    if (key == HKEY_FINP) {     /* Enter comes as READY (field_ready_cb) */
        accept();
    } else if (key == LV_KEY_ESC) {
        dismiss();
    } else {
        volume_key(key);
    }
    /* before LVGL's own handler (PREPROCESS), which would type the key into the text */
    if (textarea_key_writes_nothing(key)) {
        lv_event_stop_processing(e);
    }
}

/* A USB keyboard's Enter, the on-screen keyboard's Enter and its tick: for each LVGL sends READY to a one-line text
 * box, once a press. The on-screen keyboard has a READY of its own for the tick only: taken from there, its Enter did
 * nothing (#498) */
static void field_ready_cb(lv_event_t *e) {
    (void)e;
    accept();
}

/* The MFK held on the text box, when no on-screen keyboard has it: the window closes as with ESC. LVGL's text box is
 * no editable object: the knob's press there is a click, which does nothing, its hold a long press; a touch's hold
 * stays a touch's */
static void field_hold_cb(lv_event_t *e) {
    lv_indev_t *indev = lv_event_get_indev(e);

    if (indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_ENCODER) {
        dismiss();
    }
}

/* Under the text, on the right: how to send and how to leave without sending */
static void make_hint(void) {
    lv_coord_t line = lv_font_get_line_height(&sony_16);
    lv_obj_t  *hint = lv_label_create(window);

    lv_obj_set_style_text_font(hint, &sony_16, 0);
    lv_obj_set_style_text_color(hint, TC(text_mute), 0);
    lv_label_set_text(hint, "Enter: OK    Esc, or hold the MFK: close");
    /* in the box's bottom padding, made higher for it: the row with the text stays as it was */
    lv_obj_set_style_pad_bottom(window, line + 10, 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_RIGHT, 0, line + 2);
}

static void kbd_cb(lv_event_t *e) {
    switch (lv_event_get_code(e)) {
        case LV_EVENT_KEY: {
            uint32_t key = *(uint32_t *)lv_event_get_param(e);

            if (key == LV_KEY_ESC) {    /* the keys have the focus: ESC leaves as well */
                dismiss();
            } else if (key == HKEY_FINP) {      /* and the hand mic's F-INP is OK as well */
                accept();
            } else {
                volume_key(key);
            }
            break;
        }
        case LV_EVENT_CANCEL:
            dismiss();
            break;

        case LV_EVENT_FOCUSED:
            /* a USB keyboard plugged in meanwhile: its Tab leads to the text box, which takes its letters */
            if (keyboard_ready() && !lv_obj_get_group(field)) {
                lv_group_add_obj(keyboard_group, field);
            }
            /* a long knob press leaves edit mode: the knob then moved the focus off the keys and the keyboard looked
             * stuck */
            if (!lv_group_get_editing(keyboard_group)) {
                lv_group_set_editing(keyboard_group, true);
            }
            break;

        default:
            break;
    }
}

/* LVGL has already inserted the letter or switched layouts. Leave an explicit
 * choice of layout alone, so ABC can still be used to type a callsign. */
static void initial_capital_cb(lv_event_t *e) {
    lv_obj_t *keys = lv_event_get_target(e);

    if (lv_keyboard_get_mode(keys) == LV_KEYBOARD_MODE_TEXT_UPPER) {
        const char *key = lv_btnmatrix_get_btn_text(keys, lv_btnmatrix_get_selected_btn(keys));
        if (!key || key[0] < 'A' || key[0] > 'Z' || key[1]) {
            return;
        }
        lv_keyboard_set_mode(keys, LV_KEYBOARD_MODE_TEXT_LOWER);
    }
    lv_obj_remove_event_cb(keys, initial_capital_cb);
}

void textarea_window_initial_capital(void) {
    if (kbd) {
        lv_obj_add_event_cb(kbd, initial_capital_cb, LV_EVENT_VALUE_CHANGED, NULL);
    }
}

void textarea_window_digits(void) {
    textarea_window_number(false);
}

void textarea_window_number(bool decimal) {
    if (!window) return;
    lv_textarea_set_accepted_chars(field, decimal ? "0123456789." : "0123456789");
    if (!kbd) return;
    lv_keyboard_set_mode(kbd, LV_KEYBOARD_MODE_NUMBER);
    /* Keep the shared LVGL maps untouched. */
    for (uint16_t i = 0; ; ++i) {
        const char *key = lv_btnmatrix_get_btn_text(kbd, i);
        if (!key || !*key) break;
        if (!strcmp(key, "+/-") || (!decimal && !strcmp(key, "."))) {
            lv_btnmatrix_set_btn_ctrl(kbd, i, LV_BTNMATRIX_CTRL_HIDDEN | LV_BTNMATRIX_CTRL_DISABLED);
        }
    }
}

static void make_kbd(void) {
    static const lv_event_code_t codes[] = {LV_EVENT_CANCEL, LV_EVENT_KEY, LV_EVENT_FOCUSED};

    kbd = lv_keyboard_create(lv_scr_act());
    lv_keyboard_set_textarea(kbd, field);
    lv_keyboard_set_mode(kbd, LV_KEYBOARD_MODE_TEXT_UPPER);
    for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
        lv_obj_add_event_cb(kbd, kbd_cb, codes[i], NULL);
    }
    lv_obj_set_style_bg_color(kbd, bg_color, LV_PART_MAIN);
    lv_obj_add_style(kbd, &dialog_item_focus_style, LV_PART_ITEMS | LV_STATE_FOCUSED);
    lv_group_add_obj(keyboard_group, kbd);
}

lv_obj_t *textarea_window_open(textarea_window_cb_t ok_cb, textarea_window_cb_t cancel_cb) {
    lv_obj_t *row, *title_box;

    on_ok     = ok_cb;
    on_cancel = cancel_cb;

    /* the box: a message box, higher up */
    window = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(window);
    lv_obj_add_style(window, &msg_style, 0);
    lv_obj_clear_flag(window, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_y(window, 80);

    /* a row: the title (empty unless given), then the text filling the rest */
    row = lv_obj_create(window);
    lv_obj_set_layout(row, LV_LAYOUT_FLEX);
    lv_obj_remove_style(row, NULL, LV_PART_MAIN | LV_STATE_ANY);
    /* at least the text's line high: at 35 px the fonts with a higher one (DejaVu, the default: 43) lost what goes
     * under the baseline, and J showed as I, j as i (#220) */
    lv_obj_set_height(row, LV_MAX(35, lv_font_get_line_height(&sony_44)));
    lv_obj_set_width(row, 560);
    lv_obj_center(row);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);

    title_box = lv_obj_create(row);
    lv_obj_remove_style(title_box, NULL, LV_PART_MAIN | LV_STATE_ANY);
    lv_obj_set_size(title_box, LV_SIZE_CONTENT, LV_PCT(100));
    title = lv_label_create(title_box);
    lv_obj_set_style_text_font(title, &sony_36, 0);
    lv_label_set_text(title, "");
    lv_obj_align_to(title, title_box, LV_ALIGN_LEFT_MID, 0, 0);

    field = lv_textarea_create(row);
    lv_obj_remove_style(field, NULL, LV_PART_MAIN | LV_STATE_ANY);
    lv_obj_set_size(field, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_text_color(field, TC(text), 0);
    lv_obj_set_style_bg_color(field, TC(text), LV_PART_CURSOR);
    lv_obj_set_style_bg_opa(field, LV_OPA_80, LV_PART_CURSOR);
    lv_textarea_set_one_line(field, true);
    lv_textarea_set_max_length(field, 64);
    lv_obj_clear_flag(field, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_text_font(field, &sony_44, 0);
    lv_obj_set_flex_grow(field, 1);
    if (ok_cb || cancel_cb) {
        lv_obj_add_event_cb(field, field_key_cb, LV_EVENT_KEY | LV_EVENT_PREPROCESS, NULL);
        lv_obj_add_event_cb(field, field_ready_cb, LV_EVENT_READY, NULL);
    }

    kbd = NULL;
    if (!keyboard_ready()) {
        make_kbd();
    } else if (ok_cb || cancel_cb) {
        lv_obj_add_event_cb(field, field_hold_cb, LV_EVENT_LONG_PRESSED, NULL);
        make_hint();
    }
    /* The on-screen keys are the knob's, the text box is not in the group beside them. There it got the knob when a
     * window over them closed, and no key could be reached; and with two in the group LVGL takes a press of 0.4 s for
     * a way to the other one, so the tick and the keyboard key, which act on the release, did nothing (#498) */
    if (!kbd) {
        lv_group_add_obj(keyboard_group, field);
    }
    /* Move focus off the list under the window. An empty group already focused its first object
     * when it was added, and a second announcement would cut off the title. */
    lv_obj_t *target = kbd ? kbd : field;
    if (lv_group_get_focused(keyboard_group) != target) lv_group_focus_obj(target);
    lv_group_set_editing(keyboard_group, true);
    return window;
}

static void hint_title(const char *text) {
#ifdef HOST_BUILD
    if (!voice_focus_hint) return;
#endif
    char said[64];
    snprintf(said, sizeof(said), "%s", text ? text : "");
    for (size_t n = strlen(said); n > 0 && (said[n - 1] == ' ' || said[n - 1] == ':'); n--) said[n - 1] = '\0';
    if (said[0]) voice_focus_hint(said);
}

lv_obj_t *textarea_window_open_w_label(textarea_window_cb_t ok_cb, textarea_window_cb_t cancel_cb, const char *text) {
    /* Opening the window focuses the field synchronously. Queue the title before that happens. */
    hint_title(text);
    lv_obj_t *w = textarea_window_open(ok_cb, cancel_cb);

    lv_label_set_text(title, text);
    return w;
}

void textarea_window_close() {
    if (kbd) {
        lv_obj_del(kbd);
        kbd = NULL;
    }
    if (window) {
        lv_obj_del(window);
        window = NULL;
    }
}

void textarea_window_cancel(void) {
    if (window) {
        dismiss();
    }
}

bool textarea_window_is_open(void) {
    return window != NULL;
}

bool textarea_window_on_screen_keys(void) {
    return kbd != NULL;
}

bool textarea_window_is(const lv_obj_t *w) {
    return w && w == window;
}

bool textarea_window_type(uint32_t key) {
    if (!window) {
        return false;
    }
    if (key == LV_KEY_BACKSPACE) {
        lv_textarea_del_char(field);
    } else {
        lv_textarea_add_char(field, key);
    }
    return true;
}

const char *textarea_window_get() {
    return lv_textarea_get_text(field);
}

void textarea_window_set(const char *val) {
    lv_textarea_set_text(field, val);
}

lv_obj_t *textarea_window_text() {
    return field;
}
