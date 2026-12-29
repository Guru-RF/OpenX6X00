/* Host test shim of src/params/params.h: the station's callsign */
#pragma once
typedef struct { struct { char x[32]; } callsign; } params_t;
extern params_t params;
