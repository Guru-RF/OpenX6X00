#include "cfg_api.h"

#include "atu_cache_api.h"
#include "settings_manager.h"

// The opaque C handles are the concrete Parameter<T> / ComputedParameter<T>
// instantiations owned by the static SettingsManager below. Casts are safe
// because C code only ever receives them through this API.

// Owned by C++ for the whole program; never deleted.
SettingsManager cfg_sm;

// --- extern globals (declared in cfg_api.h), filled by cfg_api_init() ---
// Grouped by storage scope, matching cfg_api.h: GLOBAL -> BAND -> MODE -> OTHER
// (Transverter) -> COMPUTED.

// GLOBAL
ParamInt         *cfg_volume              = nullptr;
ParamInt         *cfg_squelch             = nullptr;
ParamInt         *cfg_rfgain              = nullptr;
ParamInt         *cfg_rit                 = nullptr;
ParamInt         *cfg_xit                 = nullptr;
ParamFloat       *cfg_pwr                 = nullptr;
ParamInt         *cfg_bat_10w             = nullptr;
ParamInt         *cfg_band_id             = nullptr;
ParamInt         *cfg_mic                 = nullptr;
ParamInt         *cfg_hmic                = nullptr;
ParamInt         *cfg_imic                = nullptr;
ParamInt         *cfg_moni                = nullptr;
ParamInt         *cfg_wefax_align         = nullptr;   // WEFAX app
ParamInt         *cfg_wefax_tilt          = nullptr;
ParamInt         *cfg_wefax_plan          = nullptr;
ParamInt         *cfg_wefax_night         = nullptr;
ParamInt         *cfg_atu_enabled         = nullptr;
ParamInt         *cfg_auto_level_enabled  = nullptr;
ParamFloat       *cfg_auto_level_offset   = nullptr;
ParamInt         *cfg_knob_info           = nullptr;
ParamInt         *cfg_buttons_hide        = nullptr;
ParamText        *cfg_apps_hidden         = nullptr;
ParamInt         *cfg_knob_press_next     = nullptr;
ParamInt         *cfg_mfk_rings           = nullptr;
ParamInt         *cfg_panel_stripes       = nullptr;
ParamInt         *cfg_decoder_open_here   = nullptr;
ParamInt         *cfg_mode_from_plan      = nullptr;
ParamInt         *cfg_band_region         = nullptr;
ParamInt         *cfg_birdie_marks        = nullptr;
ParamInt         *cfg_spectrum_show       = nullptr;
ParamInt         *cfg_spectrum_height     = nullptr;
ParamInt         *cfg_digi_text_compact   = nullptr;
ParamInt         *cfg_call_marks          = nullptr;
ParamInt         *cfg_custom_marks        = nullptr;
ParamInt         *cfg_marker_hold         = nullptr;
ParamText        *cfg_marker_list         = nullptr;
ParamInt         *cfg_channel_marks       = nullptr;
ParamInt         *cfg_cluster_spots_wf    = nullptr;
ParamInt         *cfg_rigctl              = nullptr;
ParamInt         *cfg_walkie              = nullptr;
ParamInt         *cfg_walkie_mem          = nullptr;
ParamInt         *cfg_walkie_ch           = nullptr;
ParamInt         *cfg_walkie_mic          = nullptr;
ParamInt         *cfg_walkie_wf           = nullptr;
ParamInt         *cfg_band_plan           = nullptr;
ParamInt         *cfg_wr12                = nullptr;
ParamInt         *cfg_speaker_off         = nullptr;
ComputedParamInt *cfg_dial_lock           = nullptr;
ParamInt         *cfg_kbd_layout          = nullptr;
ParamInt         *cfg_mic_updown          = nullptr;
ParamInt         *cfg_smeter_needle       = nullptr;
ParamInt         *cfg_smeter_color        = nullptr;
ParamInt         *cfg_wf_palette          = nullptr;
ParamInt         *cfg_filter_color        = nullptr;
ParamInt         *cfg_filter_shade        = nullptr;
ParamInt         *cfg_filter_shade_where  = nullptr;
ParamInt         *cfg_spectrum_line_color = nullptr;
ParamInt         *cfg_spectrum_fill_color = nullptr;
ParamInt         *cfg_spectrum_fill_gradient = nullptr;
ParamInt         *cfg_spectrum_fill_level = nullptr;
ParamInt         *cfg_smeter_bar_color = nullptr;
ParamInt         *cfg_swr_color = nullptr;
ParamInt         *cfg_swr_protect = nullptr;
ParamInt         *cfg_tx_outside_bands = nullptr;
ParamInt         *cfg_tx_ranges        = nullptr;
SubjectInt       *cfg_tx_ranges_read   = nullptr;
SubjectInt       *cfg_brightness       = nullptr;
ParamFloat       *cfg_tune_pwr    = nullptr;
ParamInt         *cfg_tune_time   = nullptr;
ParamInt         *cfg_smeter_lamp         = nullptr;
ParamInt         *cfg_broadcast_name      = nullptr;
ParamInt         *cfg_cluster_column      = nullptr;
ParamInt         *cfg_cluster_order       = nullptr;
ParamInt         *cfg_cluster_all_bands   = nullptr;
ParamInt         *cfg_waterfall_ref       = nullptr;
ParamInt         *cfg_smeter_cal          = nullptr;
ParamInt         *cfg_smeter_pre          = nullptr;
ParamInt         *cfg_smeter_att          = nullptr;
ParamInt         *cfg_smeter_att_bat      = nullptr;
ParamInt         *cfg_smeter_rfg          = nullptr;
ParamInt         *cfg_waterfall_speed     = nullptr;
ParamInt         *cfg_wf_show             = nullptr;
ParamInt         *cfg_wf_mode             = nullptr;
ParamInt         *cfg_wf_3d               = nullptr;
ParamInt         *cfg_wf_3d_colors        = nullptr;
ParamInt         *cfg_wf_3d_depth         = nullptr;
ParamInt         *cfg_wf_3d_tilt          = nullptr;
ParamInt         *cfg_wf_3d_floor         = nullptr;
ParamInt         *cfg_wf_3d_peak          = nullptr;
ParamInt         *cfg_wf_3d_glide         = nullptr;
ParamInt         *cfg_wf_3d_range         = nullptr;
ParamInt         *cfg_wf_closeup          = nullptr;
ParamText        *cfg_encoder_bind        = nullptr;
ParamInt         *cfg_power_display       = nullptr;
ParamInt         *cfg_callsign_show       = nullptr;
ParamInt         *cfg_freq_one_dot        = nullptr;
ParamInt         *cfg_vox_on              = nullptr;
ParamInt         *cfg_vox_gain            = nullptr;
ParamInt         *cfg_vox_ag              = nullptr;
ParamInt         *cfg_vox_delay           = nullptr;
ParamInt         *cfg_mail_monitor        = nullptr;
ParamInt         *cfg_ft8_show_all        = nullptr;
ParamInt         *cfg_ft8_protocol        = nullptr;
ParamInt         *cfg_ft8_auto            = nullptr;
ParamInt         *cfg_ft8_gather_min      = nullptr;
ParamInt         *cfg_ft8_hold_freq       = nullptr;
ParamInt         *cfg_ft8_foryou          = nullptr;
ParamInt         *cfg_ft8_cq_rows         = nullptr;
ParamInt         *cfg_ft8_auto_sync       = nullptr;
ParamInt         *cfg_wspr_tx_pct         = nullptr;
ParamInt         *cfg_spot_snap_hold      = nullptr;
ParamInt         *cfg_spot_snap_slow      = nullptr;
ParamInt         *cfg_freq_accel_onset    = nullptr;
ParamInt         *cfg_wspr_tx_freq        = nullptr;
ParamInt         *cfg_wspr_upload         = nullptr;
ParamInt         *cfg_wspr_dbm            = nullptr;
ParamInt         *cfg_wspr_hop            = nullptr;
ParamInt         *cfg_wspr_bands          = nullptr;
ParamInt         *cfg_rade_pwr            = nullptr;
ParamInt         *cfg_rade_report         = nullptr;
ParamInt         *cfg_pskreporter         = nullptr;
ParamInt         *cfg_zello_talk_bt       = nullptr;
ParamInt         *cfg_zello_to_rf         = nullptr;
ParamInt         *cfg_zello_to_zello      = nullptr;
ParamInt         *cfg_zello_limit         = nullptr;
ParamInt         *cfg_zello_pause         = nullptr;
ParamInt         *cfg_zello_id            = nullptr;
ParamInt         *cfg_zello_id_min        = nullptr;
ParamInt         *cfg_svx_talk_bt         = nullptr;
ParamInt         *cfg_svx_to_rf           = nullptr;
ParamInt         *cfg_svx_to_svx          = nullptr;
ParamInt         *cfg_svx_limit           = nullptr;
ParamInt         *cfg_svx_pause           = nullptr;
ParamInt         *cfg_svx_id              = nullptr;
ParamInt         *cfg_svx_id_min          = nullptr;
ParamInt         *cfg_link_ctcss          = nullptr;
ParamInt         *cfg_repeater_limit      = nullptr;
ParamInt         *cfg_repeater_id_min     = nullptr;
ParamInt         *cfg_dmr_tg              = nullptr;
ParamInt         *cfg_field_boot          = nullptr;
ParamInt         *cfg_field_respot        = nullptr;
ParamInt         *cfg_voice_msg_gain      = nullptr;
ParamInt         *cfg_bt_mic_gain         = nullptr;
ParamInt         *cfg_bt_mic_agc          = nullptr;
ParamInt         *cfg_bt_mic_agc_t        = nullptr;
ParamInt         *cfg_bt_mic_eq           = nullptr;
ParamInt         *cfg_bt_mic_eq_bass      = nullptr;
ParamInt         *cfg_bt_mic_eq_mid       = nullptr;
ParamInt         *cfg_bt_mic_eq_treble    = nullptr;
ParamInt         *cfg_bt_mic_eq_overs     = nullptr;
ParamInt         *cfg_bt_btn_ptt          = nullptr;
ParamInt         *cfg_bt_btn_ptt_s        = nullptr;
ParamInt         *cfg_bt_btn_ffrew        = nullptr;
ParamInt         *cfg_bt_rx_eq            = nullptr;
ParamInt         *cfg_bt_rx_eq_bass       = nullptr;
ParamInt         *cfg_bt_rx_eq_mid        = nullptr;
ParamInt         *cfg_bt_rx_eq_treble     = nullptr;
ParamInt         *cfg_voice_mode          = nullptr;
ParamInt         *cfg_voice_lang          = nullptr;
ParamInt         *cfg_voice_rate          = nullptr;
ParamInt         *cfg_voice_pitch         = nullptr;
ParamInt         *cfg_voice_volume        = nullptr;
ParamInt         *cfg_voice_interrupt     = nullptr;
ParamInt         *cfg_voice_read_text     = nullptr;
ParamInt         *cfg_voice_repeat_count  = nullptr;
ParamInt         *cfg_voice_interrupt_delay_ms      = nullptr;
ParamInt         *cfg_voice_freq_interrupt_delay_ms = nullptr;
ParamInt         *cfg_ft8_max_repeats     = nullptr;
ParamInt         *cfg_ft8_info            = nullptr;
ParamInt         *cfg_swrscan_linear      = nullptr;
ParamInt         *cfg_swrscan_span        = nullptr;
ParamInt         *cfg_swrscan_quick       = nullptr;
ParamInt         *cfg_key_tone            = nullptr;
ParamInt         *cfg_key_speed           = nullptr;
ParamInt         *cfg_key_mode            = nullptr;
ParamInt         *cfg_iambic_mode         = nullptr;
ParamInt         *cfg_key_vol             = nullptr;
ParamInt         *cfg_key_train           = nullptr;
ParamInt         *cfg_qsk_time            = nullptr;
ParamFloat       *cfg_key_ratio           = nullptr;
ParamInt         *cfg_cw_peak_on          = nullptr;
ParamInt         *cfg_cwt_level           = nullptr;
ParamInt         *cfg_cwt_group           = nullptr;
ParamInt         *cfg_cwt_speed_held      = nullptr;
ParamInt         *cfg_cwt_tx_fixed        = nullptr;
ParamInt         *cfg_cwt_copy_level      = nullptr;
ParamInt         *cfg_cwt_copy_group      = nullptr;
ParamInt         *cfg_cw_peak_q           = nullptr;
ParamInt         *cfg_paddle_map[4]       = {};
ParamInt         *cfg_paddle_swap         = nullptr;
ParamInt         *cfg_paddle_serial       = nullptr;
ParamInt         *cfg_cw_decoder          = nullptr;
ParamInt         *cfg_cw_tune             = nullptr;
ParamInt         *cfg_cw_tune_place       = nullptr;
ParamInt         *cfg_cw_tune_position    = nullptr;
ParamInt         *cfg_cw_live             = nullptr;
ParamInt         *cfg_cw_deep             = nullptr;
ParamFloat       *cfg_cw_decoder_snr      = nullptr;
ParamInt         *cfg_agc_hang            = nullptr;
ParamInt         *cfg_agc_knee            = nullptr;
ParamInt         *cfg_agc_slope           = nullptr;
ParamInt         *cfg_dnf                 = nullptr;
ParamInt         *cfg_dnf_center          = nullptr;
ParamInt         *cfg_dnf_width           = nullptr;
ParamInt         *cfg_dnf_auto            = nullptr;
ParamInt         *cfg_nb                  = nullptr;
ParamInt         *cfg_nb_level            = nullptr;
ParamInt         *cfg_nb_width            = nullptr;
ParamInt         *cfg_nr                  = nullptr;
ParamInt         *cfg_nr_level            = nullptr;
ParamFloat       *cfg_output_gain         = nullptr;
ParamInt         *cfg_comp                = nullptr;
ParamFloat       *cfg_comp_threshold_offset = nullptr;
ParamFloat       *cfg_comp_makeup_offset    = nullptr;
ParamInt         *cfg_fm_emphasis         = nullptr;
ParamInt         *cfg_tx_filter_low       = nullptr;
ParamInt         *cfg_tx_filter_high      = nullptr;
ParamInt         *cfg_cessb_on            = nullptr;
ParamFloat       *cfg_cessb_power_up      = nullptr;
ParamInt         *cfg_textlog             = nullptr;
ParamInt         *cfg_textlog_mb          = nullptr;
ParamInt         *cfg_card_space_warn     = nullptr;
ParamInt         *cfg_load_meter          = nullptr;
ParamInt         *cfg_first_start_done    = nullptr;
ParamText        *cfg_country             = nullptr;
ParamInt         *cfg_meteo_alerts        = nullptr;
ParamInt         *cfg_meteo_from          = nullptr;
ParamText        *cfg_meteo_place         = nullptr;
ParamInt         *cfg_meteo_units         = nullptr;
ParamInt         *cfg_units               = nullptr;
ParamText        *cfg_kbd_dev_volume      = nullptr;
ParamInt         *cfg_wf_fixed_jump       = nullptr;
ParamInt         *cfg_wf_fixed_after      = nullptr;

