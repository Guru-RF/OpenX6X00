/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The parameters used by cat.cpp. Only the dial and mode are set in cat_ptt_test. */
#pragma once
#include <stdint.h>
#include "cfg/scope_zoom.h"

struct Subject {};

template <typename T> struct Parameter {
    T value = 0;
    T get() const { return value; }
    void set(T x) { value = x; }
    void subscribe(void (*)(Subject *, void *), void *) {}
};

template <typename T> using ComputedParameter = Parameter<T>;

struct Settings {
    Parameter<int32_t> cp_bg_freq, cp_cur_att, cp_cur_filter_bw, cp_cur_filter_high, cp_cur_mode, cp_cur_pre,
        cp_fg_freq, p_band_current_vfo, p_band_split, p_band_vfoa_freq, p_band_vfoa_mode, p_band_vfob_freq,
        p_band_vfob_mode, p_key_tone, p_mode_freq_step, p_mode_zoom, p_moni, p_nb, p_nr, p_rfgain, p_rit, p_squelch,
        p_volume, p_xit;
    Parameter<float> p_pwr;
    void cfg_band_vfo_copy() {}
};

inline Settings cfg_sm;
