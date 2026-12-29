// SPDX-License-Identifier: LGPL-2.1-or-later
//
// Xiegu X6100 LVGL GUI - the CHANNELS window (dialog_channels.h).
//
// A one-column table, one row per channel: the MFK moves the cursor, a press tunes the
// channel and closes the window. Each cell holds a blank and the row is painted at the end
// of its draw (name on the left, frequency and mode on the right), so the cursor and the
// scrolling stay LVGL's own. Keys: Close, Add, Delete, Edit (name) and Drag: while
// dragging the MFK carries the channel up and down the list, Drop writes the new order.
// A channel may name an app (#346: RTTY, WEFAX, NAVTEX, SSTV; Edit held goes through them),
// shown after its name: the press opens that app and then tunes (channel_recall.h). The hand
// mic's UP/DOWN only tune.
//
// Copyright (c) 2026 Giovanni Ricciardi IU1WXY, own code of the IU1WXY firmware

#include "dialog_channels.h"     /* dialog_channels */

#include <stdlib.h>
#include <stdio.h>       /* snprintf */
#include <string.h>      /* strcmp, strlen */

#include "channels.h"            /* the list and its file */
#include "channel_recall.h"      /* what a recall does, in which order */
#include "keyboard.h"            /* keyboard_group */
#include "textarea_window.h"     /* the name editor */
#include "cfg/cfg_api.h"         /* the current frequency */
#include "styles.h"              /* fonts */
#include "radio_types.h"
#include "theme.h"
#include "msg_box.h"
#include "screen_main.h"         /* the locks */
#include "voice.h"
#include "voice_focus.h"

static void window_open_cb(lv_obj_t *parent);
static void window_close_cb(void);
static void key_close_cb(button_data_t *data);
static void key_lists_cb(button_data_t *data);
static void key_back_cb(button_data_t *data);
static void key_page_cb(button_data_t *data);
static void key_add_cb(button_data_t *data);
static void key_delete_cb(button_data_t *data);
static void key_edit_cb(button_data_t *data);
static void key_app_cb(button_data_t *data);
static void key_drag_cb(button_data_t *data);
static void key_drop_cb(button_data_t *data);

static button_data_t btn_close  = { .type = BTN_TEXT, .label = "Close\nhold: Lists", .press = key_close_cb,
                                    .hold = key_lists_cb };
static button_data_t btn_add    = { .type = BTN_TEXT, .label = "Add",    .press = key_add_cb };
static button_data_t btn_delete = { .type = BTN_TEXT, .label = "Delete", .press = key_delete_cb };
/* Edit: the name; held: the app the channel opens (#346) */
static button_data_t btn_edit   = { .type = BTN_TEXT, .label = "Edit\nhold: App", .press = key_edit_cb,
                                    .hold = key_app_cb };
static button_data_t btn_drag   = { .type = BTN_TEXT, .label = "Drag",   .press = key_drag_cb };
static button_data_t btn_drop   = { .type = BTN_TEXT, .label = "Drop",   .press = key_drop_cb };

static buttons_page_t keys_page = {
    .items = { &btn_close, &btn_add, &btn_delete, &btn_edit, &btn_drag }
};

static button_data_t btn_back = { .type = BTN_TEXT, .label = "Back", .press = key_back_cb };
static button_data_t btn_prev = { .type = BTN_TEXT, .label = "Prev page", .press = key_page_cb };
static button_data_t btn_next = { .type = BTN_TEXT, .label = "Next page", .press = key_page_cb };
static buttons_page_t lists_page = { .items = { &btn_back, &btn_prev, &btn_next } };

static dialog_t win = {
    .btn_page       = &keys_page,
    .construct_cb   = window_open_cb,
    .destruct_cb    = window_close_cb,
};

dialog_t *dialog_channels = &win;   /* the hand mic V/M key opens it */

static lv_obj_t *table, *title;

/* The picker shares the table and MFK. Keep each page small even on cards with
 * more lists than LVGL can address or scroll in a single table. */
#define LISTS_PER_PAGE 100
static channel_list_info_t *choices;
static size_t choice_count, page_start;

static uint16_t row_count(void) {
    return choices ? LV_MIN(choice_count - page_start, LISTS_PER_PAGE) : channels_count();
}

