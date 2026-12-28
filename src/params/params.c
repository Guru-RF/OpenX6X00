/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */


#include "params.h"
#include "../board.h"

#include "db.h"

#include "../util.h"
#include "../mfk.h"
#include "../vol.h"
#include "../dialog_msg_cw.h"
#include "../qth/qth.h"
#include "../screen_idle.h"

#include "../cfg/db.h"
#include "../cfg/cfg_api.h"

#include "lvgl/lvgl.h"

#include <unistd.h>
#include <stdio.h>
#include <pthread.h>
#include <sqlite3.h>
#include <string.h>

#define BAND_NOT_LOADED -10

params_t params = {
    .brightness_normal = 5, .brightness_idle = 4, .brightness_timeout = 30,
    /* The screensaver after 5 minutes and never dark, until set. Dark after 5 minutes before it came: a radio
     * where that was changed keeps its moment, with the screensaver before it (migrations.c, _16) */
    .screen_off_min = SCREEN_OFF_MIN_DEFAULT, .screen_off_always = false,
    .screen_saver           = { .x = SCREEN_SAVER_DEFAULT, .min = 0, .max = SCREEN_SAVER_LAST, .name = "screen_saver" },
    .screen_saver_min       = { .x = SCREEN_SAVER_MIN_DEFAULT, .name = "screen_saver_min" },
    .screen_saver_speed     = { .x = SAVER_SPEED_NORMAL, .min = 0, .max = SAVER_SPEED_LAST, .name = "screen_saver_speed" },
    .brightness_buttons     = BUTTONS_TEMPORARILY,

    .spectrum_beta          = { .name = "spectrum_beta", .x = 85, .min = 0, .max = 90 },
    .spectrum_filled        = { .x = true,  .name = "spectrum_filled"},
    .spectrum_peak          = { .x = true,  .name = "spectrum_peak"},
    .spectrum_peak_hold     = { .x = 5,  .min=1, .max=10, .name = "spectrum_peak_hold"},
    .spectrum_peak_speed    = { .x = 5,  .min=1, .max=30, .name = "spectrum_peak_speed"},
    .waterfall_smooth_scroll= { .x = false,  .name = "waterfall_smooth_scroll" },
    .waterfall_center_line  = { .x = true,  .name = "waterfall_center_line" },
    .waterfall_zoom         = { .x = true,  .name = "waterfall_zoom" },
    .mag_freq               = { .x = false,  .name = "mag_freq" },
    .icon_menus             = { .x = true,   .name = "icon_menus" },
    .mag_info               = { .x = false, .name = "mag_info" },
    .mag_alc                = { .x = true,  .name = "mag_alc" },
    .clock_12h              = { .x = false, .name = "clock_12h" },
    .clock_view             = CLOCK_TIME_POWER,
    .clock_time_timeout     = 5,
    .clock_power_timeout    = 3,
    .clock_tx_timeout       = 1,

    .charger                = { .x = 1, .min = 0, .max = 2, .name = "charger"},
    /* The X6100's PA bias. The X6200 takes its base's own (pa_bias.c, #173) */
    .bias_drive             = 450,
    .bias_final             = 650,
    .line_in                = 10,
    .line_out               = 10,
    .spmode                 = { .x = false,             .name = "spmode" },
    .freq_accel             = { .x = FREQ_ACCEL_LITE,   .name = "freq_accel" },
    .screen_rec_split       = { .x = 0, .min = 0, .max = 4, .name = "screen_rec_split" },

    .cw_encoder_period      = 10,
    .voice_msg_period       = 10,

    .rtty_center            = 800,
    .rtty_shift = 450, .rtty_rate = 5000, .rtty_reverse = true,
    .rtty_bits              = 5,
    .rtty_snr               = 3.0f,
    .rtty_mark              = { .x = false,     .name = "rtty_mark" },

    .ft8_tx_freq            = { .x = 1325,      .name = "ft8_tx_freq" },
    .js8_tx_freq           = { .name = "js8_tx_freq", .x = 1500 },
    .js8_hold_offset       = { .name = "js8_hold_offset", .x = false },
    .js8_auto              = { .name = "js8_auto", .x = false },
    .js8_hb                = { .name = "js8_hb", .x = false },
    .js8_hb_ack            = { .name = "js8_hb_ack", .x = false },
    .js8_relay             = { .name = "js8_relay", .x = true },
    .js8_hb_interval       = { .name = "js8_hb_interval", .x = 30 },
    .js8_cq_interval       = { .name = "js8_cq_interval", .x = 1 },
    .js8_log_prompt        = { .name = "js8_log_prompt", .x = true },
    .js8_log_activation    = { .name = "js8_log_activation", .x = 0, .min = 0, .max = 2 },
    .js8_alerts            = { .name = "js8_alerts", .x = 7, .min = 0, .max = 31 }, /* beep, to me, inbox */
    .js8_speed             = { .name = "js8_speed", .x = 0, .min = 0, .max = 3 },   /* Normal */
    .js8_rx_all            = { .name = "js8_rx_all", .x = true },
    .js8_text_large        = { .name = "js8_text_large", .x = false },
    .js8_ghostnet          = { .name = "js8_ghostnet", .x = false },
    .js8_custom_on         = { .name = "js8_custom_on", .x = false },
    .js8_custom_hz         = { .name = "js8_custom_hz", .x = 0 },
    .ft8_custom_on          = { .x = false,     .name = "ft8_custom_on" },
    .ft8_custom_hz          = { .x = 0,         .name = "ft8_custom_hz" },
#ifdef BOARD_X6200
    /* Its own name: v0.3.0 to v0.3.3 read the X6200's ALC the wrong way round (as the X6100's) and learned the
     * drive down to the floor, 40 dB under the power (issues #1, #8); that value is left behind. Again after
     * v0.3.8, which kept the steps made while the base's power still came up after the key: the level climbed to
     * the codec's top, 33.4 dB (#126). Every X6200 starts once from the default, where it gives its setting at once */
    .ft8_output_gain_offset = { .x = 0.0f,      .name = "ft8_output_gain_offset_v3" },
#else
    .ft8_output_gain_offset = { .x = 0.0f,      .name = "ft8_output_gain_offset" },
#endif
    .ft8_output_gain_base   = { .x = "",        .name = "ft8_output_gain_base" },
    .ft8_cq_modifier        = { .x = "",        .name = "ft8_cq_modifier"},
    .sstv_denoise           = { .x = true,      .name = "sstv_denoise" },
    .sstv_reply_rx          = { .x = true,      .name = "sstv_reply_rx" },
    .sstv_tx_mode           = { .x = 0,         .name = "sstv_tx_mode" },
    .aero_area              = { .x = 0,         .name = "aero_area" },
    .cb_plan                = { .x = 0,         .name = "cb_plan" },
    .cb_mode                = { .x = 0,         .name = "cb_mode" },
    .cb_knob                = { .x = true,      .name = "cb_knob" },
    .cw_qrss_hz             = { { .name = "cw_qrss_30m_hz" }, { .name = "cw_qrss_80m_hz" } },
    .cw_bcn_start           = { .x = -1,        .name = "cw_bcn_start" },
    .cw_bcn_until           = { .x = 0,         .name = "cw_bcn_until", .min = 0, .max = 2 },
    .cw_bcn_sends           = { .x = 10,        .name = "cw_bcn_sends" },
    .cw_bcn_end             = { .x = -1,        .name = "cw_bcn_end" },

    .long_gen               = ACTION_SCREENSHOT,
    .long_app               = ACTION_APP_RECORDER,
    .long_key               = ACTION_NONE,
    .long_msg               = ACTION_RECORDER,
    .long_dfn               = ACTION_VOICE_MODE,    /* speech: screen off only, always, off; how a blind operator turns it on */
    /* The full-screen waterfall out of the box (#302): DFL had no action, and its page (the filter) is the one of
     * the free keys that has to do with the waterfall. A radio whose DFL was given an action, None too, keeps
     * it: only a setting never changed is not in the settings' file */
    .long_dfl               = ACTION_WF_FULL,
    .long_fst               = ACTION_STEP_DOWN, /* as before it could be set; the stock firmware locks the dial */

    .press_f1               = ACTION_STEP_UP,
    .press_f2               = ACTION_NONE,
    .press_f3               = ACTION_NONE,
    .long_f1                = ACTION_STEP_DOWN,
    .long_f2                = ACTION_NONE,
    .long_f3                = ACTION_NONE,

    .play_gain_db_f         = { .x = 0.0f, .name = "play_gain_db_f"},
    .rec_gain_db_f          = { .x = 0.0f, .name = "rec_gain_db_f"},

    .qth                    = { .x = "",  .max_len = 6, .name = "qth" },
    .callsign               = { .x = "",  .max_len = 12, .name = "callsign" },

    .wifi_enabled           = { .x = false, .name="wifi_enabled" },
    .base_daily_check       = { .x = false, .name = "base_daily_check" },

    .theme                  = { .x = THEME_SIMPLE, .name="theme"},
    .theme_name             = { .x = "RF.Guru", .max_len = 31, .name = "theme_name" },
    .language               = { .x = "", .max_len = 15, .name = "language" },
    .font                  = { .x = 2, .name="font"},     /* FONT_DEJAVU */
};



