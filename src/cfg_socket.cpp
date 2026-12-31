/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  The web configurator's local socket: one JSON object per line, one request per connection.
 *    {"cmd":"disp_get"}                               -> {"t":"disp", option: value..., "theme":name, "themes":[...]}
 *    {"cmd":"disp_set","text":name,"val":v}           -> {"t":"ok"} or {"t":"err","err":"..."}; "theme":name for the theme
 *    {"cmd":"disp_set","text":"app_hide","app":key,"val":0|1}   an app out of the APP menus or back (Settings > Apps,
 *                                                        #351; disp_get's "apps":[[key,name,hidden]...]), and
 *    {"cmd":"disp_set","text":"apps_show_all","val":1}   all of them back
 *    {"cmd":"eth_get"}                                -> {"t":"eth", ...}
 *    {"cmd":"eth_set","dhcp":0|1,"ip":..,"mask":..,"gw":..,"dns":..}
 *    {"cmd":"wifi_get"}                               -> {"t":"wifi","profiles":[{"uuid":...,"name":...,...}]}
 *    {"cmd":"hotspot_get"}                            -> {"t":"hotspot","state":"off","reason":""}
 *    {"cmd":"hotspot_set","on":true|false}
 *    {"cmd":"wifi_set","uuid":...,"dhcp":0|1,"ip":..,"mask":..,"gw":..,"dns":..}
 *    {"cmd":"band_use","lo":hz,"hi":hz}               -> {"t":"band_use","use":0|1|2} (none, receive, transmit)
 *    {"cmd":"digi_lists"}                             -> {"t":"digi_lists","plan":p,"region":r,"lists":{"6":[[hz,own]...],..}}
 *    {"cmd":"calling_marks_get"}                      -> {"t":"calling_marks","plan":name,"region":r,"rows":[{"hz":hz,"label":text},...],...}
 *    {"cmd":"tx_ranges_read"}                         -> {"t":"tx_ranges", "tx_own_count":n, ...} after the own TX list
 *                                                        is read again (the web server wrote its file)
 *    {"cmd":"radio_get"}                              -> {"t":"radio","hz":..,"tx_hz":..,"mode":"USB-D",...}: what the
 *                                                        radio is on, for Wavelog's live link (wavelog_cat.h, #245)
 *    {"cmd":"tune","hz":hz,"mode":"USB-D"}            -> {"t":"ok"} or {"t":"err","err":"..."}: a click on a spot in
 *                                                        Wavelog; frequency and mode only, refused while transmitting
 *    {"cmd":"pos_get"}                                -> {"t":"pos","lat":..,"lon":..,"src":"GPS"|"Phone"|"Locator"|
 *                                                        "Typed"|"Country","place":..,"cc":"BE","country":..,
 *                                                        "lang":"nl","notices":0|1,"units":0|1}: where the weather
 *                                                        is asked for (meteo_position: where the radio is, or the
 *                                                        locator or the place typed as Settings > General > STATION >
 *                                                        Weather from says, else the place of its country), "src":""
 *                                                        without any; "place" the one typed; the country, the GUI's
 *                                                        language, APP > Weather > Notices and Weather units
 *                                                        (METEO_UNITS_*). For the web Flights page (which leaves
 *                                                        "Country" aside) and the web Weather page
 *    {"cmd":"readiness_get"}                          -> live station, clock, audio, mode and TX checks for Remote
 *    {"cmd":"station_get"}                            -> {"t":"station","callsign":"IU1ABC","qth":"JN45ma",
 *                                                        "qth_used":..,"src":"GPS"|"Phone"|"Locator"|"","tx":0|1}:
 *                                                        saved identity and the locator of station_position()
 *    {"cmd":"station_pos","lat":..,"lon":..,"acc":m}  -> as station_get. Update only the Field Ops phone fix, as the
 *                                                        Panel's "pos" does. Accuracy optional. Refused during TX
 *  The values are checked here and applied on the LVGL thread through the scheduler, as the
 *  Settings pages apply them.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "cfg_socket.h"
#include "settings_window.h"
#include "key_bindings.h"
#include "custom_markers.h"

#include "cfg/settings_manager.h"
#include "cfg/settings_manager_api.h"
#include "cfg/apps_list.h"
#include "wifi.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>

extern "C" {
    #include "band_plan.h"
    #include "cJSON.h"
    #include "channel_list.h"
    #include "clock_sync.h"
    #include "control_owner.h"
    #include "countries.h"
    #include "digi_freqs.h"
    #include "gps.h"
    #include "i18n.h"
    #include "meteo.h"
    #include "params/params.h"
    #include "qth/qth.h"
    #include "radio.h"
    #include "scheduler.h"
    #include "screen_idle.h"
    #include "screen_light.h"
    #include "screen_main.h"
    #include "station.h"
    #include "theme.h"
    #include "walkie.h"
    #include "wavelog_cat.h"

    #include "lvgl/lvgl.h"
    #include <errno.h>
    #include <pthread.h>
    #include <sys/socket.h>
    #include <sys/stat.h>
    #include <sys/un.h>
    #include <unistd.h>
}

#define SOCK_PATH "/tmp/x6100_cfg.sock"
/* markers_set carries both the original and the edited list (32 rows each,
 * including JSON-escaped UTF-8). Keep the old limit on other requests. */
#define IN_SIZE   8192
#define OUT_SIZE  4096

/* Screen options of Settings > Display, by name: the ranges the page may set */
static const struct {
    const char         *name;
    Parameter<int32_t> *p;
    int32_t             min, max;
} disp_ints[] = {
    {"wf_show", &cfg_sm.p_wf_show, 0, 1},
    {"wf_mode", &cfg_sm.p_wf_mode, 0, 1},
    {"wf_3d", &cfg_sm.p_wf_3d, 0, 1},             /* live, waterfall_view.c reads them at each draw */
    {"wf_3d_colors", &cfg_sm.p_wf_3d_colors, 0, 2},
    {"wf_3d_depth", &cfg_sm.p_wf_3d_depth, 8, 64},
    {"wf_3d_tilt", &cfg_sm.p_wf_3d_tilt, 0, 10},
    {"wf_3d_floor", &cfg_sm.p_wf_3d_floor, 0, 40},
    {"wf_3d_peak", &cfg_sm.p_wf_3d_peak, 0, 1},
    {"wf_3d_glide", &cfg_sm.p_wf_3d_glide, 0, 3},
    {"wf_3d_range", &cfg_sm.p_wf_3d_range, 20, 60},
    {"wf_closeup", &cfg_sm.p_wf_closeup, 0, 3},     /* not on bases without IQ (closeup_shown()) */
    {"wf_fixed_jump", &cfg_sm.p_wf_fixed_jump, 0, 2},  /* Fixed mode: live, waterfall_view.c reads them */
    {"wf_fixed_after", &cfg_sm.p_wf_fixed_after, 0, 2},
    {"auto_level", &cfg_sm.p_auto_level_enabled, 0, 1},
    {"wf_speed", &cfg_sm.p_waterfall_speed, 1, 5},
    {"band_plan", &cfg_sm.p_band_plan, 0, 1},
    {"call_marks", &cfg_sm.p_call_marks, 0, 1},
    {"custom_marks", &cfg_sm.p_custom_marks, 0, 1},
    {"marker_hold", &cfg_sm.p_marker_hold, 0, 1},
    {"cluster_spots_wf", &cfg_sm.p_cluster_spots_wf, 0, 1},
    {"cluster_column", &cfg_sm.p_cluster_column, 0, 1},
    {"cluster_order", &cfg_sm.p_cluster_order, 0, 1},
    {"cluster_all_bands", &cfg_sm.p_cluster_all_bands, 0, 1},
    {"smeter_needle", &cfg_sm.p_smeter_needle, 0, 1},
    {"smeter_color", &cfg_sm.p_smeter_color, 0, 2},
    {"wf_palette", &cfg_sm.p_wf_palette, 0, 6},
    {"filter_color", &cfg_sm.p_filter_color, 0, 8},
    {"filter_shade", &cfg_sm.p_filter_shade, 0, 4},
    {"filter_shade_where", &cfg_sm.p_filter_shade_where, 0, 1},
    {"spectrum_line_color", &cfg_sm.p_spectrum_line_color, -1, 0xffffff},
    {"spectrum_fill_color", &cfg_sm.p_spectrum_fill_color, -1, 0xffffff},
    {"spectrum_fill_gradient", &cfg_sm.p_spectrum_fill_gradient, 0, 1},
    {"spectrum_fill_level", &cfg_sm.p_spectrum_fill_level, 0, 1},
    {"smeter_bar_color", &cfg_sm.p_smeter_bar_color, -1, 0xffffff},
    {"swr_color", &cfg_sm.p_swr_color, -1, 0xffffff},
    {"smeter_lamp", &cfg_sm.p_smeter_lamp, 0, 1},
    {"spectrum_show", &cfg_sm.p_spectrum_show, 0, 1},   /* live: main_screen.c follows them */
    {"spectrum_height", &cfg_sm.p_spectrum_height, 60, 160},
    {"digi_text_compact", &cfg_sm.p_digi_text_compact, 0, 1},
    {"knob_info", &cfg_sm.p_knob_info, 0, 1},
    {"buttons_hide", &cfg_sm.p_buttons_hide, 0, 3},     /* live: screen_main.c follows it */
    {"knob_lines_stay", &cfg_sm.p_knob_lines_stay, 0, 1},   /* live: knob_info.cpp follows it */
    {"knob_press_next", &cfg_sm.p_knob_press_next, 0, 1},   /* live: screen_main.c reads it at each press */
#ifdef BOARD_X6200
    {"mfk_rings", &cfg_sm.p_mfk_rings, 0, 1},           /* live: mfk_device.c reads it; the X6100 has one ring, no row */
#endif
    {"panel_stripes", &cfg_sm.p_panel_stripes, 0, 1},   /* live: panel_stripes.c follows it */
    {"walkie", &cfg_sm.p_walkie, 0, 1},                 /* live: walkie.c follows it */
    {"walkie_wf", &cfg_sm.p_walkie_wf, 0, 1},           /* live: walkie.c looks at it ten times a second (#302) */
    {"speaker_off", &cfg_sm.p_speaker_off, 0, 1},       /* live: radio.c follows it */
    {"indep_vfo", &cfg_sm.p_indep_vfo, 0, 1},           /* Station: independent VFOs */
    {"band_key_mode", &cfg_sm.p_band_key_mode, 0, 1},
    {"dial_follow_mode", &cfg_sm.p_dial_follow_mode, 0, 1},
    {"mode_from_plan", &cfg_sm.p_mode_from_plan, 0, 1}, /* Station: the mode follows the band plan */
    {"band_region", &cfg_sm.p_band_region, 0, BP_PLAN_COUNT - 1},  /* Station: the band plan; live, screen_main.c */
    {"meteo_units", &cfg_sm.p_meteo_units, 0, 1},       /* Station: Weather units, the web Weather page (#315); live,
                                                         * dialog_meteo.c draws again */
    {"units", &cfg_sm.p_units, 0, 2},                   /* Station: Units over each app's own (#442); live, the apps
                                                         * read it as they draw */
    {"birdie_marks", &cfg_sm.p_birdie_marks, 0, 2},     /* Main screen: Birdie Cal's carriers */
    {"zoom_step_per_mode", &cfg_sm.p_zoom_step_per_mode, 0, 1},   /* Main screen: live, zoom_step_scope follows it */
    {"step_per_zoom", &cfg_sm.p_step_per_zoom, 0, 1},   /* Main screen (#132): live, step_zoom follows it */
    {"freq_step_lo", &cfg_sm.p_freq_step_lo, 0, FREQ_STEPS_N - 1},  /* Main screen: Tuning steps, read at each FST */
    {"freq_step_hi", &cfg_sm.p_freq_step_hi, 0, FREQ_STEPS_N - 1},
    {"power_display", &cfg_sm.p_power_display, 0, 3},  /* Main screen: live, clock.c reads it */
    {"ext_volt_warn", &cfg_sm.p_ext_volt_warn, 0, 255},
    {"callsign_show", &cfg_sm.p_callsign_show, 0, 1},  /* Main screen (#292): live, main_call.c follows it */
    {"band_list_name", &cfg_sm.p_band_list_name, 0, 1},
    {"freq_one_dot", &cfg_sm.p_freq_one_dot, 0, 1},    /* Main screen (#344): live, freq_strip.c follows it */
    {"cw_tune_place", &cfg_sm.p_cw_tune_place, 0, 1},  /* Main screen (#308): live, freq_strip.c follows it */
    {"cw_tune_position", &cfg_sm.p_cw_tune_position, 0, 2},
    {"tx_outside_bands", &cfg_sm.p_tx_outside_bands, 0, 1},   /* TX Cal (#121): live, radio.c, info_bar.c and
                                                                 * freq_strip.c follow it */
    {"tx_ranges", &cfg_sm.p_tx_ranges, TX_RANGES_BANDS, TX_RANGES_OWN},  /* TX Cal (#247): the same; Own list reads
                                                                           * its file first (disp_apply) */
    {"wspr_hop", &cfg_sm.p_wspr_hop, 0, 1},             /* WSPR band hopping (#190), the web Digital modes page: */
    {"wspr_bands", &cfg_sm.p_wspr_bands, 0, WSPR_HOP_MAX},   /* live, dialog_wspr.c reads them at each cycle */
#ifdef BOARD_X6200
    {"wr12", &cfg_sm.p_wr12, 0, 1},                     /* live: screen_main.c follows it; the X6100 has no row */
#endif
};

static const struct {
    const char    *name;
    params_bool_t *b;
} disp_bools[] = {
    {"wf_center_line", &params.waterfall_center_line},
    {"wf_zoom", &params.waterfall_zoom},
    {"wf_smooth", &params.waterfall_smooth_scroll},
    {"mag_freq", &params.mag_freq},
    {"icon_menus", &params.icon_menus},
    {"mag_info", &params.mag_info},
    {"mag_alc", &params.mag_alc},
    {"clock_12h", &params.clock_12h},
    {"spectrum_filled", &params.spectrum_filled},
    {"spectrum_peak", &params.spectrum_peak},
};

typedef struct {
    char    name[24];
    char    text[40];
    int32_t val;
} disp_set_t;

static bool get_int(cJSON *req, int32_t min, int32_t max, int32_t *out) {
    cJSON *v = cJSON_GetObjectItemCaseSensitive(req, "val");

    if (!cJSON_IsNumber(v) || v->valuedouble < min || v->valuedouble > max)
        return false;
    *out = (int32_t)v->valuedouble;
    return true;
}

/* The close-up only where the base sends IQ: on the X6200 (HW_CAP_PSD) the page gets no row and may not set it */
static bool closeup_shown(const char *name) {
    return strcmp(name, "wf_closeup") || !(radio_caps() & HW_CAP_PSD);
}

/* LVGL thread */
static void disp_apply(void *arg) {
    disp_set_t *d = (disp_set_t *)arg;
    bool        tx = !strcmp(d->name, "tx_ranges") || !strcmp(d->name, "tx_outside_bands");

    if (!strcmp(d->name, "tx_ranges") && d->val == TX_RANGES_OWN) {
        cfg_tx_ranges_load();       /* the file as it is now, as Settings does (#247) */
        cfg_tx_ranges_changed();
    }
    for (auto &o : disp_ints)
        if (!strcmp(d->name, o.name))
            o.p->set(d->val);
    if (tx)
        cfg_api_flush_all();        /* where the radio may transmit: saved now, kept by a radio switched off at once */
    for (auto &o : disp_bools)
        if (!strcmp(d->name, o.name))
            params_bool_set(o.b, d->val);
    if (!strcmp(d->name, "auto_level_offset")) {
        cfg_sm.p_auto_level_offset.set(d->val / 10.0f);
    } else if (!strcmp(d->name, "bright_normal")) {
        backlight_set_normal(d->val);       /* as Settings: the idle level not above it */
    } else if (!strcmp(d->name, "bright_idle")) {
        params_lock();
        params.brightness_idle = d->val;
        params_unlock(&params.dirty.brightness_idle);
    } else if (!strcmp(d->name, "bright_timeout")) {
        params_lock();
        params.brightness_timeout = screen_dim_set(params.brightness_timeout, d->val);   /* 0 Off (#271) */
        params_unlock(&params.dirty.brightness_timeout);
        backlight_tick();
    } else if (!strcmp(d->name, "screen_off_min")) {
        params_lock();
        params.screen_off_min = LV_CLAMP(0, d->val, 120);
        params_unlock(&params.dirty.screen_off_min);
        backlight_settings_changed();
    } else if (!strcmp(d->name, "screen_off_always")) {
        params_lock();
        params.screen_off_always = d->val != 0;
        params_unlock(&params.dirty.screen_off_always);
        backlight_settings_changed();
    } else if (!strcmp(d->name, "screen_saver")) {
        params_uint8_set(&params.screen_saver, d->val);
        backlight_settings_changed();
    } else if (!strcmp(d->name, "screen_saver_min")) {
        params_uint16_set(&params.screen_saver_min, d->val);
        backlight_settings_changed();
    } else if (!strcmp(d->name, "screen_saver_speed")) {
        params_uint8_set(&params.screen_saver_speed, d->val);
    } else if (!strcmp(d->name, "bright_buttons")) {
        backlight_set_buttons((buttons_light_t)d->val);
    } else if (!strcmp(d->name, "app_hide")) {
        /* as Settings > Apps (#351): the APP grid and the APP pages follow it */
        char text[APPS_HIDDEN_LEN];

        apps_hidden_format(apps_hidden_set(apps_hidden_parse(cfg_sm.p_apps_hidden.get().c_str()),
                                           apps_list_find(d->text), d->val != 0), text, sizeof(text));
        cfg_sm.p_apps_hidden.set(text);
    } else if (!strcmp(d->name, "apps_show_all")) {
        cfg_sm.p_apps_hidden.set("");
    } else if (!strcmp(d->name, "theme")) {
        /* as Settings: saved and applied live */
        params_str_set(&params.theme_name, d->text);
        params_flush();
        cfg_api_flush_all();
        main_screen_set_theme(d->text);
    }
}

static const char *disp_set(cJSON *req, disp_set_t *d) {
    cJSON *t = cJSON_GetObjectItemCaseSensitive(req, "text");
    if (!cJSON_IsString(t) || strlen(t->valuestring) >= sizeof(d->name))
        return "Invalid option";
    memset(d, 0, sizeof(*d));
    strcpy(d->name, t->valuestring);
    if (!strcmp(d->name, "theme")) {
        cJSON *n = cJSON_GetObjectItemCaseSensitive(req, "theme");

        if (radio_get_state() != RADIO_RX)
            return "Radio is transmitting";     /* the open app closes */
        if (walkie_on())
            return "Not in walkie mode";        /* its screen holds the buttons */
        char names[32][32];
        int  count = theme_list(names, 32);

        for (int i = 0; cJSON_IsString(n) && i < count; i++)
            if (!strcmp(n->valuestring, names[i])) {
                snprintf(d->text, sizeof(d->text), "%s", names[i]);
                return NULL;
            }
        return "Unknown theme";
    }
    int32_t min = 0, max = 1;
    bool    known = false;
    if (!strcmp(d->name, "app_hide")) {
        cJSON *a = cJSON_GetObjectItemCaseSensitive(req, "app");

        if (!cJSON_IsString(a) || !apps_list_can_hide(apps_list_find(a->valuestring)))
            return "Unknown app";       /* Settings too: never hidden */
        snprintf(d->text, sizeof(d->text), "%s", a->valuestring);
        known = true;
    }
    if (!strcmp(d->name, "apps_show_all"))
        min = 1, known = true;
    for (auto &o : disp_ints)
        if (!strcmp(d->name, o.name) && closeup_shown(o.name)) {
            min = o.min, max = o.max, known = true;
        }
    for (auto &o : disp_bools)
        if (!strcmp(d->name, o.name))
            known = true;
    if (!strcmp(d->name, "auto_level_offset"))
        min = -150, max = 150, known = true;   /* tenths of dB */
    if (!strcmp(d->name, "bright_normal") || !strcmp(d->name, "bright_idle"))
        min = SCREEN_BRIGHT_OFF, max = SCREEN_BRIGHT_MAX, known = true;
    if (!strcmp(d->name, "bright_timeout"))
        min = SCREEN_DIM_OFF, max = SCREEN_DIM_MAX_S, known = true;
    if (!strcmp(d->name, "bright_buttons"))
        min = 0, max = 2, known = true;
    if (!strcmp(d->name, "screen_off_min"))
        min = 0, max = 120, known = true;
    if (!strcmp(d->name, "screen_off_always"))
        min = 0, max = 1, known = true;
    if (!strcmp(d->name, "screen_saver"))
        min = 0, max = SCREEN_SAVER_LAST, known = true;
    if (!strcmp(d->name, "screen_saver_min"))
        min = 1, max = SCREEN_MIN_MAX, known = true;
    if (!strcmp(d->name, "screen_saver_speed"))
        min = 0, max = SAVER_SPEED_LAST, known = true;
    if (!known)
        return "Unknown option";
    if (!get_int(req, min, max, &d->val))
        return "Invalid value";
    return NULL;
}

/* The own TX list as read last (#247), for the web page's note: ',"tx_own_count":n,...' */
static int tx_own_fields(char *buf, size_t size) {
    tx_ranges_own_t st = tx_ranges_own_state();

    return snprintf(buf, size, ",\"tx_own_count\":%d,\"tx_own_bad\":%d,\"tx_own_first_bad\":%d,\"tx_own_missing\":%d",
                    st.count, st.bad, st.first_bad, st.missing ? 1 : 0);
}

/* LVGL thread, the socket's thread waiting: the hidden apps' set (a text setting is not read from another thread) */
static void apps_hidden_cb(void *arg) {
    *(uint32_t *)arg = apps_hidden_parse(cfg_sm.p_apps_hidden.get().c_str());
}

/* ',"apps":[["modes","Modes",0],...]': the apps that can be hidden, in the APP grid's order, 1 for a hidden one.
 * Nothing when it would not fit whole or the GUI thread does not answer: the page then shows no Apps card */
static int apps_fields(char *buf, size_t size) {
    uint32_t hidden = 0;
    size_t   need = 16;
    int      l;

    for (int id = 0; id < APPID_COUNT; id++)
        if (apps_list_can_hide(id))
            need += strlen(apps_list_key(id)) + strlen(apps_list_name(id)) + 10;
    if (need >= size || !scheduler_call(apps_hidden_cb, &hidden))
        return 0;
    l = snprintf(buf, size, ",\"apps\":[");
    for (int id = 0, n = 0; id < APPID_COUNT; id++)
        if (apps_list_can_hide(id))
            l += snprintf(buf + l, size - l, "%s[\"%s\",\"%s\",%d]", n++ ? "," : "", apps_list_key(id),
                          apps_list_name(id), apps_hidden_has(hidden, id) ? 1 : 0);
    l += snprintf(buf + l, size - l, "]");
    return l;
}

static int disp_get(char *buf, size_t size) {
    int  l = snprintf(buf, size, "{\"t\":\"disp\"");
    char names[32][32];
    int  count = theme_list(names, 32);

    for (auto &o : disp_ints)
        if (closeup_shown(o.name))
            l += snprintf(buf + l, size - l, ",\"%s\":%d", o.name, (int)o.p->get());
    for (auto &o : disp_bools)
        l += snprintf(buf + l, size - l, ",\"%s\":%d", o.name, o.b->x ? 1 : 0);
    l += snprintf(buf + l, size - l,
                  ",\"auto_level_offset\":%d,\"bright_normal\":%d,\"bright_idle\":%d,\"bright_timeout\":%d,"
                  "\"bright_buttons\":%d,\"screen_off_min\":%d,\"screen_off_always\":%d,\"screen_saver\":%d,"
                  "\"screen_saver_min\":%d,\"screen_saver_speed\":%d,\"theme\":\"%s\",\"themes\":[",
                  (int)lroundf(cfg_sm.p_auto_level_offset.get() * 10), params.brightness_normal, params.brightness_idle,
                  params.brightness_timeout, (int)params.brightness_buttons, params.screen_off_min, params.screen_off_always ? 1 : 0,
                  params.screen_saver.x, params.screen_saver_min.x, params.screen_saver_speed.x, params.theme_name.x);
    for (int i = 0; i < count && l < (int)size - 300; i++)   /* room for the band plan and the own list after them */
        l += snprintf(buf + l, size - l, "%s\"%s\"", i ? "," : "", names[i]);
    l += snprintf(buf + l, size - l, "]");
    /* The band plan in use and what Auto finds (the locator or the callsign: letters, digits and /) */
    const char *how;
    char        at[16];
    int         region = band_plan_auto(&how, at, sizeof(at));
    l += snprintf(buf + l, size - l, ",\"band_region_now\":%d,\"band_region_auto\":%d,\"band_region_how\":\"%s\","
                  "\"band_region_at\":\"%s\"", band_plan_now(), region, how, at);
    l += tx_own_fields(buf + l, size - l);
    if (l < (int)size - 4)
        l += apps_fields(buf + l, size - l - 4);    /* room for the end kept */
    l += snprintf(buf + l, size - l, "}\n");
    return l;
}

/* Ethernet (wifi.cpp): the saved profile and the adapter's state, checked as Settings checks them */
static const char *eth_keys[ETH_FIELDS] = {"ip", "mask", "gw", "dns"};

static int eth_get(char *buf, size_t size) {
    eth_info_t in;

    eth_get_info(&in);
    int l = snprintf(buf, size, "{\"t\":\"eth\",\"present\":%d,\"connected\":%d,\"state\":\"%s\",\"iface\":\"%s\","
                     "\"addr\":\"%s\",\"gateway\":\"%s\",\"dhcp\":%d",
                     in.present, in.connected, in.state, in.iface, in.addr, in.gw, in.cfg.dhcp);
    for (int i = 0; i < ETH_FIELDS; i++)
        l += snprintf(buf + l, size - l, ",\"%s\":\"%s\"", eth_keys[i], in.cfg.field[i]);
    l += snprintf(buf + l, size - l, "}\n");
    return l;
}

static const char *ip_settings(cJSON *req, eth_cfg_t *cfg) {
    cJSON *dhcp = cJSON_GetObjectItemCaseSensitive(req, "dhcp");

    memset(cfg, 0, sizeof(*cfg));
    if (!cJSON_IsNumber(dhcp) && !cJSON_IsBool(dhcp))
        return "Invalid mode";
    cfg->dhcp = cJSON_IsTrue(dhcp) || (cJSON_IsNumber(dhcp) && dhcp->valueint);
    for (int i = 0; i < ETH_FIELDS; i++) {
        cJSON *v = cJSON_GetObjectItemCaseSensitive(req, eth_keys[i]);

        if (v && !cJSON_IsString(v))
            return "Invalid value";
        if (v && strlen(v->valuestring) >= sizeof(cfg->field[i]))
            return "Value too long";
        if (v)
            strcpy(cfg->field[i], v->valuestring);
    }
    return eth_check(cfg);
}

static void eth_apply_cb(void *arg) {
    eth_apply((eth_cfg_t *)arg);
}

/* Changing mode can disconnect the browser. The password stays on the radio. */
static const char *hotspot_request(cJSON *req, char *out, size_t size, int *len) {
    struct Job {
        bool set, on;
        hotspot_state_t state;
        const char *reason;
    } job = {};
    if (req) {
        cJSON *on = cJSON_GetObjectItemCaseSensitive(req, "on");
        if (!cJSON_IsBool(on)) return "Invalid hotspot switch";
        job.set = true;
        job.on = cJSON_IsTrue(on);
    }
    if (!scheduler_call([](void *arg) {
            auto &j = *static_cast<Job *>(arg);
            if (j.set) {
                j.reason = wifi_hotspot_set(j.on);
            } else {
                j.state = wifi_hotspot()->state;
                if (j.state == HOTSPOT_OFF) j.reason = wifi_hotspot_unavailable();
            }
        }, &job))
        return "Busy, try again";
    if (job.set) return job.reason;
    static const char *states[] = {"off", "starting", "on", "stopping"};
    *len = snprintf(out, size, "{\"t\":\"hotspot\",\"state\":\"%s\",\"reason\":\"%s\"}\n",
                    states[job.state], job.reason ? job.reason : "");
    return NULL;
}

/* Read NetworkManager on the GUI thread. The list can exceed OUT_SIZE and names need JSON escaping. */
static const char *wifi_get(std::string &reply) {
    std::vector<wifi_profile_t> profiles;
    if (!scheduler_call([](void *arg) { *static_cast<std::vector<wifi_profile_t> *>(arg) = wifi_profiles(); }, &profiles))
        return "Busy, try again";

    cJSON *root = cJSON_CreateObject();
    cJSON *rows = cJSON_AddArrayToObject(root, "profiles");
    bool ok = rows && cJSON_AddStringToObject(root, "t", "wifi");
    for (const auto &profile : profiles) {
        if (!ok) break;
        cJSON *row = cJSON_CreateObject();
        ok = row && cJSON_AddItemToArray(rows, row) &&
             cJSON_AddStringToObject(row, "uuid", profile.uuid.c_str()) &&
             cJSON_AddStringToObject(row, "name", profile.name.c_str()) &&
             cJSON_AddBoolToObject(row, "active", profile.active) &&
             cJSON_AddBoolToObject(row, "dhcp", profile.cfg.dhcp);
        for (int i = 0; ok && i < ETH_FIELDS; i++)
            ok = cJSON_AddStringToObject(row, eth_keys[i], profile.cfg.field[i]);
    }
    char *text = ok ? cJSON_PrintUnformatted(root) : NULL;
    cJSON_Delete(root);
    if (!text) return "No memory";
    reply = text;
    free(text);
    reply += '\n';
    return NULL;
}

static const char *wifi_set(cJSON *req) {
    struct Job {
        const char *uuid;
        eth_cfg_t cfg;
        const char *err;
    } job = {};
    job.uuid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(req, "uuid"));
    if (!job.uuid || !*job.uuid) return "Select a saved WiFi network";
    if (const char *err = ip_settings(req, &job.cfg)) return err;
    if (!scheduler_call([](void *arg) {
            auto &j = *static_cast<Job *>(arg);
            j.err = wifi_apply_ip(j.uuid, &j.cfg);
        }, &job))
        return "Busy, try again";
    return job.err;
}