static void show_title(void) {
    channel_list_info_t *lists;
    size_t n = channels_catalog(&lists);
    const char *name = "?";

    for (size_t i = 0; i < n; i++)
        if (!strcmp(lists[i].id, channels_active_id())) name = lists[i].name;
    lv_label_set_text_fmt(title, "CHANNELS   %s", name);
    free(lists);
}

/* Rows, -1 for none. recalled lives as long as the GUI (not saved): the window
   opens on it, the hand mic UP/DOWN step from it */
static int16_t recalled = -1;
static int16_t renaming = -1;       /* row whose name is in the keyboard window */
static int16_t renamed = -1;        /* row to put the cursor back on after a rename */
static int16_t dragging = -1;       /* row the dragged channel is on, -1 when not dragging */

/* Mode as shown in the list: "?" for one the file can't hold */
static const char *mode_label(radio_mode_t mode) {
    const char *name = channels_mode_name(mode);
    radio_mode_t back;

    return channels_mode_parse(name, &back) && back == mode ? name : "?";
}

static void fill_table(void) {
    uint16_t n = row_count();

    if (!table) return;
    if (choices) {
        for (uint16_t i = 0; i < n; i++) {
            const channel_list_info_t *item = &choices[page_start + i];
            lv_table_set_cell_value_fmt(table, i, 0, "%s%s", item->name,
                                        !strcmp(item->id, channels_active_id()) ? "  *" : "");
        }
        return;
    }
    /* One empty row when there are no channels: LVGL crashes on a table cut to zero rows */
    for (uint16_t i = 0; i < (n ? n : 1); i++) lv_table_set_cell_value(table, i, 0, " ");
    lv_table_set_row_cnt(table, n ? n : 1);
}

static void draw_row_cb(lv_event_t *e) {
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);

    if (choices || !dsc || dsc->part != LV_PART_ITEMS) return;

    lv_obj_t *obj = lv_event_get_target(e);
    uint16_t cols = lv_table_get_col_cnt(obj);

    if (!cols) return;

    const channel_t *c = channels_get(dsc->id / cols);

    if (!c) return;

    lv_draw_label_dsc_t text = *dsc->label_dsc;
    const lv_area_t *cell = dsc->draw_area;
    lv_area_t a = {
        .y1 = cell->y1 + lv_obj_get_style_pad_top(obj, LV_PART_ITEMS),
        .y2 = cell->y2 - lv_obj_get_style_pad_bottom(obj, LV_PART_ITEMS),
    };
    char mhz[24];

    text.opa = LV_OPA_COVER;

    a.x1 = cell->x1 + lv_obj_get_style_pad_left(obj, LV_PART_ITEMS);
    a.x2 = cell->x2 - 340;
    if (channels_app_known(c->app)) {
        /* The app the channel opens (#346), at the end of the name's column in the accent colour; the name keeps
         * what is left of it */
        lv_draw_label_dsc_t tag = text;
        lv_area_t           t   = a;

        t.x1 = a.x2 - lv_txt_get_width(c->app, strlen(c->app), tag.font, tag.letter_space, LV_TEXT_FLAG_NONE);
        tag.color = TC(accent);
        tag.align = LV_TEXT_ALIGN_RIGHT;
        lv_draw_label(dsc->draw_ctx, &tag, &t, c->app, NULL);
        a.x2 = t.x1 - 10;
    }
    text.align = LV_TEXT_ALIGN_LEFT;
    lv_draw_label(dsc->draw_ctx, &text, &a, c->name, NULL);

    snprintf(mhz, sizeof(mhz), "%u.%03u.%03u", c->freq / 1000000, c->freq / 1000 % 1000, c->freq % 1000);
    a.x1 = cell->x2 - 335;
    a.x2 = cell->x2 - 110;
    text.align = LV_TEXT_ALIGN_RIGHT;
    lv_draw_label(dsc->draw_ctx, &text, &a, mhz, NULL);

    a.x1 = cell->x2 - 105;
    a.x2 = cell->x2 - 12;
    lv_draw_label(dsc->draw_ctx, &text, &a, mode_label(c->mode), NULL);
}