/* System params */

static bool params_load_bool(params_bool_t *var, const char *name, const int32_t x) {
    if (strcmp(name, var->name) == 0) {
        var->x = x;
        return true;
    }

    return false;
}

static bool params_load_uint8(params_uint8_t *var, const char *name, const int32_t x) {
    if (strcmp(name, var->name) == 0) {
        var->x = x;
        return true;
    }

    return false;
}

static bool params_load_uint16(params_uint16_t *var, const char *name, const int32_t x) {
    if (strcmp(name, var->name) == 0) {
        var->x = x;
        return true;
    }

    return false;
}

static bool params_load_int32(params_int32_t *p, const char *name, int32_t value) {
    bool match = strcmp(name, p->name) == 0;

    if (match) p->x = value;
    return match;
}

/* The JS8 window's settings, one row of the params table */
static bool params_load_js8(params_t *p, const char *name, int32_t i) {
    return params_load_bool(&p->js8_hold_offset, name, i) ||
        params_load_bool(&p->js8_auto, name, i) ||
        params_load_bool(&p->js8_hb, name, i) ||
        params_load_bool(&p->js8_hb_ack, name, i) ||
        params_load_bool(&p->js8_relay, name, i) ||
        params_load_uint16(&p->js8_hb_interval, name, i) ||
        params_load_uint16(&p->js8_cq_interval, name, i) ||
        params_load_bool(&p->js8_log_prompt, name, i) ||
        params_load_uint8(&p->js8_log_activation, name, i) ||
        params_load_uint8(&p->js8_alerts, name, i) ||
        params_load_uint8(&p->js8_speed, name, i) ||
        params_load_bool(&p->js8_rx_all, name, i) ||
        params_load_bool(&p->js8_text_large, name, i) ||
        params_load_bool(&p->js8_ghostnet, name, i) ||
        params_load_bool(&p->js8_custom_on, name, i) ||
        params_load_int32(&p->js8_custom_hz, name, i) ||
        params_load_uint16(&p->js8_tx_freq, name, i);
}

