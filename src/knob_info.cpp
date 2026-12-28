/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY
 */

/* The two lines over the buttons that say what VOL and MFK control and its value (Settings >
 * Knob info). The name is bright while the knob chooses the control, the value while it
 * changes the value. */

#include "knob_info.h"

#include "button_bar.h"
#include "cluster/client.h"
#include "cluster_column.h"
#include "mfk_control.h"
#include "radio_controls.h"
#include "vol_control.h"
#include "voice.h"

#include "cfg/settings_manager.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

extern "C" {
#include "gui_styles.h"
#include "msg_box.h"
#include "screen_idle.h"
#include "screen_light.h"
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
}

#define LINE_H 26
#define LEFT   2

/* A control as the label shows it: its name and its value now */
struct Knob {
    const char                   *name;
    Subject                      *subj;     /* nullptr: the cluster column (controls.cpp refreshes it) */
    std::function<std::string()>  value;
};

static Knob num(const char *name, SubjectT<int32_t> &s) {
    return {name, &s, [&s] { return std::to_string(s.get()); }};
}

static Knob num(const char *name, SubjectT<float> &s) {
    return {name, &s, [&s] {
        char buf[16];

        snprintf(buf, sizeof(buf), "%0.1f", s.get());
        return std::string(buf);
    }};
}

static Knob pick(const char *name, SubjectT<int32_t> &s, std::vector<std::string> names) {
    return {name, &s, [&s, names] {
        int32_t v = s.get();

        return v >= 0 && (size_t)v < names.size() ? names[v] : std::string("Unknown");
    }};
}

static Knob on_off(const char *name, SubjectT<int32_t> &s) {
    return pick(name, s, {"Off", "On"});
}

