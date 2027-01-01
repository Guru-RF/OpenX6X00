/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of the clock in the field: the rule (src/clock_rule.c), a time station's minute marker
 *  (src/time_station.c) and WWV's time code (src/time_code.c) on audio made up here. See the Makefile.
 */

#include "clock_sync.h"
#include "rds_clock.h"
#include "time_code.h"
#include "time_station.h"

#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        checks++;                                           \
        if (!(cond)) {                                      \
            fails++;                                        \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);     \
            printf(__VA_ARGS__);                            \
            printf("\n");                                   \
        }                                                   \
    } while (0)

/* ---- the rule ---- */

static void test_keeper(void) {
    CHECK(clock_sync_keeper_of(NTPD_GPS, false) == CLOCK_BY_GPS, "ntpd selected GPS");
    CHECK(clock_sync_keeper_of(NTPD_UNSYNCED, false) == CLOCK_BY_NONE, "no source, even with a position");
    CHECK(clock_sync_keeper_of(NTPD_SYNCED, false) == CLOCK_BY_NTP, "ntpd synchronised: NTP, the kernel unsure (a step)");
    CHECK(clock_sync_keeper_of(NTPD_UNSYNCED, true) == CLOCK_BY_NONE, "ntpd says no source: nothing, whatever the kernel");
    CHECK(clock_sync_keeper_of(NTPD_UNKNOWN, true) == CLOCK_BY_NTP, "no ntpd answer: the kernel's word");
    CHECK(clock_sync_keeper_of(NTPD_UNKNOWN, false) == CLOCK_BY_NONE, "no answer, the kernel unsynced: nothing");
}

static void test_may_step(void) {
    const clock_by_t movers[] = {CLOCK_BY_HAND, CLOCK_BY_STATION, CLOCK_BY_FT8};

    /* GPS and NTP keep it: nobody moves it, Auto Sync or not */
    for (size_t i = 0; i < 3; i++) {
        CHECK(!clock_sync_may_step(movers[i], CLOCK_BY_GPS, CLOCK_BY_NONE, 0.2, true), "%s: not under the GPS",
              clock_sync_by_name(movers[i]));
        CHECK(!clock_sync_may_step(movers[i], CLOCK_BY_NTP, CLOCK_BY_NONE, 0.2, true), "%s: not under NTP",
              clock_sync_by_name(movers[i]));
    }

    /* nothing keeps it */
    CHECK(clock_sync_may_step(CLOCK_BY_HAND, CLOCK_BY_NONE, CLOCK_BY_NONE, 0.2, false), "Time Sync by hand: yes");
    CHECK(clock_sync_may_step(CLOCK_BY_STATION, CLOCK_BY_NONE, CLOCK_BY_NONE, 0.2, false),
          "a time station listened to: yes, Auto Sync off too");
    CHECK(clock_sync_may_step(CLOCK_BY_STATION, CLOCK_BY_NONE, CLOCK_BY_FT8, 0.2, false), "a station after FT8: yes");
    CHECK(!clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_NONE, 0.2, false), "FT8 with Auto Sync off: no");
    CHECK(clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_NONE, 0.2, true), "FT8 with Auto Sync on: yes");
    CHECK(clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_FT8, 0.2, true), "FT8 after FT8: yes");
    CHECK(clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_HAND, 0.2, true), "FT8 after Time Sync: yes");
    CHECK(!clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_STATION, 0.15, true),
          "FT8 0.15 s off after a time station: no (the stations' own clocks, the station is nearer the truth)");
    CHECK(!clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_STATION, -0.49, true),
          "FT8 -0.49 s off after a station: no");
    CHECK(clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_STATION, CLOCK_SYNC_STATION_TRUST_S, true),
          "FT8 0.5 s off after a station: yes, a drift");
    CHECK(clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_STATION, -0.8, true),
          "FT8 -0.8 s off after a station: yes, a drift");
    CHECK(!clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NONE, CLOCK_BY_STATION, 0.8, false),
          "FT8 0.8 s off after a station, Auto Sync off: no");
    CHECK(!clock_sync_may_step(CLOCK_BY_FT8, CLOCK_BY_NTP, CLOCK_BY_STATION, 0.8, true),
          "FT8 0.8 s off under NTP: no");
    CHECK(!clock_sync_may_step(CLOCK_BY_GPS, CLOCK_BY_NONE, CLOCK_BY_NONE, 0.2, true) &&
              !clock_sync_may_step(CLOCK_BY_NTP, CLOCK_BY_NONE, CLOCK_BY_NONE, 0.2, true),
          "GPS and NTP move no clock here (ntpd does)");
}

/* ntpd's answer: a mode 6 header, its status word's first byte the leap bits and the sync source */
static ntpd_source_t ntpd(uint8_t mode_byte, uint8_t op_byte, int leap, int source, size_t n) {
    uint8_t r[48] = {0};

    r[0] = mode_byte;
    r[1] = op_byte;
    r[3] = 1;
    r[4] = (uint8_t)(leap << 6 | source);
    return clock_sync_ntpd_reply(r, n);
}

