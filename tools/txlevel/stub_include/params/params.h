/* Host test shim of src/params/params.h: the level the apps share and the base it was found on, the playback gain, the
 * Line-in */
#pragma once
#include <stdint.h>
typedef struct {
    float x;
} params_float_t;
typedef struct {
    char x[32];
} params_str_t;
typedef struct {
    params_float_t ft8_output_gain_offset, play_gain_db_f;
    params_str_t   ft8_output_gain_base;
    uint8_t        line_in;
} params_t;
extern params_t params;
void params_float_set(params_float_t *p, float v);
void params_str_set(params_str_t *p, const char *v);
