/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include <ft8lib/constants.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "../radio.h"
#include "../clock.h"
#include "common.h"
#include "types.h"

typedef enum {
    BUTTONS_DARK = 0,
    BUTTONS_LIGHT,
    BUTTONS_TEMPORARILY
} buttons_light_t;

typedef enum {
    ACTION_NONE = 0,
    ACTION_SCREENSHOT,
    ACTION_RECORDER,
    ACTION_MUTE,
    ACTION_STEP_UP,
    ACTION_STEP_DOWN,
    ACTION_VOICE_MODE,  /* speech mode: screen off only, always, off (voice_change_mode) */
    ACTION_BAT_INFO,    /* unused (spoken battery info removed) */
    ACTION_NR_TOGGLE,
    ACTION_NB_TOGGLE,
    ACTION_WF_MODE,     /* appended: waterfall Centered/Fixed toggle */
    ACTION_SCREEN_REC,  /* appended after WF_MODE: screen + audio recording on/off */
    ACTION_ATT_TOGGLE,  /* appended after SCREEN_REC */
    ACTION_PRE_TOGGLE,
    ACTION_ATU_TOGGLE,  /* appended after PRE_TOGGLE */
    ACTION_ATU_TUNE,    /* start a tuning cycle: transmits a carrier */
    ACTION_EXT_TUNE,    /* appended after ATU_TUNE: TUNE for an external tuner, on or off (ext_tune.h) */
    ACTION_FREQ_LOCK,   /* appended after EXT_TUNE: the user's frequency lock on or off, as the X6100's LOCK key */
    ACTION_WF_3D,       /* appended after FREQ_LOCK: the 3D waterfall on or off */
    ACTION_CW_DECODER,  /* appended after WF_3D: the CW decoder on or off (#196) */
    ACTION_CW_ZAP,      /* the CW ZAP button's: onto the signal the CW Tuner hears (#196) */
    ACTION_SWL_PANEL,   /* appended after CW_ZAP: the SWL panel, again the next station, as the X6100 mic's GENE (#155) */
    ACTION_SWL_SAVE,    /* the station the SWL panel shows saved as a channel, as the X6100 mic's NW (#155) */
    ACTION_WF_FULL,     /* appended after SWL_SAVE: the waterfall over the whole main screen, or back (#302) */
    ACTION_CHARGER,     /* 24, appended after WF_FULL: the Charger setting to its next state, Off, On, Shadow (#276) */

    ACTION_APP_RTTY = 100,
    ACTION_APP_FT8,
    ACTION_APP_SWRSCAN,
    ACTION_APP_GPS,
    ACTION_APP_SETTINGS,
    ACTION_APP_RECORDER,
    ACTION_APP_QTH,
    ACTION_APP_CALLSIGN,
    ACTION_APP_WIFI,
    ACTION_APP_WEFAX, ACTION_APP_NAVTEX, ACTION_APP_JS8,  /* from JS8 on, appended: the values are stored in settings */
    ACTION_APP_SSTV,    /* appended after JS8 */
    ACTION_APP_CLUSTER, /* appended after SSTV */
    ACTION_APP_MODES,   /* appended after CLUSTER */
    ACTION_APP_CWTRAINER, /* appended after MODES */
    ACTION_APP_WSPR,    /* appended after CWTRAINER */
    ACTION_APP_CW_KBD,  /* appended after WSPR */
    ACTION_APP_FIELD, /* appended after CW_KBD: Field Ops (POTA/SOTA) */
    ACTION_APP_BANDS, /* appended after FIELD: the band overview of Field Ops alone */
    ACTION_APP_SNAKE, /* appended after BANDS: the hidden game (long press on APP > GPS) */
    ACTION_APP_PSK,     /* 121, appended after SNAKE: PSK31/PSK63 (upstream's 114/115 are MODES/CWTRAINER here) */
    ACTION_APP_OLIVIA,  /* 122 */
    ACTION_APP_JTTY,    /* 123, appended after OLIVIA */
    ACTION_APP_CHANNELS, /* 124: the CHANNELS window, as the hand mic V/M key */
    ACTION_APP_BIRDIE,   /* 125: Birdie Cal */
    ACTION_APP_PROPAGATION, /* 126: band conditions and the NCDXF beacons */
    ACTION_APP_SCAN,     /* 127: Scanner */
    ACTION_APP_FREEDV,   /* 128: RADE (FreeDV) */
    ACTION_APP_FIRST_START, /* 129: the first-start guide (first_start.c), from Settings > General; no key gets it */
    ACTION_APP_MAIL,     /* 130: Winlink mail on the radio (#294) */
    ACTION_APP_XOTA,     /* 131: xOTA Hunter */
    ACTION_APP_CW_CONSOLE, /* 132: the CW Console (dialog_cw_console.c) */
    ACTION_APP_SWL,     /* 133: the broadcast timetable, separate from the nearby SWL panel */
    ACTION_APP_HELL,    /* 134: plain Feld Hell */
    ACTION_APP_ALE,     /* 135: 2G ALE (dialog_ale.c) */

    /* The CX8ANM edition's numbers (condoruy's fork), so a key given one of its apps there opens it here as well */
    ACTION_APP_METEO = 200,   /* Weather (dialog_meteo.c) */
    ACTION_APP_IRADIO = 201,  /* Internet radio (dialog_iradio.c) */
    ACTION_APP_ZELLO = 202,   /* Zello (dialog_zello.c) */
    ACTION_APP_FLIGHTS = 203, /* Flights */
    ACTION_APP_AERO = 204,  /* HF Air Band */
    ACTION_APP_CB = 205,    /* CB */
    ACTION_APP_SVX = 206,   /* SVXConnect (dialog_svx.c) */
    ACTION_APP_DMR = 207,   /* DMR (dialog_dmr.c); the CX8ANM edition's is 206, SVXConnect's here */
    ACTION_APP_HFDL = 208,  /* HF data link */
    ACTION_APP_DV = 209,    /* D-Star/Fusion */
    ACTION_APP_ALLSTAR = 210,
    ACTION_APP_ECHOLINK = 211,
} press_action_t;