static void test_ntpd(void) {
    CHECK(ntpd(0x16, 0x82, 0, 6, 48) == NTPD_SYNCED, "synchronised to a server (source 6, NTP)");
    CHECK(ntpd(0x16, 0x82, 0, 4, 48) == NTPD_GPS, "gpsd through SHM (sync_uhf_radio)");
    CHECK(ntpd(0x16, 0xa2, 0, 4, 48) == NTPD_GPS, "first fragment of a GPS response");
    uint8_t peer[12] = {0x16, 0x82, 0, 1, 4, 0, 0, 1};
    CHECK(clock_sync_ntpd_reply(peer, sizeof(peer)) == NTPD_UNKNOWN, "peer status is not system status");
    CHECK(ntpd(0x16, 0x82, 3, 4, 48) == NTPD_UNSYNCED, "GPS with leap alarm");
    CHECK(ntpd(0x16, 0xc2, 0, 4, 48) == NTPD_UNKNOWN, "error reply");
    CHECK(ntpd(0x16, 0x82, 1, 6, 48) == NTPD_SYNCED, "a leap second announced: still synchronised");
    CHECK(ntpd(0x16, 0x82, 3, 6, 48) == NTPD_UNSYNCED, "leap bits 3: not synchronised");
    CHECK(ntpd(0x16, 0x82, 0, 5, 48) == NTPD_UNSYNCED, "its local clock: no source");
    CHECK(ntpd(0x16, 0x82, 0, 0, 48) == NTPD_UNSYNCED, "source unspecified: none");
    CHECK(ntpd(0x16, 0x02, 0, 6, 48) == NTPD_UNKNOWN, "a question, not an answer");
    CHECK(ntpd(0x24, 0x82, 0, 6, 48) == NTPD_UNKNOWN, "mode 4, not 6");
    CHECK(ntpd(0x16, 0x81, 0, 6, 48) == NTPD_UNKNOWN, "an answer to another op");
    CHECK(ntpd(0x16, 0x82, 0, 6, 8) == NTPD_UNKNOWN, "too short");
}

static void test_learn(void) {
    clock_learned_t l = {0.15f, 0};

    for (int i = 0; i < 5; i++)
        clock_sync_learn(&l, i % 2 ? 0.30f : 0.20f, 0.3f);
    CHECK(l.n == 5 && fabsf(l.value - 0.24f) < 1e-4f, "the first five averaged: %.3f", l.value);
    for (int i = 0; i < 5; i++)
        clock_sync_learn(&l, 0.24f, 0.3f);
    CHECK(clock_sync_learn(&l, 0.44f, 0.3f) && fabsf(l.value - 0.25f) < 1e-3f, "then 5 %% of each: %.3f", l.value);
    CHECK(!clock_sync_learn(&l, 0.80f, 0.3f) && l.n == 11, "one far off, ten in: left out");
    CHECK(!clock_sync_learn(&l, NAN, 0.3f), "no number: left out");
}

/* ---- the minute marker, on audio made up here ---- */

#define FS      TIME_STATION_FS
#define T0      1763291700.0        /* a minute's start (true time): 2026-11-16 11:15 UTC, one every station marks */

typedef enum { RWM, WWV, WWVH, CHU, NONE } kind_t;

/* The station's tone on (1) or off (0), true time t s */
static int keyed(kind_t k, double t) {
    double s   = fmod(t, 60.0);     /* into the minute */
    int    sec = (int)s;
    double in  = s - sec;           /* into the second */

    switch (k) {
        case RWM:  return sec == 0 ? in < 0.5 : in < 0.1;              /* the minute 500 ms, the seconds 100 ms */
        case WWV:
        case WWVH: return sec == 0 ? in < 0.8 : (sec != 29 && sec != 59 && in < 0.005);   /* ticks 5 ms */
        case CHU:
            if (sec == 0)
                return in < 0.5;
            if (sec == 29 || sec >= 51)
                return 0;
            return sec >= 31 && sec <= 39 ? in < 0.01 : in < 0.3;
        default:   return 0;
    }
}

static double gauss(void) {
    double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = (rand() + 1.0) / (RAND_MAX + 2.0);

    return sqrt(-2.0 * log(u)) * cos(2 * M_PI * v);
}

/* Feeds `minutes` of the station (from T0 - 20 s, true time) to the detector listening to `listen`: the clock ahead
 * by `ahead`, the signal `delay` late (the path), blocks of 256 samples coming 0 to `late` s after their last sample */
static void feed(kind_t k, int listen, double ahead, double delay, double late, double minutes, double snr_amp) {
    float  buf[256];
    double dial = time_stations[listen].freq_hz - time_stations[listen].dial_hz;    /* below the carrier */
    double tone = dial + (k == RWM ? 0.0 : k == WWVH ? 1200.0 : 1000.0);            /* RWM keys its carrier */
    long   n    = (long)((minutes * 60.0 + 20.0) * FS);

    time_station_start(listen);
    for (long i = 0; i < n; i += 256) {
        for (int j = 0; j < 256; j++) {
            double t = T0 - 20.0 + (i + j) / FS;      /* true time of this sample */
            double a = k != NONE && keyed(k, t - delay) ? snr_amp : 0.0;

            buf[j] = (float)(a * sin(2 * M_PI * tone * t) + 0.05 * gauss());
        }

        double up = (i + 255) / FS + late * (rand() / (double)RAND_MAX);

        time_station_audio_at(256, buf, T0 - 20.0 + ahead + up, up);
    }
}

