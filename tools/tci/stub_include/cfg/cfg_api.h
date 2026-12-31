/* Host test shim of src/cfg/cfg_api.h: the parameters the TCI server reads and sets */
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct ParamInt ParamInt;
typedef struct ParamFloat ParamFloat;
typedef struct ComputedParamInt ComputedParamInt;
int32_t param_i_get(const ParamInt *p);
void    param_i_set(ParamInt *p, int32_t v);
float   param_f_get(const ParamFloat *p);
int32_t cparam_i_get(const ComputedParamInt *p);
void    cparam_i_set(ComputedParamInt *p, int32_t value);
bool    cfg_is_valid_hw_freq(int32_t freq);
void    cfg_pwr_set(float watts);
float   cfg_pwr_scale_max(void);
extern ParamInt *cfg_rit, *cfg_key_speed, *cfg_band_if_shift;
extern ParamFloat *cfg_pwr;
extern ComputedParamInt *cfg_fg_freq, *cfg_cur_mode, *cfg_cur_agc, *cfg_cur_filter_low, *cfg_cur_filter_high;
extern ComputedParamInt *cfg_mode_lo_offset;