/* What the radio can do somewhere in [lo, hi] Hz (band_use: HF, the transverters that are on, the X6200's receive
 * ranges): the web Bands page checks a TX shift with it. Read only, answered from this thread */
static const char *band_use_get(cJSON *req, char *out, size_t size, int *l) {
    cJSON *lo = cJSON_GetObjectItemCaseSensitive(req, "lo");
    cJSON *hi = cJSON_GetObjectItemCaseSensitive(req, "hi");

    if (!cJSON_IsNumber(lo) || !cJSON_IsNumber(hi) || lo->valuedouble < -2e9 || hi->valuedouble > 2e9 ||
        lo->valuedouble > hi->valuedouble)
        return "Invalid range";
    *l = snprintf(out, size, "{\"t\":\"band_use\",\"use\":%d}\n",
                  (int)cfg_sm.band_use((int32_t)lo->valuedouble, (int32_t)hi->valuedouble));
    return NULL;
}

/* The lists the band keys of PSK, Olivia and JTTY step through (digi_freqs.c): the band plan in use (bp_plan_t), its
 * region, and for each of the three types every dial frequency with 1 for the user's own. The web Digital modes page
 * shows them beside the user's rows, the region and the built-in lists being the GUI's alone. Answered from this
 * thread: the table's statements have their locks, the database connection is serialized (params/db.c) */