// BAND
ParamInt         *cfg_band_current_vfo    = nullptr;
ParamInt         *cfg_band_if_shift       = nullptr;
ParamInt         *cfg_band_vfoa_freq      = nullptr;
ParamInt         *cfg_band_vfob_freq      = nullptr;
ParamFloat       *cfg_band_dac_offset     = nullptr;
ParamInt         *cfg_band_grid_min       = nullptr;
ParamInt         *cfg_band_grid_max       = nullptr;
ParamInt         *cfg_band_split          = nullptr;
ParamInt         *cfg_band_tx_shift       = nullptr;
ParamInt         *cfg_band_tx_i_offset    = nullptr;
ParamInt         *cfg_band_tx_q_offset    = nullptr;
ParamInt         *cfg_band_vfoa_mode      = nullptr;
ParamInt         *cfg_band_vfob_mode      = nullptr;
ParamInt         *cfg_band_vfoa_att       = nullptr;
ParamInt         *cfg_band_vfob_att       = nullptr;
ParamInt         *cfg_band_vfoa_pre       = nullptr;
ParamInt         *cfg_band_vfob_pre       = nullptr;
ParamInt         *cfg_band_vfoa_agc       = nullptr;
ParamInt         *cfg_band_vfob_agc       = nullptr;

// MODE
ParamInt         *cfg_mode_squelch        = nullptr;
ParamInt         *cfg_mode_zoom           = nullptr;
ParamInt         *cfg_mode_freq_step      = nullptr;