/* The controls of the app knobs (RTTY, WEFAX) have none: those apps show their own */
static const std::map<int, Knob> knobs = {
    {CTRL_VOL, num("Volume", cfg_sm.p_volume)},
    {CTRL_SQL, num("Voice SQL", cfg_sm.p_squelch)},
    {CTRL_RFG, num("RF gain", cfg_sm.p_rfgain)},
    {CTRL_FILTER_LOW, num("Filter low", cfg_sm.cp_cur_filter_low)},
    {CTRL_FILTER_HIGH, num("Filter high", cfg_sm.cp_cur_filter_high)},
    {CTRL_FILTER_BW, num("Filter bw", cfg_sm.cp_cur_filter_bw)},
    {CTRL_PWR, num("Power", cfg_sm.p_pwr)},
    {CTRL_MONI, num("Moni level", cfg_sm.p_moni)},
    {CTRL_BRIGHTNESS, {"Brightness", &cfg_sm.s_brightness, [] { return std::string(backlight_normal_text()); }}},
    {CTRL_SPECTRUM_FACTOR, {"Zoom", &cfg_sm.p_mode_zoom, [] {
        int32_t z = cfg_sm.p_mode_zoom.get();
        return zoom_wide(z) ? std::to_string(zoom_span_hz(z) / 1000) + " kHz" : std::to_string(z);
    }}},
    {CTRL_COMP, {"Compressor", &cfg_sm.p_comp, [] { return std::string(params_comp_str_get(cfg_sm.p_comp.get())); }}},
    {CTRL_VOX_ON, on_off("VOX", cfg_sm.p_vox_en)},
    {CTRL_RIT, num("RIT", cfg_sm.p_rit)},
    {CTRL_XIT, num("XIT", cfg_sm.p_xit)},
    {CTRL_IF_SHIFT, num("IF shift", cfg_sm.p_band_if_shift)},
    {CTRL_WF_REF, num("WF ref", cfg_sm.p_waterfall_ref)},
    {CTRL_WF_MODE, pick("WF mode", cfg_sm.p_wf_mode, {"Centered", "Fixed"})},
    {CTRL_WF_3D, on_off("WF 3D", cfg_sm.p_wf_3d)},
    {CTRL_WF_3D_DEPTH, num("3D depth", cfg_sm.p_wf_3d_depth)},
    {CTRL_WF_3D_TILT, num("3D tilt", cfg_sm.p_wf_3d_tilt)},
    {CTRL_WF_3D_FLOOR, num("3D floor", cfg_sm.p_wf_3d_floor)},
    {CTRL_CLUSTER, {"Cluster", nullptr, [] { return std::string(cluster_column_move(0)); }}},
    {CTRL_CLUSTER_ORDER, pick("Cluster order", cfg_sm.p_cluster_order, {"Freq", "Time"})},
    {CTRL_CLUSTER_BANDS, pick("Cluster bands", cfg_sm.p_cluster_all_bands, {"Band", "All"})},
    {CTRL_CLUSTER_MODES, {"Cluster modes", nullptr, [] {
        uint8_t m = cluster_filter()->modes;
        return std::string(m == CLUSTER_FM_ALL ? "All" : m == CLUSTER_FM_CW ? "CW" : m == CLUSTER_FM_SSB ? "SSB"
                           : m == CLUSTER_FM_DIG ? "DIG" : m == (CLUSTER_FM_CW | CLUSTER_FM_DIG) ? "CW+DIG" : "Some");
    }}},

    {CTRL_AGC, pick("AGC", cfg_sm.cp_cur_agc, {"Off", "Slow", "Fast", "Auto"})},
    {CTRL_PRE, on_off("PRE", cfg_sm.cp_cur_pre)},
    {CTRL_ATT, on_off("ATT", cfg_sm.cp_cur_att)},
    {CTRL_ATU, on_off("ATU", cfg_sm.p_atu_enabled)},
    {CTRL_STEP, {"Step", &cfg_sm.p_mode_freq_step,
                 [] {
                     char st[16];

                     return std::string(cfg_freq_step_text(cfg_sm.p_mode_freq_step.get(), st, sizeof(st)));
                 }}},

    {CTRL_DNF, on_off("Notch filter", cfg_sm.p_dnf)},
    {CTRL_DNF_CENTER, num("DNF center", cfg_sm.p_dnf_center)},
    {CTRL_DNF_WIDTH, num("DNF width", cfg_sm.p_dnf_width)},
    {CTRL_DNF_AUTO, on_off("DNF auto", cfg_sm.p_dnf_auto)},
    {CTRL_NB, on_off("Noise blanker", cfg_sm.p_nb)},
    {CTRL_NB_LEVEL, num("NB level", cfg_sm.p_nb_level)},
    {CTRL_NB_WIDTH, num("NB width", cfg_sm.p_nb_width)},
    {CTRL_NR, on_off("Noise reduction", cfg_sm.p_nr)},
    {CTRL_NR_LEVEL, num("NR level", cfg_sm.p_nr_level)},

    {CTRL_KEY_SPEED, num("Key speed", cfg_sm.p_key_speed)},
    {CTRL_KEY_TRAIN, on_off("Key train", cfg_sm.p_key_train)},
    {CTRL_KEY_MODE, pick("Key mode", cfg_sm.p_key_mode, {"Manual", "Auto-L", "Auto-R"})},
    {CTRL_IAMBIC_MODE, pick("Iambic mode", cfg_sm.cp_iambic_mode, {"A", "B", "Ultimatic"})},
    {CTRL_KEY_TONE, num("Key tone", cfg_sm.p_key_tone)},
    {CTRL_KEY_VOL, num("Key vol", cfg_sm.p_key_vol)},
    {CTRL_QSK_TIME, num("QSK time", cfg_sm.p_qsk_time)},
    {CTRL_KEY_RATIO, num("Key ratio", cfg_sm.p_key_ratio)},
    {CTRL_CW_DECODER, {"CW decoder", &cfg_sm.cp_cw_reader, [] { return std::string(controls_cw_decoder_text()); }}},
    {CTRL_CW_TUNE, on_off("CW tuner", cfg_sm.p_cw_tune)},
    {CTRL_CW_DECODER_SNR, num("CW decoded snr", cfg_sm.p_cw_decoder_snr)},
    {CTRL_CW_PEAK_ON, on_off("CW peak", cfg_sm.p_cw_peak_on)},
#ifdef BOARD_X6200      /* in tenths there (board.h) */
    {CTRL_CW_PEAK_Q, {"CW peak Q", &cfg_sm.p_cw_peak_q, [] {
        char q[16];

        snprintf(q, sizeof(q), "%0.1f", cfg_sm.p_cw_peak_q.get() / (float)BOARD_CW_PEAK_Q_DIV);
        return std::string(q);
    }}},
#else
    {CTRL_CW_PEAK_Q, num("CW peak Q", cfg_sm.p_cw_peak_q)},
#endif
};