static int station(const char *name) {
    for (int i = 0; i < time_stations_n; i++)
        if (!strcmp(time_stations[i].name, name))
            return i;
    return -1;
}

static void test_marker(void) {
    time_station_state_t st;

    srand(3);

    struct {
        kind_t      k;
        const char *listen;
        double      ahead, delay;
    } cases[] = {
        {RWM, "RWM 9996", 0.237, 0.012},
        {RWM, "RWM 4996", -1.480, 0.004},
        {WWV, "WWV 10000", -0.083, 0.031},
        {WWVH, "WWVH 15000", 0.6, 0.045},
    };

    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        int i = station(cases[c].listen);

        CHECK(i >= 0, "%s is a station", cases[c].listen);
        feed(cases[c].k, i, cases[c].ahead, cases[c].delay, 0.015, 3.2, 0.3);
        time_station_get(&st);

        double want = -(cases[c].ahead + cases[c].delay);

        printf("  %s, the clock %+.3f s, the path %.3f s: %d markers, %s raw %+.4f s (want %+.4f), %.0f dB\n",
               cases[c].listen, cases[c].ahead, cases[c].delay, st.markers, st.result ? "result" : "no result", st.raw,
               want, st.snr_db);
        CHECK(st.markers == 4, "%s: the four minute markers, no second pulse (%d)", cases[c].listen, st.markers);
        CHECK(st.result && fabs(st.raw - want) < 0.003, "%s: the clock found to 3 ms (%+.4f, want %+.4f)",
              cases[c].listen, st.raw, want);
        CHECK(!st.code_read, "%s: no time code in it", cases[c].listen);
    }

    /* WWVH's 1200 Hz to a WWV listener (1000 Hz): nothing; WWV's to a WWVH listener neither */
    feed(WWVH, station("WWV 5000"), 0.1, 0.0, 0.01, 2.2, 0.3);
    time_station_get(&st);
    CHECK(!st.result && st.markers == 0, "WWVH unheard on WWV's tone (%d markers)", st.markers);
    feed(WWV, station("WWVH 5000"), 0.1, 0.0, 0.01, 2.2, 0.3);
    time_station_get(&st);
    CHECK(!st.result && st.markers == 0, "WWV unheard on WWVH's tone (%d markers)", st.markers);

    /* noise only */
    feed(NONE, station("RWM 9996"), 0.0, 0.0, 0.01, 2.2, 0.0);
    time_station_get(&st);
    CHECK(!st.result && st.markers == 0, "noise: no marker (%d)", st.markers);

    /* a weak station still: the tone at the noise's level */
    feed(RWM, station("RWM 14996"), 0.05, 0.0, 0.01, 3.2, 0.05);
    time_station_get(&st);
    CHECK(st.result && fabs(st.raw + 0.05) < 0.005, "a weak RWM: found (%+.4f, %.0f dB)", st.raw, st.snr_db);

    /* a restart (the clock set): the result goes, the markers start again */
    time_station_restart();
    {
        float b[256] = {0};

        time_station_audio_at(256, b, T0, 0.0);
    }
    time_station_get(&st);
    CHECK(st.on && !st.result && st.markers == 0, "after a restart: no result until two new markers");

    time_station_stop();
    time_station_get(&st);
    CHECK(!st.on, "stopped");
}

static void test_quiet(void) {
    const time_station_t *rwm = &time_stations[station("RWM 9996")], *wwv = &time_stations[station("WWV 10000")];

    CHECK(time_station_quiet_until(rwm, 0) == 10 && time_station_quiet_until(rwm, 9) == 10, "RWM :00-:09: until :10");
    CHECK(time_station_quiet_until(rwm, 10) == -1 && time_station_quiet_until(rwm, 29) == -1, "RWM :10-:29: markers");
    CHECK(time_station_quiet_until(rwm, 30) == 40 && time_station_quiet_until(rwm, 39) == 40, "RWM :30-:39: until :40");
    CHECK(time_station_quiet_until(rwm, 45) == -1, "RWM :45: markers");
    CHECK(time_station_quiet_until(wwv, 5) == -1, "WWV: every minute");

    int bpm = station("BPM 10000");

    CHECK(bpm >= 0 && time_station_quiet_until(&time_stations[bpm], 12) == 15, "BPM :10-:14 (its carrier): until :15");
    CHECK(bpm >= 0 && time_station_quiet_until(&time_stations[bpm], 27) == 30, "BPM :25-:29 (UT1): until :30");
    CHECK(bpm >= 0 && time_station_quiet_until(&time_stations[bpm], 50) == -1, "BPM :50: markers");
    CHECK(time_station_next_s(station("RWM 9996"), (time_t)T0 - 600 + 30) == 270, "RWM at :05:30: next marker at :10");
    CHECK(time_station_next_s(station("WWV 10000"), (time_t)T0 + 30) == 30, "WWV: the next minute's");
}