/* MSG > CW's beacon (#71) */
static bool params_load_cw_beacon(params_t *p, const char *name, int32_t i) {
    return params_load_int32(&p->cw_qrss_hz[0], name, i) ||
        params_load_int32(&p->cw_qrss_hz[1], name, i) ||
        params_load_int32(&p->cw_bcn_start, name, i) ||
        params_load_uint8(&p->cw_bcn_until, name, i) ||
        params_load_uint16(&p->cw_bcn_sends, name, i) ||
        params_load_int32(&p->cw_bcn_end, name, i);
}

static bool params_load_float(params_float_t *var, const char *name, float x) {
    if (strcmp(name, var->name) == 0) {
        var->x = x;
        return true;
    }

    return false;
}

static bool params_load_str(params_str_t *var, const char *name, const char *x) {
    if (strcmp(name, var->name) == 0) {
        strncpy(var->x, x, sizeof(var->x) - 1);
        return true;
    }

    return false;
}

static bool params_load() {
    sqlite3_stmt    *stmt;
    int             rc;

    rc = sqlite3_prepare_v2(db, "SELECT * FROM params", -1, &stmt, 0);

    if (rc != SQLITE_OK) {
        return false;
    }

    /* Rows until the end or a failed read (a damaged page): "!= SQLITE_DONE" went on past the error, with NULL columns */
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const char      *name = sqlite3_column_text(stmt, 0);
        const float     f = sqlite3_column_double(stmt, 1);
        const int32_t   i = sqlite3_column_int(stmt, 1);
        const int64_t   l = sqlite3_column_int64(stmt, 1);
        const char      *t = sqlite3_column_text(stmt, 1);

        if (!name) {
            continue;
        }
        if (strcmp(name, "cw_encoder_period") == 0) {
            params.cw_encoder_period = i;
        } else if (strcmp(name, "voice_msg_period") == 0) {
            params.voice_msg_period = i;
        } else if (strcmp(name, "rtty_rate") == 0) {
            params.rtty_rate = i;
        } else if (strcmp(name, "rtty_shift") == 0) {
            params.rtty_shift = i;
        } else if (strcmp(name, "rtty_center") == 0) {
            params.rtty_center = i;
        } else if (strcmp(name, "rtty_reverse") == 0) {
            params.rtty_reverse = i;
        } else if (strcmp(name, "brightness_normal") == 0) {
            params.brightness_normal = i;
        } else if (strcmp(name, "brightness_idle") == 0) {
            params.brightness_idle = i;
        } else if (strcmp(name, "brightness_timeout") == 0) {
            params.brightness_timeout = i;
        } else if (strcmp(name, "screen_off_min") == 0) {
            params.screen_off_min = i;
        } else if (strcmp(name, "screen_off_always") == 0) {
            params.screen_off_always = i != 0;
        } else if (strcmp(name, "brightness_buttons") == 0) {
            params.brightness_buttons = i;
        } else if (strcmp(name, "line_in") == 0) {
            params.line_in = i;
        } else if (strcmp(name, "line_out") == 0) {
            params.line_out = i;
        } else if (strcmp(name, "clock_view") == 0) {
            params.clock_view = i;
        } else if (strcmp(name, "clock_time_timeout") == 0) {
            params.clock_time_timeout = i;
        } else if (strcmp(name, "clock_power_timeout") == 0) {
            params.clock_power_timeout = i;
        } else if (strcmp(name, "clock_tx_timeout") == 0) {
            params.clock_tx_timeout = i;
        } else if (strcmp(name, "long_gen") == 0) {
            params.long_gen = i;
        } else if (strcmp(name, "long_app") == 0) {
            params.long_app = i;
        } else if (strcmp(name, "long_key") == 0) {
            params.long_key = i;
        } else if (strcmp(name, "long_msg") == 0) {
            params.long_msg = i;
        } else if (strcmp(name, "long_dfn") == 0) {
            params.long_dfn = i;
        } else if (strcmp(name, "long_dfl") == 0) {
            params.long_dfl = i;
        } else if (strcmp(name, "long_fst") == 0) {
            params.long_fst = i;
        } else if (strcmp(name, "press_f1") == 0) {
            params.press_f1 = i;
        } else if (strcmp(name, "press_f2") == 0) {
            params.press_f2 = i;
        } else if (strcmp(name, "press_f3") == 0) {
            params.press_f3 = i;
        } else if (strcmp(name, "long_f1") == 0) {
            params.long_f1 = i;
        } else if (strcmp(name, "long_f2") == 0) {
            params.long_f2 = i;
        } else if (strcmp(name, "long_f3") == 0) {
            params.long_f3 = i;
        }

        if (params_load_float(&params.play_gain_db_f, name, f)) continue;
        if (params_load_float(&params.rec_gain_db_f, name, f)) continue;

        if (params_load_uint8(&params.charger, name, i)) continue;
        if (params_load_uint8(&params.screen_saver, name, i)) continue;
        if (params_load_uint16(&params.screen_saver_min, name, i)) continue;
        if (params_load_uint8(&params.screen_saver_speed, name, i)) continue;
        if (params_load_bool(&params.mag_freq, name, i)) continue;
        if (params_load_bool(&params.icon_menus, name, i)) continue;
        if (params_load_js8(&params, name, i)) continue;
        if (params_load_cw_beacon(&params, name, i)) continue;
        if (params_load_bool(&params.rtty_mark, name, i)) continue;
        if (params_load_bool(&params.sstv_denoise, name, i)) continue;
        if (params_load_bool(&params.sstv_reply_rx, name, i)) continue;
        if (params_load_uint8(&params.sstv_tx_mode, name, i)) continue;
        if (params_load_uint8(&params.aero_area, name, i)) continue;
        if (params_load_uint8(&params.cb_plan, name, i)) continue;
        if (params_load_uint8(&params.cb_mode, name, i)) continue;
        if (params_load_bool(&params.cb_knob, name, i)) continue;
        if (params_load_bool(&params.ft8_custom_on, name, i)) continue;
        if (params_load_int32(&params.ft8_custom_hz, name, i)) continue;
        if (params_load_bool(&params.mag_info, name, i)) continue;
        if (params_load_bool(&params.mag_alc, name, i)) continue;
        if (params_load_bool(&params.clock_12h, name, i)) continue;
        if (params_load_uint8(&params.spectrum_beta, name, i)) continue;
        if (params_load_uint8(&params.spectrum_peak_hold, name, i)) continue;
        if (params_load_uint8(&params.spectrum_peak_speed, name, i)) continue;
        if (params_load_bool(&params.spectrum_filled, name, i)) continue;
        if (params_load_bool(&params.spectrum_peak, name, i)) continue;
        if (params_load_bool(&params.waterfall_smooth_scroll, name, i)) continue;
        if (params_load_bool(&params.waterfall_center_line, name, i)) continue;
        if (params_load_bool(&params.waterfall_zoom, name, i)) continue;
        if (params_load_bool(&params.spmode, name, i)) continue;
        if (params_load_float(&params.ft8_output_gain_offset, name, f)) continue;
        if (params_load_str(&params.ft8_output_gain_base, name, t)) continue;
        if (params_load_str(&params.ft8_cq_modifier, name, t)) continue;

        if (params_load_uint8(&params.freq_accel, name, i)) continue;
        if (params_load_uint8(&params.screen_rec_split, name, i)) continue;

        if (params_load_uint16(&params.ft8_tx_freq, name, i)) continue;

        if (params_load_str(&params.qth, name, t)) continue;

        if (params_load_str(&params.callsign, name, t)) continue;
        if (params_load_str(&params.theme_name, name, t)) continue;
        if (params_load_str(&params.language, name, t)) continue;
        if (params_load_bool(&params.wifi_enabled, name, i)) continue;
        if (params_load_bool(&params.base_daily_check, name, i)) continue;
        if (params_load_uint8(&params.theme, name, i)) continue;
        if (params_load_uint8(&params.font, name, i)) continue;
    }

    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