/* Row under the cursor, -1 when there is none */
/* Spoken: "40 meters net, 7.150, L S B" */
static void row_said(lv_obj_t *t, uint16_t row, char *buf, size_t size) {
    if (choices) {
        snprintf(buf, size, "%s", row < row_count() ? choices[page_start + row].name : "");
        return;
    }
    const channel_t *c = channels_get(row);
    char             f[32], m[32];

    (void)t;
    if (!c) {
        snprintf(buf, size, "%s", channels_count() ? "" : "No channels. F2 adds the current frequency");
        return;
    }
    voice_freq_text(c->freq, f, sizeof(f));
    voice_mode_text(channels_mode_name(c->mode), m, sizeof(m));
    if (channels_app_known(c->app))
        snprintf(buf, size, "%s%s%s, %s, opens %s", c->name[0] ? c->name : "", c->name[0] ? ", " : "", f, m, c->app);
    else
        snprintf(buf, size, "%s%s%s, %s", c->name[0] ? c->name : "", c->name[0] ? ", " : "", f, m);
}

static int16_t cursor_row(void) {
    uint16_t row = LV_TABLE_CELL_NONE, col;

    if (!table) return -1;
    lv_table_get_selected_cell(table, &row, &col);
    return row < row_count() ? row : -1;
}

static void give_table_the_mfk(void) {
    lv_group_add_obj(keyboard_group, table);
    lv_group_focus_obj(table);
    lv_group_set_editing(keyboard_group, true);
}

static void moved_cb(lv_event_t *e);
static void pressed_cb(lv_event_t *e);