/* ---- WWV's time code: its signal made up here from NIST SP 250-67, and a made-up clock it sets ---- */

#define M0  ((time_t)1798536660)    /* 2026-12-29 09:31 UTC, a minute's start */

/* The minute's 60 seconds in the code (table 2.1): the second, the number it is of, its weight */
static void encode(time_t utc, char sec[60]) {
    static const struct {
        int  s;
        char of;
        int  weight;
    } bits[] = {
        {4, 'y', 1},   {5, 'y', 2},   {6, 'y', 4},   {7, 'y', 8},   {51, 'y', 10}, {52, 'y', 20}, {53, 'y', 40},
        {54, 'y', 80}, {10, 'm', 1},  {11, 'm', 2},  {12, 'm', 4},  {13, 'm', 8},  {15, 'm', 10}, {16, 'm', 20},
        {17, 'm', 40}, {20, 'h', 1},  {21, 'h', 2},  {22, 'h', 4},  {23, 'h', 8},  {25, 'h', 10}, {26, 'h', 20},
        {30, 'd', 1},  {31, 'd', 2},  {32, 'd', 4},  {33, 'd', 8},  {35, 'd', 10}, {36, 'd', 20}, {37, 'd', 40},
        {38, 'd', 80}, {40, 'd', 100}, {41, 'd', 200},
    };
    struct tm tm;

    gmtime_r(&utc, &tm);
    for (int s = 0; s < 60; s++)
        sec[s] = s == 0 ? '-' : s % 10 == 9 ? 'P' : '0';
    for (size_t i = 0; i < sizeof(bits) / sizeof(bits[0]); i++) {
        int of = bits[i].of == 'y' ? tm.tm_year % 100 : bits[i].of == 'm' ? tm.tm_min
                 : bits[i].of == 'h' ? tm.tm_hour : tm.tm_yday + 1;
        int unit = bits[i].weight >= 100 ? 100 : bits[i].weight >= 10 ? 10 : 1;

        if (of / unit % 10 & bits[i].weight / unit)
            sec[bits[i].s] = '1';
    }
}

/* encode's minute with second s something else: what is read of it from 2026 on, 0 nothing */
static time_t with(time_t utc, int s, char c) {
    char   sec[60];
    time_t got = 0;

    encode(utc, sec);
    sec[s] = c;
    return time_code_frame(sec, 2026, &got) ? got : 0;
}

static time_t at_utc(int year, int mon, int day, int hour, int min) {
    struct tm tm = {.tm_year = year - 1900, .tm_mon = mon - 1, .tm_mday = day, .tm_hour = hour, .tm_min = min};

    return timegm(&tm);
}

static void test_frame(void) {
    /* The pulses drawn in the publication's figure 2.7: "2001, 173 days, 21 hours, 10 minutes", in summer time */
    static const char figure[] = "-01010000P" "000001000P" "100000100P" "110001110P" "100000000P" "100001110P";
    time_t            fig = at_utc(2001, 6, 22, 21, 10), t = 0;
    char              sec[60];
    int               wrong = 0;

    CHECK(time_code_frame(figure, 2001, &t) && t == fig, "figure 2.7 read: %ld, want %ld", (long)t, (long)fig);
    encode(fig, sec);
    for (int s = 0; s < 60; s++)
        wrong += sec[s] != figure[s] && s != 2 && s != 50 && s < 55;    /* the summer time and UT1, not made here */
    CHECK(!wrong, "this test's own code is the figure's (%d seconds not)", wrong);

    /* WWV itself, 10 March 2022 19:08, as this decoder read it off a recording in the Shortwave Radio Audio Archive: a
     * reserved second or two spoiled, the year's 80 under the voice */
    static const char heard[] = "-?0001000P" "0001?0000P" "10010100-P" "100100110P" "00000?000P" "0010?0100P";

    CHECK(time_code_frame(heard, 2010, &t) && t == at_utc(2022, 3, 10, 19, 8), "a minute heard: %ld", (long)t);

    for (time_t d = at_utc(2026, 1, 1, 0, 0); d < at_utc(2046, 1, 1, 0, 0); d += 86400 + 3660)
        wrong += with(d, 1, '0') != d || with(d, 52, '?') != d || with(d, 54, '?') != d;
    CHECK(!wrong, "twenty years of dates and times read, the voice over the year's tens too (%d not)", wrong);
    CHECK(!with(at_utc(2025, 12, 31, 23, 59), 1, '0') && !with(at_utc(2046, 1, 1, 0, 1), 1, '0'), "and no other year");
    CHECK(with(at_utc(2028, 12, 31, 23, 59), 1, '0') == at_utc(2028, 12, 31, 23, 59), "a leap year's day 366");
    CHECK(!with(at_utc(2028, 12, 31, 23, 59), 4, '1'), "day 366 of 2029: there is none");

    t = at_utc(2026, 12, 29, 9, 31);
    CHECK(!with(t, 0, '0') && !with(t, 0, '?'), "second 0 with a pulse, or not read: no minute");
    CHECK(!with(t, 39, '1') && !with(t, 59, '?'), "a position marker missing: no minute");
    CHECK(!with(t, 22, 'P') && !with(t, 22, '-'), "a position marker or no pulse where a bit has to be: no minute");
    CHECK(!with(t, 12, '?') && !with(t, 51, '?'), "a bit of the time or the date not read: no minute");
    CHECK(!with(t, 53, '1') && !with(t, 52, '0'), "2066, 2006: not this one's year");
    CHECK(with(t, 55, '?') == t && with(t, 44, '1') == t, "the bits not used: whatever they are");
    CHECK(!with(t, 22, '1'), "an hour's units of 13: no minute");
    CHECK(!with(at_utc(2026, 12, 29, 9, 51), 16, '1'), "a minute of 71: no minute");
    CHECK(!with(at_utc(2026, 12, 29, 19, 31), 26, '1'), "an hour of 39: no minute");
}