static void params_save_bool(params_bool_t *var) {
    if (var->dirty) {
        params_write_int(var->name, var->x, &var->dirty);
    }
}

static void params_save_uint8(params_uint8_t *var) {
    if (var->dirty) {
        params_write_int(var->name, var->x, &var->dirty);
    }
}

static void params_save_uint16(params_uint16_t *var) {
    if (var->dirty) {
        params_write_int(var->name, var->x, &var->dirty);
    }
}

static void params_save_int32(params_int32_t *p) {
    if (p->dirty)
        params_write_int(p->name, p->x, &p->dirty);
}

static void params_save_js8(params_t *p) {
    params_save_bool(&p->js8_hold_offset);
    params_save_bool(&p->js8_auto);
    params_save_bool(&p->js8_hb);
    params_save_bool(&p->js8_hb_ack);
    params_save_bool(&p->js8_relay);
    params_save_uint16(&p->js8_hb_interval);
    params_save_uint16(&p->js8_cq_interval);
    params_save_bool(&p->js8_log_prompt);
    params_save_uint8(&p->js8_log_activation);
    params_save_uint8(&p->js8_alerts);
    params_save_uint8(&p->js8_speed);
    params_save_bool(&p->js8_rx_all);
    params_save_bool(&p->js8_text_large);
    params_save_bool(&p->js8_ghostnet);
    params_save_bool(&p->js8_custom_on);
    params_save_int32(&p->js8_custom_hz);
    params_save_uint16(&p->js8_tx_freq);
}

