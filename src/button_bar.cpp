/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY
 *
 *  The five buttons over F1-F5: the pages of the front keys, the slots on screen that show
 *  whatever page is loaded (an app's too), and the knob marks on the buttons.
 */
#include "button_bar.h"
#include "voice_focus.h"

#include "board.h"
#include "radio_controls.h"
#include "util.h"
#include "radio.h"
#include "tx_player.h"
#include "knob_info.h"
#include "log_power.h"
#include "cfg/settings_manager.h"
#include "cfg/encoder_defaults.h"
#include "cfg/apps_list.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

extern "C" {
#include "ext_tune.h"
#include "key_bindings.h"
#include "screen_rec.h"
#include "msg_box.h"
#include "walkie.h"
#include "cw_field.h"
#include "front_keys.h"
#include "freq_entry.h"
#include "control_owner.h"
#include "screen_light.h"
#include "rtty_send.h"
#include "apps_menu.h"
}
#include "voice.h"

#define STATE_MARK_OK  LV_STATE_USER_3  /* alternative active colour on the button itself */
#define STATE_ASSIGNED LV_STATE_USER_1  /* bound to a knob in the knob binds */
#define STATE_ACTIVE   LV_STATE_USER_2  /* the knob is on this control now */

/* One of the five places on screen */
struct _disp_button_t {
    lv_obj_t      *parent;    /* the button itself */
    lv_obj_t      *label;
    lv_obj_t      *value;     /* second line of a "Name:\nvalue" label */
    lv_obj_t      *vol_mark;
    lv_obj_t      *mfk_mark;
    button_data_t *data;      /* what it shows, or NULL */
};

static disp_btn_t      slots[BUTTONS];
static buttons_page_t *cur_page;
static bool            hidden;       /* buttons_hide() */
static std::string     knob_binds;   /* cfg encoder_bind as last notified: a char a control */

static void slot_refresh(disp_btn_t *s);
static void set_btn_text(disp_btn_t *b, const char *text);

/* ---- what the buttons do ---- */

/* The controls the VOL knob takes at a press; it has them from the start */
static bool vol_by_default(cfg_ctrl_t ctrl) {
    return std::find(kEncoderVolDefaults.begin(), kEncoderVolDefaults.end(), ctrl) != kEncoderVolDefaults.end();
}

/* Press: the control to its knob. The knob is the default one, not the bound one; on
 * the walkie screen the VOL knob stays the volume */
static void knob_press(button_data_t *d) {
    cfg_ctrl_t ctrl = (cfg_ctrl_t)d->ctrl;

    if (ctrl < CTRL_FAST_ACCESS_LAST && vol_by_default(ctrl) && !walkie_on()) {
        vol_set_ctrl(ctrl);
        controls_encoder_remember(ENCODER_BIND_VOL, ctrl);
    } else {
        mfk_set_ctrl(ctrl);
        controls_encoder_remember(ENCODER_BIND_MFK, ctrl);
    }
}

/* Hold: the next bind of the control, none -> VOL -> MFK -> none */
static void knob_bind_hold(button_data_t *d) {
    std::string binds = cfg_sm.p_encoder_bind.get();

    if ((size_t)d->ctrl >= binds.size()) return;
    char &b = binds[d->ctrl];
    switch (b) {
        case ENCODER_BIND_NONE:
            msg_update_text_fmt("Added to VOL encoder");
            b = ENCODER_BIND_VOL;
            break;
        case ENCODER_BIND_VOL:
            msg_update_text_fmt("Moved to MFK encoder");
            b = ENCODER_BIND_MFK;
            break;
        case ENCODER_BIND_MFK:
            msg_update_text_fmt("Removed from MFK encoder");
            b = ENCODER_BIND_NONE;
            break;
        default:
            b = ENCODER_BIND_NONE;
    }
    cfg_sm.p_encoder_bind.set(binds);
}

static void app_press(button_data_t *d) {
    main_screen_start_app((press_action_t)d->ctrl);
}

static void mem_press(button_data_t *d) {
    mem_load(d->ctrl);
}

static void mem_hold(button_data_t *d) {
    mem_save(d->ctrl);
}

/* ---- labels ---- */

/* One buffer for all: a label is copied by the button before the next is made */
static const char *text(const char *fmt, ...) {
    static char buf[32];
    va_list     ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), i18n_tr(fmt), ap);   /* "NR: %d" as a whole, before the number is in */
    va_end(ap);
    return buf;
}

static const char *on_off(int32_t v) {
    return v ? "On" : "Off";
}

static const char *agc_label() {
    static const char *const names[] = {"Off", "Slow", "Fast", "Auto"};
    int32_t                  agc = cfg_sm.cp_cur_agc.get();

    return text("AGC:\n%s", agc >= 0 && agc <= radio_agc_auto ? names[agc] : "?");
}

static const char *screen_rec_label() {
    return screen_rec_is_on() ? "Stop\nrec" : "Screen\nrec";
}

static const char *wf_mode_label() {
    return cfg_sm.p_wf_mode.get() ? "WF\nFixed" : "WF\nCenter";
}

static const char *wf_3d_label() {
    return cfg_sm.p_wf_3d.get() ? "WF\n3D" : "WF\n2D";
}

/* Label shows the span the button selects */
static const char *span_label(int diff) {
    static char buf[2][24];
    static int  n;

    n ^= 1;
    int32_t z = cfg_sm.p_mode_zoom.get();
    int32_t next = zoom_step(z, diff);
    if (next == z) return diff < 0 ? "Span +\nmax" : "Span -\nmin";
    snprintf(buf[n], sizeof buf[n], "Span %s\n%g kHz", diff < 0 ? "+" : "-", zoom_span_hz(next) / 1000.0);
    return buf[n];
}

static const char *span_wider_label() {
    return span_label(-1);
}

static const char *span_narrower_label() {
    return span_label(1);
}

/* TX power in the digital apps, after the app and radio limits */
static const char *dig_pwr_label() {
    float w = log_power(0);
    if (w) return text("LOG %g W:\n%g W", w, tx_player_power());
    static char buf[20];
    snprintf(buf, sizeof(buf), "Power\n%g W", tx_player_power());
    return buf;
}

#ifdef BOARD_X6200
static constexpr auto dig_pwr_cb = nullptr;    /* readout only: the control ring sets power */
#else
/* The setting itself (the radio follows it): radio_set_pwr() alone left the label and the
 * next step on the old value, and the transmission levelled to it */
static void dig_pwr_cb(button_data_t *data) {
    static const float steps[] = {0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 3.0f, 5.0f, 7.0f, 10.0f};
    float cap = tx_digital_cap();
    float p = LV_MIN(cfg_sm.p_pwr.get(), cap), next = steps[0];

    for (float s : steps) {
        if (s > cap) break;
        if (s > p + 0.05f) {
            next = s;
            break;
        }
    }
    cfg_sm.p_pwr.set(next);
    /* A step up that the setting did not take is the top it allows now (on battery: 5 W),
     * so round to the first: the button stayed on 5 W there */
    if (next > p && cfg_sm.p_pwr.get() < p + 0.05f) {
        cfg_sm.p_pwr.set(steps[0]);
    }
}
#endif

/* TUNE for an external tuner: a press starts it at its own power (the label's), again stops it. ext_tune.c
 * refreshes and marks it as it starts and ends */
static const char *ext_tune_label() {
    return ext_tune_on() ? "Ext tune:\nStop" : text("Ext tune:\n%0.1f W", cfg_sm.p_tune_pwr.get());
}

/* ---- the buttons ---- */

using label_fn_t = const char *(*)();
using action_t   = void (*)(button_data_t *);

/* A value on a knob: press takes the knob, hold changes the bind */
static button_data_t knob(label_fn_t label, cfg_ctrl_t ctrl, void *subj) {
    return {.type = BTN_TEXT_FN, .label_fn = label, .press = knob_press, .hold = knob_bind_hold,
            .ctrl = ctrl, .encoder_allowed = true, .subj = (Subject *)subj};
}

/* An on/off switched by the press, on a knob too */
static button_data_t knob_toggle(label_fn_t label, action_t toggle, cfg_ctrl_t ctrl, void *subj) {
    button_data_t b = knob(label, ctrl, subj);
    b.press = toggle;
    return b;
}

static button_data_t page_btn(const char *name) {
    return {.type = BTN_TEXT, .label = name, .press = button_next_page_cb, .hold = button_prev_page_cb};
}

static button_data_t app_btn(const char *name, press_action_t app) {
    return {.type = BTN_TEXT, .label = name, .press = app_press, .ctrl = app};
}

static button_data_t mem_btn(const char *name, int32_t mem) {
    return {.type = BTN_TEXT, .label = name, .press = mem_press, .hold = mem_hold, .ctrl = mem};
}

static button_data_t fn_btn(label_fn_t label, action_t press, void *subj) {
    return {.type = BTN_TEXT_FN, .label_fn = label, .press = press, .subj = (Subject *)subj};
}

/* VOL */
static button_data_t btn_vol = {.type = BTN_TEXT_FN,
                                .label_fn = [] { return text("Volume:\n%i", cfg_sm.p_volume.get()); },
                                .press = knob_press, .ctrl = CTRL_VOL, .encoder_allowed = true,
                                .subj = (Subject *)&cfg_sm.p_volume};   /* never off its knob */
static button_data_t btn_sql = knob([] { return text("Squelch:\n%i", cfg_sm.p_squelch.get()); },
                                    CTRL_SQL, &cfg_sm.p_squelch);