typedef struct {
    time_t     first;       /* the first whole minute, after 20 s of the one before */
    double     minutes;
    double     ahead;       /* the clock's error, s: the page moves it */
    clock_by_t keeper;
    double     path;        /* s from the station to here, and what the page takes off for it */
    double     noise;       /* rms, the carrier 1 */
    double     dial_off;    /* Hz */
    bool       rough;       /* fading, a fast AGC and a voice low in tone */
    long       lie[6];      /* s that a minute's code is wrong by */
    double     stop_at;     /* Listen stopped then, s into the first minute; 0 never */
    double     other_at;    /* and the clock set by another hand, by this */
    double     other_step;
    bool       deaf;        /* the page not looking */

    int        steps, kept, right;
    double     step, step_at;   /* the last one */
} play_t;

static unsigned seen;

/* The GPS / Clock page's part (station_result): the clock moves when the rule says so */
static void page(play_t *p, double t) {
    time_station_state_t st;
    double               step;

    time_station_get(&st);
    switch (clock_sync_station(&st, &seen, p->path, p->keeper, &step)) {
        case CLOCK_STATION_KEPT:  p->kept++; break;
        case CLOCK_STATION_RIGHT: p->right++; break;
        case CLOCK_STATION_STEP:
            p->ahead += step;
            time_station_restart();     /* as clock_sync_step does */
            p->steps++;
            p->step    = step;
            p->step_at = t;
            break;
        default: break;
    }
}

/* A tone (its phase) that modulates the carrier by depth: the upper sideband, and the lower one down to the 50 Hz the
 * receiver's USB filter still passes, 450 Hz below the carrier */
static double complex am(double hz, double depth, double phase) {
    return depth / 2 * (hz < 450.0 ? 2 * cos(phase) : cexp(I * phase));
}

/* WWV t s after the first minute's start, its own time, round its carrier: the ticks and the minute's marker at 100 %,
 * nothing else from 10 ms before a second to 30 ms after, the code's 100 Hz at 50 % (3.3 times less between the
 * pulses), a 500 or 600 Hz tone at 50 % to second 45, the voice at 75 % before the minute */
static double complex wwv(const play_t *p, double t) {
    static long    minute = -99;
    static char    sec[60];
    long           k  = (long)floor(t / 60.0);
    double         in = t - 60.0 * k, w = 2 * M_PI * t;
    int            s  = (int)in;
    double complex v  = 1.0;

    if (k != minute)        /* each play starts in minute -1 */
        encode(p->first + 60 * k + (k >= 0 && k < 6 ? p->lie[k] : 0), sec);
    minute = k;
    in    -= s;

    if (s == 0 && in < 0.8)
        return v + am(1000, 1.0, w * ((p->first + 60 * k) % 3600 ? 1000 : 1500));   /* the hour's is 1500 Hz */
    if (in < 0.005 && s != 0 && s != 29 && s != 59)
        return v + am(1000, 1.0, w * 1000);
    if (in < 0.03 || in >= 0.99)
        return v;

    double pulse = sec[s] == '0' ? 0.17 : sec[s] == '1' ? 0.47 : sec[s] == 'P' ? 0.77 : 0.0;

    v += am(100, in < 0.03 + pulse ? 0.5 : 0.5 / 3.3, w * 100);
    if (s > 0 && s < 45)
        v += am(500, 0.5, w * (k % 2 ? 500 : 600));
    if (p->rough && s + in > 52.5 && s + in < 58.8) {
        double pitch = 2 * M_PI * 118.0 * t - 60.0 * cos(w * 0.3);      /* 100 to 136 Hz */
        double loud  = 0.75 / 3.0 * (0.6 + 0.4 * sin(w * 3.7));

        for (int h = 1; h <= 10; h++)
            v += am(118.0 * h, loud / h, pitch * h);
    }
    return v;
}

