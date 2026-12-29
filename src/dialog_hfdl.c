/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Offline HF data link. The dialog owns the decoder and consumes its JSON
 * on the LVGL thread. Only receiver audio crosses from the DSP thread. */
#include "dialog_hfdl.h"
#include "app_frame.h"
#include "audio.h"
#include "buttons.h"
#include "cfg/cfg_api.h"
#include "dialog_flights.h"
#include "digi_textlog.h"
#include "dsp.h"
#include "events.h"
#include "hfdl.h"
#include "hfdl_decoder.h"
#include "keyboard.h"
#include "live_map.h"
#include "map_geo.h"
#include "msg_box.h"
#include "qth/qth.h"
#include "radio.h"
#include "screen_main.h"
#include "station.h"
#include "styles.h"
#include "units.h"
#include "voice.h"
#include "voice_focus.h"

#include <stdio.h>
#include <string.h>

#ifndef DUMPHFDL
#define DUMPHFDL "/usr/bin/dumphfdl"
#endif
_Static_assert(AUDIO_CAPTURE_RATE / AUDIO_DECIM == HFDL_RATE, "check dumphfdl input rate");

enum view {
    STATIONS,
    LOG,
    SPLIT,
    FULL,
    WORLD
};
static enum view   view;
static app_frame_t frame;
static lv_obj_t   *table, *plot, *history, *legend, *world_btn, *world;
static lv_timer_t *timer;
static int         sel, rows;
static int         active   = -1;
static const int   ranges[] = {500, 1000, 2500, 5000, 10000, 20020};
static unsigned    range_i  = 4;
static double      lat, lon;
static hfdl_data_t data;
static const char *error;
static dialog_t    dialog;

static void show(enum view v);
static void tune(void);
static void step(int32_t dir);

static void stop(void) {
    if (active < 0)
        return;
    hfdl_stop();
    radio_set_rx_dsp_off(false);
    active = -1;
}

static void stations_cb(button_data_t *b) {
    show(STATIONS);
}
static void log_cb(button_data_t *b) {
    show(LOG);
}
static void map_cb(button_data_t *b) {
    show(view == SPLIT ? FULL : view == FULL ? WORLD : SPLIT);
}
static void range_cb(button_data_t *b) {
    range_i = (range_i + 1) % (sizeof(ranges) / sizeof(*ranges));
    show(view == FULL ? FULL : SPLIT);
}

static void tune_cb(button_data_t *b) {
    if (active >= 0 && (view != STATIONS || active == sel)) {
        stop();
        show(STATIONS);
    } else {
        tune();
    }
}

static const char *tune_label(void) {
    return active >= 0 && (view != STATIONS || active == sel) ? "Stop" : "Tune\n+ decode";
}

static const char *map_label(void) {
    return view == SPLIT ? "Full radar" : view == FULL ? "World map" : "Split radar";
}

static button_data_t  stations_btn = {.type = BTN_TEXT, .label = "Stations", .press = stations_cb};
static button_data_t  tune_btn     = {.type = BTN_TEXT_FN, .label_fn = tune_label, .press = tune_cb};
static button_data_t  log_btn      = {.type = BTN_TEXT, .label = "ACARS\nlog", .press = log_cb};
static button_data_t  map_btn      = {.type = BTN_TEXT_FN, .label_fn = map_label, .press = map_cb};
static button_data_t  range_btn    = {.type = BTN_TEXT, .label = "Range", .press = range_cb};
static buttons_page_t page         = {
    {&stations_btn, &tune_btn, &log_btn, &map_btn, &range_btn}
};

static void draw_world(void) {
    live_map_pt_t points[HFDL_TRACKS];
    for (int i = 0; i < data.count; i++) {
        const hfdl_track_t *t = &data.tracks[i];
        points[i].lat         = t->lat;
        points[i].lon         = t->lon;
        points[i].kind        = LIVE_MAP_ACTIVE;
        snprintf(points[i].label, sizeof(points[i].label), "%s", t->name);
    }
    live_map_draw(points, data.count, 0, 0, 0, NULL, NULL);
}