static button_data_t btn_rfg = knob([] { return text("RF gain:\n%i", cfg_sm.p_rfgain.get()); },
                                    CTRL_RFG, &cfg_sm.p_rfgain);

static const char *tx_pwr_label() {
    float w = log_power(0);
    return w ? text("LOG %g W:\n%0.1f W", w, cfg_sm.p_pwr.get()) : text("TX power:\n%0.1f W", cfg_sm.p_pwr.get());
}

static void power_hold(button_data_t *) {
    log_power_hold();
}

button_data_t btn_tx_pwr = {.type = BTN_TEXT_FN, .label_fn = tx_pwr_label, .press = knob_press, .hold = power_hold,
                            .ctrl = CTRL_PWR, .encoder_allowed = true, .subj = &cfg_sm.p_pwr};
button_data_t btn_dig_pwr = {.type = BTN_TEXT_FN, .label_fn = dig_pwr_label, .press = dig_pwr_cb, .hold = power_hold,
                             .subj = &cfg_sm.p_pwr};
button_data_t btn_ext_tune = fn_btn(ext_tune_label, [](button_data_t *) { ext_tune_toggle(); }, &cfg_sm.p_tune_pwr);
/* The screen's brightness, as Settings > Display sets it: a press puts it on VOL (#271). It took Moni level's
 * place on VOL 2:2; Moni level is in Settings > Audio, and a knob bound to it keeps it (CTRL_MONI) */
static button_data_t btn_bright = knob([] { return text("Brightness:\n%s", backlight_normal_text()); },
                                       CTRL_BRIGHTNESS, &cfg_sm.s_brightness);

/* DFL */
static button_data_t btn_flt_low = knob([] { return text("Filter low:\n%i Hz", cfg_sm.cp_cur_filter_low.get()); },
                                        CTRL_FILTER_LOW, &cfg_sm.cp_cur_filter_low);
static button_data_t btn_flt_high = knob([] { return text("Filter high:\n%i Hz", cfg_sm.cp_cur_filter_high.get()); },
                                         CTRL_FILTER_HIGH, &cfg_sm.cp_cur_filter_high);
static button_data_t btn_flt_bw = knob([] { return text("Filter BW:\n%i Hz", cfg_sm.cp_cur_filter_bw.get()); },
                                       CTRL_FILTER_BW, &cfg_sm.cp_cur_filter_bw);
/* F5 still resets on a press. Holding the three filter values changes their knob binds. */
static const char *filter_reset_label() {
    int32_t lo, hi;

    cfg_sm.filter_default(&lo, &hi);
    if (!cfg_sm.filter_bw_lock_available()) return text("Filter reset\nto %i-%i Hz", lo, hi);
    if (cfg_sm.p_filter_bw_lock.get()) return text("Reset %i-%i\nBW lock ON", lo, hi);
    return text("Reset %i-%i\nHold: BW lock", lo, hi);
}

static void filter_reset_press(button_data_t *b) {
    int32_t lo, hi;

    cfg_sm.filter_reset();
    cfg_sm.filter_default(&lo, &hi);
    msg_update_text_fmt("Filter reset: %i-%i Hz", lo, hi);
    buttons_refresh(b);
}

static void filter_reset_hold(button_data_t *b) {
    if (!cfg_sm.filter_bw_lock_available()) return;

    auto &lock = cfg_sm.p_filter_bw_lock;
    lock.set(!lock.get());
    msg_update_text_fmt("BW lock: %s", on_off(lock.get()));
    buttons_refresh(b);
}

static button_data_t btn_flt_reset = {.type = BTN_TEXT_FN, .label_fn = filter_reset_label,
                                      .press = filter_reset_press, .hold = filter_reset_hold,
                                      .subj = &cfg_sm.cp_cur_mode};

/* MFK */
static button_data_t btn_rit = knob([] { return text("RIT:\n%+i", cfg_sm.p_rit.get()); }, CTRL_RIT, &cfg_sm.p_rit);
static button_data_t btn_xit = knob([] { return text("XIT:\n%+i", cfg_sm.p_xit.get()); }, CTRL_XIT, &cfg_sm.p_xit);
static button_data_t btn_zoom = {.type = BTN_TEXT, .label = "Spectrum\nZoom", .press = knob_press,
                                 .hold = knob_bind_hold, .ctrl = CTRL_SPECTRUM_FACTOR, .encoder_allowed = true};
static button_data_t btn_wf_ref = knob([] { return text("WF ref:\n%+i dB", cfg_sm.p_waterfall_ref.get()); },
                                       CTRL_WF_REF, &cfg_sm.p_waterfall_ref);
/* The X6200 has no physical AGC key. With a shift stored, holding AGC on MFK 2 pauses or resumes it. */
static void agc_hold(button_data_t *d) {
#ifdef BOARD_X6200
    if (cfg_sm.p_band_tx_shift.get()) {
        main_screen_toggle_split();
        return;
    }
#endif
    knob_bind_hold(d);
}

static button_data_t btn_agc = {.type = BTN_TEXT_FN, .label_fn = agc_label,
                                .press = [](button_data_t *) { main_screen_agc_next(); }, .hold = agc_hold,
                                .ctrl = CTRL_AGC, .encoder_allowed = true, .subj = &cfg_sm.cp_cur_agc};
/* PRE and ATT: the X6200 has no PRE key (the X6100's PRE key, held: ATT), and its sensitivity is specified with
 * the preamp on; per band, as the keys set them */
static button_data_t btn_pre = knob_toggle([] { return text("PRE:\n%s", on_off(cfg_sm.cp_cur_pre.get())); },
                                           [](button_data_t *b) {
                                               cfg_sm.cp_cur_pre.set(!cfg_sm.cp_cur_pre.get());
                                               buttons_refresh(b);
                                           }, CTRL_PRE, &cfg_sm.cp_cur_pre);
static button_data_t btn_att = knob_toggle([] { return text("ATT:\n%s", on_off(cfg_sm.cp_cur_att.get())); },
                                           [](button_data_t *b) {
                                               cfg_sm.cp_cur_att.set(!cfg_sm.cp_cur_att.get());
                                               buttons_refresh(b);
                                           }, CTRL_ATT, &cfg_sm.cp_cur_att);
static button_data_t btn_atu = knob_toggle([] { return text("ATU:\n%s", on_off(cfg_sm.p_atu_enabled.get())); },
                                           [](button_data_t *) {
                                               cfg_sm.p_atu_enabled.set(!cfg_sm.p_atu_enabled.get());
                                           }, CTRL_ATU, &cfg_sm.p_atu_enabled);
/* The tuning step: a press puts it on the MFK, as RIT and XIT; held, it goes on a knob too */
static button_data_t btn_step = knob([] {
                                         char st[16];

                                         return text("Step:\n%s",
                                                     cfg_freq_step_text(cfg_sm.p_mode_freq_step.get(), st, sizeof(st)));
                                     }, CTRL_STEP,
                                     &cfg_sm.p_mode_freq_step);
static button_data_t btn_comp = knob([] { return text("Comp:\n%s", params_comp_str_get(cfg_sm.p_comp.get())); },
                                     CTRL_COMP, &cfg_sm.p_comp);
static button_data_t btn_if_shift = knob([] { return text("IF shift:\n%i", cfg_sm.p_band_if_shift.get()); },
                                         CTRL_IF_SHIFT, &cfg_sm.p_band_if_shift);
static button_data_t btn_vox = knob_toggle([] { return text("VOX:\n%s", on_off(cfg_sm.p_vox_en.get())); },
                                           controls_toggle_vox, CTRL_VOX_ON, &cfg_sm.p_vox_en);
static button_data_t btn_wf_mode = knob_toggle(wf_mode_label, controls_toggle_wf_mode, CTRL_WF_MODE, &cfg_sm.p_wf_mode);
static button_data_t btn_wf_3d = knob_toggle(wf_3d_label, controls_toggle_wf_3d, CTRL_WF_3D, &cfg_sm.p_wf_3d);
static button_data_t btn_3d_depth = knob([] { return text("3D depth:\n%i", cfg_sm.p_wf_3d_depth.get()); },
                                         CTRL_WF_3D_DEPTH, &cfg_sm.p_wf_3d_depth);
static button_data_t btn_3d_tilt = knob([] { return text("3D tilt:\n%i", cfg_sm.p_wf_3d_tilt.get()); },
                                        CTRL_WF_3D_TILT, &cfg_sm.p_wf_3d_tilt);
static button_data_t btn_3d_floor = knob([] { return text("3D floor:\n+%i", cfg_sm.p_wf_3d_floor.get()); },
                                         CTRL_WF_3D_FLOOR, &cfg_sm.p_wf_3d_floor);
static button_data_t btn_span_wider = fn_btn(span_wider_label, controls_span_wider, &cfg_sm.p_mode_zoom);
static button_data_t btn_span_narrower = fn_btn(span_narrower_label, controls_span_narrower, &cfg_sm.p_mode_zoom);
static button_data_t btn_screen_rec = fn_btn(screen_rec_label, [](button_data_t *) { screen_rec_toggle(); }, NULL);

/* KEY */
static button_data_t btn_key_speed = knob([] { return text("Speed:\n%i wpm", cfg_sm.p_key_speed.get()); },
                                          CTRL_KEY_SPEED, &cfg_sm.p_key_speed);