static void params_save_cw_beacon(params_t *p) {
    params_save_int32(&p->cw_qrss_hz[0]);
    params_save_int32(&p->cw_qrss_hz[1]);
    params_save_int32(&p->cw_bcn_start);
    params_save_uint8(&p->cw_bcn_until);
    params_save_uint16(&p->cw_bcn_sends);
    params_save_int32(&p->cw_bcn_end);
}

static void params_save_float(params_float_t *var) {
    if (var->dirty) {
        params_write_float(var->name, var->x, &var->dirty);
    }
}

static void params_save_str(params_str_t *var) {
    if (var->dirty) {
        params_write_text(var->name, var->x, &var->dirty);
    }
}

/* False: not everything is on the card; the dirty flags say what, the next save tries again */
static bool params_save() {
    params_write_begin();

    if (params.dirty.cw_encoder_period)     params_write_int("cw_encoder_period", params.cw_encoder_period, &params.dirty.cw_encoder_period);
    if (params.dirty.voice_msg_period)      params_write_int("voice_msg_period", params.voice_msg_period, &params.dirty.voice_msg_period);

    if (params.dirty.rtty_rate)             params_write_int("rtty_rate", params.rtty_rate, &params.dirty.rtty_rate);
    if (params.dirty.rtty_shift)            params_write_int("rtty_shift", params.rtty_shift, &params.dirty.rtty_shift);
    if (params.dirty.rtty_center)           params_write_int("rtty_center", params.rtty_center, &params.dirty.rtty_center);
    if (params.dirty.rtty_reverse)          params_write_int("rtty_reverse", params.rtty_reverse, &params.dirty.rtty_reverse);

    if (params.dirty.line_in)               params_write_int("line_in", params.line_in, &params.dirty.line_in);
    if (params.dirty.line_out)              params_write_int("line_out", params.line_out, &params.dirty.line_out);

    if (params.dirty.brightness_normal)     params_write_int("brightness_normal", params.brightness_normal, &params.dirty.brightness_normal);
    if (params.dirty.brightness_idle)       params_write_int("brightness_idle", params.brightness_idle, &params.dirty.brightness_idle);
    if (params.dirty.brightness_timeout)    params_write_int("brightness_timeout", params.brightness_timeout, &params.dirty.brightness_timeout);
    if (params.dirty.screen_off_min)        params_write_int("screen_off_min", params.screen_off_min, &params.dirty.screen_off_min);
    if (params.dirty.screen_off_always)     params_write_int("screen_off_always", params.screen_off_always, &params.dirty.screen_off_always);
    if (params.dirty.brightness_buttons)    params_write_int("brightness_buttons", params.brightness_buttons, &params.dirty.brightness_buttons);

    if (params.dirty.clock_view)            params_write_int("clock_view", params.clock_view, &params.dirty.clock_view);
    if (params.dirty.clock_time_timeout)    params_write_int("clock_time_timeout", params.clock_time_timeout, &params.dirty.clock_time_timeout);
    if (params.dirty.clock_power_timeout)   params_write_int("clock_power_timeout", params.clock_power_timeout, &params.dirty.clock_power_timeout);
    if (params.dirty.clock_tx_timeout)      params_write_int("clock_tx_timeout", params.clock_tx_timeout, &params.dirty.clock_tx_timeout);

    if (params.dirty.long_gen)              params_write_int("long_gen", params.long_gen, &params.dirty.long_gen);
    if (params.dirty.long_app)              params_write_int("long_app", params.long_app, &params.dirty.long_app);
    if (params.dirty.long_key)              params_write_int("long_key", params.long_key, &params.dirty.long_key);
    if (params.dirty.long_msg)              params_write_int("long_msg", params.long_msg, &params.dirty.long_msg);
    if (params.dirty.long_dfn)              params_write_int("long_dfn", params.long_dfn, &params.dirty.long_dfn);
    if (params.dirty.long_dfl)              params_write_int("long_dfl", params.long_dfl, &params.dirty.long_dfl);
    if (params.dirty.long_fst)              params_write_int("long_fst", params.long_fst, &params.dirty.long_fst);

    if (params.dirty.press_f1)              params_write_int("press_f1", params.press_f1, &params.dirty.press_f1);
    if (params.dirty.press_f2)              params_write_int("press_f2", params.press_f2, &params.dirty.press_f2);
    if (params.dirty.press_f3)              params_write_int("press_f3", params.press_f3, &params.dirty.press_f3);
    if (params.dirty.long_f1)               params_write_int("long_f1", params.long_f1, &params.dirty.long_f1);
    if (params.dirty.long_f2)               params_write_int("long_f2", params.long_f2, &params.dirty.long_f2);
    if (params.dirty.long_f3)               params_write_int("long_f3", params.long_f3, &params.dirty.long_f3);

    params_save_float(&params.play_gain_db_f);
    params_save_float(&params.rec_gain_db_f);

    params_save_uint8(&params.freq_accel);
    params_save_uint8(&params.screen_rec_split);

    params_save_uint16(&params.ft8_tx_freq);

    params_save_uint8(&params.charger);
    params_save_uint8(&params.screen_saver);
    params_save_uint16(&params.screen_saver_min);
    params_save_uint8(&params.screen_saver_speed);
    params_save_bool(&params.mag_freq);
    params_save_bool(&params.icon_menus);
    params_save_js8(&params);
    params_save_cw_beacon(&params);
    params_save_bool(&params.rtty_mark);
    params_save_bool(&params.sstv_denoise);
    params_save_bool(&params.sstv_reply_rx);
    params_save_uint8(&params.sstv_tx_mode);
    params_save_uint8(&params.aero_area);
    params_save_uint8(&params.cb_plan);
    params_save_uint8(&params.cb_mode);
    params_save_bool(&params.cb_knob);
    params_save_bool(&params.ft8_custom_on);
    params_save_int32(&params.ft8_custom_hz);
    params_save_bool(&params.mag_info);
    params_save_bool(&params.mag_alc);
    params_save_bool(&params.clock_12h);
    params_save_uint8(&params.spectrum_beta);
    params_save_uint8(&params.spectrum_peak_hold);
    params_save_uint8(&params.spectrum_peak_speed);
    params_save_bool(&params.spectrum_filled);
    params_save_bool(&params.spectrum_peak);
    params_save_bool(&params.waterfall_smooth_scroll);
    params_save_bool(&params.waterfall_center_line);
    params_save_bool(&params.waterfall_zoom);
    params_save_bool(&params.spmode);
    params_save_float(&params.ft8_output_gain_offset);
    params_save_str(&params.ft8_output_gain_base);
    params_save_str(&params.ft8_cq_modifier);

    params_save_str(&params.qth);
    params_save_str(&params.callsign);
    params_save_str(&params.theme_name);
    params_save_str(&params.language);
    params_save_bool(&params.wifi_enabled);
    params_save_bool(&params.base_daily_check);
    params_save_uint8(&params.theme);
    params_save_uint8(&params.font);

    return params_write_commit();
}

