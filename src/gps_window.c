/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - GPS / Clock screen, two views (F4OLI's redesign, 22/11/2026). Clock: the time, what keeps
 *  it, and the sources in their order (NTP, GPS, a time station, FT8; the clock chip only the start), by clock_sync.h's
 *  rule. Station: a time station heard, its minute on a dial with the next marker, the tone's level, the markers heard
 *  and whether they agree, the date and time WWV sends, the hour's marker minutes. View changes the view; Listen goes
 *  to Station.
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY, own code of the IU1WXY firmware
 */

#include "gps_window.h"

#include "gps.h"
#include "bt_dev.h"
#include "gui_styles.h"
#include "gui_events.h"
#include "radio.h"
#include "key_input.h"
#include "qth/qth.h"
#include "clock_sync.h"
#include "time_station.h"
#ifdef BOARD_X6200
#include "band_keep.h"
#include "cfg/scope_zoom.h"
#include "rds_clock.h"
#include "smeter.h"
#endif
#include "freq_list.h"
#include "msg_box.h"
#include "theme.h"
#include "cfg/cfg_api.h"
#include "ft8/time_sync.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define W           770
#define LADDER_X    396
#define LADDER_W    368
#define SRC_N       4
#define HIST_X      216
#define HIST_W      552
#define DIAL_R      90
#define SEGS        30

#define FT8_WORD_AGE_S  600     /* FT8's word older than this is none */
#define STEP_LONG_S     60.0    /* a step this long is told as the date and time set, not in seconds */

static lv_obj_t   *win;
static lv_obj_t   *view_clock, *view_station;
static bool        station_view;
static lv_timer_t *status_timer;
static int         station = 1;     /* RWM 9996: Moscow, heard all over Europe */
static bool        listening;
static bool        tuned;           /* the radio given back on close */
static unsigned    result_seen;

/* Clock view */
static lv_obj_t *l_time, *l_date, *keep_box, *l_keep_name, *l_keep_detail, *l_gps, *l_ft8;
static lv_obj_t *src_box[SRC_N], *src_name[SRC_N], *src_detail[SRC_N], *src_tag[SRC_N];

/* Station view */
static lv_obj_t *l_st_name, *l_st_freq, *chip, *l_chip, *l_holder, *dial, *l_next, *tone_bar, *l_tone, *sched;
static lv_obj_t *l_hist_hint, *l_code;
static lv_obj_t *hist_box[TIME_STATION_HIST], *hist_t[TIME_STATION_HIST], *hist_off[TIME_STATION_HIST],
    *hist_db[TIME_STATION_HIST], *hist_ok[TIME_STATION_HIST];
static float     tone_db;

#ifdef BOARD_X6200
/* The tuned broadcast station is an extra choice while its base can supply RDS.
 * Keep the HF index separate so FM never indexes the HF station table. */
static bool         fm_available, fm_selected;
static int32_t      fm_freq;
static uint32_t     fm_polled;
static rds_report_t fm_report;
static rds_clock_t  fm_clock;
static char         fm_name[32];
static bool         fm_zoom_changed;
static lv_obj_t    *hf_panel, *fm_panel, *l_fm_name, *l_fm_data, *l_fm_time, *l_fm_hint;

#define FM_FIRST_HZ 88000000
#define FM_STEP_HZ  100000
#define FM_CHANNELS ((108000000 - FM_FIRST_HZ) / FM_STEP_HZ)

static struct {
    enum { FM_IDLE, FM_MEASURE, FM_CHECK } phase;
    float       db[FM_CHANNELS];
    int         channel;
    uint32_t    since, seq;
    const char *failure;
} search;

static void fm_search_cb(lv_event_t *e);
static void listen_stop(void);
#endif

static lv_obj_t *l_quality, *source_dd, *speed_dd, *peer_dd, *channel_dd, *l_port;
static char peers[BT_DEV_MAX + 1][18];   /* first option disconnects */
static char usb_detail[64];

static void open_cb(lv_obj_t *parent);
static void close_cb(void);
static void window_key_cb(lv_event_t *e);

static const char *view_label(void);
static const char *station_label(void);
static const char *listen_label(void);
static const char *auto_sync_label(void);
static void view_cb(button_data_t *btn);
static void station_cb(button_data_t *btn);
static void listen_cb(button_data_t *btn);
static void ft8_set_cb(button_data_t *btn);
static void auto_sync_cb(button_data_t *btn);

static button_data_t btn_view     = {.type = BTN_TEXT_FN, .label_fn = view_label, .press = view_cb};
static button_data_t btn_station  = {.type = BTN_TEXT_FN, .label_fn = station_label, .press = station_cb};
static button_data_t btn_listen   = {.type = BTN_TEXT_FN, .label_fn = listen_label, .press = listen_cb};
static button_data_t btn_ft8_set  = {.type = BTN_TEXT, .label = "Set from\nFT8", .press = ft8_set_cb};
static button_data_t btn_ft8_auto = {.type = BTN_TEXT_FN, .label_fn = auto_sync_label, .press = auto_sync_cb};

static buttons_page_t page = {{&btn_view, &btn_station, &btn_listen, &btn_ft8_set, &btn_ft8_auto}};

static dialog_t dialog = {
    .construct_cb = open_cb, .destruct_cb = close_cb, .key_cb = window_key_cb, .btn_page = &page
};

dialog_t *dialog_gps = &dialog;

/* ---- small parts ---- */

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_color_t col, lv_coord_t x, lv_coord_t y) {
    lv_obj_t *l = lv_label_create(parent);

    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, col, 0);
    lv_obj_set_pos(l, x, y);
    lv_label_set_text(l, "");
    return l;
}

static lv_obj_t *box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, lv_color_t bg) {
    lv_obj_t *b = lv_obj_create(parent);

    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_bg_color(b, bg, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, 6, 0);
    lv_obj_set_style_border_color(b, TC(ok), 0);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return b;
}

/* A source's box green and framed when it keeps the clock */
static void lit(lv_obj_t *b, bool on) {
    lv_obj_set_style_bg_color(b, on ? lv_color_mix(TC(ok), TC(row), 60) : TC(row), 0);
    lv_obj_set_style_border_width(b, on ? 2 : 0, 0);
}

/* "3 min ago" */
static void ago(char *buf, size_t size, time_t when) {
    long s = (long)(time(NULL) - when);

    if (s < 90)
        snprintf(buf, size, "%ld s ago", s < 0 ? 0 : s);
    else if (s < 90 * 60)
        snprintf(buf, size, "%ld min ago", s / 60);
    else
        snprintf(buf, size, "%ld h ago", s / 3600);
}