/* One of the two lines */
class KnobLine {
    lv_obj_t   *label = nullptr;   /* made again by knobs_init() on a theme change */
    const char *arrow;
    const Knob *knob = nullptr;
    bool        edit = true;
    Subscription sub;

    static void changed_cb(Subject *subj, void *self) {
        ((KnobLine *)self)->show();
    }

  public:
    explicit KnobLine(const char *arrow) : arrow(arrow) {}

    lv_obj_t *obj() {
        return label;
    }

    void show() {
        if (!knob || !label) {
            return;
        }

        show_value(knob->name, knob->value().c_str());
    }

    void show_value(const char *name, const char *val) {
        uint32_t    on = theme_hex(TC_btn_mark), off = theme_hex(TC_text_soft);
        char        buf[64];

        if (theme_shape.mono) {     /* 1bit: what the knob changes now in brackets, not in a colour */
            snprintf(buf, sizeof(buf), edit ? "%s %s: [%s]" : "%s [%s]: %s", arrow, name, val);
        } else {
            snprintf(buf, sizeof(buf), "%s #%06x %s:# #%06x %s#", arrow, edit ? off : on, name, edit ? on : off, val);
        }
        lv_label_set_text(label, buf);
    }

    void make(lv_obj_t *parent, lv_coord_t y) {
        label = lv_label_create(parent);
        lv_obj_add_style(label, &knobs_style, 0);
        lv_obj_set_pos(label, LEFT, y);
        lv_label_set_recolor(label, true);
        lv_label_set_text(label, "");
        set_edit(true);
    }

    void set_edit(bool on) {
        edit = on;
        show();
    }

    void set_knob(const Knob *k) {
        if (k == knob) {
            show();
            return;
        }
        knob = k;

        ObserverDelayed *obs = k->subj ? k->subj->subscribe_delayed(changed_cb, this) : nullptr;

        sub = Subscription(obs);
        if (obs) {
            sub->notify();      /* shown from the GUI loop, as any change */
        } else {
            show();
        }
    }

    /* For an app that draws the knobs itself; ctrl gives the scale */
    bool info(cfg_ctrl_t ctrl, const char **name, char *val, size_t size, float *level, bool *is_edit) {
        if (!knob) {
            return false;
        }
        *name = knob->name;
        snprintf(val, size, "%s", knob->value().c_str());
        *is_edit = edit;

        /* the settings' ranges (settings_manager.h) */
        float max = ctrl == CTRL_VOL                                            ? BOARD_VOL_MAX
                  : ctrl == CTRL_SQL || ctrl == CTRL_RFG || ctrl == CTRL_MONI ? 100
                  : ctrl == CTRL_PWR                                            ? cfg_pwr_scale_max()
                  : ctrl == CTRL_BRIGHTNESS                                     ? SCREEN_BRIGHT_MAX
                                                                                : 0;

        *level = max > 0 ? atof(val) / max : -1;
        return true;
    }
};

/* Never destroyed: their subscriptions must not outlive the settings at exit */
static KnobLine &vol_line = *new KnobLine(LV_SYMBOL_UP);
static KnobLine &mfk_line = *new KnobLine(LV_SYMBOL_DOWN);
static bool      enabled;
static bool      wanted = true;     /* knobs_display(): no window or decoder text over them */
static bool      tucked;            /* hidden with the buttons (Hide buttons, button_bar.cpp) */
static bool      stay;              /* Keep knob lines: shown while the buttons are hidden (#128) */
static bool      covered;           /* the full-screen waterfall is over them (knobs_cover(), #302) */

static void show_lines();

static KnobLine    power_line(LV_SYMBOL_DOWN);
static lv_timer_t *power_timer;

static void hide_power(lv_timer_t *timer) {
    lv_obj_add_flag(power_line.obj(), LV_OBJ_FLAG_HIDDEN);
    lv_timer_pause(timer);
}

/* App windows and RTTY's decoder cover the normal knob lines. Show just the power in the MFK
 * line's place until two seconds after the last turn, or until the main lines come back. */