/* * */

static void * params_thread(void *arg) {
    int fails = 0;      /* saves in a row that did not get through: the card may be gone */

    while (true) {
        pthread_mutex_lock(&params_mux);
        if (params_ready_to_save()) {
            if (params_save()) {
                if (fails) LV_LOG_USER("Settings saved again after %d failed saves", fails);
                fails = 0;
            } else {
                if (fails == 0) LV_LOG_ERROR("Settings not saved: kept to try again");
                fails++;
                params_save_again();
            }
        }
        pthread_mutex_unlock(&params_mux);
        usleep(fails ? 5000000 : 100000);   /* a failing card is not hammered */
    }
    return NULL;
}

/* Save now, before the GUI restarts itself or the radio goes off. Nothing without a settings database (none opened,
 * or closed again when the settings did not load): its statements would run on none */
void params_flush() {
    if (!db) {
        return;
    }
    pthread_mutex_lock(&params_mux);
    params_save();
    pthread_mutex_unlock(&params_mux);
}

void params_init() {
    int rc;
    if (database_init()) {      /* cfg_db_init with it: the new cfg statements */
        // Init the new SettingsManager-backed C-API: loads global/band/mode
        // params into cfg_sm and fills the cfg_* handles (Stage 1 migration).
        cfg_api_init(NULL);

        // Background deferred-save thread for the new params (Idle until the
        // consumers begin writing through the new API).
        cfg_api_start_flush_thread();

        if (!params_load()) {
            LV_LOG_ERROR("Load params");
            sqlite3_close(db);
            db = NULL;
        }

    } else {
        LV_LOG_ERROR("Open params.db");
    }

    pthread_t thread;

    pthread_create(&thread, NULL, params_thread, NULL);
    pthread_detach(thread);
}