static void play(play_t *p) {
    float  buf[256];
    double level = 1.0, hold = 0.0;

    for (long i = 0; i < (long)((p->minutes * 60.0 + 20.0) * FS); i += 256) {
        double t = 0;

        for (int j = 0; j < 256; j++) {
            t = (i + j) / FS - 20.0;    /* the true time, from the first minute */

            double complex v = wwv(p, t - p->path) * cexp(I * 2 * M_PI * (500.0 + p->dial_off) * t);

            if (p->rough)
                v *= 0.6 + 0.4 * sin(2 * M_PI * 0.23 * t);
            v += p->noise * (gauss() + I * gauss());
            if (p->rough) {     /* up in 1.5 ms, 15 ms later down by 300 dB a second */
                double a = cabs(v);

                if (a > level) {
                    level += (a - level) / (0.0015 * FS);
                    hold   = 0.015 * FS;
                } else if (hold > 0) {
                    hold--;
                } else {
                    level *= pow(10.0, -300.0 / 20.0 / FS);
                }
                v /= level;
            }
            buf[j] = (float)(0.2 * creal(v));
        }

        if (p->stop_at > 0 && t >= p->stop_at)
            time_station_stop();
        if (p->other_at > 0 && t >= p->other_at) {
            p->ahead   += p->other_step;
            p->other_at = 0;
        }

        double up = t + 0.015 * (rand() / (double)RAND_MAX);     /* the block comes late */

        time_station_audio_at(256, buf, (double)p->first + p->ahead + up, up);
        if (!p->deaf && i / 256 % 4 == 0)
            page(p, t);
    }
}

static time_station_state_t listen(play_t *p) {
    time_station_state_t st;

    time_station_start(station("WWV 10000"));
    play(p);
    time_station_get(&st);
    return st;
}

#define SLOW  -19043.4      /* a clock 5 h 17 min 23.4 s behind */