// TRANSVERTER (OTHER)
ParamInt         *cfg_transverter_0_from  = nullptr;
ParamInt         *cfg_transverter_0_to    = nullptr;
ParamInt         *cfg_transverter_0_shift = nullptr;
ParamInt         *cfg_transverter_1_from  = nullptr;
ParamInt         *cfg_transverter_1_to    = nullptr;
ParamInt         *cfg_transverter_1_shift = nullptr;
ParamFloat       *cfg_transverter_0_pwr   = nullptr;
ParamFloat       *cfg_transverter_1_pwr   = nullptr;

// COMPUTED (current operating state)
ComputedParamInt *cfg_fg_freq             = nullptr;
ComputedParamInt *cfg_cur_mode            = nullptr;
ComputedParamInt *cfg_cur_agc             = nullptr;
ComputedParamInt *cfg_cur_att             = nullptr;
ComputedParamInt *cfg_cur_pre             = nullptr;
ComputedParamInt *cfg_bg_freq             = nullptr;
ComputedParamInt *cfg_cur_filter_low      = nullptr;
ComputedParamInt *cfg_cur_filter_high     = nullptr;
ComputedParamInt *cfg_cur_filter_bw       = nullptr;
ComputedParamInt *cfg_carrier_offset      = nullptr;
ComputedParamInt *cfg_mode_lo_offset      = nullptr;
ComputedParamInt *cfg_mode_tx_lo_offset   = nullptr;
ComputedParamInt *cfg_cur_iambic_mode     = nullptr;