/* A new table each time: rows are never left empty after a delete. The cursor starts on row 0 */
static void make_table(void) {
    if (table != NULL) {
        lv_group_remove_obj(table);
        lv_obj_del(table);
    }
    table = lv_table_create(win.obj);
    lv_obj_set_style_border_width(table, 0, LV_PART_MAIN);
    lv_obj_set_size(table, 700, 270);
    lv_obj_align(table, LV_ALIGN_TOP_MID, 0, 50);
    lv_table_set_col_cnt(table, 1);
    lv_table_set_col_width(table, 0, 690);
    lv_obj_set_style_bg_color(table, TC(bg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(table, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_set_style_border_width(table, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(table, LV_OPA_TRANSP, LV_PART_ITEMS);
    lv_obj_set_style_text_color(table, TC(text), LV_PART_ITEMS);
    lv_obj_set_style_text_font(table, &sony_24, LV_PART_ITEMS);
    lv_obj_set_style_pad_top(table, 5, LV_PART_ITEMS);
    lv_obj_set_style_pad_bottom(table, 5, LV_PART_ITEMS);
    lv_obj_set_style_pad_left(table, 12, LV_PART_ITEMS);
    /* The cursor row: dimmed text, no highlight */
    lv_obj_set_style_text_color(table, TC(text_mute), LV_PART_ITEMS | LV_STATE_EDITED);
    lv_obj_set_style_bg_opa(table, LV_OPA_TRANSP, LV_PART_ITEMS | LV_STATE_EDITED);

    fill_table();
    lv_obj_add_event_cb(table, pressed_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(table, moved_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(table, draw_row_cb, LV_EVENT_DRAW_PART_END, NULL);
    voice_focus_set_row_cb(table, row_said);
    give_table_the_mfk();
}

/* Move the cursor to a row as the MFK would, optionally scrolling it to mid-list */
static void cursor_to(int16_t row, bool middle) {
    if (!table || row < 0 || row >= row_count()) return;

    for (int16_t i = 0; i < row; i++) lv_group_send_data(keyboard_group, LV_KEY_DOWN);
    lv_obj_update_layout(table);
    if (!middle) return;

    lv_coord_t h = lv_font_get_line_height(lv_obj_get_style_text_font(table, LV_PART_ITEMS))
        + lv_obj_get_style_pad_top(table, LV_PART_ITEMS) + lv_obj_get_style_pad_bottom(table, LV_PART_ITEMS);
    lv_coord_t y = row * h + h / 2 - lv_obj_get_content_height(table) / 2;

    lv_obj_scroll_to_y(table, y < 0 ? 0 : y, LV_ANIM_OFF);
}

/* The radio behind a recall (channel_recall.h). The app's opening closes this window, as any app's does */
static void recall_open_app(const char *app) {
    static const struct { const char *id; press_action_t action; } apps[] = {
        { "RTTY", ACTION_APP_RTTY }, { "WEFAX", ACTION_APP_WEFAX }, { "NAVTEX", ACTION_APP_NAVTEX },
        { "SSTV", ACTION_APP_SSTV },
    };

    for (size_t i = 0; i < sizeof(apps) / sizeof(apps[0]); i++)
        if (!strcmp(apps[i].id, app)) {
            main_screen_start_app(apps[i].action);
            return;
        }
}

/* A channel holds its carrier's frequency. With RTTY open on it and its dial on the mark (#495) the dial is the mark's:
 * the carrier's distance from it taken off, so that the radio is tuned where it is without that setting */
static radio_mode_t recall_to;     /* the channel's mode, which comes after its frequency */

static void recall_freq(uint32_t hz) { cparam_i_set(cfg_fg_freq, (int32_t)hz - cfg_carrier_offset_for(recall_to)); }
static void recall_mode(radio_mode_t mode) { cparam_i_set(cfg_cur_mode, mode); }
static void recall_agc(radio_agc_t agc) { cparam_i_set(cfg_cur_agc, agc); }
static void recall_pre(bool on) { cparam_i_set(cfg_cur_pre, on ? radio_pre_on : radio_pre_off); }
static void recall_att(bool on) { cparam_i_set(cfg_cur_att, on ? radio_att_on : radio_att_off); }

static const channel_recall_ops_t recall_ops = {
    .open_app = recall_open_app, .set_freq = recall_freq, .set_mode = recall_mode,
    .set_agc = recall_agc, .set_pre = recall_pre, .set_att = recall_att,
};

/* open_app: the window's press, which opens the channel's app first (#346); the hand mic's UP/DOWN only tune */
static bool tune(int16_t row, bool close, bool open_app) {
    const channel_t *c = row < 0 ? NULL : channels_get(row);

    if (!c) return false;

    /* An app holding the frequency or the mode (FT8, WSPR, SSTV on the air...): no recall, as the main knob does not
     * tune. The hand mic's UP/DOWN tuned past them, keyed too. The user's LOCK lets a recall through: it is there
     * against a knob turned by accident, and a recall is chosen (#111; up to v0.3.11 it said "dial locked"). The
     * lock stays on, so the knob still does not move the recalled frequency */
    const char *why = main_screen_freq_app_locked() ? "the app holds the frequency"
                      : main_screen_mode_locked()   ? "the app holds the mode"
                                                    : NULL;
    if (why) {
        msg_update_text_fmt("Channel not tuned: %s", why);
        return false;
    }

    channel_t ch = *c;      /* a copy: an app that opens may read the file again (WeFax lists the WEFAX channels) */

    bool locked = main_screen_freq_user_locked();
    recalled = row;
    recall_to = ch.mode;
    /* The app first, then the channel: an app opens where it was last used, and tuned first the radio ended there.
     * The app's own close brings the radio back to where it was before the recall, as for an app opened by hand */
    if (!channel_recall(&ch, open_app, &recall_ops) && close) dialog_destruct();
    /* Keep LOCK through a deliberate recall even onto another band or mode. */
    if (locked) main_screen_user_lock_freq(true);
    return true;        /* tuned */
}

static void set_f5(button_data_t *btn) {
    keys_page.items[4] = btn;
    buttons_load(4, btn);
}

static void show_choices(size_t at) {
    page_start = at / LISTS_PER_PAGE * LISTS_PER_PAGE;
    lv_label_set_text_fmt(title, "CHOOSE LIST   %u-%u / %u", (unsigned)page_start + 1,
                          (unsigned)page_start + row_count(), (unsigned)choice_count);
    make_table();
    cursor_to(at - page_start, true);
}

static void key_lists_cb(button_data_t *data) {
    if (dragging >= 0 || renaming >= 0 || choices) return;
    choice_count = channels_catalog(&choices);
    if (!choice_count) {
        msg_update_text_fmt("Cannot read channel lists");
        return;
    }
    size_t at = 0;
    for (size_t i = 0; i < choice_count; i++)
        if (!strcmp(choices[i].id, channels_active_id())) at = i;
    lists_page.items[1] = choice_count > LISTS_PER_PAGE ? &btn_prev : NULL;
    lists_page.items[2] = choice_count > LISTS_PER_PAGE ? &btn_next : NULL;
    buttons_load_page(&lists_page);
    show_choices(at);
}

static void key_page_cb(button_data_t *data) {
    if (data == &btn_next)
        show_choices(page_start + LISTS_PER_PAGE < choice_count ? page_start + LISTS_PER_PAGE : 0);
    else
        show_choices(page_start ? page_start - LISTS_PER_PAGE : choice_count - 1);
}

static void key_back_cb(button_data_t *data) {
    free(choices);
    choices = NULL;
    buttons_load_page(&keys_page);
    show_title();
    make_table();
    cursor_to(recalled, true);
}

static void pressed_cb(lv_event_t *e) {
    if (dragging >= 0) return;

    int16_t row = cursor_row();
    if (row < 0) return;
    if (!choices) {
        tune(row, true, true);
        return;
    }
    const channel_list_info_t *item = &choices[page_start + row];
    bool switching = strcmp(item->id, channels_active_id()) != 0;
    if (!channels_select(item->id)) {
        msg_update_text_fmt("Cannot select list %s", item->name);
        return;
    }
    if (switching) recalled = -1;
    voice_say_text_fmt("Channels, %s", item->name);
    /* Do not let this press carry through to the channel table. */
    lv_indev_t *indev = lv_indev_get_act();
    if (indev) lv_indev_wait_release(indev);
    key_back_cb(NULL);
}

/* While dragging, the channel follows the cursor; the order is saved on Drop */
static void moved_cb(lv_event_t *e) {
    int16_t to = dragging < 0 ? -1 : cursor_row();
    int16_t from = dragging;

    if (to < 0 || to == from || !channels_move(from, to)) return;

    if (recalled == from)
        recalled = to;
    else if (from < to && recalled > from && recalled <= to)
        recalled--;
    else if (from > to && recalled >= to && recalled < from)
        recalled++;
    dragging = to;
    fill_table();
}

static void key_close_cb(button_data_t *data) {
    dialog_destruct();      /* window_close_cb does the rest */
}

static void key_add_cb(button_data_t *data) {
    if (dragging >= 0 || !channels_add_current()) return;

    make_table();
    cursor_to(channels_count() - 1, false);
    lv_obj_scroll_to_y(table, LV_COORD_MAX, LV_ANIM_OFF);
}

static void key_delete_cb(button_data_t *data) {
    int16_t row = dragging >= 0 ? -1 : cursor_row();

    if (row < 0 || !channels_delete(row)) return;

    if (recalled == row)
        recalled = -1;
    else if (recalled > row)
        recalled--;

    make_table();

    int16_t n = channels_count();
    int16_t next = row > 0 ? row - 1 : 0;

    if (n > 0) cursor_to(next < n ? next : n - 1, true);
}

static void rename_done(void *arg) {
    int16_t row = renamed;

    renamed = -1;
    if (!win.run || !win.obj) return;
    make_table();
    cursor_to(row, true);
}

static bool rename_ok_cb(void) {
    if (renaming < 0 || renaming >= channels_count()) {
        renaming = -1;
        give_table_the_mfk();
        return true;    /* nothing to rename: the keyboard closes */
    }
    if (!channels_set_name(renaming, textarea_window_get())) return false;

    /* The table is rebuilt once the keyboard window is done with its own OK */
    renamed = renaming;
    renaming = -1;
    lv_async_call(rename_done, NULL);
    return true;        /* the keyboard closes */
}

static bool rename_cancel_cb(void) {
    renaming = -1;
    give_table_the_mfk();
    return true;        /* closes, the name as it was */
}

static void key_edit_cb(button_data_t *data) {
    int16_t row = dragging >= 0 ? -1 : cursor_row();

    if (row < 0) return;

    renaming = row;
    lv_group_remove_obj(table);
    textarea_window_open(rename_ok_cb, rename_cancel_cb);
    lv_textarea_set_max_length(textarea_window_text(), CHANNEL_NAME_MAX - 1);
    lv_textarea_set_placeholder_text(textarea_window_text(), "Channel name");
    textarea_window_set(channels_get(row)->name);
}

/* Edit held (#346): the app the channel opens, the next of none, RTTY, WEFAX, NAVTEX and SSTV; saved at once */
static void key_app_cb(button_data_t *data) {
    int16_t          row = dragging >= 0 ? -1 : cursor_row();
    const channel_t *c   = row < 0 ? NULL : channels_get(row);

    if (!c) return;

    const char *app = channels_app_next(c->app);

    if (!channels_set_app(row, app)) {
        msg_update_text_fmt("Channel not saved");
        return;
    }
    lv_obj_invalidate(table);
    if (app[0]) {
        msg_update_text_fmt("Channel opens %s", app);
        voice_say_text_fmt("Opens %s", app);
    } else {
        msg_update_text_fmt("Channel opens no app");
        voice_say_text_fmt("Opens no app");
    }
}

static void key_drag_cb(button_data_t *data) {
    int16_t row = cursor_row();

    if (row < 0) return;
    dragging = row;
    set_f5(&btn_drop);
    {
        const channel_t *c = channels_get(row);

        voice_say_text_fmt("Moving %s. Turn the small knob to move it, F5 to drop it there",
                           c && c->name[0] ? c->name : "the channel");
    }
}

static void key_drop_cb(button_data_t *data) {
    if (dragging < 0) return;

    /* A failed write: go back to what the file holds */
    bool saved = channels_save();

    if (!saved) channels_load();
    {
        int16_t row = cursor_row();

        if (saved)
            voice_say_text_fmt("Dropped at %d of %d, saved", row + 1, (int)channels_count());
        else
            voice_say_text_fmt("Not saved: the order is as before");
    }
    dragging = -1;
    set_f5(&btn_drag);
    if (!saved) make_table();
}

static void window_open_cb(lv_obj_t *parent) {
    if (!channels_load()) msg_update_text_fmt("Cannot read active channel list");
    dragging = -1;
    keys_page.items[4] = &btn_drag;

    /* Same size and frame as the WEFAX big view; dialog_init's own background is turned
       off or its outline would show under the frame */
    win.obj = dialog_init(parent);
    lv_obj_set_size(win.obj, TEXT_PANEL_W, 350);
    lv_obj_center(win.obj);
    lv_obj_set_style_bg_img_src(win.obj, NULL, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(win.obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(win.obj, 0, LV_PART_MAIN);

    lv_obj_t *frame = lv_obj_create(win.obj);

    lv_obj_remove_style_all(frame);
    lv_obj_set_size(frame, TEXT_PANEL_W, 350);
    lv_obj_center(frame);
    lv_obj_set_style_bg_color(frame, TC(frame), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(frame, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(frame, TC(dialog_border), LV_PART_MAIN);
    lv_obj_set_style_border_opa(frame, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(frame, 8, LV_PART_MAIN);
    lv_obj_clear_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(frame, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_move_background(frame);

    title = lv_label_create(win.obj);
    lv_obj_set_style_text_font(title, &sony_22, 0);
    show_title();
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    make_table();

    cursor_to(recalled, true);
}

static void window_close_cb(void) {
    free(choices);
    choices = NULL;
    title = table = NULL;
    renaming = -1;
    dragging = -1;
    keys_page.items[4] = &btn_drag;
}

void dialog_channels_poll(void) {
    if (!win.run) channels_reload_if_changed();
}

const char *dialog_channels_last_recalled_name(void) {    /* see dialog_channels.h */
    return recalled < 0 ? "" : channels_display_name(recalled);
}

bool dialog_channels_recall_relative(int8_t step) {
    /* Read the file every time: the hand mic UP/DOWN keys work before the window was ever
       opened and see edits made by hand */
    if (dragging >= 0 || renaming >= 0) return false;
    int16_t row = channels_relative(recalled, step);
    if (row < 0 || !tune(row, false, false)) return false;

    /* The window is open: rebuild it with the cursor on the new channel */
    if (win.run && win.obj && table && !choices) {
        make_table();
        cursor_to(recalled, true);
    }
    return true;
}
