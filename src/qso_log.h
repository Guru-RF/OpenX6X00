/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2024 Georgy Dyuldin aka R2RFE
 */

#pragma once

#include <stdio.h>
#include <time.h>
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    BAND_OTHER  = 0,
    BAND_6M     = 6,
    BAND_10M    = 10,
    BAND_12M    = 12,
    BAND_13CM   = 13,   /* QO-100's uplink (#394) */
    BAND_15M    = 15,
    BAND_17M    = 17,
    BAND_20M    = 20,
    BAND_30M    = 30,
    BAND_40M    = 40,
    BAND_60M    = 60,
    BAND_80M    = 80,
    BAND_160M   = 160,
} qso_log_band_t;


typedef enum {
    MODE_OTHER,
    MODE_SSB,
    MODE_AM,
    MODE_FM,
    MODE_CW,
    MODE_FT8,
    MODE_FT4,
    MODE_RTTY,
    MODE_JS8,   /* ADIF MFSK / JS8 */
    MODE_FT2,   /* ADIF MFSK / FT2 */
    MODE_PSK31, /* ADIF PSK / PSK31 */
    MODE_PSK63, /* ADIF PSK / PSK63 */
} qso_log_mode_t;

typedef struct {
    char local_call[32];
    char remote_call[32];
    time_t time;
    qso_log_mode_t mode;
    int rsts;
    int rstr;
    double freq_mhz;    /* retain individual Hz above 16 MHz */
    double freq_rx_mhz; /* a satellite's downlink, 0 none; for the ADIF logs, not in the database */
    char sat[12];       /* ADIF SAT_NAME, "" none; as freq_rx_mhz */
    float tx_pwr;       /* watts, 0 unknown */
    qso_log_band_t band;
    char name[64];
    char qth[64];
    char local_grid[8];
    char remote_grid[8];
} qso_log_record_t;


typedef enum {
    SEARCH_WORKED_NO,
    SEARCH_WORKED_YES,
    SEARCH_WORKED_SAME_MODE,
} qso_log_search_worked_t;


bool qso_log_init();

int qso_log_record_save(qso_log_record_t qso);

void qso_log_import_adif(const char *path);

/**
 * Create qso log recort struct.
 * Required params: `local_call`, `remote_call`, qso_time`, `mode`, `rsts`, `rstr`,  and `freq_mhz`
 */
qso_log_record_t qso_log_record_create(const char *local_call, const char *remote_call,
                                       time_t qso_time, qso_log_mode_t mode, int rsts, int rstr, uint64_t freq_hz,
                                       const char *name, const char *qth,
                                       const char *local_grid, const char *remote_grid);

/* A QSO through a satellite: freq_hz given to qso_log_record_create is the uplink. rx_hz 0: none, as it is */
static inline void qso_log_record_sat(qso_log_record_t *r, int64_t rx_hz, const char *sat) {
    r->freq_rx_mhz = rx_hz / 1e6;
    snprintf(r->sat, sizeof(r->sat), "%s", sat);
}

/**
 * Search callsign in log.
 */
qso_log_search_worked_t qso_log_search_worked(const char *callsign, qso_log_mode_t mode, qso_log_band_t band);


qso_log_band_t qso_log_freq_to_band(uint64_t freq_hz);

/* Each call of the log once, as logged (any band or mode): fn(call, ud). How many, -1 on an error. The FT8 app's
 * countries worked, for its NEW (F4OLI's redesign) */
int qso_log_each_call(void (*fn)(const char *call, void *ud), void *ud);