void params_msg_cw_load() {
    sqlite3_stmt    *stmt;
    int             rc;

    rc = sqlite3_prepare_v2(db, "SELECT id,val FROM msg_cw", -1, &stmt, 0);

    if (rc != SQLITE_OK) {
        return;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        int         id = sqlite3_column_int(stmt, 0);
        const char  *val = sqlite3_column_text(stmt, 1);

        dialog_msg_cw_append(id, val);
    }

    sqlite3_finalize(stmt);
}

int params_msg_cw_list(char (*out)[PARAMS_MSG_CW_LEN], int max) {
    sqlite3_stmt *stmt;
    int           n = 0;

    if (sqlite3_prepare_v2(db, "SELECT val FROM msg_cw ORDER BY id", -1, &stmt, 0) != SQLITE_OK) {
        return 0;
    }
    while (n < max && sqlite3_step(stmt) == SQLITE_ROW) {
        const char *val = (const char *)sqlite3_column_text(stmt, 0);
        snprintf(out[n++], PARAMS_MSG_CW_LEN, "%s", val ? val : "");
    }
    sqlite3_finalize(stmt);
    return n;
}

void params_msg_cw_new(const char *val) {
    sqlite3_stmt    *stmt;
    int             rc;

    rc = sqlite3_prepare_v2(db, "INSERT INTO msg_cw (val) VALUES(?)", -1, &stmt, 0);

    if (rc != SQLITE_OK) {
        return;
    }

    sqlite3_bind_text(stmt, 1, val, strlen(val), 0);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    dialog_msg_cw_append(sqlite3_last_insert_rowid(db), val);
}