static const cfg_digital_type_t digi_types[] = {CFG_DIG_TYPE_PSK, CFG_DIG_TYPE_OLIVIA, CFG_DIG_TYPE_JTTY};

/* Each entry at most "[2147483647,1]," */
static_assert(sizeof(digi_types) / sizeof(digi_types[0]) * (DIGI_FREQS_MAX * 15 + 8) + 96 < OUT_SIZE,
              "the digi_lists answer may not fit");

static int digi_lists_get(char *buf, size_t size) {
    int l = snprintf(buf, size, "{\"t\":\"digi_lists\",\"plan\":%d,\"region\":%d,\"lists\":{", band_plan_now(),
                     band_plan_region());

    for (size_t t = 0; t < sizeof(digi_types) / sizeof(digi_types[0]); t++) {
        digi_freq_t list[DIGI_FREQS_MAX];
        int         n = digi_freqs_get(digi_types[t], list, DIGI_FREQS_MAX);

        l += snprintf(buf + l, size - l, "%s\"%d\":[", t ? "," : "", (int)digi_types[t]);
        for (int i = 0; i < n; i++)
            l += snprintf(buf + l, size - l, "%s[%d,%d]", i ? "," : "", (int)list[i].freq, list[i].own ? 1 : 0);
        l += snprintf(buf + l, size - l, "]");
    }
    l += snprintf(buf + l, size - l, "}}\n");
    return l;
}

