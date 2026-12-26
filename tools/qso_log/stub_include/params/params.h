/* tools/qso_log: the callsign setting, the one setting qso_log.c reads */
#pragma once
typedef struct {
    struct {
        char x[16];
    } callsign;
    struct { int x; } ft8_tx_freq;
    int rtty_center;
} params_t;
extern params_t params;