static void test_code(void) {
    time_station_state_t st;

    srand(5);
    for (int i = 0; i < time_stations_n; i++) {
        const time_station_t *s = &time_stations[i];

        CHECK(!s->code_hz || (s->code_hz == s->freq_hz - s->dial_hz && s->code_hz % 25 == 0),
              "%s: its carrier is the tone the dial gives", s->name);
    }

    /* One minute, however well read, and the next one's marker: the clock stays */
    play_t one = {.first = M0, .minutes = 1.9, .ahead = SLOW, .path = 0.012, .noise = 0.1};

    st = listen(&one);
    CHECK(st.code_read == 1 && st.code_utc == M0, "a minute read: its date and time (%d, %ld)", st.code_read,
          (long)st.code_utc);
    CHECK(st.markers >= 2, "and two markers heard (%d)", st.markers);
    CHECK(!one.steps && !st.result, "one reading: the clock stays (%d steps, %+.3f s)", one.steps, one.step);

    /* The second minute says the same of the clock: set, the seconds on the station's ticks */
    play_t two = {.first = M0, .minutes = 2.3, .ahead = SLOW, .path = 0.012, .noise = 0.1};

    listen(&two);
    printf("  a clock 5 h 17 min 23.4 s behind: moved %+.4f s after %.1f s, then %+.4f s off\n", two.step, two.step_at,
           two.ahead);
    CHECK(two.steps == 1 && two.step_at > 119.0 && two.step_at < 121.0,
          "two readings that agree: set once (%d, %.1f s)", two.steps, two.step_at);
    CHECK(fabs(two.ahead) < 0.003, "its seconds on the station's ticks, to 3 ms (%+.4f s)", two.ahead);

    /* A clock chip without its battery: 1970 */
    play_t old = {.first = M0, .minutes = 2.3, .ahead = -(double)M0 + 3725.25, .path = 0.03, .noise = 0.1};

    listen(&old);
    CHECK(old.steps == 1 && fabs(old.ahead) < 0.003, "a clock in 1970: set to the date (%d steps, %+.4f s off)",
          old.steps, old.ahead);

    /* The second minute says another time: the two disagree, and it takes two more */
    play_t lie = {.first = M0, .minutes = 3.9, .ahead = SLOW, .noise = 0.1, .lie = {0, 180}};

    st = listen(&lie);
    CHECK(st.code_read == 3 && !lie.steps,
          "a wrong minute between two right ones: the clock stays (%d read, %d steps, %+.3f s)", st.code_read,
          lie.steps, lie.step);
    lie.minutes = 4.3;
    lie.ahead   = SLOW;
    listen(&lie);
    CHECK(lie.steps == 1 && lie.step_at > 239.0 && fabs(lie.ahead) < 0.003,
          "until the fourth agrees with the third (%d steps, at %.1f s, %+.4f s off)", lie.steps, lie.step_at,
          lie.ahead);

    /* A clock on the right minute, the first minute's code wrong: never an hour off, the markers still set the ms */
    play_t near = {.first = M0, .minutes = 3.3, .ahead = 0.21, .noise = 0.1, .lie = {3600}};

    listen(&near);
    CHECK(near.steps == 1 && fabs(near.step) < 1.0 && fabs(near.ahead) < 0.003,
          "a wrong hour to a clock 0.21 s ahead: only the 0.21 s (%d steps, %+.4f s)", near.steps, near.step);

    /* A year misread the same way twice (the voice is over its tens): 2066 */
    play_t year = {.first = M0, .minutes = 2.3, .noise = 0.1};

    year.lie[0] = year.lie[1] = (long)(at_utc(2066, 12, 29, 9, 31) - M0);
    st = listen(&year);
    CHECK(!st.code_read && st.code_missed == 2 && !year.steps, "2066 twice: not a year (%d read, %d not, %d steps)",
          st.code_read, st.code_missed, year.steps);

    /* Off: never listened to, stopped after a reading, stopped with a result the page had not seen */
    play_t off = {.first = M0, .minutes = 3.3, .ahead = SLOW, .noise = 0.1};

    time_station_stop();
    play(&off);
    time_station_get(&st);
    CHECK(!st.on && !off.steps && off.ahead == SLOW, "off: the clock stays (%d steps)", off.steps);
    off.stop_at = 90.0;
    listen(&off);
    CHECK(!off.steps && off.ahead == SLOW, "stopped after the first minute: the clock stays (%d steps)", off.steps);
    off.stop_at = 0;
    off.minutes = 2.3;
    off.deaf    = true;
    st = listen(&off);
    CHECK(st.result, "two readings that agree, the page not looking");
    time_station_stop();
    page(&off, 0);
    CHECK(!off.steps && off.ahead == SLOW, "stopped before it looked: the clock stays (%d steps)", off.steps);

    /* NTP or the GPS keeps the clock: the station only measures */
    play_t ntp = {.first = M0, .minutes = 2.3, .ahead = 0.004, .path = 0.02, .noise = 0.1, .keeper = CLOCK_BY_NTP};

    listen(&ntp);
    CHECK(!ntp.steps && ntp.kept, "under NTP: the clock stays (%d steps, %d results)", ntp.steps, ntp.kept);
    ntp.keeper = CLOCK_BY_GPS;
    ntp.ahead  = SLOW;
    ntp.kept   = 0;
    listen(&ntp);
    CHECK(!ntp.steps && ntp.kept, "under the GPS: the clock stays (%d steps, %d results)", ntp.steps, ntp.kept);

    /* Another hand sets the clock between two readings: both were of a clock that is gone, two new ones */
    play_t other = {.first = M0, .minutes = 4.3, .ahead = SLOW, .noise = 0.1, .other_at = 90.0, .other_step = 7200.0};

    listen(&other);
    CHECK(other.steps == 1 && other.step_at > 200.0 && fabs(other.ahead) < 0.003,
          "the clock set by another hand: started over (%d steps, at %.1f s, %+.4f s off)", other.steps, other.step_at,
          other.ahead);

    /* The New Year between two readings, the hour's own marker (1500 Hz) not taken for a minute's */
    play_t eve = {.first = at_utc(2026, 12, 31, 23, 59), .minutes = 3.3, .ahead = 3 * 86400 + 0.5, .noise = 0.1};

    st = listen(&eve);
    CHECK(eve.steps == 1 && fabs(eve.ahead) < 0.003 && eve.step_at > 179.0,
          "over the New Year: set (%d steps, at %.1f s, %+.4f s off)", eve.steps, eve.step_at, eve.ahead);

    /* A rough path: fading, a fast AGC, the dial 12 Hz off, a low voice before the minute */
    play_t rough = {.first = M0, .minutes = 4.3, .ahead = SLOW, .path = 0.03, .noise = 0.15, .rough = true};

    rough.dial_off = -12;

    listen(&rough);
    printf("  a rough path: set after %.1f s, then %+.4f s off\n", rough.step_at, rough.ahead);
    CHECK(rough.steps >= 1 && fabs(rough.ahead) < 0.005, "a rough path: set (%d steps, %+.4f s off)", rough.steps,
          rough.ahead);

    /* Only noise */
    play_t noise = {.first = M0, .minutes = 2.3, .ahead = SLOW, .noise = 30.0};

    st = listen(&noise);
    CHECK(!noise.steps && !st.code_read, "noise: the clock stays (%d markers, %d read)", st.markers, st.code_read);
    time_station_stop();
}

/* ---- X6200 FM RDS, with an I2C base and a host clock made up here ---- */

static uint8_t report[28] = {
    1, 3, 0x34, 0x12, 0x45, 0x23, 1, 0, 0xe2, 4, 0, 0,  /* PI 1234, 74565 groups, 1250 ms */
    0xea, 7, 12, 31, 23, 59, 0xf9, 7,                   /* 2026-12-31 23:59 UTC, local -3:30 */
    'K', 'l', 'a', 'r', 'a', ' ', ' ', ' '
};
static int reads, fail_at;

static bool read_reg(int fd, uint16_t reg, uint8_t *buf, uint16_t len) {
    (void)fd;
    reads++;
    bool ok = reads == 1 ? reg == 0x4200 && len == 1 :
              reads == 2 && report[0] == 1 && reg == 0x4201 && len == 27;

    CHECK(ok, "RDS read %d: unexpected address %04x or length %u", reads, reg, len);
    if (!ok || fail_at == reads)
        return false;
    memcpy(buf, report + (reg - 0x4200), len);
    return true;
}