/* LVGL thread, the socket's thread waiting (scheduler_call): the own list read again from the file the web server
 * wrote, and what follows the TX ranges told */
static void tx_ranges_read_cb(void *arg) {
    (void)arg;
    cfg_tx_ranges_load();
    cfg_tx_ranges_changed();
}

/* Wavelog's live link (#245): a click on a spot tunes the radio on the LVGL thread, this thread waiting for whether it
 * did (wavelog_cat_tune) */
typedef struct {
    int32_t     hz;
    int         mode;
    const char *err;
} tune_req_t;

static void tune_cb(void *arg) {
    tune_req_t *t = (tune_req_t *)arg;

    t->err = wavelog_cat_tune(t->hz, t->mode);
}

static const char *tune(cJSON *req) {
    cJSON     *hz   = cJSON_GetObjectItemCaseSensitive(req, "hz");
    cJSON     *mode = cJSON_GetObjectItemCaseSensitive(req, "mode");
    tune_req_t t;

    if (!cJSON_IsNumber(hz) || hz->valuedouble < 0 || hz->valuedouble > 2e9 ||
        hz->valuedouble != std::floor(hz->valuedouble))
        return "Invalid frequency";
    t.hz   = (int32_t)hz->valuedouble;
    t.mode = cJSON_IsString(mode) ? wavelog_cat_mode(mode->valuestring) : -1;
    t.err  = NULL;
    if (t.mode < 0)
        return "Invalid mode";
    if (!scheduler_call(tune_cb, &t))
        return "Busy, try again";
    return t.err;
}