static button_data_t btn_key_vol = knob([] { return text("Volume:\n%i", cfg_sm.p_key_vol.get()); },
                                        CTRL_KEY_VOL, &cfg_sm.p_key_vol);
static button_data_t btn_key_train = knob_toggle([] { return text("Train:\n%s", on_off(cfg_sm.p_key_train.get())); },
                                                 controls_toggle_key_train, CTRL_KEY_TRAIN, &cfg_sm.p_key_train);
static button_data_t btn_key_tone = knob([] { return text("Tone:\n%i Hz", cfg_sm.p_key_tone.get()); },
                                         CTRL_KEY_TONE, &cfg_sm.p_key_tone);
static button_data_t btn_key_mode = knob(
    [] { return text("Mode:\n%s", params_key_mode_str_get((radio_key_mode_t)cfg_sm.p_key_mode.get())); },
    CTRL_KEY_MODE, &cfg_sm.p_key_mode);
static button_data_t btn_iambic = knob_toggle(
    [] {    /* as the base keys it: B for an Ultimatic it lacks */
        return text("Iambic:\n%s mode", params_iambic_mode_str_ger((radio_iambic_mode_t)cfg_sm.cp_iambic_mode.get()));
    },
    controls_cycle_key_iambic_mode, CTRL_IAMBIC_MODE, &cfg_sm.cp_iambic_mode);
static button_data_t btn_qsk = knob([] { return text("QSK time:\n%i ms", cfg_sm.p_qsk_time.get()); },
                                    CTRL_QSK_TIME, &cfg_sm.p_qsk_time);
static button_data_t btn_ratio = knob([] { return text("Ratio:\n%0.1f", cfg_sm.p_key_ratio.get()); },
                                      CTRL_KEY_RATIO, &cfg_sm.p_key_ratio);

/* CW decoder */
static button_data_t btn_cw_zap = {.type = BTN_TEXT, .label = "CW\nZAP", .press = controls_cw_zap};
/* Tap to toggle the peak, hold to put its Q on the MFK. */
static button_data_t btn_cw_peak = {
    .type = BTN_TEXT_FN, .label_fn = [] { return text("CW peak:\n%s", on_off(cfg_sm.p_cw_peak_on.get())); },
    .press = controls_toggle_cw_peak, .hold = knob_press, .ctrl = CTRL_CW_PEAK_Q,
    .encoder_allowed = true, .subj = &cfg_sm.p_cw_peak_on};
static button_data_t btn_cw_log = {.type = BTN_TEXT, .label = "Log\nQSO",
                                   .press = [](button_data_t *) { cw_field_log_open(); }};
static button_data_t btn_cw_decoder = knob_toggle(
    [] { return text("Decoder:\n%s", controls_cw_decoder_text()); },
    controls_cycle_cw_decoder, CTRL_CW_DECODER, &cfg_sm.cp_cw_reader);
static button_data_t btn_cw_tuner = knob_toggle([] { return text("Tuner:\n%s", on_off(cfg_sm.p_cw_tune.get())); },
                                                controls_toggle_cw_tuner, CTRL_CW_TUNE, &cfg_sm.p_cw_tune);
static button_data_t btn_cw_snr = knob([] { return text("Dec SNR:\n%0.1f dB", cfg_sm.p_cw_decoder_snr.get()); },
                                       CTRL_CW_DECODER_SNR, &cfg_sm.p_cw_decoder_snr);
static button_data_t btn_cw_parse = fn_btn([] { return cfg_sm.p_cw_parse.get() ? "Parse:\nOn" : "Parse:\nOff"; },
                                           [](button_data_t *) { cfg_sm.p_cw_parse.set(!cfg_sm.p_cw_parse.get()); },
                                           &cfg_sm.p_cw_parse);

/* DFN */
static button_data_t btn_dnf = knob_toggle([] { return text("DNF:\n%s", on_off(cfg_sm.p_dnf.get())); },
                                           controls_toggle_dnf, CTRL_DNF, &cfg_sm.p_dnf);
static button_data_t btn_dnf_center = knob([] { return text("DNF freq:\n%i Hz", cfg_sm.p_dnf_center.get()); },
                                           CTRL_DNF_CENTER, &cfg_sm.p_dnf_center);
static button_data_t btn_dnf_width = knob([] { return text("DNF width:\n%i Hz", cfg_sm.p_dnf_width.get()); },
                                          CTRL_DNF_WIDTH, &cfg_sm.p_dnf_width);
static button_data_t btn_dnf_auto = knob_toggle([] { return text("DNF auto:\n%s", on_off(cfg_sm.p_dnf_auto.get())); },
                                                controls_toggle_dnf_auto, CTRL_DNF_AUTO, &cfg_sm.p_dnf_auto);
static button_data_t btn_nb = knob_toggle([] { return text("NB:\n%s", on_off(cfg_sm.p_nb.get())); },
                                          controls_toggle_nb, CTRL_NB, &cfg_sm.p_nb);
static button_data_t btn_nb_level = knob([] { return text("NB level:\n%i", cfg_sm.p_nb_level.get()); },
                                         CTRL_NB_LEVEL, &cfg_sm.p_nb_level);
static button_data_t btn_nb_width = knob([] { return text("NB width:\n%i Hz", cfg_sm.p_nb_width.get()); },
                                         CTRL_NB_WIDTH, &cfg_sm.p_nb_width);
static button_data_t btn_nr = knob_toggle([] { return text("NR:\n%s", on_off(cfg_sm.p_nr.get())); },
                                          controls_toggle_nr, CTRL_NR, &cfg_sm.p_nr);
static button_data_t btn_nr_level = knob([] { return text("NR level:\n%i", cfg_sm.p_nr_level.get()); },
                                         CTRL_NR_LEVEL, &cfg_sm.p_nr_level);

/* VM: held saves the memory, a press loads it */
static button_data_t btn_mem[] = {mem_btn("Set 1", 1), mem_btn("Set 2", 2), mem_btn("Set 3", 3), mem_btn("Set 4", 4),
                                  mem_btn("Set 5", 5), mem_btn("Set 6", 6), mem_btn("Set 7", 7), mem_btn("Set 8", 8)};

/* APP; the digital mode apps are in the Modes menu */
static button_data_t btn_modes = app_btn("Modes", ACTION_APP_MODES);
static button_data_t btn_cluster = app_btn("Cluster", ACTION_APP_CLUSTER);
static button_data_t btn_freq = {.type = BTN_TEXT, .label = "Frequency",
                                 .press = [](button_data_t *) {
                                     if (!main_screen_freq_locked()) main_screen_open_dialog(dialog_freq);
                                 },
                                 .hold = [](button_data_t *) { main_screen_action(ACTION_RX_SDR); }};
static button_data_t btn_xota = app_btn("xOTA\nHunter", ACTION_APP_XOTA);
static button_data_t btn_cwconsole = app_btn("CW\nConsole", ACTION_APP_CW_CONSOLE);
static button_data_t btn_swr = app_btn("SWR\nScan", ACTION_APP_SWRSCAN);
static button_data_t btn_rec = app_btn("RX\nRecorder", ACTION_APP_RECORDER);
static button_data_t btn_settings = app_btn("Settings", ACTION_APP_SETTINGS);
static button_data_t btn_cwt = app_btn("CW\nTrainer", ACTION_APP_CWTRAINER);
static button_data_t btn_mic_shy = app_btn("Mic Shy", ACTION_APP_MIC_SHY);
static button_data_t btn_cwkbd = app_btn("CW\nKeyboard", ACTION_APP_CW_KBD);
static button_data_t btn_field = app_btn("Field\nOps", ACTION_APP_FIELD);
static button_data_t btn_chans = app_btn("Channels", ACTION_APP_CHANNELS);
static button_data_t btn_bands = app_btn("Bands", ACTION_APP_BANDS);
static button_data_t btn_prop = app_btn("Propa-\ngation", ACTION_APP_PROPAGATION);
static button_data_t btn_scan = app_btn("Scanner", ACTION_APP_SCAN);
static button_data_t btn_iradio = app_btn("Internet\nradio", ACTION_APP_IRADIO);
static button_data_t btn_zello = app_btn("Zello", ACTION_APP_ZELLO);
static button_data_t btn_svx = app_btn("SVXConnect", ACTION_APP_SVX);
static button_data_t btn_allstar = app_btn("AllStarLink", ACTION_APP_ALLSTAR);
static button_data_t btn_echolink = app_btn("EchoLink", ACTION_APP_ECHOLINK);
static button_data_t btn_dv = app_btn("D-Star/\nFusion", ACTION_APP_DV);
static button_data_t btn_dmr = app_btn("DMR", ACTION_APP_DMR);
static button_data_t btn_hfdl = app_btn("HFDL", ACTION_APP_HFDL);
static button_data_t btn_flights = app_btn("Flights", ACTION_APP_FLIGHTS);
static button_data_t btn_aero = app_btn("HF Air\nBand", ACTION_APP_AERO);
static button_data_t btn_cb = app_btn("CB", ACTION_APP_CB);
static button_data_t btn_swl = app_btn("SWL list", ACTION_APP_SWL);
static button_data_t btn_meteo = app_btn("Weather", ACTION_APP_METEO);
static button_data_t btn_mail = app_btn("Mail", ACTION_APP_MAIL);
static button_data_t btn_gps = {.type = BTN_TEXT, .label = "GPS /\nClock", .press = app_press,
                                .hold = [](button_data_t *) { main_screen_start_app(ACTION_APP_SNAKE); },  /* the hidden game */
                                .ctrl = ACTION_APP_GPS};

