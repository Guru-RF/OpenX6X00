// SPDX-License-Identifier: LGPL-2.1-or-later
// Only the settings cat.cpp uses. Share frequency and mode with the C stubs.
#pragma once
extern "C" {
#include "cfg/cfg_api.h"
}
#include "cfg/scope_zoom.h"
struct Subject {};
template <class T> struct Parameter {
    T                  value = 0;
    ComputedParamInt **param = nullptr;
    T                  get() { return param ? cparam_i_get(*param) : value; }
    void               set(T v) {
        if (param)
            cparam_i_set(*param, v);
        else
            value = v;
    }
    void subscribe(void (*)(Subject *, void *), void *) {}
};
template <class T> using ComputedParameter = Parameter<T>;
static struct {
    Parameter<int32_t> cp_fg_freq{0, &cfg_fg_freq}, cp_cur_mode{0, &cfg_cur_mode}, cp_bg_freq, cp_cur_att,
        cp_cur_filter_bw, cp_cur_filter_high, cp_cur_pre, p_band_current_vfo, p_band_split, p_band_vfoa_freq,
        p_band_vfoa_mode, p_band_vfob_freq, p_band_vfob_mode, p_key_tone, p_mode_freq_step, p_mode_zoom{1}, p_moni,
        p_nb, p_nr, p_rfgain, p_rit, p_squelch, p_volume, p_xit;
    Parameter<float> p_pwr;
    void             cfg_band_vfo_copy() {}
} cfg_sm;