/* The web Flights and Weather pages: where the radio is, read on the LVGL thread (the locator is a setting), this
 * thread waiting */
typedef struct {
    double      lat, lon;
    const char *src;
    bool        ok;
    char        place[METEO_PLACE_MAX];     /* the place typed for the weather, "" none */
} pos_req_t;

static void pos_cb(void *arg) {
    pos_req_t *p = (pos_req_t *)arg;

    p->ok = meteo_position(&p->lat, &p->lon, &p->src);
    snprintf(p->place, sizeof(p->place), "%s", cfg_sm.p_meteo_place.get().c_str());
}

static const char *pos_get(char *out, size_t size, int *l) {
    pos_req_t   p = {0, 0, "", false, ""};
    char        cc[3];
    cJSON      *o;
    char       *text;

    if (!scheduler_call(pos_cb, &p))
        return "Busy, try again";
    o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "t", "pos");
    if (p.ok) {
        cJSON_AddNumberToObject(o, "lat", p.lat);
        cJSON_AddNumberToObject(o, "lon", p.lon);
    }
    cJSON_AddStringToObject(o, "src", p.ok ? p.src : "");
    cJSON_AddStringToObject(o, "place", p.place);
    cJSON_AddStringToObject(o, "cc", country_code(cc));
    cJSON_AddStringToObject(o, "country", country_name(country_now()));
    cJSON_AddStringToObject(o, "lang", i18n_code()[0] ? i18n_code() : "en");
    cJSON_AddNumberToObject(o, "notices", cfg_sm.p_meteo_alerts.get());
    cJSON_AddNumberToObject(o, "units", cfg_sm.p_meteo_units.get());
    cJSON_AddNumberToObject(o, "units_global", cfg_sm.p_units.get());   /* Units over it (#442): 0 Per app */
    text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!text)
        return "No memory";
    *l = snprintf(out, size, "%s\n", text);
    free(text);
    return NULL;
}