/* RTTY: the decoder's page; its others, the sending (#312), are rtty_send.c's */
static button_data_t btn_rtty_rate = {.type = BTN_TEXT, .label = "Rate", .press = knob_press,
                                      .ctrl = CTRL_RTTY_RATE, .encoder_allowed = true};
static button_data_t btn_rtty_shift = {.type = BTN_TEXT, .label = "Shift", .press = knob_press,
                                       .ctrl = CTRL_RTTY_SHIFT, .encoder_allowed = true};
static button_data_t btn_rtty_center = {.type = BTN_TEXT, .label = "Center", .press = knob_press,
                                        .ctrl = CTRL_RTTY_CENTER, .encoder_allowed = true};
static button_data_t btn_rtty_reverse = {.type = BTN_TEXT, .label = "Reverse", .press = knob_press,
                                         .ctrl = CTRL_RTTY_REVERSE, .encoder_allowed = true};
static button_data_t btn_rtty_p1 = {.type = BTN_TEXT, .label = "(RTTY 1:7)", .press = button_next_page_cb,
                                    .hold = button_prev_page_cb, .next = &rtty_page_send, .prev = &rtty_page_log};
buttons_page_t buttons_page_rtty = {{&btn_rtty_p1, &btn_rtty_rate, &btn_rtty_shift, &btn_rtty_center, &btn_rtty_reverse}};

/* ---- pages and groups; buttons_init() links the page buttons of a group in a ring ---- */

static button_data_t btn_vol_p1 = page_btn("(VOL 1:2)"), btn_vol_p2 = page_btn("(VOL 2:2)");
static button_data_t btn_mfk_p1 = page_btn("(MFK 1:4)"), btn_mfk_p2 = page_btn("(MFK 2:4)"),
                     btn_mfk_p3 = page_btn("(MFK 3:4)"), btn_mfk_p4 = page_btn("(MFK 4:4)");
static button_data_t btn_app_p1 = page_btn("(APP 1:8)"), btn_app_p2 = page_btn("(APP 2:8)"),
                     btn_app_p3 = page_btn("(APP 3:8)"), btn_app_p4 = page_btn("(APP 4:8)"),
                     btn_app_p5 = page_btn("(APP 5:8)"), btn_app_p6 = page_btn("(APP 6:8)"),
                     btn_app_p7 = page_btn("(APP 7:8)"), btn_app_p8 = page_btn("(APP 8:8)");
static button_data_t btn_key_p1 = page_btn("(KEY 1:2)"), btn_key_p2 = page_btn("(KEY 2:2)");
static button_data_t btn_cw_p1 = page_btn("(CW 1:2)"), btn_cw_p2 = page_btn("(CW 2:2)");
static button_data_t btn_dfn_p1 = page_btn("(DFN 1:3)"), btn_dfn_p2 = page_btn("(DFN 2:3)"),
                     btn_dfn_p3 = page_btn("(DFN 3:3)");
static button_data_t btn_mem_p1 = page_btn("(MEM 1:2)"), btn_mem_p2 = page_btn("(MEM 2:2)");

buttons_page_t        buttons_page_vol_1 = {{&btn_vol_p1, &btn_vol, &btn_sql, &btn_rfg, &btn_tx_pwr}};

/* A separate home page so even a reassigned F1 leaves the entire VOL/MFK ring
 * available via GEN. Default slots use the real controls, with their holds and
 * live values. Each override has its own button even for duplicate actions. */
static buttons_page_t home;
static bool custom_home;

static void home_press(button_data_t *button) {
    main_screen_action((press_action_t)button->ctrl);
}

void buttons_home_update() {
    static button_data_t assigned[BUTTONS];

    bool was_custom = custom_home;
    custom_home = false;
    for (int i = 0; i < BUTTONS; i++) {
        const key_action_t *a = key_override((keypad_key_t)(KEYPAD_F1 + i));

        home.items[i] = buttons_page_vol_1.items[i];
        if (!a) continue;
        custom_home = true;
        assigned[i] = {.type = BTN_TEXT, .label = a->caption, .press = home_press, .ctrl = a->action};
        home.items[i] = &assigned[i];
    }
    if (cur_page == &home || (!was_custom && custom_home && cur_page == &buttons_page_vol_1 && !walkie_on()))
        buttons_load_home();
}

bool buttons_home_custom() {
    return custom_home;
}

void buttons_load_home() {
    buttons_load_page(custom_home ? &home : &buttons_page_vol_1);
}

static buttons_page_t page_vol_2 = {{&btn_vol_p2, &btn_bright, &btn_pre, &btn_att, &btn_atu}};
static buttons_page_t page_mfk_1 = {{&btn_mfk_p1, &btn_rit, &btn_xit, &btn_zoom, &btn_wf_ref}};
static buttons_page_t page_mfk_2 = {{&btn_mfk_p2, &btn_agc, &btn_comp, &btn_if_shift, &btn_vox}};
static buttons_page_t page_mfk_3 = {{&btn_mfk_p3, &btn_wf_mode, &btn_span_wider, &btn_span_narrower, &btn_screen_rec}};
static buttons_page_t page_mfk_4 = {{&btn_mfk_p4, &btn_wf_3d, &btn_3d_depth, &btn_3d_tilt, &btn_3d_floor}};

static buttons_page_t page_app_1 = {{&btn_app_p1, &btn_modes, &btn_cluster, &btn_freq, &btn_rec}};
static buttons_page_t page_app_2 = {{&btn_app_p2, &btn_swr, &btn_settings, &btn_cwt, &btn_mic_shy}};
/* Screen rec: the MFK 3:4 one too */
static buttons_page_t page_app_3 = {{&btn_app_p3, &btn_chans, &btn_bands, &btn_gps, &btn_screen_rec}};
static buttons_page_t page_app_4 = {{&btn_app_p4, &btn_cwkbd, &btn_prop, &btn_scan, &btn_iradio}};
/* SVXConnect next to Zello, the voice links one after the other */
static buttons_page_t page_app_5 = {{&btn_app_p5, &btn_zello, &btn_svx, &btn_allstar, &btn_echolink}};
static buttons_page_t page_app_6 = {{&btn_app_p6, &btn_cb, &btn_meteo, &btn_dv, &btn_dmr}};
static buttons_page_t page_app_7 = {{&btn_app_p7, &btn_hfdl, &btn_xota, &btn_cwconsole, &btn_swl}};
static buttons_page_t page_app_8 = {{&btn_app_p8, &btn_flights, &btn_aero, &btn_mail, &btn_field}};

static buttons_page_t page_key_1 = {{&btn_key_p1, &btn_key_speed, &btn_key_vol, &btn_key_train, &btn_key_tone}};
static buttons_page_t page_key_2 = {{&btn_key_p2, &btn_key_mode, &btn_iambic, &btn_qsk, &btn_ratio}};
static buttons_page_t page_cw_1 = {{&btn_cw_p1, &btn_cw_zap, &btn_cw_peak, &btn_cw_dx, &btn_cw_log}};
static buttons_page_t page_cw_2 = {{&btn_cw_p2, &btn_cw_decoder, &btn_cw_tuner, &btn_cw_snr, &btn_cw_parse}};

static buttons_page_t page_dfn_1 = {{&btn_dfn_p1, &btn_dnf, &btn_dnf_center, &btn_dnf_width, &btn_dnf_auto}};
static buttons_page_t page_dfn_2 = {{&btn_dfn_p2, &btn_nb, &btn_nb_level, &btn_nb_width}};
static buttons_page_t page_dfn_3 = {{&btn_dfn_p3, &btn_nr, &btn_nr_level}};

/* one page, no page button */
static buttons_page_t page_dfl = {{&btn_flt_low, &btn_flt_high, &btn_flt_bw, &btn_step, &btn_flt_reset}};

static buttons_page_t page_mem_1 = {{&btn_mem_p1, &btn_mem[0], &btn_mem[1], &btn_mem[2], &btn_mem[3]}};
static buttons_page_t page_mem_2 = {{&btn_mem_p2, &btn_mem[4], &btn_mem[5], &btn_mem[6], &btn_mem[7]}};

buttons_group_t buttons_group_gen = {&buttons_page_vol_1, &page_vol_2,
                                     &page_mfk_1, &page_mfk_2, &page_mfk_3, &page_mfk_4};
buttons_group_t buttons_group_app = {&page_app_1, &page_app_2, &page_app_3, &page_app_4, &page_app_5, &page_app_6, &page_app_7, &page_app_8};
buttons_group_t buttons_group_key = {&page_key_1, &page_key_2, &page_cw_1, &page_cw_2};
buttons_group_t buttons_group_dfn = {&page_dfn_1, &page_dfn_2, &page_dfn_3};
buttons_group_t buttons_group_dfl = {&page_dfl};
buttons_group_t buttons_group_vm = {&page_mem_1, &page_mem_2};

/* The APP pages as they come, four apps to a page in this order. Settings > Apps hides apps (cfg/apps_list.h, #351):
 * app_pages_fill() then puts the ones left on the pages in the same order, closed up, on as many pages as they need.
 * Frequency is a front-key shortcut only. APPID_COUNT is outside the grid's IDs, so apps_hidden_has leaves it visible. */
