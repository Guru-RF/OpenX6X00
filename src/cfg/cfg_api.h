#pragma once

// C-compatible API for the SettingsManager's parameters (Stage B). This header
// is the umbrella entry point for C (and C++) consumers: it aggregates the
// per-type C-API headers and exposes the opaque extern parameter pointers,
// filled by cfg_api_init().
//
// Per-type APIs (all included here for convenience):
//   - subject_api.h            generic Subject/SubjectT/Observer helpers
//   - parameter_api.h          Parameter<T> typed get/set
//   - computed_api.h           ComputedParameter<T> set/get
//   - atu_cache_api.h          ATU tuner-network cache
//   - settings_manager_api.h   init, flush, band/VFO switching, freq helpers
//
// All accessors route through Parameter<T>::set / SubjectT<T>::get, so
// validators, deferred-write enqueue and observer notifications all apply.
// Ownership: the parameters (and the SettingsManager singleton) are static and
// owned by C++ (cfg_api.cpp). C code only receives/holds opaque pointers and
// must never free them. Observers returned by *_subscribe are owned by C/UI
// code and freed with param_unsubscribe.
//
// cfg_api_init() does NOT open the DB or call cfg_db_init(): the caller owns
// the sqlite3 connection and table initialisation (avoids double-Init).

#include "computed_api.h"
#include "subject_api.h"
#include "parameter_api.h"
#include "atu_cache_api.h"
#include "settings_manager_api.h"