/* Phone station API adapted from martinoIU2IJW. Use a distinct command so a web server paired
 * with the fork's GUI cannot send a fix to its persistent station_set handler. */
#define STATION_ACC_MAX_M 1000      /* as station_position() takes the phone's */

typedef struct {
    bool        set;
    double      lat, lon;
    int         acc;
    char        callsign[sizeof(params.callsign.x)];
    char        qth[sizeof(params.qth.x)];
    char        used[9];
    const char *src;
    bool        tx;
} station_req_t;

static void station_cb(void *arg) {
    station_req_t *r = (station_req_t *)arg;
    double         lat, lon;

    r->tx = ctl_transmitting();
    if (r->set) {
        if (r->tx)
            return;
        gps_phone_set(r->lat, r->lon, r->acc);
    }
    snprintf(r->callsign, sizeof(r->callsign), "%s", params.callsign.x);
    snprintf(r->qth, sizeof(r->qth), "%s", params.qth.x);
    /* Report the locator of the fix that supplied src. Keep a saved locator at its original precision. */
    if (station_position(&lat, &lon, &r->src)) {
        if (!strcmp(r->src, "Locator")) {
            snprintf(r->used, sizeof(r->used), "%.8s", r->qth);
        } else {
            qth_pos_to_str(lat, lon, r->used);
            r->used[6] = 0;
        }
    }
}