static const struct {
    button_data_t *btn;
    app_id_t       id;
} app_btns[] = {
    {&btn_modes, APPID_MODES},      {&btn_cluster, APPID_CLUSTER},   {&btn_freq, APPID_COUNT},           {&btn_rec, APPID_RECORDER},
    {&btn_swr, APPID_SWRSCAN},      {&btn_settings, APPID_SETTINGS}, {&btn_cwt, APPID_CWTRAINER},        {&btn_mic_shy, APPID_MIC_SHY},
    {&btn_chans, APPID_CHANNELS},   {&btn_bands, APPID_BANDS},       {&btn_gps, APPID_GPS},              {&btn_screen_rec, APPID_SCREEN_REC},
    {&btn_cwkbd, APPID_CW_KBD},     {&btn_prop, APPID_PROPAGATION},  {&btn_scan, APPID_SCAN},            {&btn_iradio, APPID_IRADIO},
    {&btn_zello, APPID_ZELLO},      {&btn_svx, APPID_SVX},           {&btn_allstar, APPID_ALLSTAR},      {&btn_echolink, APPID_ECHOLINK},
    {&btn_cb, APPID_CB},            {&btn_meteo, APPID_METEO},       {&btn_dv, APPID_DV},                {&btn_dmr, APPID_DMR},
    {&btn_hfdl, APPID_HFDL},        {&btn_xota, APPID_XOTA},         {&btn_cwconsole, APPID_CW_CONSOLE}, {&btn_swl, APPID_SWL},
    {&btn_flights, APPID_FLIGHTS},  {&btn_aero, APPID_AERO},         {&btn_mail, APPID_MAIL},            {&btn_field, APPID_FIELD},
};

#define APP_BTNS  ARRAY_SIZE(app_btns)
#define APP_PAGES ARRAY_SIZE(buttons_group_app)

static_assert(APP_PAGES * APPS_PER_PAGE >= APP_BTNS, "an APP page more is needed");
static_assert(BUTTONS == APPS_PER_PAGE + 1, "an APP page is its page button and APPS_PER_PAGE apps");

static struct {
    buttons_page_t **pages;
    size_t           n;     /* the APP group's: the pages in use (app_pages_fill()) */
} groups[] = {
    {buttons_group_gen, ARRAY_SIZE(buttons_group_gen)}, {buttons_group_app, ARRAY_SIZE(buttons_group_app)},
    {buttons_group_key, ARRAY_SIZE(buttons_group_key)}, {buttons_group_dfn, ARRAY_SIZE(buttons_group_dfn)},
    {buttons_group_dfl, ARRAY_SIZE(buttons_group_dfl)}, {buttons_group_vm, ARRAY_SIZE(buttons_group_vm)},
};

/* ---- the slots on screen ---- */

static void set_state(lv_obj_t *obj, lv_state_t state, bool on) {
    if (on) {
        lv_obj_add_state(obj, state);
    } else {
        lv_obj_clear_state(obj, state);
    }
}

