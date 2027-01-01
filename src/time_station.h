/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - a time station's minute marker: the moment the clock should read :00, for the clock in the field
 *  (clock_sync.h, the GPS / Clock page). RWM (Moscow) keys its carrier 500 ms on the minute in minutes :10-:29 and
 *  :40-:59, CHU (Ottawa) sends a 1000 Hz tone 500 ms, WWV (Colorado) 1000 Hz and WWVH (Hawaii) 1200 Hz 800 ms. In
 *  USB on the dial given each comes out as its tone. A marker found to a few ms; which minute is the clock's own, so
 *  the clock must already be within 30 s (the clock chip keeps it so). Two markers 1 to 5 minutes apart that agree
 *  within 30 ms make a result.
 *
 *  WWV sends the date and the time as well (time_code.h). There a minute's marker with the code of that minute is a
 *  reading of its own, whatever the clock says: two of them that agree, by the same rule, make a result that sets a
 *  clock any time off. A minute whose code can't be read still has its marker.
 *
 *  From OlivLoze's fork (F4OLI): the detector and RWM and WWV; CHU and WWVH added here (#261, #275).
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The audio's rate: the apps' (AUDIO_CAPTURE_RATE / AUDIO_DECIM) */
#define TIME_STATION_FS     11025.0

typedef struct {
    const char *name;       /* "RWM 9996" */
    int32_t     freq_hz;    /* the station */
    int32_t     dial_hz;    /* USB dial: the marker at tone_hz */
    int         tone_hz;
    int         marker_ms;
    int         advance_ms; /* sent this early (BPM 20 ms) */
    uint64_t    minutes;    /* bit m: the start of minute m has a UTC marker (RWM keys none from :00 to :09 and :30 to
                               :39, BPM sends UT1 from :25 to :29 and :55 to :59, its carrier alone :10-:14, :40-:44;
                               WWV's hour has its 1500 Hz tone) */
    int         code_hz;    /* its time code is read, by its carrier at this tone; 0 it sends none (or not yet read) */
} time_station_t;

extern const time_station_t time_stations[];
extern const int            time_stations_n;

typedef struct {
    double t;                           /* a marker, by the clock; NAN none */
    double raw;                         /* its minute's start minus it, s: the nearest minute's, or the code's own */
} time_station_reading_t;

/* Two independent minutes, one to five minutes apart, measuring the same clock offset within 30 ms. */
bool time_station_agree(const time_station_reading_t *a, const time_station_reading_t *b);

/* Listens for station i's markers (the radio tuned by the caller); stop. Any thread */
void time_station_start(int i);
void time_station_stop(void);

/* Every marker so far was of the clock before (it was set): start over. No result of that clock is given after it. Any
 * thread */
void time_station_restart(void);

/* The receiver's audio at TIME_STATION_FS (audio thread), the clock read as it comes */
void time_station_audio(unsigned int n, float *samples);

/* The same with the clocks given (CLOCK_REALTIME and CLOCK_MONOTONIC, s) as the block came: the host test. Their
 * difference changes only when the clock is set: by another hand (ntpd, the web's Time page), the markers start over */
void time_station_audio_at(unsigned int n, const float *samples, double now, double up);

#define TIME_STATION_HIST 4

typedef struct {
    double at;              /* the minute it marked, by the clock */
    float  raw;             /* the minute's start minus the marker, s */
    float  ahead;           /* the clock ahead (+) or behind (-) by it, the delay as it was then taken off */
    float  snr_db;
    bool   agree;           /* within 30 ms of the one before it */
} time_station_marker_t;

typedef struct {
    bool     on;
    int      station;
    float    snr_db;        /* the last marker over the noise, 0 none */
    int      markers;       /* heard since the start or the last restart */
    double   marker_at;     /* the last one, by the clock */
    bool     result;        /* two markers agree, or two minutes' codes */
    double   raw;           /* then the minute's start minus the marker, by the clock, s: -(the clock ahead + the
                             * delay from the station to the measure). By the code any size, by markers 30 s at most */
    unsigned result_id;     /* changes with each result, from one start to the next too */
    float    tone_db;       /* the tone over the noise now (the last 0.2 s's peak), 0 none */
    int      hist_n;        /* the markers heard, newest last */
    time_station_marker_t hist[TIME_STATION_HIST];
    int      code_read;     /* the minutes heard whose code was read, and not, since the start or the last restart */
    int      code_missed;
    time_t   code_utc;      /* the last one read: the start of its minute, UTC */
    bool     code_agree;    /* and the one before it said the same of the clock: a result */
} time_station_state_t;

void time_station_get(time_station_state_t *st);

/* A station's minutes without markers: the next minute with them (0-59), -1 when this one has them */
int time_station_quiet_until(const time_station_t *s, int minute);

/* Station i marks the start of this minute of the hour (0-59) */
bool time_station_minute_ok(int i, int minute);

/* Seconds until station i's next marker after now, by the clock; -1 none within the hour */
int time_station_next_s(int i, time_t now);

/* The delay from the station to the measure now (clock_sync_station_delay), each marker's offset taken with it */
void time_station_delay(float delay);

#ifdef __cplusplus
}
#endif