static const char *station_parse(cJSON *req, station_req_t *r) {
    cJSON *lat = cJSON_GetObjectItemCaseSensitive(req, "lat");
    cJSON *lon = cJSON_GetObjectItemCaseSensitive(req, "lon");
    cJSON *acc = cJSON_GetObjectItemCaseSensitive(req, "acc");

    /* Exactly cmd, lat, lon and optionally acc. Reject extra or duplicate keys before scheduling. */
    if (!cJSON_IsNumber(lat) || !cJSON_IsNumber(lon) || !std::isfinite(lat->valuedouble) ||
        !std::isfinite(lon->valuedouble) || std::fabs(lat->valuedouble) > 90 || std::fabs(lon->valuedouble) > 180)
        return "Invalid position";
    if (cJSON_GetArraySize(req) != (acc ? 4 : 3))
        return "Unexpected station field";
    if (acc && (!cJSON_IsNumber(acc) || !std::isfinite(acc->valuedouble) || acc->valuedouble < 0))
        return "Invalid accuracy";
    if (acc && acc->valuedouble > STATION_ACC_MAX_M)
        return "Position too coarse";
    r->lat = lat->valuedouble;
    r->lon = lon->valuedouble;
    r->acc = acc ? (int)std::lround(acc->valuedouble) : 0;
    return NULL;
}

static const char *station(cJSON *req, bool set, char *out, size_t size, int *l) {
    station_req_t r = {};
    const char   *err;
    cJSON        *o;
    char         *text;

    r.set = set;
    if (!set && cJSON_GetArraySize(req) != 1)
        return "Unexpected station field";
    if (set && (err = station_parse(req, &r)))
        return err;
    if (!scheduler_call(station_cb, &r))
        return "Busy, try again";
    if (set && r.tx)
        return "The radio is transmitting";
    o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "t", "station");
    cJSON_AddStringToObject(o, "callsign", r.callsign);
    cJSON_AddStringToObject(o, "qth", r.qth);
    cJSON_AddStringToObject(o, "qth_used", r.used);
    cJSON_AddStringToObject(o, "src", r.src);
    cJSON_AddNumberToObject(o, "tx", r.tx);
    text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!text)
        return "No memory";
    *l = snprintf(out, size, "%s\n", text);
    free(text);
    return NULL;
}

/* One read of the operator's settings on the GUI thread. Query ntpd only on the socket thread. */
static void readiness_cb(void *arg) {
    cJSON      *o = (cJSON *)arg;
    const char *app = main_screen_digital_app();
    int         mic = radio_get_mic();
    int32_t     hz;
    char        why[128];

    cJSON_AddStringToObject(o, "callsign", params.callsign.x);
    cJSON_AddStringToObject(o, "grid", station_qth());
    cJSON_AddStringToObject(o, "mic", mic == radio_mic_handle ? "Hand" : mic == radio_mic_builtin ? "Built-in" : "Auto");
    cJSON_AddStringToObject(o, "app", app ? app : "");
    cJSON_AddStringToObject(o, "mode", channels_mode_name((radio_mode_t)cfg_sm.cp_cur_mode.get()));
    cJSON_AddBoolToObject(o, "train", cfg_sm.p_key_train.get());
    const char *no = radio_listen_reason();
    if (radio_no_data()) no = "no data from the base";
    else if (ctl_transmitting()) no = "radio transmitting";
    else if (!no && radio_key_refused(&hz)) {
        no = cfg_tx_refusal_text(hz, why, sizeof(why));
        if (!no) {    /* The base keys the dial in split, even with a valid TX VFO. */
            no = cfg_sm.p_qo100_rx_if.get() == cfg_sm.p_qo100_tx_if.get()
                     ? "QO-100: no uplink there" : "QO-100 with two IFs";
        }
    }
    cJSON_AddStringToObject(o, "refusal", no ? no : "");
}

static const char *readiness_get(char *out, size_t size, int *l) {
    cJSON *o = cJSON_CreateObject();
    if (!o) return "No memory";
    if (!scheduler_call(readiness_cb, o)) {
        cJSON_Delete(o);
        return "Busy, try again";
    }
    clock_by_t keeper = clock_sync_keeper(NULL), by;
    char       name[64];
    time_t     when;
    double     step;

    cJSON_AddStringToObject(o, "t", "readiness");
    cJSON_AddStringToObject(o, "clock", keeper == CLOCK_BY_NONE ? "" : clock_sync_by_name(keeper));
    if (clock_sync_last(&by, name, sizeof(name), &when, &step)) {
        cJSON_AddStringToObject(o, "last_by", clock_sync_by_name(by));
        cJSON_AddNumberToObject(o, "last_sync", when);
    }
    char *text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!text) return "No memory";
    *l = snprintf(out, size, "%s\n", text);
    free(text);
    return NULL;
}

/* Only the radio knows which mic keys exist and which actions each list offers.
 * Read and write on the GUI thread so a reply includes any edit just made. */
struct keys_job {
    const char *cmd;
    cJSON *req;
    const char *error;
    std::string &reply;
};

static void keys_request(void *arg) {
    auto &j = *static_cast<keys_job *>(arg);
    if (!strcmp(j.cmd, "keys_reset")) {
        settings_keys_reset();
        return;
    }
    if (!strcmp(j.cmd, "keys_set")) {
        cJSON *name = cJSON_GetObjectItemCaseSensitive(j.req, "name");
        cJSON *val = cJSON_GetObjectItemCaseSensitive(j.req, "val");
        j.error = "Invalid key or action";
        if (!cJSON_IsString(name) || !cJSON_IsNumber(val) || val->valuedouble != val->valueint) return;
        if (!strcmp(name->valuestring, "mic_updown")) {
            if (val->valueint != 0 && val->valueint != 1) return;
            cfg_sm.p_mic_updown.set(val->valueint);
        } else if (!key_assign(key_by_name(name->valuestring), val->valueint)) {
            return;
        }
        settings_keys_refresh();
        j.error = nullptr;
        return;
    }

    static const char *sections[] = {"short", "main", "long", "mic"};
    cJSON *root = cJSON_CreateObject();
    cJSON *rows = cJSON_AddArrayToObject(root, "rows");
    bool ok = rows && cJSON_AddStringToObject(root, "t", "keys") &&
              cJSON_AddNumberToObject(root, "default", KEY_DEFAULT) &&
              cJSON_AddNumberToObject(root, "mic_updown", cfg_sm.p_mic_updown.get());
    for (size_t i = 0; ok && i < key_binding_count; i++) {
        const auto &b = key_bindings[i];
        cJSON *row = cJSON_CreateObject();
        ok = row && cJSON_AddItemToArray(rows, row) &&
             cJSON_AddStringToObject(row, "name", b.name) && cJSON_AddStringToObject(row, "label", b.label) &&
             cJSON_AddStringToObject(row, "section", sections[b.section]) && cJSON_AddNumberToObject(row, "val", *b.value);
    }
    for (auto section : {KEYS_SHORT, KEYS_MIC}) {
        size_t n;
        const auto *list = key_actions(section, &n);
        cJSON *actions = cJSON_AddArrayToObject(root, section == KEYS_MIC ? "mic" : "front");
        for (size_t i = 0; ok && i < n; i++) {
            cJSON *a = cJSON_CreateObject();
            ok = a && cJSON_AddItemToArray(actions, a) && cJSON_AddNumberToObject(a, "val", list[i].action) &&
                 cJSON_AddStringToObject(a, "label", list[i].label);
        }
    }
    char *text = ok ? cJSON_PrintUnformatted(root) : nullptr;
    cJSON_Delete(root);
    if (!text) {
        j.error = "No memory";
        return;
    }
    j.reply = text;
    free(text);
    j.reply += '\n';
}