static void status(void) {
    hfdl_channel_t ch = hfdl_channel(active >= 0 ? active : sel);
    if (active >= 0)
        lv_label_set_text_fmt(frame.head_left, "HFDL   %d kHz USB   GS %02d", ch.hz / 1000, ch.station->id);
    else
        lv_label_set_text(frame.head_left, "HFDL   Stopped");
    lv_label_set_text_fmt(frame.head_right, "%u frames   %u ACARS", data.frames, data.messages);
    if (view == WORLD) {
        lv_label_set_text_fmt(frame.status, "World map   %d aircraft in last 30 min", data.count);
        draw_world();
    } else if (view == SPLIT || view == FULL) {
        const char *source;
        if (!station_position(&lat, &lon, &source)) {
            lat    = ch.station->lat;
            lon    = ch.station->lon;
            source = ch.station->name;
        }
        char range[24];
        units_dist_fmt(range, sizeof(range), ranges[range_i], 0, units_us(false));
        lv_label_set_text_fmt(frame.status, "%s   %s   %d aircraft in last 30 min", source, range, data.count);
        if (view == FULL) {
            lv_label_set_text_fmt(legend, "HFDL   %s\n%s\n%d aircraft\n\nTurn for range\nTap to return", range, source,
                                  data.count);
        }
        lv_obj_invalidate(plot);
    } else if (view == STATIONS && error) {
        lv_label_set_text(frame.status, error);
    } else if (view == LOG) {
        lv_label_set_text(frame.status, "ACARS   Newest first   Turn the small knob to scroll");
    } else {
        lv_label_set_text(frame.status, "Tap a frequency or press the small knob to tune and decode");
    }
}

static bool next_point(void *arg, flight_point_t *pt) {
    int *i = arg;
    if (*i >= data.count)
        return false;
    hfdl_track_t *t = &data.tracks[(*i)++];
    pt->distance    = qth_pos_dist(lat, lon, t->lat, t->lon);
    pt->bearing     = map_geo_bearing(lat, lon, t->lat, t->lon);
    pt->label       = t->name;
    return true;
}

static void draw_map(lv_event_t *e) {
    int i = 0;
    flights_plot_draw(e, ranges[range_i], units_us(false), next_point, &i);
}

static void show_log(void) {
    unsigned n = LV_MIN(data.messages, HFDL_HISTORY);
    lv_table_set_row_cnt(history, n ? n : 1);
    if (!n)
        lv_table_set_cell_value(history, 0, 0, "No ACARS messages yet");
    for (unsigned i = 0; i < n; i++)
        lv_table_set_cell_value(history, i, 0, data.log[(data.messages - 1 - i) % HFDL_HISTORY]);
}