#ifdef __cplusplus
extern "C" {
#endif

// --- Opaque extern globals, filled by cfg_api_init() ---
// Each maps to a concrete public SettingsManager member. Int params map to
// ParamInt, scaled-float params to ParamFloat (read-only), and p_encoder_bind (a string)
// to ParamText. The extern list is the exhaustive set of C-reachable
// parameters — every SettingsManager parameter is exposed so migrating C/C++
// consumers can read/write the same values through one API.
//
// Grouped by storage scope: GLOBAL -> BAND -> MODE -> OTHER (Transverter) ->
// COMPUTED (current operating state, not persisted).

// --- GLOBAL params (flat `params` table) ---
extern ParamInt         *cfg_volume;            // p_volume
extern ParamInt         *cfg_squelch;           // p_squelch
extern ParamInt         *cfg_rfgain;            // p_rfgain
extern ParamInt         *cfg_rit;               // p_rit
extern ParamInt         *cfg_xit;               // p_xit
extern ParamFloat       *cfg_pwr;               // p_pwr
extern ParamInt         *cfg_bat_10w;           // p_bat_10w
extern ParamInt         *cfg_band_id;           // p_band_id (persisted current band)
extern ParamInt         *cfg_mic;               // p_mic
extern ParamInt         *cfg_wefax_align;       // p_wefax_align, WEFAX picture shift
extern ParamInt         *cfg_wefax_tilt;        // p_wefax_tilt, WEFAX picture slant
extern ParamInt         *cfg_wefax_plan;        // p_wefax_plan, WEFAX Auto Plan on when the app opens
extern ParamInt         *cfg_wefax_night;       // p_wefax_night, WEFAX charts dimmed: 0 Auto (sun down), 1 On, 2 Off
extern ParamInt         *cfg_hmic;              // p_hmic
extern ParamInt         *cfg_imic;              // p_imic
extern ParamInt         *cfg_moni;              // p_moni
extern ParamInt         *cfg_atu_enabled;       // p_atu_enabled

// UI
extern ParamInt         *cfg_auto_level_enabled; // p_auto_level_enabled
extern ParamFloat       *cfg_auto_level_offset;  // p_auto_level_offset
extern ParamInt         *cfg_knob_info;          // p_knob_info
extern ParamInt         *cfg_buttons_hide;       // p_buttons_hide
extern ParamText        *cfg_apps_hidden;        // p_apps_hidden
extern ParamInt         *cfg_knob_press_next;    // p_knob_press_next
extern ParamInt         *cfg_mfk_rings;          // p_mfk_rings
extern ParamInt         *cfg_panel_stripes;      // p_panel_stripes
extern ParamInt         *cfg_decoder_open_here;  // RTTY, WeFax and NavTex at the current dial
extern ParamInt         *cfg_mode_from_plan;     // p_mode_from_plan
extern ParamInt         *cfg_band_region;        // p_band_region
extern ParamInt         *cfg_birdie_marks;       // p_birdie_marks
extern ParamInt         *cfg_spectrum_show;      // p_spectrum_show
extern ParamInt         *cfg_spectrum_height;    // p_spectrum_height
extern ParamInt         *cfg_digi_text_compact;  // p_digi_text_compact
extern ParamInt         *cfg_call_marks;         // p_call_marks
extern ParamInt         *cfg_custom_marks;       // p_custom_marks
extern ParamInt         *cfg_marker_hold;        // p_marker_hold
extern ParamText        *cfg_marker_list;        // p_marker_list
extern ParamInt         *cfg_channel_marks;      // p_channel_marks
extern ParamInt         *cfg_cluster_spots_wf;   // p_cluster_spots_wf
extern ParamInt         *cfg_rigctl;             // p_rigctl
extern ParamInt         *cfg_walkie;             // p_walkie
extern ParamInt         *cfg_walkie_mem;         // p_walkie_mem
extern ParamInt         *cfg_walkie_ch;          // p_walkie_ch
extern ParamInt         *cfg_walkie_mic;         // p_walkie_mic
extern ParamInt         *cfg_walkie_wf;          // p_walkie_wf
extern ParamInt         *cfg_band_plan;          // p_band_plan
extern ParamInt         *cfg_wr12;               // p_wr12 (the X6200: the WR12 on HOST)
extern ParamInt         *cfg_speaker_off;        // p_speaker_off
extern ComputedParamInt *cfg_dial_lock;          // cp_dial_lock: the user's lock on this band and mode
extern ParamInt         *cfg_kbd_layout;         // p_kbd_layout
extern ParamInt         *cfg_mic_updown;         // p_mic_updown: what the hand mic's UP/DOWN do (mic_updown.h)
extern ParamInt         *cfg_smeter_needle;      // p_smeter_needle
extern ParamInt         *cfg_smeter_color;       // p_smeter_color
extern ParamInt         *cfg_wf_palette;         // p_wf_palette
extern ParamInt         *cfg_filter_color;       // p_filter_color
extern ParamInt         *cfg_filter_shade;       // p_filter_shade: 0 edges only, 4 the full shade (#167)
extern ParamInt         *cfg_filter_shade_where; // p_filter_shade_where: 0 the passband shaded, 1 outside it (#250)
extern ParamInt         *cfg_spectrum_line_color; // p_spectrum_line_color
extern ParamInt         *cfg_spectrum_fill_color; // p_spectrum_fill_color
extern ParamInt         *cfg_spectrum_fill_gradient; // p_spectrum_fill_gradient
extern ParamInt         *cfg_spectrum_fill_level; // p_spectrum_fill_level
extern ParamInt         *cfg_smeter_bar_color;   // p_smeter_bar_color
extern ParamInt         *cfg_swr_color;          // p_swr_color
extern ParamInt         *cfg_swr_protect;        // p_swr_protect
extern ParamInt         *cfg_tx_outside_bands;   // p_tx_outside_bands
extern ParamInt         *cfg_tx_ranges;          // p_tx_ranges (tx_ranges_t, #247)
extern SubjectInt       *cfg_tx_ranges_read;     // s_tx_ranges_read: a read of the own list (cfg_tx_ranges_changed)
extern SubjectInt       *cfg_brightness;         // s_brightness: the screen's brightness as set (backlight_set_normal)
extern ParamFloat       *cfg_tune_pwr;           // p_tune_pwr
extern ParamInt         *cfg_tune_time;          // p_tune_time
extern ParamInt         *cfg_smeter_lamp;        // p_smeter_lamp
extern ParamInt         *cfg_broadcast_name;     // p_broadcast_name
extern ParamInt         *cfg_band_list_name;    // p_band_list_name
extern ParamInt         *cfg_cluster_column;     // p_cluster_column
extern ParamInt         *cfg_cluster_order;      // p_cluster_order
extern ParamInt         *cfg_cluster_all_bands;  // p_cluster_all_bands
extern ParamInt         *cfg_waterfall_ref;      // p_waterfall_ref
extern ParamInt         *cfg_smeter_cal;         // p_band_smeter_cal (current band)
extern ParamInt         *cfg_smeter_pre;         // p_smeter_pre
extern ParamInt         *cfg_smeter_att;         // p_smeter_att (X6200: p_band_smeter_att, current band, on a supply)
extern ParamInt         *cfg_smeter_att_bat;     // X6200: p_band_smeter_att_bat, current band, on battery (#125)
extern ParamInt         *cfg_smeter_rfg;         // p_smeter_rfg
extern ParamInt         *cfg_waterfall_speed;    // p_waterfall_speed
extern ParamInt         *cfg_wf_show;            // p_wf_show
extern ParamInt         *cfg_wf_mode;            // p_wf_mode
extern ParamInt         *cfg_wf_3d;              // p_wf_3d
extern ParamInt         *cfg_wf_3d_colors;       // p_wf_3d_colors
extern ParamInt         *cfg_wf_3d_depth;        // p_wf_3d_depth
extern ParamInt         *cfg_wf_3d_tilt;         // p_wf_3d_tilt
extern ParamInt         *cfg_wf_3d_floor;        // p_wf_3d_floor
extern ParamInt         *cfg_wf_3d_peak;         // p_wf_3d_peak
extern ParamInt         *cfg_wf_3d_glide;        // p_wf_3d_glide
extern ParamInt         *cfg_wf_3d_range;        // p_wf_3d_range
extern ParamInt         *cfg_wf_closeup;         // p_wf_closeup

/* The close-up's span for a p_wf_closeup value: 0 (off), 2000, 5000, 10000 Hz */
uint32_t wf_closeup_span_hz(int32_t v);
extern ParamText        *cfg_encoder_bind;       // p_encoder_bind
extern ParamInt         *cfg_power_display;      // p_power_display
extern ParamInt         *cfg_ext_volt_warn;      // tenths of a volt, 0 off
extern ParamInt         *cfg_callsign_show;      // p_callsign_show: the callsign on the main screen (#292)
extern ParamInt         *cfg_freq_one_dot;       // p_freq_one_dot: 14.074000 on the main screen (#344)

// VOX
extern ParamInt *cfg_vox_on;   // p_vox_en
extern ParamInt *cfg_vox_gain; // p_vox_gain
extern ParamInt *cfg_vox_ag;   // p_vox_ag
extern ParamInt *cfg_vox_delay; // p_vox_delay

extern ParamInt *cfg_mail_monitor;   // Mail > Listen, Mercury

// FT8
extern ParamInt *cfg_ft8_show_all;   // p_ft8_show_all
extern ParamInt *cfg_ft8_protocol;   // p_ft8_protocol
extern ParamInt *cfg_ft8_auto;       // p_ft8_auto
extern ParamInt *cfg_ft8_gather_min;
extern ParamInt *cfg_ft8_hold_freq;  // p_ft8_hold_freq
extern ParamInt *cfg_ft8_foryou;     // p_ft8_foryou
extern ParamInt *cfg_ft8_cq_rows;    // p_ft8_cq_rows: CQ rows Edge / Filled (#359)
extern ParamInt *cfg_ft8_auto_sync;  // p_ft8_auto_sync
extern ParamInt *cfg_wspr_tx_pct;    // p_wspr_tx_pct
extern ParamInt *cfg_spot_snap_hold; // p_spot_snap_hold
extern ParamInt *cfg_spot_snap_slow; // p_spot_snap_slow
extern ParamInt *cfg_freq_accel_onset; // p_freq_accel_onset
extern ParamInt *cfg_wspr_tx_freq;   // p_wspr_tx_freq
extern ParamInt *cfg_wspr_upload;    // p_wspr_upload
extern ParamInt *cfg_wspr_dbm;       // p_wspr_dbm
extern ParamInt *cfg_wspr_hop;       // p_wspr_hop
extern ParamInt *cfg_wspr_bands;     // p_wspr_bands
extern ParamInt *cfg_rade_pwr;       // p_rade_pwr
extern ParamInt *cfg_rade_report;    // p_rade_report
extern ParamInt *cfg_pskreporter;    // p_pskreporter
extern ParamInt *cfg_zello_talk_bt;  // p_zello_talk_bt
extern ParamInt *cfg_zello_to_rf;    // p_zello_to_rf
extern ParamInt *cfg_zello_to_zello; // p_zello_to_zello
extern ParamInt *cfg_zello_limit;    // p_zello_limit
extern ParamInt *cfg_zello_pause;    // p_zello_pause
extern ParamInt *cfg_zello_id;       // p_zello_id
extern ParamInt *cfg_zello_id_min;   // p_zello_id_min
extern ParamInt *cfg_svx_talk_bt;    // p_svx_talk_bt
extern ParamInt *cfg_svx_profile;    // p_svx_profile
extern ParamInt *cfg_svx_to_rf;      // p_svx_to_rf
extern ParamInt *cfg_svx_to_svx;     // p_svx_to_svx
extern ParamInt *cfg_svx_limit;      // p_svx_limit
extern ParamInt *cfg_svx_pause;      // p_svx_pause
extern ParamInt *cfg_svx_id;         // p_svx_id
extern ParamInt *cfg_svx_id_min;     // p_svx_id_min
extern ParamInt *cfg_link_ctcss;     // p_link_ctcss
extern ParamInt *cfg_repeater_limit;   // p_repeater_limit
extern ParamInt *cfg_repeater_id_min;  // p_repeater_id_min
extern ParamInt *cfg_dmr_tg;         // p_dmr_tg
extern ParamInt *cfg_field_boot;     // p_field_boot
extern ParamInt *cfg_field_respot;   // p_field_respot
extern ParamInt *cfg_voice_msg_gain; // p_voice_msg_gain
extern ParamInt *cfg_bt_mic_gain; // p_bt_mic_gain
extern ParamInt *cfg_bt_mic_agc; // p_bt_mic_agc
extern ParamInt *cfg_bt_mic_agc_t; // p_bt_mic_agc_t
extern ParamInt *cfg_bt_mic_eq; // p_bt_mic_eq
extern ParamInt *cfg_bt_mic_eq_bass; // p_bt_mic_eq_bass
extern ParamInt *cfg_bt_mic_eq_mid; // p_bt_mic_eq_mid
extern ParamInt *cfg_bt_mic_eq_treble; // p_bt_mic_eq_treble
extern ParamInt *cfg_bt_mic_eq_overs; // p_bt_mic_eq_overs
extern ParamInt *cfg_bt_btn_ptt; // p_bt_btn_ptt
extern ParamInt *cfg_bt_btn_ptt_s; // p_bt_btn_ptt_s
extern ParamInt *cfg_bt_btn_ffrew; // p_bt_btn_ffrew
extern ParamInt *cfg_bt_rx_eq; // p_bt_rx_eq
extern ParamInt *cfg_bt_rx_eq_bass; // p_bt_rx_eq_bass
extern ParamInt *cfg_bt_rx_eq_mid; // p_bt_rx_eq_mid
extern ParamInt *cfg_bt_rx_eq_treble; // p_bt_rx_eq_treble
// Spoken feedback (voice.cpp)
extern ParamInt *cfg_voice_mode;     // p_voice_mode: 0 Off, 1 screen dark, 2 Always
extern ParamInt *cfg_voice_lang;     // p_voice_lang: voice_item[]
extern ParamInt *cfg_voice_rate;     // p_voice_rate, %
extern ParamInt *cfg_voice_pitch;    // p_voice_pitch, %
extern ParamInt *cfg_voice_volume;   // p_voice_volume, %
extern ParamInt *cfg_voice_interrupt;          // p_voice_interrupt
extern ParamInt *cfg_voice_read_text;          // p_voice_read_text
extern ParamInt *cfg_voice_repeat_count;       // p_voice_repeat_count
extern ParamInt *cfg_voice_interrupt_delay_ms;      // p_voice_interrupt_delay_ms
extern ParamInt *cfg_voice_freq_interrupt_delay_ms; // p_voice_freq_interrupt_delay_ms
extern ParamInt *cfg_ft8_max_repeats; // p_ft8_max_repeats
extern ParamInt *cfg_ft8_info;       // p_ft8_info

// SWR scan
extern ParamInt *cfg_swrscan_linear; // p_swrscan_linear
extern ParamInt *cfg_swrscan_span;   // p_swrscan_span
extern ParamInt *cfg_swrscan_quick;  // p_swrscan_quick

// CW
extern ParamInt   *cfg_key_tone;            // p_key_tone
extern ParamInt   *cfg_key_speed;           // p_key_speed
extern ParamInt   *cfg_key_mode;            // p_key_mode
extern ParamInt   *cfg_iambic_mode;         // p_iambic_mode
extern ParamInt   *cfg_key_vol;             // p_key_vol
extern ParamInt   *cfg_key_train;           // p_key_train
extern ParamInt   *cfg_qsk_time;            // p_qsk_time
extern ParamFloat *cfg_key_ratio;           // p_key_ratio
extern ParamInt   *cfg_cw_peak_on;          // p_cw_peak_on
extern ParamInt   *cfg_cw_peak_q;           // p_cw_peak_q
extern ParamInt   *cfg_paddle_map[4];       // p_paddle_kbd, _btn, _midi, _ser (paddle_src_t order)
extern ParamInt   *cfg_paddle_swap;         // p_paddle_swap
extern ParamInt   *cfg_paddle_serial;       // p_paddle_serial

// CW decoder
extern ParamInt   *cfg_cwt_level;           // p_cwt_level
extern ParamInt   *cfg_cwt_group;           // p_cwt_group
extern ParamInt   *cfg_cwt_speed_held;      // p_cwt_speed_held
extern ParamInt   *cfg_cwt_tx_fixed;        // p_cwt_tx_fixed
extern ParamInt   *cfg_cwt_copy_level;      // p_cwt_copy_level
extern ParamInt   *cfg_cwt_copy_group;      // p_cwt_copy_group
extern ParamInt   *cfg_cw_decoder;         // p_cw_decoder
extern ParamInt   *cfg_cw_tune;            // p_cw_tune
extern ParamInt   *cfg_cw_tune_place;      // p_cw_tune_place: the bars and the WPM in the frequency strip (#308)
extern ParamInt   *cfg_cw_tune_position;   // p_cw_tune_position: the bars on the spectrum (#606)
extern ParamInt   *cfg_cw_live;            // p_cw_live
extern ParamInt   *cfg_cw_deep;            // p_cw_deep
extern ParamFloat *cfg_cw_decoder_snr;     // p_cw_decoder_snr

// AGC
extern ParamInt *cfg_agc_hang;  // p_agc_hang
extern ParamInt *cfg_agc_knee;  // p_agc_knee
extern ParamInt *cfg_agc_slope; // p_agc_slope

// DSP
extern ParamInt *cfg_dnf;        // p_dnf
extern ParamInt *cfg_dnf_center; // p_dnf_center
extern ParamInt *cfg_dnf_width;  // p_dnf_width
extern ParamInt *cfg_dnf_auto;   // p_dnf_auto
extern ParamInt *cfg_nb;         // p_nb
extern ParamInt *cfg_nb_level;   // p_nb_level
extern ParamInt *cfg_nb_width;   // p_nb_width
extern ParamInt *cfg_nr;         // p_nr
extern ParamInt *cfg_nr_level;   // p_nr_level

// DSP custom
extern ParamFloat *cfg_output_gain;          // p_output_gain
extern ParamInt   *cfg_comp;                 // p_comp
extern ParamFloat *cfg_comp_threshold_offset; // p_comp_threshold_offset
extern ParamFloat *cfg_comp_makeup_offset;    // p_comp_makeup_offset
extern ParamInt   *cfg_fm_emphasis;          // p_fm_emphasis
extern ParamInt   *cfg_tx_filter_low;        // p_tx_filter_low
extern ParamInt   *cfg_tx_filter_high;       // p_tx_filter_high
extern ParamInt   *cfg_cessb_on;             // p_cessb_on
extern ParamFloat *cfg_cessb_power_up;       // p_cessb_power_up

// Text log of the keyboard modes
extern ParamInt   *cfg_textlog;              // p_textlog
extern ParamInt   *cfg_textlog_mb;           // p_textlog_mb
extern ParamInt   *cfg_card_space_warn;      // p_card_space_warn
extern ParamInt   *cfg_load_meter;           // p_load_meter

// The first-start guide had
extern ParamInt   *cfg_first_start_done;     // p_first_start_done

// The country the radio is used in: ISO 3166-1 alpha-2 in capitals, "" none set (countries.h reads it)
extern ParamText  *cfg_country;              // p_country

// APP > Weather > Notices: the warnings checked in the background, a new one as a notice
extern ParamInt   *cfg_meteo_alerts;         // p_meteo_alerts
// Where the weather is asked for (meteo.h, METEO_FROM_*) and the place typed for it
extern ParamInt   *cfg_meteo_from;           // p_meteo_from
extern ParamText  *cfg_meteo_place;          // p_meteo_place
// The units the weather is shown in (meteo.h, METEO_UNITS_*)
extern ParamInt   *cfg_meteo_units;          // p_meteo_units
extern ParamInt   *cfg_units;                // p_units: Units over each app's own (units.h, #442)
extern ParamText  *cfg_kbd_dev_volume;       // p_kbd_dev_volume (kbd_devices.h)

// Waterfall Mode Fixed: when the view moves on, and where the line goes
extern ParamInt   *cfg_wf_fixed_jump;        // p_wf_fixed_jump
extern ParamInt   *cfg_wf_fixed_after;       // p_wf_fixed_after
extern ParamInt   *cfg_wf_cursor;            // p_wf_cursor: ask cfg_cursor_on(), which has the base in it

// QO-100 (#394): ask radio_sat() (radio.h), which has the dial and the converters in it
extern ParamInt   *cfg_qo100;                // p_qo100
extern ParamInt   *cfg_qo100_rx_if;          // p_qo100_rx_if
extern ParamInt   *cfg_qo100_tx_if;          // p_qo100_tx_if

// --- BAND params ---
extern ParamInt   *cfg_band_current_vfo;  // p_band_current_vfo
extern ParamInt   *cfg_band_if_shift;     // p_band_if_shift
extern ParamInt   *cfg_band_vfoa_freq;    // p_band_vfoa_freq
extern ParamInt   *cfg_band_vfob_freq;    // p_band_vfob_freq
extern ParamFloat *cfg_band_dac_offset;   // p_band_dac_offset
extern ParamInt   *cfg_band_grid_min;     // p_band_grid_min
extern ParamInt   *cfg_band_grid_max;     // p_band_grid_max
extern ParamInt   *cfg_band_split;        // p_band_split
extern ParamInt   *cfg_band_tx_shift;     // p_band_tx_shift (Hz, 0 off)
extern ParamInt   *cfg_band_tx_i_offset;  // p_band_tx_i_offset
extern ParamInt   *cfg_band_tx_q_offset;  // p_band_tx_q_offset
extern ParamInt   *cfg_band_vfoa_mode;    // p_band_vfoa_mode
extern ParamInt   *cfg_band_vfob_mode;    // p_band_vfob_mode
extern ParamInt   *cfg_band_vfoa_att;     // p_band_vfoa_att
extern ParamInt   *cfg_band_vfob_att;     // p_band_vfob_att
extern ParamInt   *cfg_band_vfoa_pre;     // p_band_vfoa_pre
extern ParamInt   *cfg_band_vfob_pre;     // p_band_vfob_pre
extern ParamInt   *cfg_band_vfoa_agc;     // p_band_vfoa_agc
extern ParamInt   *cfg_band_vfob_agc;     // p_band_vfob_agc

// --- MODE params ---
extern ParamInt *cfg_mode_squelch;   // p_mode_squelch
extern ParamInt *cfg_mode_zoom;      // p_mode_zoom ("spectrum_factor")
extern ParamInt *cfg_mode_freq_step; // p_mode_freq_step

// --- Transverter params (OTHER storage, fixed HW conversion) ---
// Values are Hz (p_transverter_{0,1}_{from,to,shift}), the TX power limits W (p_transverter_{0,1}_pwr, 0 none).
extern ParamInt *cfg_transverter_0_from;
extern ParamInt *cfg_transverter_0_to;
extern ParamInt *cfg_transverter_0_shift;
extern ParamFloat *cfg_transverter_0_pwr;
extern ParamInt *cfg_transverter_1_from;
extern ParamInt *cfg_transverter_1_to;
extern ParamInt *cfg_transverter_1_shift;
extern ParamFloat *cfg_transverter_1_pwr;

// --- Computed params (current operating state, not persisted) ---
extern ComputedParamInt *cfg_fg_freq;          // cp_fg_freq
extern ComputedParamInt *cfg_cur_mode;         // cp_cur_mode
extern ComputedParamInt *cfg_cur_agc;          // cp_cur_agc
extern ComputedParamInt *cfg_cur_att;          // cp_cur_att
extern ComputedParamInt *cfg_cur_pre;          // cp_cur_pre
extern ComputedParamInt *cfg_bg_freq;          // cp_bg_freq
extern ComputedParamInt *cfg_cur_filter_low;   // cp_cur_filter_low
extern ComputedParamInt *cfg_cur_filter_high;  // cp_cur_filter_high
extern ComputedParamInt *cfg_cur_filter_bw;    // cp_cur_filter_bw
extern ComputedParamInt *cfg_carrier_offset;   // cp_carrier_offset
extern ComputedParamInt *cfg_mode_lo_offset;   // cp_mode_lo_offset
extern ComputedParamInt *cfg_mode_tx_lo_offset; // cp_mode_tx_lo_offset
extern ComputedParamInt *cfg_cur_iambic_mode;  // cp_iambic_mode

// S-meter calibration for the site ping: *start = the value of bands never calibrated, then up to
// max bands whose own value differs from it (name, dB). Returns how many
int cfg_smeter_cal_bands(int *start, char (*names)[16], int *vals, int max);

#ifdef __cplusplus
} // extern "C"
#endif