/* The answer to one request line */
static std::string handle_line(const char *line) {
    char out[OUT_SIZE];
    const size_t size = sizeof(out);
    std::string reply;
    cJSON      *req  = cJSON_ParseWithOpts(line, NULL, true);
    cJSON      *name = cJSON_GetObjectItemCaseSensitive(req, "cmd");
    const char *err  = NULL;
    int         l    = 0;

    if (!cJSON_IsString(name)) {
        err = "Bad request";
    } else if (strlen(line) > 1022 && strcmp(name->valuestring, "markers_set")) {
        err = "Request too long";
    } else if (!strcmp(name->valuestring, "markers_get") || !strcmp(name->valuestring, "markers_set") ||
               !strcmp(name->valuestring, "calling_marks_get")) {
        marker_request_t job = {req, out, size, NULL};
        if (!scheduler_call(custom_markers_request, &job))
            err = "Busy, try again";
        else if (!(err = job.error))
            l = strlen(out);
    } else if (!strcmp(name->valuestring, "keys_get") || !strcmp(name->valuestring, "keys_set") ||
               !strcmp(name->valuestring, "keys_reset")) {
        keys_job job{name->valuestring, req, nullptr, reply};
        err = scheduler_call(keys_request, &job) ? job.error : "Busy, try again";
    } else if (!strcmp(name->valuestring, "disp_get")) {
        l = disp_get(out, size);
    } else if (!strcmp(name->valuestring, "disp_set")) {
        disp_set_t d;
        if (!(err = disp_set(req, &d)) && !scheduler_put(disp_apply, &d, sizeof(d)))
            err = "Busy, try again";    /* not "ok" for a change that will not happen (audit A21) */
    } else if (!strcmp(name->valuestring, "eth_get")) {
        l = eth_get(out, size);
    } else if (!strcmp(name->valuestring, "eth_set")) {
        eth_cfg_t cfg;
        if (!(err = ip_settings(req, &cfg)) && !scheduler_put(eth_apply_cb, &cfg, sizeof(cfg)))
            err = "Busy, try again";
    } else if (!strcmp(name->valuestring, "hotspot_get")) {
        err = hotspot_request(NULL, out, size, &l);
    } else if (!strcmp(name->valuestring, "hotspot_set")) {
        err = hotspot_request(req, out, size, &l);
    } else if (!strcmp(name->valuestring, "wifi_get")) {
        err = wifi_get(reply);
    } else if (!strcmp(name->valuestring, "wifi_set")) {
        err = wifi_set(req);
    } else if (!strcmp(name->valuestring, "band_use")) {
        err = band_use_get(req, out, size, &l);
    } else if (!strcmp(name->valuestring, "digi_lists")) {
        l = digi_lists_get(out, size);
    } else if (!strcmp(name->valuestring, "radio_get")) {
        l = wavelog_cat_state(out, size);
    } else if (!strcmp(name->valuestring, "tune")) {
        err = tune(req);
    } else if (!strcmp(name->valuestring, "pos_get")) {
        err = pos_get(out, size, &l);
    } else if (!strcmp(name->valuestring, "readiness_get")) {
        err = readiness_get(out, size, &l);
    } else if (!strcmp(name->valuestring, "station_get")) {
        err = station(req, false, out, size, &l);
    } else if (!strcmp(name->valuestring, "station_pos")) {
        err = station(req, true, out, size, &l);
    } else if (!strcmp(name->valuestring, "tx_ranges_read")) {
        if (!scheduler_call(tx_ranges_read_cb, NULL)) {
            err = "Busy, try again";
        } else {
            l = snprintf(out, size, "{\"t\":\"tx_ranges\"");
            l += tx_own_fields(out + l, size - l);
            l += snprintf(out + l, size - l, "}\n");
        }
    } else {
        err = "Unknown command";
    }
    cJSON_Delete(req);
    if (err)
        l = snprintf(out, size, "{\"t\":\"err\",\"err\":\"%s\"}\n", err);
    if (l) return l > 0 && l < (int)size ? std::string(out, l) : "";
    if (!reply.empty()) return reply;
    return "{\"t\":\"ok\"}\n";
}

/* One request per connection: a line in, a line out, the socket closes */
static void serve(int fd) {
    char   in[IN_SIZE];
    size_t n = 0;
    struct timeval tv = {3, 0};

    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    while (n < sizeof(in) - 1) {
        ssize_t r = recv(fd, in + n, sizeof(in) - 1 - n, 0);
        if (r <= 0)
            break;
        n += r;
        if (memchr(in, '\n', n))
            break;
    }
    in[n] = 0;
    char *nl = strchr(in, '\n');
    if (nl) {
        *nl  = 0;
        std::string reply = handle_line(in);
        for (size_t sent = 0; sent < reply.size();) {
            ssize_t n = send(fd, reply.data() + sent, reply.size() - sent, MSG_NOSIGNAL);
            if (n <= 0) break;
            sent += n;
        }
    }
    close(fd);
}

static void *server_thread(void *arg) {
    int listen_fd = *(int *)arg;

    while (true) {
        int fd = accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC);
        if (fd < 0) {
            if (errno != EINTR)
                usleep(100000);
            continue;
        }
        serve(fd);
    }
    return NULL;
}

void cfg_socket_init(void) {
    static int         fd;
    struct sockaddr_un addr = {};
    pthread_t          th;

    unlink(SOCK_PATH);
    fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (fd < 0 || bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(fd, 4) < 0) {
        LV_LOG_ERROR("cfg_socket: can't listen on %s", SOCK_PATH);
        if (fd >= 0)
            close(fd);
        return;
    }
    chmod(SOCK_PATH, 0666);
    pthread_create(&th, NULL, server_thread, &fd);
    pthread_detach(th);
}