static void visible(lv_obj_t *o, bool on) {
    if (on)
        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void show(enum view v) {
    if (v == WORLD && !world) {
        world = live_map_create(dialog.obj, APP_FRAME_W, APP_FRAME_BODY_H);
        if (!world) {
            msg_update_text_fmt("HFDL: not enough memory for world map");
            v = SPLIT;
        } else {
            lv_obj_set_pos(world, APP_FRAME_X, APP_FRAME_BODY_Y);
        }
    } else if (v != WORLD && world) {
        lv_obj_del(world);
        world = NULL;
    }
    if (view == FULL && v != FULL)
        lv_obj_set_parent(plot, dialog.obj);
    view = v;
    visible(table, v == STATIONS);
    visible(history, v == LOG || v == SPLIT);
    visible(plot, v == SPLIT || v == FULL);
    visible(legend, v == FULL);
    visible(world_btn, v == FULL);
    int offset = v == SPLIT ? APP_FRAME_BODY_H + 6 : 0;
    if (v == SPLIT || v == LOG) {
        lv_obj_set_x(history, APP_FRAME_X + offset);
        lv_obj_set_width(history, APP_FRAME_W - offset);
        lv_table_set_col_width(history, 0, APP_FRAME_W - offset - 4);
        show_log();
    }
    if (v == FULL) {
        lv_obj_set_parent(plot, lv_scr_act());
        lv_obj_set_pos(plot, 0, 0);
        lv_obj_set_size(plot, BOARD_DISP_W, BOARD_DISP_H);
    } else if (v == SPLIT) {
        app_frame_body(plot);
        lv_obj_set_width(plot, APP_FRAME_BODY_H);
    }
    buttons_refresh(&tune_btn);
    buttons_refresh(&map_btn);
    status();
}

static void tune(void) {
    hfdl_channel_t ch = hfdl_channel(sel);
    if (!ch.station)
        return;
    if (radio_get_state() != RADIO_RX) {
        msg_update_text_fmt("HFDL: not while transmitting");
        return;
    }
    stop();
    /* A band change loads its mode. Set USB after tuning, as HF Air Band does. */
    main_screen_set_freq(ch.hz);
    cparam_i_set(cfg_cur_mode, radio_mode_usb);
    error = NULL;
    if (cparam_i_get(cfg_fg_freq) != ch.hz || cparam_i_get(cfg_cur_mode) != radio_mode_usb) {
        error = "Could not tune to the selected frequency";
    } else if (!hfdl_start(DUMPHFDL, ch.hz)) {
        error = "Could not start dumphfdl";
    } else {
        radio_set_rx_dsp_off(true);
        active = sel;
    }
    show(error ? STATIONS : SPLIT);
}

static void audio_cb(unsigned n, float *samples) {
    if (radio_get_state() == RADIO_RX)
        hfdl_feed(samples, n);
}

static void decoded(const char *line) {
    int      hz     = hfdl_channel(active).hz;
    unsigned before = data.messages;
    hfdl_parse(&data, hz, line, time(NULL));
    if (data.messages == before)
        return;
    const char *msg = data.log[before % HFDL_HISTORY];
    digi_textlog_rx("HFDL", hz, DIGI_TEXTLOG_SIG_NONE, 0, msg);
    digi_textlog_rx("HFDL", hz, DIGI_TEXTLOG_SIG_NONE, 0, "\n");
}

static void tick(lv_timer_t *t) {
    unsigned before = data.messages;
    unsigned frames = data.frames;
    int      tracks = data.count;
    hfdl_expire(&data, time(NULL));
    if (active >= 0) {
        if (cparam_i_get(cfg_fg_freq) != hfdl_channel(active).hz || cparam_i_get(cfg_cur_mode) != radio_mode_usb) {
            stop();
            error = "Decoder stopped after a frequency or mode change";
        } else if (!hfdl_read(decoded)) {
            stop();
            error = "dumphfdl stopped";
        }
        if (active < 0)
            show(STATIONS);
    }
    if (before != data.messages && (view == SPLIT || view == LOG))
        show_log();
    /* A new frame can move an existing aircraft without adding an ACARS message. */
    if (view == WORLD && frames == data.frames && tracks == data.count)
        return;
    status();
}

static void step(int32_t dir) {
    if (view == FULL) {
        int n   = sizeof(ranges) / sizeof(*ranges);
        range_i = ((int)range_i + dir % n + n) % n;
        status();
    } else if (view == LOG || view == SPLIT) {
        lv_obj_scroll_by(history, 0, -dir * 30, LV_ANIM_OFF);
    } else if (view == STATIONS) {
        sel           = LV_CLAMP(0, sel + dir, rows - 1);
        lv_table_t *t = (lv_table_t *)table;
        int         y = t->row_h[sel] / 2 - lv_obj_get_content_height(table) / 2;
        for (int i = 0; i < sel; i++)
            y += t->row_h[i];
        lv_obj_scroll_to_y(table, LV_MAX(0, y), LV_ANIM_OFF);
        lv_obj_invalidate(table);
        buttons_refresh(&tune_btn);
        hfdl_channel_t ch = hfdl_channel(sel);
        char           text[100];
        snprintf(text, sizeof(text), "%s, %d kilohertz", ch.station->name, ch.hz / 1000);
        voice_say_clean(text, true);
    }
}

static void map_tap(lv_event_t *e) {
    show(view == FULL ? SPLIT : FULL);
}

static void world_tap(lv_event_t *e) {
    show(WORLD);
}

static void enter(void) {
    if (view == STATIONS)
        tune();
    else
        show(view == FULL || view == WORLD ? SPLIT : STATIONS);
}

static void key_cb(lv_event_t *e) {
    switch (*(uint32_t *)lv_event_get_param(e)) {
        case LV_KEY_ESC:
            if (view == FULL || view == WORLD)
                show(SPLIT);
            else
                dialog_destruct();
            break;
        case LV_KEY_UP:
        case LV_KEY_LEFT:
            step(-1);
            break;
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
            step(1);
            break;
        case LV_KEY_ENTER:
            enter();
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

static void click_cb(lv_event_t *e) {
    lv_indev_t *indev = lv_indev_get_act();
    if (indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_ENCODER) {
        enter();
    }
}

static void tap(lv_event_t *e) {
    uint16_t row, col;
    lv_table_get_selected_cell(table, &row, &col);
    if (row >= rows)
        return;
    sel = row;
    tune();
}

static void draw_row(lv_event_t *e) {
    lv_obj_draw_part_dsc_t *d = lv_event_get_draw_part_dsc(e);
    if (d->part != LV_PART_ITEMS)
        return;
    int row               = d->id / 2;
    d->rect_dsc->bg_opa   = LV_OPA_COVER;
    d->rect_dsc->bg_color = row == sel ? TC(sel_bg) : row == active ? TC(near_bg) : TC(panel);
    d->label_dsc->color   = row == sel ? TC(sel_text) : d->id % 2 ? TC(accent) : TC(text);
}

static lv_obj_t *make_table(void) {
    lv_obj_t *o = lv_table_create(dialog.obj);
    lv_obj_remove_style(o, NULL, LV_STATE_ANY | LV_PART_MAIN);
    app_frame_body(o);
    lv_obj_set_style_bg_color(o, TC(panel), LV_PART_ITEMS);
    lv_obj_set_style_text_font(o, &sony_20, LV_PART_ITEMS);
    lv_obj_set_style_text_color(o, TC(text), LV_PART_ITEMS);
    lv_obj_set_style_pad_ver(o, 5, LV_PART_ITEMS);
    lv_obj_set_style_pad_hor(o, 10, LV_PART_ITEMS);
    lv_obj_set_style_border_width(o, 0, LV_PART_ITEMS);
    return o;
}

static void construct_cb(lv_obj_t *parent) {
    dialog.obj = dialog_init(parent);
    plot       = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(plot);
    app_frame_body(plot);
    lv_obj_clear_flag(plot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(plot, draw_map, LV_EVENT_DRAW_MAIN_END, NULL);
    lv_obj_add_event_cb(plot, map_tap, LV_EVENT_CLICKED, NULL);
    legend = lv_label_create(plot);
    lv_obj_set_pos(legend, 12, 12);
    lv_obj_set_width(legend, 180);
    lv_obj_set_style_text_font(legend, &sony_18, 0);
    lv_obj_set_style_text_color(legend, TC(text), 0);
    /* Full radar covers the soft keys. Keep the next view reachable by touch. */
    world_btn = lv_label_create(plot);
    lv_label_set_text(world_btn, "World map");
    lv_obj_set_style_text_font(world_btn, &sony_20, 0);
    lv_obj_set_style_text_color(world_btn, TC(sel_text), 0);
    lv_obj_set_style_bg_color(world_btn, TC(sel_bg), 0);
    lv_obj_set_style_bg_opa(world_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(world_btn, 12, 0);
    lv_obj_align(world_btn, LV_ALIGN_TOP_RIGHT, -12, 12);
    lv_obj_add_flag(world_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(world_btn, world_tap, LV_EVENT_CLICKED, NULL);
    app_frame_create(&frame, dialog.obj);
    history = make_table();
    lv_table_set_col_cnt(history, 1);
    table = make_table();
    lv_table_set_col_cnt(table, 2);
    lv_table_set_col_width(table, 0, APP_FRAME_W - 180);
    lv_table_set_col_width(table, 1, 176);
    rows = 0;
    while (hfdl_channel(rows).station)
        rows++;
    lv_table_set_row_cnt(table, rows);
    for (int i = 0; i < rows; i++) {
        hfdl_channel_t ch = hfdl_channel(i);
        lv_table_set_cell_value_fmt(table, i, 0, "GS %02d   %s", ch.station->id, ch.station->name);
        lv_table_set_cell_value_fmt(table, i, 1, "%d kHz", ch.hz / 1000);
    }
    lv_obj_add_event_cb(table, draw_row, LV_EVENT_DRAW_PART_BEGIN, NULL);
    lv_obj_add_event_cb(table, tap, LV_EVENT_CLICKED, NULL);
    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_obj_add_event_cb(dialog.obj, key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(dialog.obj, click_cb, LV_EVENT_CLICKED, NULL);
    voice_focus_quiet(dialog.obj);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);
    error = NULL;
    hfdl_expire(&data, time(NULL));
    show(STATIONS);
    lv_obj_update_layout(table);
    step(0);
    timer = lv_timer_create(tick, 500, NULL);
}

static void destruct_cb(void) {
    lv_timer_del(timer);
    if (view == FULL)
        lv_obj_del(plot); /* parented to the screen */
    world = NULL; /* deleted with the dialog */
    view = STATIONS;
    stop();
    digi_textlog_end();
    lv_group_remove_obj(dialog.obj);
}

static dialog_t dialog = {
    .construct_cb  = construct_cb,
    .destruct_cb   = destruct_cb,
    .btn_page      = &page,
    .audio_cb      = audio_cb,
    .rotary_cb     = step,
    .restore_radio = true,
};
dialog_t *dialog_hfdl = &dialog;