void cfg_api_init(void (*on_db_error)(const char *)) {
    // on_db_error is kept for signature compatibility but is currently inert
    // (plan A.1 dropped the wiring): the manager stores it but never invokes it.
    // The starting band/mode are derived internally (persisted global band_id +
    // cp_cur_mode).
    cfg_sm.init_load(on_db_error);

    // GLOBAL
    cfg_volume           = &cfg_sm.p_volume;
    cfg_squelch          = &cfg_sm.p_squelch;
    cfg_rfgain           = &cfg_sm.p_rfgain;
    cfg_rit              = &cfg_sm.p_rit;
    cfg_xit              = &cfg_sm.p_xit;
    cfg_pwr              = &cfg_sm.p_pwr;
    cfg_bat_10w          = &cfg_sm.p_bat_10w;
    cfg_band_id          = &cfg_sm.p_band_id;
    cfg_mic              = &cfg_sm.p_mic;
    cfg_wefax_tilt       = &cfg_sm.p_wefax_tilt;
    cfg_wefax_plan       = &cfg_sm.p_wefax_plan;
    cfg_wefax_night      = &cfg_sm.p_wefax_night;
    cfg_wefax_align      = &cfg_sm.p_wefax_align;
    cfg_hmic             = &cfg_sm.p_hmic;
    cfg_imic             = &cfg_sm.p_imic;
    cfg_moni             = &cfg_sm.p_moni;
    cfg_atu_enabled      = &cfg_sm.p_atu_enabled;
    cfg_auto_level_enabled = &cfg_sm.p_auto_level_enabled;
    cfg_auto_level_offset  = &cfg_sm.p_auto_level_offset;
    cfg_knob_info        = &cfg_sm.p_knob_info;
    cfg_buttons_hide     = &cfg_sm.p_buttons_hide;
    cfg_apps_hidden      = &cfg_sm.p_apps_hidden;
    cfg_knob_press_next  = &cfg_sm.p_knob_press_next;
    cfg_mfk_rings        = &cfg_sm.p_mfk_rings;
    cfg_panel_stripes    = &cfg_sm.p_panel_stripes;
    cfg_decoder_open_here = &cfg_sm.p_decoder_open_here;
    cfg_mode_from_plan   = &cfg_sm.p_mode_from_plan;
    cfg_band_region      = &cfg_sm.p_band_region;
    cfg_birdie_marks     = &cfg_sm.p_birdie_marks;
    cfg_spectrum_show    = &cfg_sm.p_spectrum_show;
    cfg_spectrum_height  = &cfg_sm.p_spectrum_height;
    cfg_digi_text_compact = &cfg_sm.p_digi_text_compact;
    cfg_call_marks       = &cfg_sm.p_call_marks;
    cfg_custom_marks     = &cfg_sm.p_custom_marks;
    cfg_marker_hold      = &cfg_sm.p_marker_hold;
    cfg_marker_list      = &cfg_sm.p_marker_list;
    cfg_channel_marks    = &cfg_sm.p_channel_marks;
    cfg_cluster_spots_wf = &cfg_sm.p_cluster_spots_wf;
    cfg_rigctl           = &cfg_sm.p_rigctl;
    cfg_walkie           = &cfg_sm.p_walkie;
    cfg_walkie_mem       = &cfg_sm.p_walkie_mem;
    cfg_walkie_ch        = &cfg_sm.p_walkie_ch;
    cfg_walkie_mic       = &cfg_sm.p_walkie_mic;
    cfg_walkie_wf        = &cfg_sm.p_walkie_wf;
    cfg_band_plan        = &cfg_sm.p_band_plan;
    cfg_wr12             = &cfg_sm.p_wr12;
    cfg_speaker_off      = &cfg_sm.p_speaker_off;
    cfg_dial_lock        = &cfg_sm.cp_dial_lock;
    cfg_kbd_layout       = &cfg_sm.p_kbd_layout;
    cfg_mic_updown       = &cfg_sm.p_mic_updown;
    cfg_smeter_needle    = &cfg_sm.p_smeter_needle;
    cfg_smeter_color     = &cfg_sm.p_smeter_color;
    cfg_wf_palette          = &cfg_sm.p_wf_palette;
    cfg_filter_color        = &cfg_sm.p_filter_color;
    cfg_filter_shade        = &cfg_sm.p_filter_shade;
    cfg_filter_shade_where  = &cfg_sm.p_filter_shade_where;
    cfg_spectrum_line_color = &cfg_sm.p_spectrum_line_color;
    cfg_spectrum_fill_color = &cfg_sm.p_spectrum_fill_color;
    cfg_spectrum_fill_gradient = &cfg_sm.p_spectrum_fill_gradient;
    cfg_spectrum_fill_level = &cfg_sm.p_spectrum_fill_level;
    cfg_smeter_bar_color = &cfg_sm.p_smeter_bar_color;
    cfg_swr_color        = &cfg_sm.p_swr_color;
    cfg_swr_protect      = &cfg_sm.p_swr_protect;
    cfg_tx_outside_bands = &cfg_sm.p_tx_outside_bands;
    cfg_tx_ranges        = &cfg_sm.p_tx_ranges;
    cfg_tx_ranges_read   = &cfg_sm.s_tx_ranges_read;
    cfg_brightness       = &cfg_sm.s_brightness;
    cfg_tune_pwr         = &cfg_sm.p_tune_pwr;
    cfg_tune_time        = &cfg_sm.p_tune_time;
    cfg_smeter_lamp      = &cfg_sm.p_smeter_lamp;
    cfg_broadcast_name   = &cfg_sm.p_broadcast_name;
    cfg_cluster_column = &cfg_sm.p_cluster_column;
    cfg_cluster_order    = &cfg_sm.p_cluster_order;
    cfg_cluster_all_bands = &cfg_sm.p_cluster_all_bands;
    cfg_waterfall_ref    = &cfg_sm.p_waterfall_ref;
    cfg_smeter_cal       = &cfg_sm.p_band_smeter_cal;
    cfg_smeter_pre       = &cfg_sm.p_smeter_pre;
#ifdef BOARD_X6200
    cfg_smeter_att       = &cfg_sm.p_band_smeter_att;   /* the X6200's attenuator: the band's (#125) */
    cfg_smeter_att_bat   = &cfg_sm.p_band_smeter_att_bat;   /* and on battery alone */
#else
    cfg_smeter_att       = &cfg_sm.p_smeter_att;
#endif
    cfg_smeter_rfg       = &cfg_sm.p_smeter_rfg;
    cfg_waterfall_speed  = &cfg_sm.p_waterfall_speed;
    cfg_wf_show          = &cfg_sm.p_wf_show;
    cfg_wf_mode          = &cfg_sm.p_wf_mode;
    cfg_wf_3d            = &cfg_sm.p_wf_3d;
    cfg_wf_3d_colors     = &cfg_sm.p_wf_3d_colors;
    cfg_wf_3d_depth      = &cfg_sm.p_wf_3d_depth;
    cfg_wf_3d_tilt       = &cfg_sm.p_wf_3d_tilt;
    cfg_wf_3d_floor      = &cfg_sm.p_wf_3d_floor;
    cfg_wf_3d_peak       = &cfg_sm.p_wf_3d_peak;
    cfg_wf_3d_glide      = &cfg_sm.p_wf_3d_glide;
    cfg_wf_3d_range      = &cfg_sm.p_wf_3d_range;
    cfg_wf_closeup       = &cfg_sm.p_wf_closeup;
    cfg_encoder_bind     = &cfg_sm.p_encoder_bind;
    cfg_power_display    = &cfg_sm.p_power_display;
    cfg_callsign_show    = &cfg_sm.p_callsign_show;
    cfg_freq_one_dot     = &cfg_sm.p_freq_one_dot;
    cfg_vox_on           = &cfg_sm.p_vox_en;
    cfg_vox_gain         = &cfg_sm.p_vox_gain;
    cfg_vox_ag           = &cfg_sm.p_vox_ag;
    cfg_vox_delay        = &cfg_sm.p_vox_delay;
    cfg_mail_monitor     = &cfg_sm.p_mail_monitor;
    cfg_ft8_show_all     = &cfg_sm.p_ft8_show_all;
    cfg_ft8_protocol     = &cfg_sm.p_ft8_protocol;
    cfg_ft8_auto         = &cfg_sm.p_ft8_auto;
    cfg_ft8_gather_min   = &cfg_sm.p_ft8_gather_min;
    cfg_ft8_hold_freq    = &cfg_sm.p_ft8_hold_freq;
    cfg_ft8_foryou       = &cfg_sm.p_ft8_foryou;
    cfg_ft8_cq_rows      = &cfg_sm.p_ft8_cq_rows;
    cfg_ft8_auto_sync    = &cfg_sm.p_ft8_auto_sync;
    cfg_wspr_tx_pct      = &cfg_sm.p_wspr_tx_pct;
    cfg_spot_snap_hold   = &cfg_sm.p_spot_snap_hold;
    cfg_spot_snap_slow   = &cfg_sm.p_spot_snap_slow;
    cfg_freq_accel_onset = &cfg_sm.p_freq_accel_onset;
    cfg_wspr_tx_freq     = &cfg_sm.p_wspr_tx_freq;
    cfg_wspr_upload      = &cfg_sm.p_wspr_upload;
    cfg_wspr_dbm         = &cfg_sm.p_wspr_dbm;
    cfg_wspr_hop         = &cfg_sm.p_wspr_hop;
    cfg_wspr_bands       = &cfg_sm.p_wspr_bands;
    cfg_rade_pwr         = &cfg_sm.p_rade_pwr;
    cfg_rade_report      = &cfg_sm.p_rade_report;
    cfg_pskreporter      = &cfg_sm.p_pskreporter;
    cfg_zello_talk_bt    = &cfg_sm.p_zello_talk_bt;
    cfg_zello_to_rf      = &cfg_sm.p_zello_to_rf;
    cfg_zello_to_zello   = &cfg_sm.p_zello_to_zello;
    cfg_zello_limit      = &cfg_sm.p_zello_limit;
    cfg_zello_pause      = &cfg_sm.p_zello_pause;
    cfg_zello_id         = &cfg_sm.p_zello_id;
    cfg_zello_id_min     = &cfg_sm.p_zello_id_min;
    cfg_svx_talk_bt      = &cfg_sm.p_svx_talk_bt;
    cfg_svx_to_rf        = &cfg_sm.p_svx_to_rf;
    cfg_svx_to_svx       = &cfg_sm.p_svx_to_svx;
    cfg_svx_limit        = &cfg_sm.p_svx_limit;
    cfg_svx_pause        = &cfg_sm.p_svx_pause;
    cfg_svx_id           = &cfg_sm.p_svx_id;
    cfg_svx_id_min       = &cfg_sm.p_svx_id_min;
    cfg_link_ctcss       = &cfg_sm.p_link_ctcss;
    cfg_repeater_limit   = &cfg_sm.p_repeater_limit;
    cfg_repeater_id_min  = &cfg_sm.p_repeater_id_min;
    cfg_dmr_tg           = &cfg_sm.p_dmr_tg;
    cfg_field_boot       = &cfg_sm.p_field_boot;
    cfg_field_respot     = &cfg_sm.p_field_respot;
    cfg_voice_msg_gain   = &cfg_sm.p_voice_msg_gain;
    cfg_bt_mic_gain      = &cfg_sm.p_bt_mic_gain;
    cfg_bt_mic_agc       = &cfg_sm.p_bt_mic_agc;
    cfg_bt_mic_agc_t     = &cfg_sm.p_bt_mic_agc_t;
    cfg_bt_mic_eq        = &cfg_sm.p_bt_mic_eq;
    cfg_bt_mic_eq_bass   = &cfg_sm.p_bt_mic_eq_bass;
    cfg_bt_mic_eq_mid    = &cfg_sm.p_bt_mic_eq_mid;
    cfg_bt_mic_eq_treble = &cfg_sm.p_bt_mic_eq_treble;
    cfg_bt_mic_eq_overs  = &cfg_sm.p_bt_mic_eq_overs;
    cfg_bt_btn_ptt       = &cfg_sm.p_bt_btn_ptt;
    cfg_bt_btn_ptt_s     = &cfg_sm.p_bt_btn_ptt_s;
    cfg_bt_btn_ffrew     = &cfg_sm.p_bt_btn_ffrew;
    cfg_bt_rx_eq         = &cfg_sm.p_bt_rx_eq;
    cfg_bt_rx_eq_bass    = &cfg_sm.p_bt_rx_eq_bass;
    cfg_bt_rx_eq_mid     = &cfg_sm.p_bt_rx_eq_mid;
    cfg_bt_rx_eq_treble  = &cfg_sm.p_bt_rx_eq_treble;
    cfg_voice_mode       = &cfg_sm.p_voice_mode;
    cfg_voice_lang       = &cfg_sm.p_voice_lang;
    cfg_voice_rate       = &cfg_sm.p_voice_rate;
    cfg_voice_pitch      = &cfg_sm.p_voice_pitch;
    cfg_voice_volume     = &cfg_sm.p_voice_volume;
    cfg_voice_interrupt  = &cfg_sm.p_voice_interrupt;
    cfg_voice_read_text  = &cfg_sm.p_voice_read_text;
    cfg_voice_repeat_count = &cfg_sm.p_voice_repeat_count;
    cfg_voice_interrupt_delay_ms      = &cfg_sm.p_voice_interrupt_delay_ms;
    cfg_voice_freq_interrupt_delay_ms = &cfg_sm.p_voice_freq_interrupt_delay_ms;
    cfg_ft8_max_repeats  = &cfg_sm.p_ft8_max_repeats;
    cfg_ft8_info         = &cfg_sm.p_ft8_info;
    cfg_swrscan_linear   = &cfg_sm.p_swrscan_linear;
    cfg_swrscan_span     = &cfg_sm.p_swrscan_span;
    cfg_swrscan_quick    = &cfg_sm.p_swrscan_quick;
    cfg_key_tone         = &cfg_sm.p_key_tone;
    cfg_key_speed        = &cfg_sm.p_key_speed;
    cfg_key_mode         = &cfg_sm.p_key_mode;
    cfg_iambic_mode      = &cfg_sm.p_iambic_mode;
    cfg_key_vol          = &cfg_sm.p_key_vol;
    cfg_key_train        = &cfg_sm.p_key_train;
    cfg_qsk_time         = &cfg_sm.p_qsk_time;
    cfg_key_ratio        = &cfg_sm.p_key_ratio;
    cfg_cw_peak_on       = &cfg_sm.p_cw_peak_on;
    cfg_cwt_level        = &cfg_sm.p_cwt_level;
    cfg_cwt_group        = &cfg_sm.p_cwt_group;
    cfg_cwt_speed_held   = &cfg_sm.p_cwt_speed_held;
    cfg_cwt_tx_fixed     = &cfg_sm.p_cwt_tx_fixed;
    cfg_cwt_copy_level   = &cfg_sm.p_cwt_copy_level;
    cfg_cwt_copy_group   = &cfg_sm.p_cwt_copy_group;
    cfg_cw_peak_q        = &cfg_sm.p_cw_peak_q;
    cfg_paddle_map[0]    = &cfg_sm.p_paddle_kbd;
    cfg_paddle_map[1]    = &cfg_sm.p_paddle_btn;
    cfg_paddle_map[2]    = &cfg_sm.p_paddle_midi;
    cfg_paddle_map[3]    = &cfg_sm.p_paddle_ser;
    cfg_paddle_swap      = &cfg_sm.p_paddle_swap;
    cfg_paddle_serial    = &cfg_sm.p_paddle_serial;
    cfg_cw_decoder       = &cfg_sm.p_cw_decoder;
    cfg_cw_tune          = &cfg_sm.p_cw_tune;
    cfg_cw_tune_place    = &cfg_sm.p_cw_tune_place;
    cfg_cw_tune_position = &cfg_sm.p_cw_tune_position;
    cfg_cw_live          = &cfg_sm.p_cw_live;
    cfg_cw_deep          = &cfg_sm.p_cw_deep;
    cfg_cw_decoder_snr   = &cfg_sm.p_cw_decoder_snr;
    cfg_agc_hang         = &cfg_sm.p_agc_hang;
    cfg_agc_knee         = &cfg_sm.p_agc_knee;
    cfg_agc_slope        = &cfg_sm.p_agc_slope;
    cfg_dnf              = &cfg_sm.p_dnf;
    cfg_dnf_center       = &cfg_sm.p_dnf_center;
    cfg_dnf_width        = &cfg_sm.p_dnf_width;
    cfg_dnf_auto         = &cfg_sm.p_dnf_auto;
    cfg_nb               = &cfg_sm.p_nb;
    cfg_nb_level         = &cfg_sm.p_nb_level;
    cfg_nb_width         = &cfg_sm.p_nb_width;
    cfg_nr               = &cfg_sm.p_nr;
    cfg_nr_level         = &cfg_sm.p_nr_level;
    cfg_output_gain      = &cfg_sm.p_output_gain;
    cfg_comp             = &cfg_sm.p_comp;
    cfg_comp_threshold_offset = &cfg_sm.p_comp_threshold_offset;
    cfg_comp_makeup_offset    = &cfg_sm.p_comp_makeup_offset;
    cfg_fm_emphasis      = &cfg_sm.p_fm_emphasis;
    cfg_tx_filter_low    = &cfg_sm.p_tx_filter_low;
    cfg_tx_filter_high   = &cfg_sm.p_tx_filter_high;
    cfg_cessb_on         = &cfg_sm.p_cessb_on;
    cfg_cessb_power_up   = &cfg_sm.p_cessb_power_up;
    cfg_textlog          = &cfg_sm.p_textlog;
    cfg_textlog_mb       = &cfg_sm.p_textlog_mb;
    cfg_card_space_warn  = &cfg_sm.p_card_space_warn;
    cfg_load_meter       = &cfg_sm.p_load_meter;
    cfg_first_start_done = &cfg_sm.p_first_start_done;
    cfg_country          = &cfg_sm.p_country;
    cfg_meteo_alerts     = &cfg_sm.p_meteo_alerts;
    cfg_meteo_from       = &cfg_sm.p_meteo_from;
    cfg_meteo_place      = &cfg_sm.p_meteo_place;
    cfg_meteo_units      = &cfg_sm.p_meteo_units;
    cfg_units            = &cfg_sm.p_units;
    cfg_kbd_dev_volume   = &cfg_sm.p_kbd_dev_volume;
    cfg_wf_fixed_jump    = &cfg_sm.p_wf_fixed_jump;
    cfg_wf_fixed_after   = &cfg_sm.p_wf_fixed_after;

    // BAND
    cfg_band_current_vfo = &cfg_sm.p_band_current_vfo;
    cfg_band_if_shift    = &cfg_sm.p_band_if_shift;
    cfg_band_vfoa_freq   = &cfg_sm.p_band_vfoa_freq;
    cfg_band_vfob_freq   = &cfg_sm.p_band_vfob_freq;
    cfg_band_dac_offset  = &cfg_sm.p_band_dac_offset;
    cfg_band_grid_min    = &cfg_sm.p_band_grid_min;
    cfg_band_grid_max    = &cfg_sm.p_band_grid_max;
    cfg_band_split       = &cfg_sm.p_band_split;
    cfg_band_tx_shift    = &cfg_sm.p_band_tx_shift;
    cfg_band_tx_i_offset = &cfg_sm.p_band_tx_i_offset;
    cfg_band_tx_q_offset = &cfg_sm.p_band_tx_q_offset;
    cfg_band_vfoa_mode   = &cfg_sm.p_band_vfoa_mode;
    cfg_band_vfob_mode   = &cfg_sm.p_band_vfob_mode;
    cfg_band_vfoa_att    = &cfg_sm.p_band_vfoa_att;
    cfg_band_vfob_att    = &cfg_sm.p_band_vfob_att;
    cfg_band_vfoa_pre    = &cfg_sm.p_band_vfoa_pre;
    cfg_band_vfob_pre    = &cfg_sm.p_band_vfob_pre;
    cfg_band_vfoa_agc    = &cfg_sm.p_band_vfoa_agc;
    cfg_band_vfob_agc    = &cfg_sm.p_band_vfob_agc;

    // MODE
    // cfg_mode_squelch     = &cfg_sm.p_mode_squelch;
    cfg_mode_zoom        = &cfg_sm.p_mode_zoom;
    cfg_mode_freq_step   = &cfg_sm.p_mode_freq_step;

    // TRANSVERTER (OTHER)
    cfg_transverter_0_from  = &cfg_sm.p_transverter_0_from;
    cfg_transverter_0_to    = &cfg_sm.p_transverter_0_to;
    cfg_transverter_0_shift = &cfg_sm.p_transverter_0_shift;
    cfg_transverter_1_from  = &cfg_sm.p_transverter_1_from;
    cfg_transverter_1_to    = &cfg_sm.p_transverter_1_to;
    cfg_transverter_1_shift = &cfg_sm.p_transverter_1_shift;
    cfg_transverter_0_pwr   = &cfg_sm.p_transverter_0_pwr;
    cfg_transverter_1_pwr   = &cfg_sm.p_transverter_1_pwr;

    // COMPUTED (current operating state)
    cfg_fg_freq          = &cfg_sm.cp_fg_freq;
    cfg_cur_mode         = &cfg_sm.cp_cur_mode;
    cfg_cur_agc          = &cfg_sm.cp_cur_agc;
    cfg_cur_att          = &cfg_sm.cp_cur_att;
    cfg_cur_pre          = &cfg_sm.cp_cur_pre;
    cfg_bg_freq          = &cfg_sm.cp_bg_freq;
    cfg_cur_filter_low   = &cfg_sm.cp_cur_filter_low;
    cfg_cur_filter_high  = &cfg_sm.cp_cur_filter_high;
    cfg_cur_filter_bw    = &cfg_sm.cp_cur_filter_bw;
    cfg_carrier_offset   = &cfg_sm.cp_carrier_offset;
    cfg_mode_lo_offset   = &cfg_sm.cp_mode_lo_offset;
    cfg_mode_tx_lo_offset = &cfg_sm.cp_mode_tx_lo_offset;
    cfg_cur_iambic_mode  = &cfg_sm.cp_iambic_mode;

    // Wire the ATU cache to the parameter sources and do the initial load.
    atu_cache_wire_subscriptions();

    // The own TX list (#247), before radio.c first looks where the radio may transmit: with Own list chosen a radio
    // starts on the file as it is now, an empty list if there is none
    cfg_tx_ranges_load();
}

int cfg_smeter_cal_bands(int *start, char (*names)[16], int *vals, int max) {
    int n = 0;

    *start = cfg_sm.p_smeter_cal.get();
    for (const auto &[name, val] : BandParamsTable::all_int("smeter_cal")) {
        if (n >= max) break;
        if (val == *start) continue;
        snprintf(names[n], 16, "%s", name.c_str());
        vals[n++] = val;
    }
    return n;
}

uint32_t wf_closeup_span_hz(int32_t v) {
    static const uint32_t span[] = {0, 2000, 5000, 10000};

    return v >= 1 && v <= 3 ? span[v] : 0;
}
