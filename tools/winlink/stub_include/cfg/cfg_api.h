/* Host test shim of src/cfg/cfg_api.h: the parameters src/winlink.c reads and sets */
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct ParamInt ParamInt;
typedef struct ComputedParamInt ComputedParamInt;
typedef struct ParamFloat ParamFloat;
int32_t param_i_get(const ParamInt *p);
void    param_i_set(ParamInt *p, int32_t value);
int32_t cparam_i_get(const ComputedParamInt *p);
float   param_f_get(const ParamFloat *p);
void    cparam_i_set(ComputedParamInt *p, int32_t value);
bool    cfg_is_valid_hw_freq(int32_t freq);
const char *cfg_tx_refusal(int32_t freq);
float   cfg_pwr_max_get(void);
float   cfg_pwr_xvtr_get(void);
extern ParamInt *cfg_band_current_vfo, *cfg_band_vfoa_mode, *cfg_band_vfob_mode;
extern ParamInt *cfg_mail_monitor;
extern ParamInt *cfg_xit, *cfg_rit, *cfg_band_tx_shift, *cfg_band_split, *cfg_tx_filter_low, *cfg_tx_filter_high;
extern ComputedParamInt *cfg_fg_freq, *cfg_cur_mode, *cfg_cur_filter_low, *cfg_cur_filter_high;
extern ParamFloat *cfg_pwr;
/* A band's dial in the settings (src/cfg/settings_manager_api.h): of it only the two VFOs' modes here */
#define CFG_BAND_DIAL_N    11
#define CFG_BAND_DIAL_MODE 3
typedef struct {
    int32_t band_id;
    int32_t val[CFG_BAND_DIAL_N];
    bool    stored[CFG_BAND_DIAL_N];
} cfg_band_dial_t;
int32_t cfg_band_current(void);
int32_t cfg_band_of(int32_t freq);
bool    cfg_band_dial_get(int32_t freq, cfg_band_dial_t *d);
bool    cfg_band_dial_put(const cfg_band_dial_t *d);
