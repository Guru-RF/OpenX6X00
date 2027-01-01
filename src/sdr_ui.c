/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * The receiver button, list and remote dial on the main screen.
 */
#include "sdr_ui.h"
#include "sdr.h"
#include "cfg/cfg_api.h"
#include "gui_styles.h"
#include "msg_box.h"
#include "key_input.h"
#include "screen_main.h"
#include "text_popup.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static lv_obj_t *parent, *shortcut, *panel, *dial, *state_label;
static lv_timer_t *timer;
static sdr_entry_t draft;
static lv_obj_t *confirm;
static int step_index = 1;
static const int steps[] = {10, 100, 1000, 5000, 10000};
static const char *const modes[] = {"USB", "LSB", "AM", "FM"};

static void list_cb(lv_event_t *e);
static void show_dial(void);
static void edit(int focus);
static void key_cb(lv_event_t *e);

bool sdr_ui_open(void) { return panel != NULL; }

static lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h, lv_color_t color) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, color, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static lv_obj_t *label(lv_obj_t *p, const char *text, int width, lv_font_t *font, lv_color_t color) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_width(l, width);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return l;
}

static lv_obj_t *button(lv_obj_t *p, int x, int y, int w, const char *text, lv_event_cb_t cb, int id) {
    lv_obj_t *o = box(p, x, y, w, 52, TC(vfo_bg));
    lv_obj_set_style_radius(o, 7, 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_border_color(o, TC(text_dim), 0);
    lv_obj_set_style_bg_color(o, TC(sel_bg), LV_STATE_PRESSED);
    lv_obj_add_event_cb(o, cb, LV_EVENT_CLICKED, (void *)(intptr_t)id);
    lv_obj_t *l = label(o, text, w - 12, &sony_22, TC(text));
    if (p != parent) {   /* the main screen keeps the MFK until the list opens */
        lv_obj_set_style_border_width(o, 3, LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(o, TC(sel_border), LV_STATE_FOCUSED);
        lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
        lv_obj_add_event_cb(o, key_cb, LV_EVENT_KEY, NULL);
        lv_group_add_obj(keyboard_group, o);
    }
    return l;
}

static int id_of(lv_event_t *e) {
    return (intptr_t)lv_event_get_user_data(e);
}

static void update_shortcut(void) {
    if (sdr_configured()) lv_obj_clear_flag(shortcut, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(shortcut, LV_OBJ_FLAG_HIDDEN);
}

static void clear(bool leaving) {
    if (timer) lv_timer_del(timer);
    timer = NULL;
    if (panel) lv_obj_del(panel);
    panel = dial = NULL;
    update_shortcut();
    if (leaving) main_screen_keys_enable(true);
}

static void page(const char *title) {
    if (!panel) main_screen_keys_enable(false);
    clear(false);
    panel = box(parent, 0, 0, BOARD_DISP_W, BOARD_DISP_H, TC(bg));
    lv_obj_t *l = label(panel, title, 440, &sony_28, TC(accent));
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 26, 24);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_LEFT, 0);
}

static void select_cb(lv_event_t *e) {
    int index = id_of(e);
    if (textarea_window_is_open()) return;
    if (!index) {
        sdr_select(0, 0, NULL);
        clear(true);
        return;
    }
    int local = cparam_i_get(cfg_cur_mode);
    const char *mode = local == radio_mode_lsb || local == radio_mode_lsb_dig ? "LSB" :
                       local == radio_mode_am || local == radio_mode_sam ? "AM" :
                       local == radio_mode_nfm || local == radio_mode_wfm ? "FM" : "USB";
    int32_t hz = cparam_i_get(cfg_fg_freq);
    if (!sdr_select(index, hz, mode)) {
        list_cb(NULL);
        msg_update_text_fmt("Cannot start receiver");
        return;
    }
    show_dial();
}

static void back_cb(lv_event_t *e) {
    if (textarea_window_is_open()) return;
    memset(&draft, 0, sizeof(draft));
    if (sdr_selected()) show_dial();
    else clear(true);
}

static void delete_cb(lv_event_t *e) {
    int index = id_of(e);
    lv_obj_t *l = lv_obj_get_child(lv_event_get_target(e), 0);
    if (confirm == l) {
        if (!sdr_delete(index)) msg_update_text_fmt("Cannot save receiver list");
        list_cb(NULL);
    } else {
        if (confirm) lv_label_set_text(confirm, "Delete");
        confirm = l;
        lv_label_set_text(l, "Confirm?");
    }
}

static void add_cb(lv_event_t *e) {
    memset(&draft, 0, sizeof(draft));
    edit(-1);
}

static void list_cb(lv_event_t *e) {
    if (panel) sdr_ui_show();
    else main_screen_action(ACTION_RX_SDR);
}

void sdr_ui_show(void) {
    if (textarea_window_is_open()) return;
    confirm = NULL;
    page("Receiver");
    button(panel, 486, 14, 150, "Add SDR", add_cb, 0);
    button(panel, 648, 14, 128, "Back", back_cb, 0);
    lv_obj_t *rows = box(panel, 24, 84, 752, 380, TC(bg));
    lv_obj_add_flag(rows, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(rows, LV_DIR_VER);
    for (int i = 0; i <= sdr_count(); i++) {
        const sdr_entry_t *r = sdr_entry(i);
        char name[96];
        snprintf(name, sizeof(name), "%s%s%s", r->name, i ? "    /    " : "", i ? sdr_kind_name[r->kind] : "");
        lv_obj_t *l = button(rows, 0, i * 62, 594, name, select_cb, i);
        if (sdr_selected() == i) {
            lv_obj_set_style_text_color(l, TC(accent), 0);
            lv_group_focus_obj(lv_obj_get_parent(l));
        }
        if (i) button(rows, 606, i * 62, 136, "Delete", delete_cb, i);
    }
}

enum { NAME, URL, CALL, PASSWORD, HZ };
static const char *const titles[] = {"Name", "URL", "Callsign", "Password", "Hz"};
static char *const fields[] = {draft.name, draft.url, draft.call, draft.password};
static const int caps[] = {sizeof(draft.name), sizeof(draft.url), sizeof(draft.call), sizeof(draft.password)};
static int field;

static void readout(void) {
    int hz = sdr_frequency();
    lv_label_set_text_fmt(dial, "%d.%03d.%03d", hz / 1000000, hz / 1000 % 1000, hz % 1000);
}

static bool accept(void) {
    const char *value = textarea_window_get();
    if (field == HZ) {
        char *end;
        long long hz = strtoll(value, &end, 10);
        if (*end || hz < 1 || hz > INT32_MAX) return false;
        sdr_tune(hz, NULL);
        readout();
    } else {
        if (strlen(value) >= (size_t)caps[field]) return false;
        strcpy(fields[field], value);
    }
    return true;
}

/* Only the keyboard has the knob while typing. Return to the same field on OK or Cancel. */
static void field_closed(lv_event_t *e) {
    lv_group_set_editing(keyboard_group, false);
    if (field == HZ) show_dial();
    else edit(field);
}

static void field_cb(lv_event_t *e) {
    if (textarea_window_is_open()) return;
    field = id_of(e);
    char title[48];
    snprintf(title, sizeof(title), "%s ", _(titles[field]));
    lv_group_remove_all_objs(keyboard_group);
    lv_obj_t *window = textarea_window_open_w_label(accept, NULL, title);
    lv_obj_add_event_cb(window, field_closed, LV_EVENT_DELETE, NULL);
    if (field == HZ) {
        textarea_window_digits();
    } else {
        lv_obj_t *ta = textarea_window_text();
        lv_textarea_set_max_length(ta, caps[field] - 1);
        if (field == PASSWORD) {
            lv_textarea_set_password_mode(ta, true);
            lv_textarea_set_password_show_time(ta, 0);
        } else textarea_window_set(fields[field]);
    }
}

static void kind_cb(lv_event_t *e) {
    if (textarea_window_is_open()) return;
    draft.kind = (draft.kind + 1) % SDR_KINDS;
    edit(-1);
}

static void done_cb(lv_event_t *e) {
    if (textarea_window_is_open()) return;
    if (id_of(e) && !sdr_add(&draft)) {
        if (sdr_count() == SDR_MAX) msg_update_text_fmt("Receiver list full");
        else msg_update_text_fmt("Cannot save. Check name and http(s) URL");
        return;
    }
    memset(&draft, 0, sizeof(draft));
    list_cb(NULL);
}

static void edit(int focus) {
    page("Add SDR");
    button(panel, 486, 14, 150, "Save", done_cb, 1);
    button(panel, 648, 14, 128, "Cancel", done_cb, 0);
    for (int i = -1; i < HZ; i++) {
        int y = 93 + (i + 1) * 70;
        lv_obj_t *l = label(panel, i < 0 ? "Kind" : titles[i], 154, &sony_22, TC(text_soft));
        lv_obj_align(l, LV_ALIGN_TOP_LEFT, 16, y + 12);
        const char *value = i < 0 ? sdr_kind_name[draft.kind] : !*fields[i] ? (i >= CALL ? "Optional" : "Required") :
                            i == PASSWORD ? "********" : fields[i];
        lv_obj_t *value_label = button(panel, 186, y, 590, value, i < 0 ? kind_cb : field_cb, i);
        if (i == focus) lv_group_focus_obj(lv_obj_get_parent(value_label));
    }
}

static void status_cb(lv_timer_t *t) {
    const char *text;
    switch (sdr_status()) {
        case SDR_CONNECTING: text = "Connecting..."; break;
        case SDR_PLAYING:    text = "Listening"; break;
        case SDR_REFUSED:    text = "Receiver refused the connection"; break;
        case SDR_OUTSIDE:    text = "Outside receiver band"; break;
        default:             text = "Disconnected"; break;
    }
    lv_label_set_text(state_label, text);
}

static void cycle_cb(lv_event_t *e) {
    if (textarea_window_is_open()) return;
    if (id_of(e)) step_index = (step_index + 1) % ARRAY_SIZE(steps);
    else {
        for (unsigned i = 0; i < ARRAY_SIZE(modes); i++) {
            if (!strcmp(sdr_mode(), modes[i])) {
                sdr_tune(sdr_frequency(), modes[(i + 1) % ARRAY_SIZE(modes)]);
                break;
            }
        }
    }
    lv_obj_t *l = lv_obj_get_child(lv_event_get_target(e), 0);
    if (id_of(e)) lv_label_set_text_fmt(l, "Step %d Hz", steps[step_index]);
    else lv_label_set_text(l, sdr_mode());
}

static void show_dial(void) {
    const sdr_entry_t *r = sdr_entry(sdr_selected());
    page(r->name);
    button(panel, 486, 14, 150, "Receiver", list_cb, 0);
    button(panel, 648, 14, 128, "Radio", select_cb, 0);
    lv_obj_t *l = label(panel, "Receive only", 700, &sony_24, TC(accent));
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 104);
    dial = button(panel, 130, 170, 540, "", field_cb, HZ);
    lv_group_focus_obj(lv_obj_get_parent(dial));
    lv_obj_set_height(lv_obj_get_parent(dial), 86);
    lv_obj_set_style_text_font(dial, &sony_60, 0);
    readout();
    state_label = label(panel, "", 700, &sony_24, TC(text_soft));
    lv_obj_align(state_label, LV_ALIGN_TOP_MID, 0, 286);
    status_cb(NULL);
    timer = lv_timer_create(status_cb, 500, NULL);
    button(panel, 130, 376, 160, sdr_mode(), cycle_cb, 0);
    l = button(panel, 302, 376, 196, "", cycle_cb, 1);
    lv_label_set_text_fmt(l, "Step %d Hz", steps[step_index]);
    button(panel, 510, 376, 160, "Reconnect", select_cb, sdr_selected());
}

bool sdr_ui_turn(int diff) {
    if (!panel) return false;
    if (dial && !textarea_window_is_open() && !main_screen_freq_locked() && sdr_turn(diff, steps[step_index])) readout();
    return true;
}

static void key_cb(lv_event_t *e) {
    switch (lv_event_get_key(e)) {
        case LV_KEY_LEFT: case LV_KEY_UP: lv_group_focus_prev(keyboard_group); break;
        case LV_KEY_RIGHT: case LV_KEY_DOWN: lv_group_focus_next(keyboard_group); break;
        case '-': case '=': sdr_ui_turn(lv_event_get_key(e) == '-' ? -1 : 1); break;
        case '[': case KEY_VOL_LEFT_EDIT: case KEY_VOL_LEFT_SELECT: main_screen_media_vol(-1); break;
        case ']': case KEY_VOL_RIGHT_EDIT: case KEY_VOL_RIGHT_SELECT: main_screen_media_vol(1); break;
        case LV_KEY_ESC: if (!dial) back_cb(NULL); break;
    }
}

void sdr_ui_init(lv_obj_t *screen) {
    parent = screen;
    panel = dial = NULL;
    if (timer) lv_timer_del(timer);
    timer = NULL;
    lv_obj_t *l = button(parent, BOARD_DISP_W - 112, BOARD_DISP_H - BUTTONS_H - 66, 104, "RX / SDR", list_cb, 0);
    shortcut = lv_obj_get_parent(l);
    update_shortcut();
    if (sdr_selected()) show_dial();
}