static void hhmm(char *buf, size_t size, time_t t) {
    struct tm tm;

    gmtime_r(&t, &tm);
    snprintf(buf, size, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

/* "29/12/2026 09:31" */
static void date_hhmm(char *buf, size_t size, time_t t) {
    struct tm tm;

    gmtime_r(&t, &tm);
    strftime(buf, size, "%d/%m/%Y %H:%M", &tm);
}

/* GPS / Clock uses the same position as the locator. Only USB's SKY details
 * come separately, in the existing coalesced window events. */
static void report_cb(lv_event_t *e) {
#if HAVE_LIBGPS
    struct gps_data_t *g = lv_event_get_param(e);
    const char *fix = g->fix.mode == MODE_3D ? "3D" : g->fix.mode == MODE_2D ? "2D" : "no fix";
    char sats[24] = "", dop[24] = "";

    if (g->set & SATELLITE_SET)
        snprintf(sats, sizeof(sats), "  %d/%d sat", g->satellites_used, g->satellites_visible);
    if (isfinite(g->dop.hdop) && g->dop.hdop > 0)
        snprintf(dop, sizeof(dop), "  HDOP %.2f", g->dop.hdop);
    snprintf(usb_detail, sizeof(usb_detail), "%s%s%s", fix, sats, dop);
#else
    (void)e;
#endif
}

static void paired_list(lv_event_t *e);

static void show_receiver(gps_config_t config) {
    lv_dropdown_set_selected(source_dd, config.source - GPS_FIX_GPSD);
    lv_obj_add_flag(speed_dd, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(peer_dd, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(channel_dd, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(l_port, LV_OBJ_FLAG_HIDDEN);
    if (config.source == GPS_FIX_GPSD) {
        for (unsigned i = 0; i < sizeof(gps_baud_rates) / sizeof(gps_baud_rates[0]); i++) {
            if (gps_baud_rates[i] == config.baud) lv_dropdown_set_selected(speed_dd, i);
        }
        lv_obj_clear_flag(speed_dd, LV_OBJ_FLAG_HIDDEN);
    } else if (config.source == GPS_FIX_NETWORK) {
        lv_label_set_text_fmt(l_port, "TCP %d   -   Settings > General > NETWORK GPS", config.port);
        lv_obj_clear_flag(l_port, LV_OBJ_FLAG_HIDDEN);
    } else {
        bt_dev_refresh();
        paired_list(NULL);
        lv_dropdown_set_selected(channel_dd, config.channel - 1);
        lv_obj_clear_flag(peer_dd, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(channel_dd, LV_OBJ_FLAG_HIDDEN);
    }
}

/* Rebuild when opened, keeping the address behind each name stable until
 * the operator chooses. A rescan can change the order of the paired list. */
static void paired_list(lv_event_t *e) {
    (void)e;
    gps_config_t config = gps_config();
    char options[64 * (BT_DEV_MAX + 1)] = "Choose paired GPS";
    int count = 0, selected = 0;
    bt_dev_t dev;
    for (int i = 0; count < BT_DEV_MAX && bt_dev_get(i, &dev); i++) {
        if (!dev.paired)
            continue;
        strcpy(peers[++count], dev.addr);
        if (!strcmp(config.peer, dev.addr))
            selected = count;
        dev.name[strcspn(dev.name, "\r\n")] = 0;
        size_t n = strlen(options);
        snprintf(options + n, sizeof(options) - n, "\n%s  %s", dev.addr + 9, dev.name);
    }
    (lv_dropdown_set_options)(peer_dd, count ? options : "Pair in Settings > Bluetooth");
    lv_dropdown_set_selected(peer_dd, selected);
}

static void receiver_cb(lv_event_t *e) {
    lv_obj_t *dd = lv_event_get_target(e);
    int choice = lv_dropdown_get_selected(dd);
    gps_config_t config = gps_config();
    if (dd == source_dd)
        config.source = GPS_FIX_GPSD + choice;
    else if (dd == speed_dd)
        config.baud = gps_baud_rates[choice];
    else if (dd == peer_dd)
        strcpy(config.peer, peers[choice]);
    else
        config.channel = choice + 1;
    if (!gps_configure(config))
        msg_update_text_fmt("Could not select GPS");
    usb_detail[0] = 0;
    show_receiver(gps_config());
}

static lv_obj_t *receiver_list(lv_obj_t *v, int x, int w, const char *options) {
    lv_obj_t *dd = lv_dropdown_create(v);
    dialog_item(&dialog, dd);
    lv_obj_set_style_bg_color(dd, TC(row), 0);
    lv_obj_set_style_bg_opa(dd, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(dd, &sony_20, 0);
    lv_obj_set_style_pad_ver(dd, 7, 0);
    lv_obj_set_pos(dd, x, 248);
    lv_obj_set_size(dd, w, 40);
    styles_dropdown_list(lv_dropdown_get_list(dd));
    lv_obj_set_style_text_font(lv_dropdown_get_list(dd), &sony_22, 0);
    lv_dropdown_set_options(dd, options);
    lv_obj_add_event_cb(dd, receiver_cb, LV_EVENT_VALUE_CHANGED, NULL);
    return dd;
}

static void build_receiver(lv_obj_t *v) {
    char options[512] = "Baud: Auto";
    for (unsigned i = 1; i < sizeof(gps_baud_rates) / sizeof(gps_baud_rates[0]); i++) {
        size_t n = strlen(options);
        snprintf(options + n, sizeof(options) - n, "\n%d baud", gps_baud_rates[i]);
    }
    source_dd = receiver_list(v, 16, 185, "USB\nNetwork\nBluetooth");
    speed_dd = receiver_list(v, 215, 210, options);
    l_port = label(v, &sony_18, TC(text_mute), 220, 256);
    peer_dd = receiver_list(v, 215, 370, "");
    lv_obj_add_event_cb(peer_dd, paired_list, LV_EVENT_READY, NULL);
    options[0] = 0;
    for (int i = 1; i <= 30; i++) {
        size_t n = strlen(options);
        snprintf(options + n, sizeof(options) - n, "%sChannel %d", i == 1 ? "" : "\n", i);
    }
    channel_dd = receiver_list(v, 599, 165, options);
}

/* ---- the clock: who keeps it ---- */

enum { SRC_NTP, SRC_GPS, SRC_STATION, SRC_FT8, SRC_CHIP, SRC_HAND };

/* The first source in the order that keeps the clock or set it last (clock_sync.h's rule: NTP and the GPS keep it; a
 * time station's step holds FT8 off for an hour; Time Sync and the phone set it by hand) */
static int holder(void) {
    clock_by_t by, k = clock_sync_keeper(NULL);
    char       name[32];
    time_t     when;
    double     step;

    if (k == CLOCK_BY_NTP)
        return SRC_NTP;
    if (k == CLOCK_BY_GPS)
        return SRC_GPS;
    if (!clock_sync_last(&by, name, sizeof(name), &when, &step))
        return SRC_CHIP;
    if (by == CLOCK_BY_STATION)
        return SRC_STATION;
    return by == CLOCK_BY_FT8 ? SRC_FT8 : SRC_HAND;
}

/* FT8's word on the clock, given whenever FT8 or FT4 is open (Auto Sync on or off); false none recent */
static bool ft8_text(char *text, size_t size) {
    clock_ft8_word_t w;
    int              n;

    clock_sync_ft8_get(&w);
    if (!w.valid || time(NULL) - w.when > FT8_WORD_AGE_S) {
        clock_sync_ft8_rx_dt(&n);
        if (clock_sync_keeper(NULL) == CLOCK_BY_NTP)
            snprintf(text, size, "learning in FT8: %d min", n);
        else
            snprintf(text, size, "no measure: open FT8%s", n ? "" : " (not learned)");
        return false;
    }
    switch (w.rc) {
        case FTX_SYNC_ON_TIME:
            snprintf(text, size, "on time (%+.2f s), %d stations", -w.step, w.stations);
            break;
        case FTX_SYNC_STEP:
            snprintf(text, size, "%s %.2f s, %d stations", w.step < 0 ? "ahead" : "behind", fabsf(w.step), w.stations);
            break;
        case FTX_SYNC_TOO_FAR:
            snprintf(text, size, "%s %.1f s: too far, Time Sync in FT8", w.step < 0 ? "ahead" : "behind",
                     fabsf(w.step));
            break;
        case FTX_SYNC_SPREAD:
            snprintf(text, size, "the stations disagree (%d)", w.stations);
            break;
        default:
            snprintf(text, size, "listening: %d stations, %d slots", w.stations, w.slots);
            break;
    }
    return true;
}

static void clock_view_update(void) {
    time_t      now = time(NULL), when = 0;
    struct tm   utc;
    char        name[32], a[24], t[8], text[96];
    double      step = 0;
    int         age, err_ms, h = holder();
    clock_by_t  by, keeper = clock_sync_keeper(&err_ms);
    time_station_state_t st;
    static const char *wd[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

    gmtime_r(&now, &utc);
    lv_label_set_text_fmt(l_time, "%02d:%02d:%02d", utc.tm_hour, utc.tm_min, utc.tm_sec);
    lv_label_set_text_fmt(l_date, "UTC  -  %s %02d/%02d/%04d", wd[utc.tm_wday], utc.tm_mday, utc.tm_mon + 1,
                          utc.tm_year + 1900);

    gps_config_t config = gps_config();
    gps_reading_t reading;
    gps_source_t source = gps_reading(&reading, &age);
    bool fresh = source != GPS_FIX_NONE && age < GPS_FRESH_S;
    bool gps_fix = fresh && source != GPS_FIX_NETWORK;
    bool last    = clock_sync_last(&by, name, sizeof(name), &when, &step);
    bool station = last && by == CLOCK_BY_STATION;
    bool ft8     = ft8_text(text, sizeof(text));

    time_station_get(&st);

    /* the box: who keeps it */
    switch (h) {
        case SRC_NTP:
            lv_label_set_text(l_keep_name, "NTP (WiFi)");
            if (err_ms)
                lv_label_set_text_fmt(l_keep_detail, "synchronised by ntpd (%d ms)", err_ms);
            else
                lv_label_set_text(l_keep_detail, "synchronised by ntpd");
            break;
        case SRC_GPS:
            lv_label_set_text(l_keep_name, "GPS");
            lv_label_set_text(l_keep_detail, "synchronised by ntpd");
            break;
        case SRC_STATION:
            hhmm(t, sizeof(t), when);
            lv_label_set_text(l_keep_name, name);
            if (fabs(step) < STEP_LONG_S)
                lv_label_set_text_fmt(l_keep_detail, "set %+.3f s at %s, FT8 only past %.1f s", step, t,
                                      CLOCK_SYNC_STATION_TRUST_S);
            else
                lv_label_set_text_fmt(l_keep_detail, "date and time set at %s, FT8 only past %.1f s", t,
                                      CLOCK_SYNC_STATION_TRUST_S);
            break;
        case SRC_FT8:
        case SRC_HAND:
            ago(a, sizeof(a), when);
            lv_label_set_text(l_keep_name, h == SRC_FT8 ? "FT8" : name);    /* "Time Sync", "phone" */
            lv_label_set_text_fmt(l_keep_detail, "set %+.2f s %s", step, a);
            break;
        default:
            lv_label_set_text(l_keep_name, "Clock chip");
            lv_label_set_text(l_keep_detail, "not set since the start");
            break;
    }
    lit(keep_box, h != SRC_CHIP);
    lv_obj_set_style_text_color(l_keep_name, h != SRC_CHIP ? TC(ok) : TC(warn), 0);

    if (fresh) {
        char grid[9];
        qth_pos_to_str(reading.lat, reading.lon, grid);
        lv_label_set_text_fmt(l_gps, "%s   %.5f  %.5f", grid, reading.lat, reading.lon);
    } else {
        lv_label_set_text(l_gps, config.source == GPS_FIX_BLUETOOTH && !config.peer[0] ?
                          "Choose a paired GPS below" : "Waiting for GPS position");
    }
    if (config.source == GPS_FIX_GPSD) {
        lv_label_set_text(l_quality, gps_status() == GPS_STATUS_WORKING ? usb_detail : "Waiting for gpsd");
    } else if (fresh) {
        static const char *quality[] = {"Fix", "GPS", "DGPS", "PPS", "RTK fixed", "RTK float"};
        char sats[24] = "", dop[24] = "";
        if (reading.used >= 0)
            snprintf(sats, sizeof(sats), "  %d sat", reading.used);
        if (reading.hdop > 0)
            snprintf(dop, sizeof(dop), "  HDOP %.2f", reading.hdop);
        lv_label_set_text_fmt(l_quality, "%s%s%s", quality[reading.quality], sats, dop);
    } else {
        lv_label_set_text(l_quality, "No fix");
    }
    lv_label_set_text_fmt(l_ft8, "FT8   %s", text);

    /* the sources in their order */
    lv_label_set_text(src_detail[SRC_NTP], keeper == CLOCK_BY_NTP ? "synchronised" : "no WiFi, or not synchronised");
    if (keeper == CLOCK_BY_GPS && !gps_fix)
        lv_label_set_text(src_detail[SRC_GPS], "Selected by ntpd");
    else
        lv_label_set_text(src_detail[SRC_GPS], config.source == GPS_FIX_NETWORK ? "Network position only" :
                          !gps_fix ? "No current fix" : source == GPS_FIX_BLUETOOTH ? "Bluetooth fix" : "USB fix");
#ifdef BOARD_X6200
    if (search.phase) {
        lv_label_set_text_fmt(src_detail[SRC_STATION], "Searching FM %.1f MHz", fm_freq / 1e6);
    } else if (search.failure) {
        lv_label_set_text(src_detail[SRC_STATION], search.failure);
    } else
#endif
    if (station) {
        hhmm(t, sizeof(t), when);
        if (fabs(step) < STEP_LONG_S)
            lv_label_set_text_fmt(src_detail[SRC_STATION], "%s: %+.3f s at %s", name, step, t);
        else
            lv_label_set_text_fmt(src_detail[SRC_STATION], "%s: date and time at %s", name, t);
#ifdef BOARD_X6200
    } else if (fm_selected && listening) {
        lv_label_set_text_fmt(src_detail[SRC_STATION], "%s: listening", fm_name);
#endif
    } else if (st.on) {
        lv_label_set_text_fmt(src_detail[SRC_STATION], "%s: %s", time_stations[st.station].name,
                              h < SRC_STATION ? "learning the delay" : "listening");
    } else {
        lv_label_set_text(src_detail[SRC_STATION], "not heard since the start");
    }
    lv_label_set_text_fmt(src_detail[SRC_FT8], "%s%s", text, h < SRC_FT8 && ft8 ? ": left alone" : "");

    for (int i = 0; i < SRC_N; i++) {
        bool        on = i == h;
        const char *tag;

        lit(src_box[i], on);
        if (on)
            tag = "KEEPS IT";
        else if ((i == SRC_GPS && !gps_fix) || (i == SRC_NTP && keeper != CLOCK_BY_NTP))
            tag = "-";      /* absent */
        else if (i == SRC_FT8 && !param_i_get(cfg_ft8_auto_sync))
            tag = "off";
        else if (i > h || (i == SRC_FT8 && !clock_sync_allowed(CLOCK_BY_FT8, 0, NULL)))
            tag = "waits";  /* one above keeps the clock, or a time station set it: it measures, steps a drift */
        else
            tag = "ready";  /* nothing above keeps it (the clock chip, set by hand): it may set it */
        lv_label_set_text(src_tag[i], tag);
        lv_obj_set_style_text_color(src_tag[i], on ? TC(ok) : TC(text_mute), 0);
        lv_obj_set_style_text_color(src_name[i], on || i > h || (i == SRC_GPS && gps_fix) ? TC(text) : TC(text_mute),
                                    0);
    }
}

/* ---- the station: a result sets the clock, or teaches the delay ---- */

/* The time by WWV's code as its last minute ends */
static const char *code_now(const time_station_state_t *st) {
    static char now[24];

    date_hhmm(now, sizeof(now), st->code_utc + 60);
    return now;
}

static void station_result(const time_station_state_t *st) {
    const char *name   = time_stations[st->station].name;
    float       delay  = clock_sync_station_delay(NULL);
    clock_by_t  keeper = clock_sync_keeper(NULL);
    double      step;

    time_station_delay(delay);      /* each marker's offset as it is measured */
    switch (clock_sync_station(st, &result_seen, delay, keeper, &step)) {
        case CLOCK_STATION_KEPT:
            if (fabs(st->raw) < 1.0) {
                clock_sync_station_delay_learn((float)-st->raw);
                msg_update_text_fmt("%s keeps the clock\nThe marker's delay learned: %.3f s",
                                    clock_sync_by_name(keeper), -st->raw);
            } else if (fabs(step) < STEP_LONG_S) {
                msg_update_text_fmt("%s keeps the clock\nBy %s it is %+.1f s off", clock_sync_by_name(keeper), name,
                                    -step);
            } else {
                msg_update_text_fmt("%s keeps the clock\n%s: %s", clock_sync_by_name(keeper), name, code_now(st));
            }
            break;
        case CLOCK_STATION_RIGHT:
            msg_update_text_fmt("Clock right by %s\n%+.3f s", name, -step);
            break;
        case CLOCK_STATION_STEP:
            if (!clock_sync_step(step, CLOCK_BY_STATION, name))
                break;
            if (fabs(step) < STEP_LONG_S)
                msg_update_text_fmt("Clock moved %+.3f s\nby %s", step, name);
            else
                msg_update_text_fmt("Clock set by %s\n%s UTC", name, code_now(st));
            break;
        default:
            break;
    }
}

/* What WWV's time code says, beside the markers; the other stations send none */
static void code_text(const time_station_state_t *st) {
    char utc[24];

    if (!time_stations[station].code_hz) {
        lv_label_set_text(l_code, "");
    } else if (!st->on) {
        lv_label_set_text(l_code, "Its time code gives the date and time");
    } else if (!st->code_read) {
        lv_label_set_text(l_code, st->code_missed ? "Time code: not read yet" : "Time code: listening");
    } else {
        date_hhmm(utc, sizeof(utc), st->code_utc);
        if (st->code_agree)
            lv_label_set_text_fmt(l_code, "Time code: %s, agrees", utc);
        else
            lv_label_set_text_fmt(l_code, "Time code: %s, one more to agree", utc);
    }
}

/* The minute on a dial: the marker at :00 (orange), the second hand */
static void dial_draw_cb(lv_event_t *e) {
    lv_draw_ctx_t     *ctx = lv_event_get_draw_ctx(e);
    lv_area_t          a;
    lv_draw_line_dsc_t ln;
    lv_draw_arc_dsc_t  arc;
    struct timespec    now;

    lv_obj_get_coords(dial, &a);

    lv_point_t c = {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};

    lv_draw_arc_dsc_init(&arc);
    arc.color = TC(line);
    arc.width = 3;
    lv_draw_arc(ctx, &arc, &c, DIAL_R, 0, 360);

    lv_draw_line_dsc_init(&ln);
    for (int s = 0; s < 60; s++) {
        double     an = (s * 6 - 90) * M_PI / 180;
        int        r1 = DIAL_R - (s % 5 ? 6 : 12);
        lv_point_t p1 = {c.x + (lv_coord_t)lround(r1 * cos(an)), c.y + (lv_coord_t)lround(r1 * sin(an))};
        lv_point_t p2 = {c.x + (lv_coord_t)lround(DIAL_R * cos(an)), c.y + (lv_coord_t)lround(DIAL_R * sin(an))};

        ln.color = s % 5 ? TC(text_mute) : TC(text);
        ln.width = s % 5 ? 1 : 2;
        lv_draw_line(ctx, &ln, &p1, &p2);
    }
    /* 15 and 45: the seconds read at a glance */
    {
        lv_draw_label_dsc_t ld;
        static const char  *q[] = {"0", "15", "30", "45"};

        lv_draw_label_dsc_init(&ld);
        ld.font  = &sony_16;
        ld.color = TC(text_mute);
        ld.align = LV_TEXT_ALIGN_CENTER;
        for (int i = 0; i < 4; i++) {
            double     an = (i * 90 - 90) * M_PI / 180;
            lv_coord_t x  = c.x + (lv_coord_t)lround((DIAL_R - 26) * cos(an)), y = c.y + (lv_coord_t)lround((DIAL_R - 26) * sin(an));
            lv_area_t  la = {x - 16, y - 9, x + 16, y + 9};

            if (i % 2 == 0)
                continue;   /* 0: the marker stands there; 30: the countdown */
            lv_draw_label(ctx, &ld, &la, q[i], NULL);
        }
    }
    /* the marker */
    ln.color = TC(warn);
    ln.width = 8;
    {
        lv_point_t p1 = {c.x, c.y}, p2 = {c.x, c.y - DIAL_R + 6};
        lv_draw_line(ctx, &ln, &p1, &p2);
    }
    /* the second hand */
    clock_gettime(CLOCK_REALTIME, &now);

    double     sec = now.tv_sec % 60 + now.tv_nsec / 1e9, an = (sec * 6 - 90) * M_PI / 180;
    lv_point_t p1 = {c.x, c.y}, p2 = {c.x + (lv_coord_t)lround((DIAL_R - 16) * cos(an)),
                                      c.y + (lv_coord_t)lround((DIAL_R - 16) * sin(an))};

    ln.color = TC(info);
    ln.width = 3;
    lv_draw_line(ctx, &ln, &p1, &p2);
}

/* The tone's level as segments, green then orange at the top */
static void tone_draw_cb(lv_event_t *e) {
    lv_draw_ctx_t     *ctx = lv_event_get_draw_ctx(e);
    lv_area_t          a, s;
    lv_draw_rect_dsc_t r;
    int                lit_n = (int)lroundf(fminf(fmaxf(tone_db, 0), 40) / 40 * SEGS);

    lv_obj_get_coords(tone_bar, &a);
    lv_draw_rect_dsc_init(&r);
    for (int i = 0; i < SEGS; i++) {
        s.x1 = a.x1 + i * 9;
        s.x2 = s.x1 + 6;
        s.y1 = a.y1;
        s.y2 = a.y2;
        r.bg_color = i >= lit_n ? TC(row) : i < SEGS * 4 / 5 ? TC(ok) : TC(warn);
        lv_draw_rect(ctx, &r, &s);
    }
}

/* The hour: the minutes with a marker green, now marked */
static void sched_draw_cb(lv_event_t *e) {
    lv_draw_ctx_t     *ctx = lv_event_get_draw_ctx(e);
    lv_area_t          a, s;
    lv_draw_rect_dsc_t r;
    time_t             now = time(NULL);
    lv_coord_t         w;

    lv_obj_get_coords(sched, &a);
    w = a.x2 - a.x1;
    lv_draw_rect_dsc_init(&r);
    for (int m = 0; m < 60; m++) {
        s.x1 = a.x1 + m * w / 60;
        s.x2 = a.x1 + (m + 1) * w / 60 - 1;
        s.y1 = a.y1;
        s.y2 = a.y1 + 15;
        r.bg_color = time_station_minute_ok(station, m) ? lv_color_mix(TC(ok), TC(row), 110) : TC(row);
        lv_draw_rect(ctx, &r, &s);
    }
    s.x1 = a.x1 + (lv_coord_t)((now % 3600) * w / 3600) - 1;
    s.x2 = s.x1 + 2;
    s.y1 = a.y1 - 4;
    s.y2 = a.y1 + 15;
    r.bg_color = TC(warn);
    lv_draw_rect(ctx, &r, &s);
}

#ifdef BOARD_X6200
/* Survey every channel, then wait for clock time in order of signal strength. The base
 * clears its report on retuning. Stay on the winner so its first minute counts. */
static void fm_channel(int channel) {
    search.channel = channel;
    fm_freq = FM_FIRST_HZ + channel * FM_STEP_HZ;
    band_keep_tune(fm_freq);
    cparam_i_set(cfg_fg_freq, fm_freq);
    if (cparam_i_get(cfg_cur_mode) != radio_mode_wfm)
        cparam_i_set(cfg_cur_mode, radio_mode_wfm);
    search.since = fm_polled = lv_tick_get();
    search.seq = meter_seq();
    fm_report = (rds_report_t){0};
}

static void fm_search_end(void) {
    search.phase = FM_IDLE;
    radio_set_scan_mute(false);
    buttons_refresh(&btn_listen);
}

static void fm_search_fail(const char *reason) {
    listen_stop();
    search.failure = reason;    /* still visible after the message goes away */
    msg_update_text_fmt("%s", reason);
}

/* One tick of the page timer. True hands the winning report to the normal Listen path. */
static bool fm_search_tick(void) {
    if (radio_get_state() != RADIO_RX) {
        search.since = lv_tick_get();
        search.seq = meter_seq();
        return false;
    }
    if (cparam_i_get(cfg_fg_freq) != fm_freq || cparam_i_get(cfg_cur_mode) != radio_mode_wfm) {
        fm_search_fail("RDS search interrupted");
        return false;
    }
    uint32_t elapsed = lv_tick_elaps(search.since);
    if (elapsed < 300)
        return false;
    if (search.phase == FM_MEASURE) {
        /* Like Scanner, discard the first frame after tuning. */
        if (meter_seq() - search.seq < 2) {
            if (elapsed < 1500)
                return false;
            search.db[search.channel] = -INFINITY;
        } else {
            search.db[search.channel] = meter_get_db();
        }
        if (search.channel + 1 < FM_CHANNELS) {
            fm_channel(search.channel + 1);
            return false;
        }
        search.phase = FM_CHECK;
    } else {
        if (lv_tick_elaps(fm_polled) < 1000)
            return false;
        fm_polled = lv_tick_get();
        if (!radio_rds_report(&fm_report)) {
            fm_search_fail("RDS report unavailable");
            return false;
        }
        if (fm_report.utc) {
            fm_search_end();
            return true;
        }
        /* Groups come many times a second, clock time normally once a minute. */
        if (elapsed < (fm_report.groups ? 65000 : 2000))
            return false;
    }

    int best = -1;
    for (int i = 0; i < FM_CHANNELS; i++)
        if (isfinite(search.db[i]) && (best < 0 || search.db[i] > search.db[best]))
            best = i;
    if (best < 0) {
        fm_search_fail("No RDS clock time found");
        return false;
    }
    search.db[best] = -INFINITY;
    fm_channel(best);
    return false;
}

static bool fm_read(void) {
    int32_t freq = cparam_i_get(cfg_fg_freq);
    if (!rds_clock_tuned(cparam_i_get(cfg_cur_mode), freq))
        freq = 0;

    bool changed = freq != fm_freq;
    if (!changed && (!fm_available || lv_tick_elaps(fm_polled) < 1000))
        return false;
    if (changed)
        fm_clock = (rds_clock_t){0};
    fm_freq = freq;
    fm_polled = lv_tick_get();
    bool available = freq && radio_rds_report(&fm_report);
    if (available != fm_available) {
        fm_available = available;
        if (fm_selected)
            listen_stop();
        fm_selected = available && !listening;
        buttons_refresh(&btn_station);
        buttons_refresh(&btn_listen);
    }
    return available;
}

/* The base decodes continuously. Only Listen may collect a pair, in either view. */
static void fm_poll(void) {
    bool ready = search.phase ? fm_search_tick() : fm_read();
    if (!ready)
        return;

    if (fm_report.name[0])
        snprintf(fm_name, sizeof(fm_name), "FM RDS %s", fm_report.name);
    else
        snprintf(fm_name, sizeof(fm_name), "FM RDS %.2f MHz", fm_freq / 1e6);
    if (!fm_selected || !listening)
        return;

    struct timespec now, up;
    clock_gettime(CLOCK_REALTIME, &now);
    clock_gettime(CLOCK_MONOTONIC, &up);
    clock_by_t keeper = clock_sync_keeper(NULL);
    double step;
    clock_station_rc_t rc = rds_clock_update(&fm_clock, &fm_report, fm_freq, now.tv_sec + now.tv_nsec / 1e9,
                                             up.tv_sec + up.tv_nsec / 1e9, keeper, &step);
    if (rc == CLOCK_STATION_STEP && clock_sync_step(step, CLOCK_BY_STATION, fm_name)) {
        char utc[24];
        date_hhmm(utc, sizeof(utc), fm_report.utc + fm_report.age_ms / 1000);
        msg_update_text_fmt("Clock set by %s\n%s UTC", fm_name, utc);
    } else if (rc == CLOCK_STATION_RIGHT) {
        msg_update_text_fmt("Clock right by %s\n%+.3f s", fm_name, -step);
    }
}

static void fm_view_update(void) {
    char utc[24];
    clock_by_t keeper = clock_sync_keeper(NULL);

    if (search.failure) {
        lv_label_set_text(l_fm_name, "FM RDS");
        lv_label_set_text(l_fm_data, "");
        lv_label_set_text(l_fm_time, search.failure);
        lv_label_set_text(l_fm_hint, "Return to Clock to try again");
        return;
    }
    if (search.phase) {
        lv_label_set_text(l_fm_name, "Searching for RDS clock time");
        lv_label_set_text_fmt(l_fm_data, "WFM   %.1f MHz     RDS groups  %u", fm_freq / 1e6, (unsigned)fm_report.groups);
        if (search.phase == FM_MEASURE)
            lv_label_set_text_fmt(l_fm_time, "Measuring signal  %d / %d", search.channel + 1, FM_CHANNELS);
        else
            lv_label_set_text(l_fm_time, "Checking strongest stations first");
        lv_label_set_text(l_fm_hint, "A station can take a minute to send the time");
        return;
    }
    lv_label_set_text(l_fm_name, fm_report.name[0] ? fm_name : "FM RDS");
    lv_label_set_text_fmt(l_fm_data, "%.2f MHz     RDS groups  %u     Clock times  %u", fm_freq / 1e6,
                          (unsigned)fm_report.groups, (unsigned)fm_report.received);
    if (fm_clock.utc) {
        time_t t = fm_report.utc + fm_report.age_ms / 1000;
        struct tm tm;
        gmtime_r(&t, &tm);
        strftime(utc, sizeof(utc), "%d/%m/%Y %H:%M:%S", &tm);
        lv_label_set_text_fmt(l_fm_time, "%s UTC", utc);
    } else {
        lv_label_set_text(l_fm_time, listening ? "Waiting for RDS time" : "Press Listen to check the time");
    }
    if (keeper != CLOCK_BY_NONE)
        lv_label_set_text_fmt(l_fm_hint, "%s keeps the clock", clock_sync_by_name(keeper));
    else if (!fm_clock.utc)
        lv_label_set_text(l_fm_hint, "Two agreeing times from this station set the date and time");
    else
        lv_label_set_text(l_fm_hint, fm_clock.agree ? "Two times agree" : "Waiting for a second time that agrees");
}
#endif

static void station_view_update(void) {
#ifdef BOARD_X6200
    if (fm_selected || search.failure) {
        lv_obj_add_flag(hf_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(fm_panel, LV_OBJ_FLAG_HIDDEN);
        fm_view_update();
        return;
    }
    lv_obj_add_flag(fm_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(hf_panel, LV_OBJ_FLAG_HIDDEN);
#endif
    time_station_state_t st;
    const time_station_t *b = &time_stations[station];
    time_t               now = time(NULL);
    int                  next = time_station_next_s(station, now), h = holder();
    char                 t[24], name[32];
    clock_by_t           by, keeper = clock_sync_keeper(NULL);

    time_station_get(&st);
    station_result(&st);
    tone_db = st.on ? st.tone_db : 0;

    {   /* "RWM 9996": the call bold, the frequency after it */
        const char *sp = strchr(b->name, ' ');
        int         n  = sp ? (int)(sp - b->name) : (int)strlen(b->name);

        lv_label_set_text_fmt(l_st_name, "%.*s", n, b->name);
        lv_label_set_text_fmt(l_st_freq, "%s kHz", sp ? sp + 1 : "");
        lv_obj_align_to(l_st_freq, l_st_name, LV_ALIGN_OUT_RIGHT_BOTTOM, 8, -2);
        lv_obj_update_layout(l_st_freq);
        lv_obj_align_to(chip, l_st_freq, LV_ALIGN_OUT_RIGHT_MID, 16, 0);
    }
    if (!st.on) {
        lv_label_set_text(l_chip, "OFF");
        lv_obj_set_style_text_color(l_chip, TC(text_mute), 0);
    } else if (next > 60) {
        lv_label_set_text_fmt(l_chip, "WAITS FOR :%02d", (int)((now + next) / 60 % 60));
        lv_obj_set_style_text_color(l_chip, TC(warn), 0);
    } else {
        lv_label_set_text(l_chip, "LISTENING");
        lv_obj_set_style_text_color(l_chip, TC(ok), 0);
    }
    bool kept = keeper != CLOCK_BY_NONE;

    if (kept)
        lv_label_set_text_fmt(l_holder, "Clock: %s, learning the delay", clock_sync_by_name(keeper));
    else if (h != SRC_CHIP && clock_sync_last(&by, name, sizeof(name), &(time_t){0}, &(double){0}))
        lv_label_set_text_fmt(l_holder, "Clock: set by %s", name);
    else
        lv_label_set_text(l_holder, "Clock: clock chip");

    if (next < 0)
        lv_label_set_text(l_next, "-");
    else if (next < 120)
        lv_label_set_text_fmt(l_next, "%d s", next);
    else
        lv_label_set_text_fmt(l_next, "%d min", next / 60);
    lv_label_set_text_fmt(l_tone, st.on ? "%.0f dB" : "-", tone_db);
    lv_obj_invalidate(dial);
    lv_obj_invalidate(tone_bar);
    lv_obj_invalidate(sched);

    code_text(&st);
    lv_label_set_text(l_hist_hint, !st.on ? "Listen: its markers come here, two that agree set the clock"
                                   : st.hist_n ? "" : "Listening: the first marker comes at the next one");
    for (int i = 0; i < TIME_STATION_HIST; i++) {
        if (i >= st.hist_n || !st.on) {
            lv_obj_add_flag(hist_box[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const time_station_marker_t *m  = &st.hist[i];
        time_t                       at = (time_t)m->at;
        struct tm                    tm;

        gmtime_r(&at, &tm);
        lv_obj_clear_flag(hist_box[i], LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_fmt(hist_t[i], "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
        /* under NTP or the GPS the clock is right: what the marker measures is the delay to the measure */
        if (kept)
            snprintf(t, sizeof(t), "delay %.3f s", -m->raw);
        else
            snprintf(t, sizeof(t), "%s %.3f s", m->ahead >= 0 ? "ahead" : "behind", fabsf(m->ahead));
        lv_label_set_text(hist_off[i], i == 0 && !m->agree ? "first" : t);
        lv_label_set_text_fmt(hist_db[i], "%.0f dB", m->snr_db);
        lv_label_set_text(hist_ok[i], m->agree ? "agree" : "");
    }
}

static void status_cb(lv_timer_t *t) {
    (void)t;
#ifdef BOARD_X6200
    fm_poll();
#endif
    if (station_view) {
        station_view_update();
    } else {
        time_station_state_t st;

        time_station_get(&st);
        station_result(&st);         /* listening goes on in the Clock view */
        clock_view_update();
    }
}

/* ---- building the views ---- */

static void build_clock_view(void) {
    static const char *names[SRC_N] = {"NTP (WiFi)", "GPS", "Time station", "FT8"};
    lv_obj_t          *v = view_clock = box(win, 0, 0, W, DIALOG_H - 8, TC(panel));

    lv_obj_set_size(v, lv_pct(100), lv_pct(100));

    lv_obj_set_style_radius(v, 0, 0);
    lv_obj_t *cap = label(v, &sony_18, TC(text_mute), 16, 4);
    lv_label_set_text(cap, "CLOCK");

#ifdef BOARD_X6200
    l_time = label(v, &sony_44, TC(text), 12, 22);
#else
    l_time = label(v, &sony_60, TC(text), 12, 18);
#endif
    l_date = label(v, &sony_20, TC(text_mute), 16, 66);

    keep_box      = box(v, 16, 92, 364, 76, TC(row));
    cap           = label(keep_box, &sony_16, TC(text_mute), 14, 0);
    lv_label_set_text(cap, "kept by");
    l_keep_name   = label(keep_box, &sony_24, TC(ok), 14, 18);
    l_keep_detail = label(keep_box, &sony_18, TC(text), 14, 48);
    lv_label_set_long_mode(l_keep_detail, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l_keep_detail, 340);
    l_gps         = label(v, &sony_18, TC(text), 16, 172);
    l_quality     = label(v, &sony_18, TC(text_mute), 16, 196);
    l_ft8         = label(v, &sony_18, TC(text_mute), 16, 220);
    lv_label_set_long_mode(l_gps, LV_LABEL_LONG_DOT);
    lv_label_set_long_mode(l_ft8, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l_gps, 370);
    lv_obj_set_width(l_ft8, 370);
#ifdef BOARD_X6200
    lv_obj_t *rds = lv_btn_create(v);
    lv_obj_remove_style_all(rds);
    dialog_item(&dialog, rds);
    lv_obj_set_pos(rds, 206, 12);
    lv_obj_set_size(rds, 174, 48);
    lv_obj_set_style_bg_opa(rds, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(rds, TC(row), 0);
    lv_obj_set_style_radius(rds, 6, 0);
    lv_obj_set_style_border_width(rds, 2, 0);
    lv_obj_set_style_border_color(rds, TC(control_border), 0);
    lv_obj_add_event_cb(rds, fm_search_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *caption = lv_label_create(rds);
    lv_obj_set_style_text_font(caption, &sony_18, 0);
    lv_label_set_text(caption, "Set time with RDS");
    lv_obj_center(caption);
#endif
    build_receiver(v);

    cap = label(v, &sony_18, TC(text_mute), LADDER_X, 6);
    lv_label_set_text(cap, "Who sets the clock (first to last)");
    for (int i = 0; i < SRC_N; i++) {
        lv_obj_t *b = src_box[i] = box(v, LADDER_X, 34 + i * 53, LADDER_W, 50, TC(row));
        lv_obj_t *n = label(b, &sony_22, TC(text_mute), 10, 12);

        lv_label_set_text_fmt(n, "%d", i + 1);
        src_name[i]   = label(b, &sony_22, TC(text), 36, 2);
        lv_label_set_text(src_name[i], names[i]);
        src_detail[i] = label(b, &sony_16, TC(text_mute), 36, 28);
        lv_label_set_long_mode(src_detail[i], LV_LABEL_LONG_DOT);
        lv_obj_set_width(src_detail[i], LADDER_W - 120);
        src_tag[i]    = label(b, &sony_18, TC(text_mute), 0, 0);
        lv_obj_align(src_tag[i], LV_ALIGN_RIGHT_MID, -10, 0);
    }
}

static void build_station_view(void) {
    lv_obj_t *v = view_station = box(win, 0, 0, W, DIALOG_H - 8, TC(panel));

    lv_obj_set_size(v, lv_pct(100), lv_pct(100));

    lv_obj_set_style_radius(v, 0, 0);

#ifdef BOARD_X6200
    fm_panel = box(v, 0, 0, lv_pct(100), lv_pct(100), TC(panel));
    l_fm_name = label(fm_panel, &sony_28, TC(text), 16, 8);
    l_fm_data = label(fm_panel, &sony_20, TC(text_mute), 16, 50);
    lv_obj_t *card = box(fm_panel, 16, 94, W - 32, 132, TC(row));
    l_fm_time = label(card, &sony_36, TC(text), 18, 18);
    l_fm_hint = label(card, &sony_20, TC(text_mute), 18, 78);
    v = hf_panel = box(v, 0, 0, lv_pct(100), lv_pct(100), TC(panel));
#endif
    l_st_name = label(v, &sony_28, TC(text), 12, 4);      /* "RWM", its frequency lighter after it */
    l_st_freq = label(v, &sony_24, TC(text_mute), 0, 0);
    chip      = box(v, 236, 4, 190, 32, TC(row));
    lv_obj_set_style_border_width(chip, 0, 0);
    l_chip    = label(chip, &sony_18, TC(ok), 0, 0);
    lv_obj_align(l_chip, LV_ALIGN_CENTER, 0, 0);
    l_holder  = label(v, &sony_18, TC(text_mute), 0, 0);
    lv_obj_align(l_holder, LV_ALIGN_TOP_RIGHT, -12, 10);

    dial = lv_obj_create(v);
    lv_obj_remove_style_all(dial);
    lv_obj_set_size(dial, 2 * DIAL_R + 8, 2 * DIAL_R + 8);
    lv_obj_set_pos(dial, 8, 56);
    lv_obj_clear_flag(dial, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(dial, dial_draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);
    lv_obj_t *nm = label(v, &sony_14, TC(text_mute), 0, 0);
    lv_obj_set_style_text_letter_space(nm, 2, 0);
    lv_label_set_text(nm, "NEXT MARKER");
    lv_obj_align_to(nm, dial, LV_ALIGN_CENTER, 0, 22);
    l_next = label(v, &sony_36, TC(warn), 0, 0);
    lv_obj_set_width(l_next, 2 * DIAL_R);
    lv_obj_set_style_text_align(l_next, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(l_next, dial, LV_ALIGN_CENTER, 0, 48);

    lv_obj_t *cap = label(v, &sony_18, TC(text_mute), HIST_X, 44);
    lv_label_set_text(cap, "Marker tone");
    tone_bar = lv_obj_create(v);
    lv_obj_remove_style_all(tone_bar);
    lv_obj_set_size(tone_bar, SEGS * 9, 22);
    lv_obj_set_pos(tone_bar, HIST_X, 68);
    lv_obj_add_event_cb(tone_bar, tone_draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);
    l_tone = label(v, &sony_24, TC(text), HIST_X + SEGS * 9 + 14, 64);

    cap = label(v, &sony_18, TC(text_mute), HIST_X, 98);
    lv_label_set_text(cap, "Markers heard");
    l_code = label(v, &sony_18, TC(text), HIST_X + 130, 98);
    lv_obj_set_width(l_code, HIST_W - 130);
    lv_obj_set_style_text_align(l_code, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(l_code, LV_LABEL_LONG_DOT);
    l_hist_hint = label(v, &sony_18, TC(text_mute), HIST_X + 10, 126);
    for (int i = 0; i < TIME_STATION_HIST; i++) {
        lv_obj_t *b = hist_box[i] = box(v, HIST_X, 122 + i * 29, HIST_W, 27, TC(row));

        lv_obj_set_style_border_width(b, 0, 0);
        hist_t[i]   = label(b, &sony_20, TC(text), 10, 2);
        hist_off[i] = label(b, &sony_20, TC(text), 120, 2);
        hist_db[i]  = label(b, &sony_20, TC(text_mute), 320, 2);
        hist_ok[i]  = label(b, &sony_20, TC(ok), 0, 0);
        lv_obj_align(hist_ok[i], LV_ALIGN_RIGHT_MID, -10, 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN);
    }

    cap = label(v, &sony_16, TC(text_mute), HIST_X, 238);
    lv_label_set_text(cap, "This hour: the minutes with a marker");
    sched = lv_obj_create(v);
    lv_obj_remove_style_all(sched);
    lv_obj_set_size(sched, HIST_W, 16);
    lv_obj_set_pos(sched, HIST_X, 260);
    lv_obj_add_event_cb(sched, sched_draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);
    for (int m = 0; m <= 60; m += 10) {
        lv_obj_t *l = label(v, &sony_14, TC(text_mute), HIST_X + m * HIST_W / 60 - (m == 60 ? 24 : m ? 10 : 0), 276);
        lv_label_set_text_fmt(l, ":%02d", m);
    }
}

static void show_view(bool st) {
    station_view = st;
    if (st) {
        lv_group_add_obj(keyboard_group, win);
        lv_group_focus_obj(win);
        lv_group_set_editing(keyboard_group, true);     /* station tuning */
        lv_obj_add_flag(view_clock, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(view_station, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(view_station, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(view_clock, LV_OBJ_FLAG_HIDDEN);
        /* A view change can interrupt a choice before the MFK confirms it. */
        show_receiver(gps_config());
        lv_group_focus_obj(source_dd);
        lv_group_remove_obj(win);
    }
    buttons_refresh(&btn_view);
    status_cb(NULL);
}

/* ---- buttons ---- */

static const char *view_label(void) {
    return station_view ? "View:\nStation" : "View:\nClock";
}

static const char *station_label(void) {
    static char text[32];

#ifdef BOARD_X6200
    if (fm_selected)
        return "Station:\nFM RDS";
#endif
    snprintf(text, sizeof(text), "Station:\n%s", time_stations[station].name);
    return text;
}

static const char *listen_label(void) {
#ifdef BOARD_X6200
    if (search.phase)
        return "Stop\nsearch";
#endif
    return listening ? "Stop\nlistening" : "Listen";
}

static const char *auto_sync_label(void) {
    return param_i_get(cfg_ft8_auto_sync) ? "Auto Sync:\nOn" : "Auto Sync:\nOff";
}

static void save_radio(void) {
    if (!tuned) {
        dialog_restore_radio_on_close();
        tuned = true;
    }
}

#ifdef BOARD_X6200
static void fm_search_cb(lv_event_t *e) {
    (void)e;
    if (search.phase) {
        show_view(true);
        return;
    }
    rds_report_t probe;
    if (radio_get_state() != RADIO_RX) {
        msg_update_text_fmt("RDS search needs receive mode");
        return;
    }
    if (!radio_rds_report(&probe)) {
        msg_update_text_fmt("RDS report unavailable");
        return;
    }
    listen_stop();
    band_keep_end();    /* a previous successful search on this page */
    save_radio();
    band_keep_begin();
    radio_set_scan_mute(true);
    search.failure = NULL;
    search.phase = FM_MEASURE;
    fm_channel(0);
    /* At the widest span the FPGA stream cannot feed the RDS decoder. */
    fm_zoom_changed = param_i_get(cfg_mode_zoom) == ZOOM_384_KHZ;
    if (fm_zoom_changed)
        param_i_set(cfg_mode_zoom, ZOOM_192_KHZ);
    fm_selected = fm_available = listening = true;
    buttons_refresh(&btn_station);
    buttons_refresh(&btn_listen);
    show_view(true);
}
#endif

/* The station's marker as a tone in USB; frequency and mode back when the window closes */
static void tune(void) {
    const time_station_t *b  = &time_stations[station];
    freq_list_item_t      it = {.freq_hz = b->freq_hz, .name = b->name};

    save_radio();
    freq_list_tune(&it, b->freq_hz - b->dial_hz);
}

static void listen_start(void) {
    listening = true;
#ifdef BOARD_X6200
    search.failure = NULL;
    if (fm_selected) {
        fm_polled = lv_tick_get() - 1000;   /* take the first reading now, without retuning */
        return;
    }
#endif
    tune();
    radio_set_rx_dsp_off(true);     /* the auto notch takes out a steady carrier, WWV's code hangs on it */
    time_station_start(station);
    dialog.audio_cb = time_station_audio;
}

static void listen_stop(void) {
    listening = false;
#ifdef BOARD_X6200
    if (fm_zoom_changed && cparam_i_get(cfg_cur_mode) == radio_mode_wfm && param_i_get(cfg_mode_zoom) == ZOOM_192_KHZ)
        param_i_set(cfg_mode_zoom, ZOOM_384_KHZ);
    fm_zoom_changed = false;
    if (search.phase) {
        /* Cancelled or exhausted: give the receiver back now. After a successful
         * search the page keeps the station until close, just as on HF. */
        fm_search_end();
        if (radio_get_state() == RADIO_RX)
            band_keep_end();
        fm_freq = 0;
        fm_selected = fm_available = false;
        buttons_refresh(&btn_station);
    }
    fm_clock = (rds_clock_t){0};
#endif
    if (dialog.audio_cb)
        radio_set_rx_dsp_off(false);
    dialog.audio_cb = NULL;
    time_station_stop();
}

static void view_cb(button_data_t *btn) {
    (void)btn;
    show_view(!station_view);
}

static void station_change(int dir) {
    int count = time_stations_n;
    int index = station;

#ifdef BOARD_X6200
    search.failure = NULL;
    if (fm_available)
        count++;
    if (fm_selected)
        index = time_stations_n;
#endif
    index = (index + dir + count) % count;
#ifdef BOARD_X6200
    if (fm_selected || index == time_stations_n) {
        listen_stop();
        buttons_refresh(&btn_listen);
    }
    fm_selected = index == time_stations_n;
#endif
    if (index < time_stations_n)
        station = index;
    buttons_refresh(&btn_station);
    if (listening)
        listen_start();
    status_cb(NULL);
}

static void station_cb(button_data_t *btn) {
    (void)btn;
    station_change(1);
}

static void listen_cb(button_data_t *btn) {
    (void)btn;
    if (listening) {
        listen_stop();
    } else {
        listen_start();
        if (!station_view)
            show_view(true);    /* listening: the station's view */
    }
    buttons_refresh(&btn_listen);
    status_cb(NULL);
}

/* Set from FT8: the step FT8's word says, by hand (Time Sync's place in the rule), if the clock did not move since */
static void ft8_set_cb(button_data_t *btn) {
    clock_ft8_word_t w;
    clock_by_t       by, keeper;
    char             name[32];
    time_t           when = 0;
    double           step;

    (void)btn;
    clock_sync_ft8_get(&w);
    if (!clock_sync_allowed(CLOCK_BY_HAND, w.step, &keeper)) {
        msg_update_text_fmt("%s keeps the clock: nothing to set from FT8", clock_sync_by_name(keeper));
    } else if (!w.valid || time(NULL) - w.when > FT8_WORD_AGE_S || (w.rc != FTX_SYNC_STEP && w.rc != FTX_SYNC_ON_TIME)) {
        msg_update_text_fmt("FT8 has no word on the clock: open FT8 or FT4 on a busy band");
    } else if (clock_sync_last(&by, name, sizeof(name), &when, &step) && when >= w.when) {
        msg_update_text_fmt("The clock moved since FT8's word: wait for the next one");
    } else if (w.rc == FTX_SYNC_ON_TIME) {
        msg_update_text_fmt("Clock right by FT8 (%+.2f s)", -w.step);
    } else {
        snprintf(name, sizeof(name), "FT8, %d stations", w.stations);
        if (clock_sync_step(w.step, CLOCK_BY_HAND, name))
            msg_update_text_fmt("Clock moved %+.2f s\nby FT8 (%d stations)", w.step, w.stations);
    }
}

/* Auto Sync: FT8 and FT4 move the clock when nothing keeps it (clock_sync.h's rule); off, they only measure */
static void auto_sync_cb(button_data_t *btn) {
    bool       on = !param_i_get(cfg_ft8_auto_sync);
    clock_by_t keeper;

    (void)btn;
    param_i_set(cfg_ft8_auto_sync, on);
    buttons_refresh(&btn_ft8_auto);
    if (!on) {
        msg_update_text_fmt("Auto Sync off\nFT8 only measures the clock: Set from FT8 steps it");
        return;
    }
    clock_sync_allowed(CLOCK_BY_FT8, 0, &keeper);
    if (keeper != CLOCK_BY_NONE)
        msg_update_text_fmt("Auto Sync on\n%s keeps the clock for now", clock_sync_by_name(keeper));
    else
        msg_update_text_fmt("Auto Sync on\nFT8 and FT4 set the clock");
}

static void open_cb(lv_obj_t *parent) {
    win        = dialog_init(parent);
    dialog.obj = win;
    tuned      = false;
    usb_detail[0] = '\0';
    lv_obj_clear_flag(win, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(win, LV_SCROLLBAR_MODE_OFF);
    build_clock_view();
    build_station_view();

    lv_obj_add_event_cb(win, report_cb, EVENT_GPS, NULL);
    lv_obj_add_event_cb(win, window_key_cb, LV_EVENT_KEY, NULL);

    /* ten times a second: the dial's hand, the tone's level */
    status_timer = lv_timer_create(status_cb, 100, NULL);
    show_view(false);
}

static void close_cb(void) {
    listen_stop();
#ifdef BOARD_X6200
    band_keep_end();
    search.failure = NULL;
    fm_selected = fm_available = false;
    fm_freq = 0;
#endif
    lv_timer_del(status_timer);
    status_timer = NULL;
}

static void window_key_cb(lv_event_t *e) {
    uint32_t key = *(uint32_t *)lv_event_get_param(e);

    if (station_view && (key == LV_KEY_RIGHT || key == LV_KEY_DOWN || key == LV_KEY_LEFT || key == LV_KEY_UP)) {
        /* the MFK steps the stations, as Station does, both ways */
        station_change(key == LV_KEY_RIGHT || key == LV_KEY_DOWN ? 1 : -1);
        return;
    }
    if (key == LV_KEY_ESC)
        dialog_destruct();
    else if (key == KEY_VOL_LEFT_EDIT || key == KEY_VOL_LEFT_SELECT)
        radio_change_vol(-1);
    else if (key == KEY_VOL_RIGHT_EDIT || key == KEY_VOL_RIGHT_SELECT)
        radio_change_vol(1);
}