static bool read_report(rds_report_t *r) {
    reads = 0;
    return rds_report_read(0, read_reg, r);
}

static void test_rds(void) {
    rds_report_t r;
    int32_t freq = 98500000;
    CHECK(rds_clock_tuned(radio_mode_wfm, 88000000) && rds_clock_tuned(radio_mode_wfm, 107900000) &&
          !rds_clock_tuned(radio_mode_wfm, 87999999) && !rds_clock_tuned(radio_mode_wfm, 108000000) &&
          !rds_clock_tuned(radio_mode_nfm, freq), "only broadcast WFM");

    report[0] = 0;
    CHECK(!read_report(&r) && reads == 1, "rfg10: one zero byte, no longer read");
    report[0] = 2;
    CHECK(!read_report(&r) && reads == 1, "unknown layout: stop after the probe");
    report[0] = 1;
    fail_at = 1;
    CHECK(!read_report(&r) && reads == 1, "no answer: no second read");
    fail_at = 2;
    CHECK(!read_report(&r) && reads == 2 && !r.utc, "failed snapshot: no clock");
    fail_at = 0;
    report[1] = 2;
    CHECK(read_report(&r) && !r.utc && !strcmp(r.name, "Klara"), "name only, padding trimmed");
    report[1] = 1;
    CHECK(read_report(&r) && r.utc && !r.name[0], "no name without its flag");
    report[1] = 3;
    report[14] = 2;
    CHECK(read_report(&r) && !r.utc, "no 31 February");
    report[14] = 12;
    CHECK(read_report(&r) && reads == 2 && r.pi == 0x1234 && r.groups == 74565 && r.age_ms == 1250 &&
          r.utc == at_utc(2026, 12, 31, 23, 59) && r.received == 7 && !strcmp(r.name, "Klara"),
          "one coherent little-endian UTC report, local offset ignored");

    /* Even seven receptions in the base are just one observation here. The radio is days slow. */
    rds_clock_t s = {0};
    double slow = 3 * 86400 + 0.375, now = r.utc + 1.25 - slow, up = 100.0, step;
    CHECK(rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE, "one time");
    rds_clock_t first = s;
    rds_report_t repeat = r;
    repeat.groups++;
    repeat.age_ms += 30000;
    CHECK(rds_clock_update(&s, &repeat, freq, now + 30, up + 30, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE,
          "polling the same reception gives no second time");

    report[4] += 2;
    report[8] = 250;
    report[9] = 0;
    report[12]++;
    report[14] = report[15] = 1;
    report[16] = report[17] = 0;
    report[19]++;
    CHECK(read_report(&r) && r.utc == at_utc(2027, 1, 1, 0, 0), "next report over New Year");
    now += 59;
    up += 59;
    CHECK(rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_STEP &&
          fabs(now + step - (r.utc + 0.25)) < 1e-6, "two agreeing times set UTC including the age");
    CHECK(rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE, "taken once");

    for (clock_by_t k = CLOCK_BY_GPS; k <= CLOCK_BY_NTP; k++) {
        s = first;
        CHECK(rds_clock_update(&s, &r, freq, now, up, k, &step) == CLOCK_STATION_KEPT,
              "%s keeps the clock", clock_sync_by_name(k));
    }
    s = first;
    CHECK(rds_clock_update(&s, &r, freq, now + .04, up + .04, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE,
          "40 ms disagreement exceeds WWV's 30 ms");
    s = first;
    CHECK(rds_clock_update(&s, &r, freq + 100000, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE, "retune");
    s = first;
    CHECK(rds_clock_update(&s, &(rds_report_t){0}, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE &&
          rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE, "empty breaks a pair");
    s = first;
    r.pi++;
    CHECK(rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE, "another PI");
    r.pi--;
    s = first;
    r.utc += 60;
    CHECK(rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE, "wrong minute");
    r.utc -= 60;
    s = first;
    CHECK(rds_clock_update(&s, &r, freq, now, up - 10, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE,
          "clock moved by another source");
    s = first;
    r.received = 1;
    CHECK(rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE, "counter reset");
    s = first;
    r.received = 7;
    CHECK(rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE,
          "no new reception despite changed UTC");
    s = (rds_clock_t){0};
    r.received = repeat.received = UINT8_MAX;
    CHECK(rds_clock_update(&s, &repeat, freq, now - 29, up - 29, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE &&
          rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_STEP &&
          rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE,
          "at 255 another agreeing minute counts once");
    s = (rds_clock_t){0};
    now += slow - 0.01;
    CHECK(rds_clock_update(&s, &repeat, freq, now - 29, up - 29, CLOCK_BY_NONE, &step) == CLOCK_STATION_NONE &&
          rds_clock_update(&s, &r, freq, now, up, CLOCK_BY_NONE, &step) == CLOCK_STATION_RIGHT,
          "already within 20 ms");
}

int main(void) {
    test_rds();
    test_keeper();
    test_may_step();
    test_ntpd();
    test_learn();
    test_marker();
    test_quiet();
    test_frame();
    test_code();
    printf("clock: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