void params_msg_cw_edit(uint32_t id, const char *val) {
    sqlite3_stmt    *stmt;
    int             rc;

    rc = sqlite3_prepare_v2(db, "UPDATE msg_cw SET val = ? WHERE id = ?", -1, &stmt, 0);

    if (rc != SQLITE_OK) {
        return;
    }

    sqlite3_bind_text(stmt, 1, val, strlen(val), 0);
    sqlite3_bind_int(stmt, 2, id);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

void params_msg_cw_delete(uint32_t id) {
    sqlite3_stmt    *stmt;
    int             rc;

    rc = sqlite3_prepare_v2(db, "DELETE FROM msg_cw WHERE id = ?", -1, &stmt, 0);

    if (rc != SQLITE_OK) {
        return;
    }

    sqlite3_bind_int(stmt, 1, id);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

void params_bool_set(params_bool_t *var, bool x) {
    params_lock();
    var->x = x;
    params_unlock(&var->dirty);
}

void params_uint8_set(params_uint8_t *var, uint8_t x) {
    params_lock();
    var->x = x;
    params_unlock(&var->dirty);
}

void params_uint16_set(params_uint16_t *var, uint16_t x) {
    params_lock();
    var->x = x;
    params_unlock(&var->dirty);
}

void params_int32_set(params_int32_t *p, int32_t value) {
    params_lock(); p->x = value; params_unlock(&p->dirty);
}

void params_float_set(params_float_t *var, float x) {
    params_lock();
    var->x = x;
    params_unlock(&var->dirty);
}

void params_str_set(params_str_t *var, const char *x) {
    params_lock();
    strncpy(var->x, x, sizeof(var->x) - 1);
    params_unlock(&var->dirty);
}

inline char * params_key_mode_str_get(radio_key_mode_t val) {
    switch (val) {
        case radio_key_manual:
            return "Manual";
        case radio_key_auto_left:
            return "Auto-L";
        case radio_key_auto_right:
            return "Auto-R";
    }
}

inline char * params_iambic_mode_str_ger(radio_iambic_mode_t val) {
    switch (val) {
        case radio_iambic_a:
            return "A";
        case radio_iambic_b:
            return "B";
        case radio_iambic_ultimatic:
            return "Ultimatic";
    }
}

inline char *params_comp_str_get(uint8_t comp) {
    static char buf[8];
    if (comp == 1) {
        return "1:1 (Off)";
    }
    sprintf(buf, "%d:1", comp);
    return buf;
}
