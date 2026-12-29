/* Host test shim of src/params/params.h: the level the apps share and the base it was found on, the playback gain, the
 * Line-in; the apps' TX offsets and actions (ext_tune.c) */
#pragma once
#include <stdint.h>
typedef struct {
    float x;
} params_float_t;
typedef struct {
    uint16_t x;
} params_uint16_t;
typedef struct {
    char x[32];
} params_str_t;
typedef struct {
    params_float_t  ft8_output_gain_offset, play_gain_db_f;
    params_str_t    ft8_output_gain_base;
    uint8_t         line_in;
    uint16_t        rtty_center;
    params_uint16_t ft8_tx_freq, js8_tx_freq;
} params_t;
extern params_t params;
void params_float_set(params_float_t *p, float v);
void params_str_set(params_str_t *p, const char *v);
typedef enum {
    ACTION_NONE     = 0,
    ACTION_APP_RTTY = 100, ACTION_APP_FT8, ACTION_APP_WEFAX = 109, ACTION_APP_NAVTEX, ACTION_APP_JS8, ACTION_APP_SSTV,
    ACTION_APP_WSPR = 116, ACTION_APP_PSK = 121, ACTION_APP_OLIVIA, ACTION_APP_JTTY, ACTION_APP_HELL = 134,
} press_action_t;