static void set_hidden(lv_obj_t *obj, bool hidden) {
    if (hidden) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

/* The knob mark shows the knob the control is bound to, else the
 * knob a press gives it; "assigned" when it is a bind, "active" when the knob is on it now */
static void marks_refresh(disp_btn_t *s) {
    button_data_t *d    = s->data;
    int            knob = ENCODER_BIND_NONE;
    bool           bound = false;

    if (d && d->ctrl >= 0 && d->encoder_allowed) {
        cfg_ctrl_t ctrl = (cfg_ctrl_t)d->ctrl;
        char       bind = (size_t)ctrl < knob_binds.size() ? knob_binds[ctrl] : ENCODER_BIND_NONE;

        if (bind != ENCODER_BIND_NONE) {
            knob  = bind;
            bound = true;
        } else if (ctrl < CTRL_LAST && d->press == knob_press) {
            knob = vol_by_default(ctrl) ? ENCODER_BIND_VOL : ENCODER_BIND_MFK;
        }
        bool active = (knob == ENCODER_BIND_VOL && ctrl == vol_get_ctrl()) ||
                      (knob == ENCODER_BIND_MFK && ctrl == mfk_ctrl);
        set_state(s->vol_mark, STATE_ACTIVE, active);
        set_state(s->mfk_mark, STATE_ACTIVE, active);
    }
    if (knob != ENCODER_BIND_VOL && knob != ENCODER_BIND_MFK) bound = false;
    set_state(s->vol_mark, STATE_ASSIGNED, bound);
    set_state(s->mfk_mark, STATE_ASSIGNED, bound);
    set_hidden(s->vol_mark, knob != ENCODER_BIND_VOL);
    set_hidden(s->mfk_mark, knob != ENCODER_BIND_MFK);
}

static void label_changed_cb(Subject *subj, void *user_data) {
    button_data_t *d = (button_data_t *)user_data;

    if (d->disp_btn) set_btn_text(d->disp_btn, d->label_fn());
}

static void slot_refresh(disp_btn_t *s) {
    button_data_t *d = s->data;

    if (!d) return;
    switch (d->type) {
        case BTN_TEXT:
            set_btn_text(s, d->label);
            break;
        case BTN_TEXT_FN:
            set_btn_text(s, d->label_fn());
            /* the label follows its setting while shown (slot_clear() ends it) */
            if (d->subj && !d->observer) d->observer = d->subj->subscribe_delayed(label_changed_cb, d);
            break;
        default:
            set_btn_text(s, "");
    }
    set_state(s->parent, LV_STATE_CHECKED, d->mark);
    set_state(s->parent, STATE_MARK_OK, d->mark && d->mark_ok);
    set_state(s->parent, LV_STATE_DISABLED, d->disabled);
    marks_refresh(s);
}

static void slot_clear(disp_btn_t *s) {
    button_data_t *d = s->data;

    set_btn_text(s, "");
    lv_obj_clear_state(s->parent, LV_STATE_CHECKED | LV_STATE_DISABLED | STATE_MARK_OK);
    for (lv_obj_t *m : {s->vol_mark, s->mfk_mark}) {
        lv_obj_clear_state(m, STATE_ASSIGNED);
        lv_obj_add_flag(m, LV_OBJ_FLAG_HIDDEN);
    }
    if (d) {
        d->disp_btn = NULL;
        if (d->observer) {
            d->observer->unsubscribe();
            delete d->observer;
            d->observer = NULL;
        }
        s->data = NULL;
    }
}

static lv_obj_t *make_mark(lv_obj_t *btn, lv_coord_t x, lv_coord_t y, bool mfk) {
    lv_obj_t *m = lv_obj_create(btn);

    lv_obj_set_pos(m, x, y);
    lv_obj_clear_flag(m, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_style(m, &btn_mark_style, 0);
    if (theme_shape.knob_mark_by_encoder) {
        lv_obj_set_style_bg_color(m, mfk ? TC(btn_mark_active) : TC(warn), 0);
        lv_obj_set_style_opa(m, LV_OPA_30, 0);
        lv_obj_set_style_opa(m, LV_OPA_60, STATE_ASSIGNED);
        lv_obj_set_style_opa(m, LV_OPA_COVER, STATE_ACTIVE);
        return m;
    }

    lv_obj_add_style(m, &btn_mark_assigned_style, STATE_ASSIGNED);
    lv_obj_add_style(m, &btn_mark_active_style, STATE_ACTIVE);
    if (mfk && theme_shape.mono) {   /* 1bit: hollow MFK, solid VOL */
        lv_obj_set_style_bg_color(m, TC(btn), 0);
        lv_obj_set_style_border_width(m, 1, 0);
        lv_obj_set_style_border_color(m, TC(text), 0);
    } else if (mfk && theme_hex(TC_info) != theme_hex(TC_btn_mark_active)) {
        lv_obj_set_style_bg_color(m, TC(info), 0);
    }
    return m;
}

/* Pointer on an F-slot: press and release the same key the front panel uses, so the
 * hold time (HOLD_MS / keypad_set_long_time) and Hide-buttons wake match a real key. */
static void slot_event_cb(lv_event_t *e) {
    uint8_t         n    = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    keypad_key_t    key  = (keypad_key_t)(KEYPAD_F1 + n);

    if (code == LV_EVENT_PRESSED) {
        ctl_local_input();
        if (backlight_tick()) {
            return;     /* woke the screen: that was the press's job */
        }
        keypad_button(key, 1);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        keypad_button(key, 0);
    }
}

static void make_slot(disp_btn_t *s, lv_obj_t *parent, lv_coord_t x, uint8_t idx) {
    lv_obj_t *f = lv_obj_create(parent);

    s->parent = f;
    lv_obj_add_flag(f, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_remove_style_all(f);
    lv_obj_add_style(f, &btn_style, 0);
    lv_obj_add_style(f, &btn_active_style, LV_STATE_CHECKED);
    lv_obj_add_style(f, &btn_ok_style, STATE_MARK_OK);
    lv_obj_add_style(f, &btn_disabled_style, LV_STATE_DISABLED);
    /* Drawn buttons: 1 px apart on every side, more when the theme says (btn_gap) */
    lv_obj_set_pos(f, x + BTN_INSET, BOARD_DISP_H - BTN_HEIGHT + BTN_INSET);
    lv_obj_set_size(f, BTN_WIDTH - 2 * BTN_INSET, BTN_HEIGHT - 2 * BTN_INSET);
    lv_obj_add_flag(f, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(f, slot_event_cb, LV_EVENT_PRESSED, (void *)(intptr_t)idx);
    lv_obj_add_event_cb(f, slot_event_cb, LV_EVENT_RELEASED, (void *)(intptr_t)idx);
    lv_obj_add_event_cb(f, slot_event_cb, LV_EVENT_PRESS_LOST, (void *)(intptr_t)idx);

    /* Knob marks: a bar on the left edge, a line along the top, or the theme's LED */
    lv_coord_t mx = theme_shape.mark[1] ? theme_shape.mark[0] : 0;
    lv_coord_t my = theme_shape.mark[1] ? (BTN_HEIGHT - 2 - theme_shape.mark[2]) / 2 : theme_shape.deck ? 0 : 10;

    s->vol_mark = make_mark(f, mx, my, false);
    s->mfk_mark = make_mark(f, mx, my, true);

    s->label = lv_label_create(f);
    lv_obj_center(s->label);
    lv_obj_set_style_text_align(s->label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_clear_flag(s->label, LV_OBJ_FLAG_CLICKABLE);

    s->value = lv_label_create(f);
    lv_obj_set_style_text_font(s->value, &sony_32, 0);
    lv_obj_set_style_text_color(s->value, TC(btn_text), 0);
    lv_obj_align(s->value, LV_ALIGN_BOTTOM_MID, 0, -5);
    lv_obj_add_flag(s->value, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s->value, LV_OBJ_FLAG_CLICKABLE);
}

static void knob_binds_cb(Subject *subj, void *user_data) {
    knob_binds = cfg_sm.p_encoder_bind.get();
    for (disp_btn_t &s : slots) slot_refresh(&s);
}

/* The APP pages from the apps that are not hidden (#351): four to a page in the pages' order, the page buttons
 * named "(APP 2:5)" for as many pages as that takes and linked in a ring of those. A page past the last one in use
 * is the last one over again, its page button on to the first: a window that opened from such a page and comes
 * back to it (dialog.prev_page) finds apps there, not an empty bar */
static char app_page_names[APP_PAGES][16];

static size_t app_pages_fill() {
    uint8_t  order[APP_BTNS], left[APP_BTNS];
    uint32_t out = apps_menu_hidden();      /* the apps taken out */

    for (size_t i = 0; i < APP_BTNS; i++) order[i] = (uint8_t)app_btns[i].id;

    size_t pages = (size_t)apps_pages(apps_shown(order, APP_BTNS, out, left), APPS_PER_PAGE);

    for (size_t p = 0; p < APP_PAGES; p++) {
        buttons_page_t *page  = buttons_group_app[p];
        button_data_t  *first = page->items[0];
        size_t          from  = p < pages ? p : pages - 1;

        for (int i = 0; i < APPS_PER_PAGE; i++) {
            int id = apps_page_app(order, APP_BTNS, out, APPS_PER_PAGE, (int)p, i);

            page->items[i + 1] = NULL;
            for (size_t b = 0; id >= 0 && b < APP_BTNS; b++) {
                if (app_btns[b].id == id) page->items[i + 1] = app_btns[b].btn;
            }
        }
        snprintf(app_page_names[p], sizeof(app_page_names[p]), "(APP %d:%d)", (int)from + 1, (int)pages);
        first->label = app_page_names[p];
        first->next  = buttons_group_app[(from + 1) % pages];
        first->prev  = buttons_group_app[(from + pages - 1) % pages];
    }
    for (auto &g : groups) {
        if (g.pages == buttons_group_app) g.n = pages;
    }
    return pages;
}

/* Settings > Apps, or the web page, hid or showed an app: the pages again, and when one of them is on the bar now,
 * the page at its place, or the last one when there are fewer */
static void apps_hidden_cb(Subject *subj, void *user_data) {
    size_t at = APP_PAGES;

    for (size_t p = 0; p < APP_PAGES; p++) {
        if (cur_page == buttons_group_app[p]) at = p;
    }
    size_t n = app_pages_fill();

    if (at < APP_PAGES) buttons_load_page(buttons_group_app[at < n ? at : n - 1]);
}

/* CW peak only where the base has it: not on an X6200 with Xiegu's base. Looked at each time the
 * page comes up: at the start of an X6200 its base may answer some seconds late (hw_x6200.c, ext_detect) */
static void cw_page_fill() {
    bool has = (radio_caps() & HW_CAP_CW_PEAK) != 0;

    page_cw_1.items[2] = has ? &btn_cw_peak : NULL;
}

void buttons_init(lv_obj_t *parent) {
    /* No auto notch where the base has none (X6100 boards before revision 3) */
    if (!(radio_caps() & HW_CAP_DNF_AUTO)) page_dfn_1.items[4] = NULL;
    app_pages_fill();   /* the APP pages without the hidden apps, before their ring is linked */

    for (const auto &g : groups) {
        for (size_t i = 0; i < g.n; i++) {
            button_data_t *first = g.pages[i]->items[0];

            if (first->press != button_next_page_cb) continue;   /* DFL: one page */
            first->next = g.pages[(i + 1) % g.n];
            first->prev = g.pages[(i + g.n - 1) % g.n];
        }
    }
    buttons_home_update();
    for (int i = 0; i < BUTTONS; i++) make_slot(&slots[i], parent, i * BTN_WIDTH, (uint8_t)i);
    hidden = false;     /* made shown (a theme change), the knob lines too (knobs_init()) */
    cfg_sm.p_encoder_bind.subscribe_delayed_and_notify(knob_binds_cb, NULL);
    static bool subscribed;      /* once: this runs again at a theme change */

    if (!subscribed) {
        log_power_init();
        cfg_sm.p_apps_hidden.subscribe_delayed(apps_hidden_cb, NULL);
        subscribed = true;
    }
}

void buttons_hide(bool hide) {
    if (hide == hidden) return;
    hidden = hide;
    for (disp_btn_t &s : slots) set_hidden(s.parent, hide);
    knobs_hide(hide);
}

bool buttons_hidden() {
    return hidden;
}

static uint32_t land_index[BUTTONS];   /* their place among the main screen's children */

void buttons_vertical(lv_obj_t *parent, lv_coord_t w, lv_coord_t h) {
    lv_coord_t bw = w - 2 * BTN_INSET, bh = h - 2 * BTN_INSET;

    buttons_hide(false);    /* Hide buttons is the main screen's: the walkie's column always shows */
    for (uint8_t i = 0; i < BUTTONS; i++) {
        lv_obj_t           *f = slots[i].parent;
        const lv_img_dsc_t *img;

        land_index[i] = lv_obj_get_index(f);
        lv_obj_set_parent(f, parent);
        lv_obj_set_pos(f, BTN_INSET, i * h + BTN_INSET);
        lv_obj_set_size(f, bw, bh);
        /* the state images at this size too (the normal one is set with the text) */
        if ((img = theme_image(TI_btn_active, bw, bh))) lv_obj_set_style_bg_img_src(f, img, LV_STATE_CHECKED);
        if ((img = theme_image(TI_btn_off, bw, bh))) lv_obj_set_style_bg_img_src(f, img, LV_STATE_DISABLED);
        slot_refresh(&slots[i]);
    }
}

void buttons_horizontal(lv_obj_t *parent) {
    for (uint8_t i = 0; i < BUTTONS; i++) {
        lv_obj_t *f = slots[i].parent;

        lv_obj_set_parent(f, parent);
        lv_obj_move_to_index(f, land_index[i]);
        lv_obj_set_pos(f, i * BTN_WIDTH + BTN_INSET, BOARD_DISP_H - BTN_HEIGHT + BTN_INSET);
        lv_obj_set_size(f, BTN_WIDTH - 2 * BTN_INSET, BTN_HEIGHT - 2 * BTN_INSET);
        lv_obj_remove_local_style_prop(f, LV_STYLE_BG_IMG_SRC, LV_STATE_CHECKED);
        lv_obj_remove_local_style_prop(f, LV_STYLE_BG_IMG_SRC, LV_STATE_DISABLED);
        slot_refresh(&slots[i]);
    }
}

void buttons_refresh(button_data_t *data) {
    if (data->disp_btn) slot_refresh(data->disp_btn);
}

void buttons_mark(button_data_t *data, bool val) {
    if (!data) return;
    data->mark = val;
    buttons_refresh(data);
}

void buttons_disabled(button_data_t *data, bool val) {
    data->disabled = val;
    buttons_refresh(data);
}

/* An encoder moved to another control: its LED goes to that button */
void buttons_refresh_marks() {
    for (disp_btn_t &s : slots) {
        if (s.parent) marks_refresh(&s);   /* not before buttons_init() */
    }
}

void buttons_screen_rec_update() {
    buttons_refresh(&btn_screen_rec);
}

/* ---- spoken feedback (voice.cpp) ---- */

static constexpr size_t button_text_size = 96;
static constexpr char unavailable[] = ", unavailable";

/* The button's text as shown now, "Name:\nvalue" as "Name, value" */
static const char *button_text(button_data_t *d) {
    static char s[button_text_size];
    const char *t = d->type == BTN_TEXT_FN ? d->label_fn() : d->type == BTN_TEXT ? d->label : "";
    const char *c = t ? strstr(t, ":\n") : NULL;

    if (!t) {
        s[0] = '\0';
    } else if (c) {
        snprintf(s, sizeof(s), "%.*s, %s", (int)(c - t), t, c + 2);
    } else {
        int  page, pages, len = 0;
        char name[40];

        /* a page key, "(BANDS\n1:1)": said "BANDS, page 1 of 1" */
        if (sscanf(t, "(%39[^\n]\n%d:%d)%n", name, &page, &pages, &len) == 3 && len && !t[len])
            snprintf(s, sizeof(s), "%s, page %d of %d", name, page, pages);
        else
            snprintf(s, sizeof(s), "%s", t);
    }
    /* a word split for the screen, "Propa-\ngation", is said whole; other line breaks are spaces */
    char *w = s;
    for (const char *p = s; *p; p++) {
        if (p[0] == '-' && p[1] == '\n') {
            p++;
            continue;
        }
        *w++ = *p == '\n' ? ' ' : *p;
    }
    *w = '\0';
    return s;
}

static void page_keys(char *out, size_t size) {
    char   labels[5][button_text_size] = {};
    size_t lengths[5] = {};
    size_t needed = 1;
    int    last = -1;

    if (!out || !size) return;
    out[0] = 0;
    for (int i = 0; cur_page && i < 5; i++) {
        button_data_t *d = cur_page->items[i];

        if (!d) continue;
        const char *raw = d->type == BTN_TEXT_FN ? d->label_fn() : d->type == BTN_TEXT ? d->label : NULL;

        if (raw && raw[0] == '(') continue;      /* the page's own name button */
        const char *t = button_text(d);

        if (!t || !t[0]) continue;
        lengths[i] = strlen(t);
        memcpy(labels[i], t, lengths[i] + 1);
        needed += (last < 0 ? 3 : 5) + lengths[i] + (d->disabled ? sizeof(unavailable) - 1 : 0);
        last = i;
    }

    /* Shorten the longest earlier labels only if necessary, keeping the last key and every "unavailable". */
    while (needed > size && last > 0) {
        int i = std::max_element(lengths, lengths + last) - lengths;
        if (lengths[i] <= 1) break;
        do {
            lengths[i]--;
            needed--;
        } while (lengths[i] && (labels[i][lengths[i]] & 0xc0) == 0x80);
        labels[i][lengths[i]] = '\0';
    }
    size_t n = 0;
    for (int i = 0; i <= last && n < size; i++) {
        if (!labels[i][0]) continue;
        n += snprintf(out + n, size - n, "%sF%d %s%s", n ? ", " : "", i + 1, labels[i],
                      cur_page->items[i]->disabled ? unavailable : "");
    }
}

void buttons_page_text(char *out, size_t size) {
    /* voice_focus_read_full reserves 300 bytes for the keys including the prefix added by say_screen. */
    page_keys(out, std::min(size, 300 - (sizeof(". F-keys: ") - 1)));
}

/* A page loaded: "(SETTINGS\n1:3)" on its first button is said "SETTINGS page 1" */
static void say_page(buttons_page_t *page) {
    button_data_t *first = page->items[0];

    if (page == &page_dfl && voice_auto_active()) {    /* DFL's one page has no page button to name it */
        char s2[600];
        size_t n2 = (size_t)snprintf(s2, sizeof(s2), "Filter page");

        for (int i = 0; i < 5 && n2 + 8 < sizeof(s2); i++) {
            button_data_t *d = page->items[i];

            if (!d) continue;
            const char *t = button_text(d);

            if (!t || !t[0]) continue;
            n2 += snprintf(s2 + n2, sizeof(s2) - n2, "%s F%d %s%s", i == 0 ? "." : ",", i + 1, t,
                           d->disabled ? unavailable : "");
        }
        voice_say_clean(s2, true);
        return;
    }
    if (voice_auto_active() && (!first || first->type != BTN_TEXT || !first->label || first->label[0] != '(')) {
        char keys[600];

        cur_page = page;
        page_keys(keys, sizeof(keys));
        if (keys[0]) voice_focus_hint_add(keys);
        return;
    }
    if (!first || first->type != BTN_TEXT || !first->label || first->label[0] != '(' || !voice_auto_active()) {
        return;
    }

    char        name[48];
    int         num = 0;
    const char *p = first->label + 1;
    size_t      n = 0;

    while (*p && *p != '\n' && *p != ' ' && *p != ')' && n + 1 < sizeof(name)) {
        name[n++] = *p++;
    }
    name[n] = '\0';
    while (*p == '\n' || *p == ' ') p++;
    if (sscanf(p, "%d:", &num) == 1 && n) {
        char   s2[600];
        size_t n2;

        snprintf(s2, sizeof(s2), "%s page %d", name, num);
        n2 = strlen(s2);
        /* What F2 to F5 hold: "VOL page 1. F2 Volume, 25, F3 Squelch, 0, ..." */
        for (int i = 1; i < 5 && n2 + 8 < sizeof(s2); i++) {
            button_data_t *d = page->items[i];

            if (!d) continue;
            const char *t = button_text(d);

            if (!t || !t[0]) continue;
            n2 += snprintf(s2 + n2, sizeof(s2) - n2, "%s F%d %s%s", i == 1 ? "." : ",", i + 1, t,
                           d->disabled ? unavailable : "");
        }
        if (voice_focus_hint_waiting()) {
            voice_focus_hint_add(s2);   /* a window opening: with its name, not cut short by it */
        } else {
            voice_say_clean(s2, true);
        }
    }
}

void buttons_load(uint8_t n, button_data_t *data) {
    slot_clear(&slots[n]);
    slots[n].data = data;
    if (data) {
        data->disp_btn = &slots[n];
        slot_refresh(&slots[n]);
    }
}

/* All five cleared first: a button on both pages must not be cleared after its new show.
 * No page (an app's page button without one): the buttons stay empty */
void buttons_load_page(buttons_page_t *page) {
    buttons_unload_page();
    if (page == &home && !custom_home) page = &buttons_page_vol_1;   /* reset while an app was open */
    if (!page) return;
    if (page == &page_cw_1) cw_page_fill();
    cur_page = page;
    for (uint8_t i = 0; i < BUTTONS; i++) buttons_load(i, page->items[i]);
    say_page(page);
}

void buttons_unload_page() {
    log_power_cancel_entry();
    cur_page = NULL;
    for (disp_btn_t &s : slots) slot_clear(&s);
}

void button_next_page_cb(button_data_t *data) {
    buttons_load_page(data->next);
}

/* No page found leaves the buttons as they are: loading none would empty them */
void button_prev_page_cb(button_data_t *data) {
    buttons_page_t *page = buttons_page_before(data);

    if (page) buttons_load_page(page);
}

void buttons_press(uint8_t n, bool hold) {
    if (log_power_cancel_entry()) return;   /* the keys under the keypad */
    button_data_t *d = slots[n].data;

    if (!d) {
        if (voice_auto_active()) voice_say_text_fmt("F%d, not used", n + 1);   /* an empty place on this page */
        return;
    }
    if (d->disabled) {
        if (voice_auto_active()) {
            char s[96];

            snprintf(s, sizeof(s), "%s, unavailable", button_text(d));
            voice_say_clean(s, false);
        }
        return;
    }
    /* A page button held goes one page back in every app and on every bar, as the main screen's and JS8's did:
     * most apps gave theirs only the press (FT8, the cluster, the messages, the CW keyboard, #317). One with a
     * hold of its own keeps it */
    action_t fn = hold ? buttons_hold_fn(d) : d->press;

    if (!fn) {
        if (voice_auto_active()) {
            char s[120];

            snprintf(s, sizeof(s), "%s, %s", button_text(d), hold ? "no long press" : "not used");
            voice_say_clean(s, false);
        }
        return;
    }

    /* Spoken feedback: a press that said nothing itself (no message, no page) says its button as it
     * reads now, a toggle its new state */
    uint32_t said = voice_say_count();

    fn(d);
    if (voice_auto_active() && voice_say_count() == said && slots[n].data == d) {
        voice_say_clean(button_text(d), false);
    }
}

/* A group's key: its next page when one of its pages is shown, else its first */
void buttons_load_page_group(buttons_group_t group) {
    for (const auto &g : groups) {
        if (g.pages != group) continue;
        /* GEN from home falls through to VOL 1. From another group or the
         * last MFK page it returns to home. Walkie has its own pages. */
        if (group == buttons_group_gen && custom_home && !walkie_on() &&
            (!buttons_group_shown(group) || cur_page == g.pages[g.n - 1])) {
            buttons_load_home();
            return;
        }
        for (size_t i = 0; i < g.n; i++) {
            button_data_t *first = cur_page == g.pages[i] ? cur_page->items[0] : NULL;

            if (first && first->next) {
                first->press(first);
                return;
            }
        }
        buttons_load_page(group[0]);
        return;
    }
}

bool buttons_group_shown(buttons_group_t group) {
    if (group == buttons_group_gen && cur_page == &home) return true;
    for (const auto &g : groups) {
        if (g.pages != group) continue;
        for (size_t i = 0; i < g.n; i++) {
            if (cur_page == g.pages[i]) return true;
        }
    }
    return false;
}

buttons_page_t *buttons_get_cur_page() {
    return cur_page;
}

/* ---- the text on a button ---- */

/* The button's size as set (the walkie screen's are narrower and taller) */
static lv_coord_t btn_w(disp_btn_t *b) {
    return lv_obj_get_style_width(b->parent, 0);
}

static lv_coord_t btn_h(disp_btn_t *b) {
    return lv_obj_get_style_height(b->parent, 0);
}

static bool btn_narrow(disp_btn_t *b) {
    return btn_w(b) < BTN_WIDTH - 2 * BTN_INSET;
}

/* VISION: the biggest size the label fits in, on one line or two ("Start\nAuto RX") */
static const lv_font_t *vision_label_font(disp_btn_t *b, const char *text) {
    static const lv_font_t *const sizes[] = {&sony_28, &sony_24, &sony_20, &sony_16, &sony_14};
    lv_coord_t                    w = btn_w(b) - 8, h = btn_h(b);
    lv_point_t                    size;

    for (const lv_font_t *f : sizes) {
        lv_txt_get_size(&size, text, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x <= w && size.y <= h) return f;
    }
    return &sony_14;
}

/* The value in a narrow button (walkie): the biggest size that fits its width ("3200 Hz") */
static const lv_font_t *narrow_value_font(disp_btn_t *b, const char *text) {
    static const lv_font_t *const sizes[] = {&sony_32, &sony_28, &sony_24, &sony_20};
    lv_point_t                    size;

    for (const lv_font_t *f : sizes) {
        lv_txt_get_size(&size, text, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x <= btn_w(b) - 8) return f;
    }
    return &sony_18;
}

/* The theme's one size for the text of every button (theme_shape.btn_text_size), and the sizes
 * under it for a text too wide for it */
static const struct {
    int16_t          size;
    const lv_font_t *font;
} btn_sizes[] = {{16, &sony_16}, {18, &sony_18}, {20, &sony_20}, {22, &sony_22}, {24, &sony_24}, {26, &sony_26},
                 {28, &sony_28}, {30, &sony_30}, {32, &sony_32}, {34, &sony_34}, {36, &sony_36}};

/* The theme's size, smaller where two lines of it do not fit the button's height (a taller font,
 * btn_gap): then the whole row takes the smaller one, a text on one line as one on two */
static int btn_size_index(disp_btn_t *b) {
    int i = 0;

    while (i + 1 < (int)ARRAY_SIZE(btn_sizes) && btn_sizes[i + 1].size <= theme_shape.btn_text_size) i++;
    while (!theme_amber && i > 0 && 2 * lv_font_get_line_height(btn_sizes[i].font) > btn_h(b)) i--;   /* Amber Trey: one line */
    return i;
}

/* The text in f, on its one line or two, inside the button */
static bool btn_fits(disp_btn_t *b, const char *text, const lv_font_t *f) {
    lv_point_t size;

    lv_txt_get_size(&size, text, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x <= btn_w(b) - 8 && size.y <= btn_h(b);
}

/* The theme's size, or the biggest under it that the text fits in */
static const lv_font_t *btn_font(disp_btn_t *b, const char *text) {
    int i = btn_size_index(b);

    while (i > 0 && !btn_fits(b, text, btn_sizes[i].font)) i--;
    return btn_sizes[i].font;
}

static bool ascii_letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* The word of n letters at w is a unit ("2950 Hz", "15 wpm", "20m"); another word after a number is
 * not ("599 Nr", a JTTY key's name) */
static bool btn_unit(const char *w, size_t n) {
    static const char *const units[] = {"Hz", "kHz", "MHz", "W", "dB", "dBm", "wpm", "ms", "s", "min",
                                        "m", "cm", "km"};

    for (const char *u : units)
        if (strlen(u) == n && !strncmp(u, w, n)) return true;
    return false;
}

/* Capitals (btn_caps), a unit after a number as it is: "Filter high:\n2950 Hz" -> "FILTER HIGH:\n2950 Hz",
 * as the deck's state rows write "STEP 500 Hz" */
static void btn_upper(char *out, size_t size, const char *text) {
    bool   unit = false;   /* in a unit right after a number */
    size_t n    = 0;

    for (const char *c = text; *c && n + 1 < size; c++) {
        if (ascii_letter(*c) && (c == text || !ascii_letter(c[-1]))) {
            const char *p = c, *e = c;

            while (p > text && p[-1] == ' ') p--;
            while (ascii_letter(*e)) e++;
            unit = p > text && p[-1] >= '0' && p[-1] <= '9' && btn_unit(c, e - c);
        }
        out[n++] = !unit && *c >= 'a' && *c <= 'z' ? *c - 'a' + 'A' : *c;
    }
    out[n] = '\0';
    i18n_upper(out, size, out, false);   /* a translation's letters beyond ASCII (é as É) */
}

/* "Name:\nvalue": the name (text_head) over the value, both in the button's size; deck: "Volume 30" on
 * one line, the name grey, and the name over the value only where one line does not fit */
static void btn_name_value(disp_btn_t *b, const char *name, const char *value) {
    char             two[64];
    const lv_font_t *f   = NULL;
    bool             one = false;
    lv_point_t       ns, vs;

    snprintf(two, sizeof(two), "%s\n%s", name, value);
    for (int i = btn_size_index(b); !f; i--) {
        const lv_font_t *t = btn_sizes[i].font;

        lv_txt_get_size(&ns, name, t, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        lv_txt_get_size(&vs, value, t, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        one = theme_shape.deck && ns.x + 6 + vs.x <= btn_w(b) - 8;
        if (one || btn_fits(b, two, t) || i == 0) f = t;
    }
    lv_label_set_text(b->label, name);
    lv_obj_set_style_text_font(b->label, f, 0);
    lv_obj_set_style_text_color(b->label, theme_shape.deck ? TC(text_dim) : TC(text_head), 0);
    lv_label_set_text(b->value, value);
    lv_obj_set_style_text_font(b->value, f, 0);
    if (one) {
        lv_obj_align(b->label, LV_ALIGN_CENTER, -(vs.x + 6) / 2, 0);
        lv_obj_align(b->value, LV_ALIGN_CENTER, (ns.x + 6) / 2, 0);
    } else {   /* the two lines as one block in the middle, as an action's two lines */
        lv_coord_t h = lv_font_get_line_height(f);

        lv_obj_align(b->label, LV_ALIGN_CENTER, 0, -h / 2);
        lv_obj_align(b->value, LV_ALIGN_CENTER, 0, h - h / 2);
    }
    lv_obj_clear_flag(b->value, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(b->parent, TC(btn), 0);
}

/* "Name:\nvalue" is a name over its value; "(PAGE 1:2)" is a page button, drawn darker; anything
 * else is an action, centred. All of them in the theme's one size (btn_text_size), in capitals where
 * the theme says so (btn_caps); VISION and the walkie's narrow buttons fit each text to the button. */
static void set_btn_text(disp_btn_t *b, const char *text) {
    bool even = !theme_shape.vision && !btn_narrow(b);
    char upper[64];

    text = i18n_tr(text);   /* the language's, before the capitals and the line split: its file has the code's text */
    if (even && theme_shape.btn_caps) {
        btn_upper(upper, sizeof(upper), text);
        text = upper;
    }
    const char *nl = strchr(text, '\n');

    if (nl && nl > text && nl[-1] == ':') {
        char name[32];
        snprintf(name, sizeof(name), "%.*s", (int)(nl - text - 1), text);
        if (even) {
            btn_name_value(b, name, nl + 1);
            return;
        }
        /* A small name over the value; VISION: the value as big as the button takes (capitals and
         * digits: no overlap); narrow: the biggest that fits its width */
        bool fit = lv_font_get_line_height(&sony_22) + lv_font_get_line_height(&sony_32) + 9
                   <= btn_h(b);
        lv_label_set_text(b->label, name);
        lv_obj_set_style_text_font(b->label, &sony_18, 0);
        lv_obj_set_style_text_color(b->label, TC(text_head), 0);
        lv_obj_align(b->label, LV_ALIGN_TOP_MID, 0, theme_shape.vision ? 0 : fit ? 4 : 2);
        lv_obj_set_style_text_font(b->value, btn_narrow(b) ? narrow_value_font(b, nl + 1) : &sony_30, 0);
        lv_obj_align(b->value, LV_ALIGN_BOTTOM_MID, 0, theme_shape.vision ? 0 : fit ? -5 : -2);
        lv_label_set_text(b->value, nl + 1);
        lv_obj_clear_flag(b->value, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(b->parent, TC(btn), 0);
        return;
    }

    bool page = text[0] == '(';
    if (page) {
        char   t[32];
        size_t n = 0;
        for (const char *c = text; *c && n < sizeof(t) - 1; c++)
            if (*c != '(' && *c != ')') t[n++] = *c;
        t[n] = '\0';
        lv_label_set_text(b->label, t);
    } else if (theme_amber && strchr(text, '\n')) {   /* Amber Trey: "Spectrum Zoom" on one line, two did not fit */
        char t[64];
        snprintf(t, sizeof(t), "%s", text);
        for (char *c = t; *c; c++)
            if (*c == '\n') *c = ' ';
        lv_label_set_text(b->label, t);
    } else {
        lv_label_set_text(b->label, text);
    }
    const char *shown = lv_label_get_text(b->label);
    lv_obj_set_style_text_font(b->label, even ? btn_font(b, shown) : vision_label_font(b, shown), 0);
    if (page) lv_obj_set_style_text_color(b->label, TC(btn_page_text), 0);
    else lv_obj_remove_local_style_prop(b->label, LV_STYLE_TEXT_COLOR, 0);   /* the button's: btn_text, btn_active_text, btn_off_text */
    lv_obj_center(b->label);
    lv_obj_add_flag(b->value, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(b->parent, page ? TC(btn_page) : TC(btn), 0);
    /* Themes with images: the page button's own, else the button's */
    const lv_img_dsc_t *img = page ? theme_image(TI_btn_page, btn_w(b), btn_h(b)) : NULL;
    if (!img) img = theme_image(TI_btn, btn_w(b), btn_h(b));
    if (img) lv_obj_set_style_bg_img_src(b->parent, img, 0);
}