void knobs_show_digital_power(float watts) {
    char value[16], line[32];

    snprintf(value, sizeof(value), BOARD_PWR_LABEL_FMT " W", watts);
    snprintf(line, sizeof(line), "Power: %s", value);
    voice_say_ctrl(line);
    if (!enabled) {
        msg_update_knob(ENCODER_BIND_MFK, line, true);
        return;
    }

    if (!power_line.obj()) {
        power_line.make(lv_layer_top(), 0);
        lv_obj_set_style_bg_opa(power_line.obj(), LV_OPA_COVER, 0);   /* over the decoded text */
        power_timer = lv_timer_create(hide_power, 2000, nullptr);
    }
    power_line.show_value("Power", value);
    lv_obj_align(power_line.obj(), LV_ALIGN_BOTTOM_LEFT, LEFT, -BTN_HEIGHT - 5);
    lv_obj_clear_flag(power_line.obj(), LV_OBJ_FLAG_HIDDEN);
    lv_timer_reset(power_timer);
    lv_timer_resume(power_timer);
}

static void knob_info_cb(Subject *subj, void *user_data) {
    enabled = cfg_sm.p_knob_info.get();
}

/* Changed in Settings (shown as it says when the window closes) or on the web Display page: at once */
static void stay_cb(Subject *subj, void *user_data) {
    stay = cfg_sm.p_knob_lines_stay.get();
    if (vol_line.obj()) {
        show_lines();
    }
}

void knobs_init(lv_obj_t *parent) {
    lv_coord_t y = BOARD_DISP_H - BTN_HEIGHT - 5;     /* just over the buttons */

    vol_line.make(parent, y - LINE_H * 2);
    mfk_line.make(parent, y - LINE_H);

    /* A line as high as its box at least: in VISION's bigger type the boxes are 35 px, the
     * two lay over each other and the MFK one ran 3 px under the buttons (#82) */
    lv_obj_update_layout(mfk_line.obj());
    lv_coord_t h = LV_MAX(LINE_H, lv_obj_get_height(mfk_line.obj()));

    lv_obj_set_y(vol_line.obj(), y - h * 2);
    lv_obj_set_y(mfk_line.obj(), y - h);
    tucked = false;     /* made shown, as the buttons are (buttons_init()) */
    covered = false;    /* a theme change ends the full-screen waterfall first (main_screen_set_theme()) */
    cfg_sm.p_knob_info.subscribe_delayed_and_notify(knob_info_cb, nullptr);

    static bool subscribed;     /* once: knobs_init() runs again at each theme change */

    if (!subscribed) {
        subscribed = true;
        cfg_sm.p_knob_lines_stay.subscribe_delayed_and_notify(stay_cb, nullptr);
    }
}

static void show_lines() {
    for (lv_obj_t *l : {vol_line.obj(), mfk_line.obj()}) {
        if (wanted && enabled && !covered && (!tucked || stay)) {
            lv_obj_clear_flag(l, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void knobs_display(bool on) {
    if (on && power_timer) hide_power(power_timer);
    wanted = on;
    show_lines();
}

void knobs_hide(bool hide) {
    tucked = hide;
    if (vol_line.obj()) {
        show_lines();
    }
}

void knobs_cover(bool cover) {
    covered = cover;
    if (vol_line.obj()) {
        show_lines();
    }
}

bool knobs_info(bool vol, const char **name, char *val, size_t size, float *level, bool *edit) {
    return vol ? vol_line.info(vol_get_ctrl(), name, val, size, level, edit)
               : mfk_line.info(mfk_ctrl, name, val, size, level, edit);
}

bool knobs_visible() {
    return vol_line.obj() && !lv_obj_has_flag(vol_line.obj(), LV_OBJ_FLAG_HIDDEN);
}

static void set_param(KnobLine &line, cfg_ctrl_t ctrl, const char *knob) {
    auto k = knobs.find(ctrl);

    if (k == knobs.end()) {
        LV_LOG_WARN("%s control %d has no knob line, skip", knob, ctrl);
        return;
    }
    line.set_knob(&k->second);
    buttons_refresh_marks();
}

void knobs_set_vol_state(bool edit) {
    vol_line.set_edit(edit);
}

void knobs_set_vol_param(cfg_ctrl_t control) {
    set_param(vol_line, control, "VOL");
}

void knobs_set_mfk_state(bool edit) {
    mfk_line.set_edit(edit);
}

void knobs_set_mfk_param(cfg_ctrl_t control) {
    set_param(mfk_line, control, "MFK");
}
