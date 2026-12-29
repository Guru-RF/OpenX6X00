/* tools/qso_log: settings used by the log and keyboard mode tests */
#pragma once
typedef struct {
    struct {
        char x[16];
    } callsign, qth;
    struct { int x; } ft8_tx_freq;
    int rtty_center;
    struct { int x; } rtty_mark;
} params_t;
extern params_t params;