typedef enum {
    FREQ_ACCEL_NONE = 0,
    FREQ_ACCEL_LITE,
    FREQ_ACCEL_STRONG,
} freq_accel_t;

/* Themes */
typedef enum {
    THEME_SIMPLE,
    THEME_LEGACY,
    THEME_OUTDOOR,
    THEME_CLASSIC,
} themes_t;


/* Params */

typedef struct {
    /* LCD */

    int16_t             brightness_normal;
    int16_t             brightness_idle;
    uint16_t            brightness_timeout; /* seconds */
    uint16_t            screen_off_min;     /* the screen blanked after this long without use, minutes, 0 never */
    bool                screen_off_always;  /* the screen stays dark: a radio run from the knob or a browser */
    params_uint8_t      screen_saver;       /* SCREEN_SAVER_* (screen_idle.h) after screen_saver_min, until a use */
    params_uint16_t     screen_saver_min;   /* minutes without a key, a knob or TX */
    params_uint8_t      screen_saver_speed; /* SAVER_SPEED_* (screen_idle.h): the Matrix rain's */
    buttons_light_t     brightness_buttons;

    /* radio */

    params_uint8_t      charger;
    uint16_t            bias_drive;
    uint16_t            bias_final;
    uint8_t             line_in;
    uint8_t             line_out;
    params_bool_t       spmode;
    params_uint8_t      freq_accel;
    params_uint8_t      screen_rec_split;   /* file length: 60, 45, 30, 15, 5 min */

    /* main screen */

    params_uint8_t      spectrum_beta;
    params_bool_t       spectrum_peak;
    params_uint8_t      spectrum_peak_hold;
    params_uint8_t      spectrum_peak_speed;
    params_bool_t       spectrum_filled;
    params_bool_t       waterfall_smooth_scroll;
    params_bool_t       waterfall_center_line;
    params_bool_t       waterfall_zoom;
    params_bool_t       mag_freq;
    params_bool_t       icon_menus;         /* APP, Modes and the Settings rail as icons */
    params_bool_t       mag_info;
    params_bool_t       mag_alc;
    params_bool_t       clock_12h;      /* the clock at the top right as 1:05 PM, not 13:05 (#54) */
    clock_view_t        clock_view;
    uint8_t             clock_time_timeout;     /* seconds */
    uint8_t             clock_power_timeout;    /* seconds */
    uint8_t             clock_tx_timeout;       /* seconds */

    /* Msg */

    uint16_t            cw_encoder_period;  /* seconds */
    uint16_t            voice_msg_period;   /* seconds */
    params_int32_t      cw_qrss_hz[2];      /* MSG > CW QRSS on 30 m and 80 m (cw_beacon.h): the frequency chosen, Hz,
                                             * 0 the band's own */
    params_int32_t      cw_bcn_start;       /* MSG > CW beacon's schedule (bcn_sched_t): start minute, -1 at once */
    params_uint8_t      cw_bcn_until;       /* bcn_until_t */
    params_uint16_t     cw_bcn_sends;
    params_int32_t      cw_bcn_end;         /* end minute, -1 none chosen yet */

    /* RTTY */

    uint16_t            rtty_center;
    uint16_t            rtty_shift;
    uint32_t            rtty_rate;
    bool                rtty_reverse;
    uint8_t             rtty_bits;
    float               rtty_snr;
    params_bool_t       rtty_mark;          /* the dial is the mark's frequency while RTTY is open (#495), else the
                                             * carrier's */

    /* FT8 */

    params_uint16_t     ft8_tx_freq, js8_tx_freq;
    params_bool_t       js8_hold_offset, js8_auto, js8_hb, js8_hb_ack;
    params_bool_t       js8_relay;       /* relays (>) passed on, MSG TO: held for others, as JS8Call does */
    params_uint16_t     js8_hb_interval, js8_cq_interval;  /* minutes; auto CQ counts from the end of each CQ */
    params_bool_t       js8_log_prompt;  /* the log form offered when a QSO ends */
    params_uint8_t      js8_log_activation; /* activation logged: 0 none, 1 POTA, 2 SOTA */
    params_uint8_t      js8_alerts;      /* JS8_ALERT_* bits in js8_window.c */
    params_uint8_t      js8_speed;       /* the js8_speed_t sent at */
    params_bool_t       js8_rx_all;      /* every speed decoded, as JS8Call's multi-decoder */
    params_bool_t       js8_text_large;  /* the board's and the conversations' small texts one size larger (#345) */
    params_bool_t       js8_ghostnet;    /* band keys go through the GhostNet frequencies */
    params_bool_t       js8_custom_on;   /* on js8_custom_hz rather than a preset */
    params_int32_t      js8_custom_hz;   /* the last custom dial frequency, 0 none */
    params_bool_t       ft8_custom_on;   /* FT8/FT4/FT2 tuned to ft8_custom_hz, not a preset */
    params_int32_t      ft8_custom_hz;   /* last custom dial frequency, 0 = none */
    params_str_t        ft8_cq_modifier;
    params_bool_t       sstv_denoise;    /* clean received pictures, keep the original too */
    params_bool_t       sstv_reply_rx;   /* Reply and Replay in the mode of the last picture received (#230) */
    params_uint8_t      sstv_tx_mode;    /* sstv_mode_t TX Mode was set to last, 0 none yet (#229) */

    /* HF Air Band and CB (aero.h, cb.h) */
    params_uint8_t      aero_area;       /* aero_area_t + 1 the list shown, 0 the radio's region's */
    params_uint8_t      cb_plan;         /* cb_plan_t + 1, 0 the radio's region's */
    params_uint8_t      cb_mode;         /* cb_mode_t + 1 chosen with Mode, 0 the plan's own */
    params_bool_t       cb_knob;         /* the main knob steps the channels while the CB app is open */

    // FT8 gain offset for different radios/bands/modes
    params_float_t      ft8_output_gain_offset;
    params_str_t        ft8_output_gain_base;   /* X6200: the version of the base it was found on (tx_player.c) */

    /* Long press actions */

    uint8_t             long_gen;
    uint8_t             long_app;
    uint8_t             long_key;
    uint8_t             long_msg;
    uint8_t             long_dfn;
    uint8_t             long_dfl;
    uint8_t             long_fst;   /* the FST key held */

    /* HMic F1, F2 actions, and F3 (the X6200's H-22) */

    uint8_t             press_f1;
    uint8_t             press_f2;
    uint8_t             press_f3;
    uint8_t             long_f1;
    uint8_t             long_f2;
    uint8_t             long_f3;

    /* Audio play/rec */

    params_float_t      play_gain_db_f;
    params_float_t      rec_gain_db_f;

    params_str_t        qth;
    params_str_t        callsign;

    /* WiFi / BT */

    params_bool_t       wifi_enabled;

    /* X6200 base firmware */

    params_bool_t       base_daily_check;   /* xiegu.eu and our releases on GitHub looked at once a day for a newer
                                             * base (S99basecheck); off until the owner turns it on in Settings > Info */
    params_str_t        base_notice_skip;   /* the release of ours the start's notice is not to offer again
                                             * (base_notice_rule.h), "" none */

    /* Theme */

    params_uint8_t       theme;         /* old setting, replaced by theme_name */
    params_str_t         theme_name;    /* built-in theme or /mnt/themes/<name>.json */
    params_str_t         language;      /* the GUI's language: a language file's name (es, zh_CN), "" English (i18n.h) */
    params_uint8_t       font;

    /* durty flags */

    struct {
        bool    vol_modes;
        bool    mfk_modes;

        bool    brightness_normal;
        bool    brightness_idle;
        bool    brightness_timeout;
        bool    screen_off_min;
        bool    screen_off_always;
        bool    brightness_buttons;

        bool    mic;
        bool    hmic;
        bool    imic;
        bool    line_in;
        bool    line_out;
        bool    moni;

        bool    vox;
        bool    vox_ag;
        bool    vox_delay;
        bool    vox_gain;

        bool    clock_view;
        bool    clock_time_timeout;
        bool    clock_power_timeout;
        bool    clock_tx_timeout;

        bool    cw_encoder_period;
        bool    voice_msg_period;

        bool    rtty_center;
        bool    rtty_shift;
        bool    rtty_rate;
        bool    rtty_reverse;

        bool    long_gen;
        bool    long_app;
        bool    long_key;
        bool    long_msg;
        bool    long_dfn;
        bool    long_dfl;
        bool    long_fst;

        bool    press_f1;
        bool    press_f2;
        bool    press_f3;
        bool    long_f1;
        bool    long_f2;
        bool    long_f3;

    } dirty;
} params_t;


extern params_t params;

void params_init();
void params_flush();

void params_bool_set(params_bool_t *var, bool x);
void params_uint8_set(params_uint8_t *var, uint8_t x);
void params_uint16_set(params_uint16_t *var, uint16_t x);
void params_int32_set(params_int32_t *p, int32_t value);
void params_str_set(params_str_t *var, const char *x);
void params_float_set(params_float_t *var, float x);

void params_msg_cw_load();
/* The MSG > CW texts in their order (the web page writes them too), at most max */
#define PARAMS_MSG_CW_LEN 65
int params_msg_cw_list(char (*out)[PARAMS_MSG_CW_LEN], int max);
void params_msg_cw_new(const char *val);
void params_msg_cw_edit(uint32_t id, const char *val);
void params_msg_cw_delete(uint32_t id);

char *params_key_mode_str_get(radio_key_mode_t val);

char *params_iambic_mode_str_ger(radio_iambic_mode_t val);
char *params_comp_str_get(uint8_t comp);


#ifdef __cplusplus
}
#endif
