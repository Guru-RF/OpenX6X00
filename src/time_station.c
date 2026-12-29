/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - a time station's minute marker (time_station.h).
 *
 *  The tone's amplitude over 10 ms (a boxcar: a tone 200 Hz away, WWVH's 1200 Hz to WWV's 1000, falls in its second
 *  null), a value each ms timed at the boxcar's middle. A run over three times the noise (the median of the last 3 s:
 *  the pulses take a tenth to a third of the time) as long as the marker, give or take 100 ms, is one; the second
 *  pulses are too short (RWM 100 ms, CHU 300 ms, WWV 5 ms). Its start is where the tone crosses halfway from the
 *  noise to its level. The audio's time comes from the clock at each block of samples: the earliest of the last 10 to
 *  20 s, as a block comes late but never early.
 *
 *  A marker of WWV's starts a minute of its time code (time_code.c), read when that minute is in.
 *
 *  From OlivLoze's fork (F4OLI), its clock_beacon.c.
 */

#include "time_station.h"

#include "time_code.h"

#include <complex.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define FS          TIME_STATION_FS
#define BOX         110         /* 10 ms */
#define ENV_N       4096        /* ms of the amplitude kept */
#define FLOOR_N     3000        /* the noise: the median of 3 s */
#define FLOOR_EVERY 250
#define BASE_BLOCK  10.0        /* s */
#define MARKER_TOL  100         /* ms */
#define GAP_TOL     0.05        /* s: two markers whole minutes apart */
#define AGREE       0.03        /* s: and saying the same */
#define APART       5           /* minutes between two readings that agree, at most */
#define MINUTES_N   8           /* minutes of a time code coming in at a time: one, and what a false marker starts */

#define RWM_MIN  0x0FFFFF003FFFFC00ULL   /* :10-:29, :40-:59 */
#define BPM_MIN  0x007FE0FFC1FF83FFULL   /* UTC :00-:09, :15-:24, :30-:39, :45-:54 */
#define ALL_MIN  0x0FFFFFFFFFFFFFFEULL   /* all but :00: WWV's hour has its 1500 Hz tone */

/* Heard best from France first: RWM, then BPM (F4OLI), WWV, WWVH. CHU shut down for good on 22 June 2026 (#261).
 * WWV with the dial 500 Hz below its carrier, for its time code: the carrier (500 Hz), the code 100 Hz on either side
 * of it and the marker (1500 Hz) are then all well inside the USB filter. With the dial on the carrier the code is at
 * 100 Hz, by the filter's edge and the receiver's centre spike, with nothing steady to hold the AGC */
const time_station_t time_stations[] = {
    {"RWM 4996", 4996000, 4995000, 1000, 500, 0, RWM_MIN, 0},
    {"RWM 9996", 9996000, 9995000, 1000, 500, 0, RWM_MIN, 0},
    {"RWM 14996", 14996000, 14995000, 1000, 500, 0, RWM_MIN, 0},
    {"BPM 5000", 5000000, 5000000, 1000, 300, 20, BPM_MIN, 0},
    {"BPM 10000", 10000000, 10000000, 1000, 300, 20, BPM_MIN, 0},
    {"BPM 15000", 15000000, 15000000, 1000, 300, 20, BPM_MIN, 0},
    {"WWV 2500", 2500000, 2499500, 1500, 800, 0, ALL_MIN, 500},
    {"WWV 5000", 5000000, 4999500, 1500, 800, 0, ALL_MIN, 500},
    {"WWV 10000", 10000000, 9999500, 1500, 800, 0, ALL_MIN, 500},
    {"WWV 15000", 15000000, 14999500, 1500, 800, 0, ALL_MIN, 500},
    {"WWV 20000", 20000000, 19999500, 1500, 800, 0, ALL_MIN, 500},
    {"WWVH 5000", 5000000, 5000000, 1200, 800, 0, ALL_MIN, 0},
    {"WWVH 10000", 10000000, 10000000, 1200, 800, 0, ALL_MIN, 0},
    {"WWVH 15000", 15000000, 15000000, 1200, 800, 0, ALL_MIN, 0},
};
const int time_stations_n = sizeof(time_stations) / sizeof(time_stations[0]);

static pthread_mutex_t      lock = PTHREAD_MUTEX_INITIALIZER;
static time_station_state_t pub;
static volatile bool        listening;
static volatile bool        restart;

/* ---- audio thread ---- */

static uint64_t idx;                    /* samples since the start */
static double   base_cur, base_prev;    /* the clock of sample 0, the two blocks' earliest */
static double   block_t0;

static double complex osc, rot;
static double complex box[BOX], box_sum;
static int            box_pos;
static double         ms_acc;

static float    env[ENV_N];
static double   env_t[ENV_N];
static double   env_pos[ENV_N];         /* in samples since the start */
static uint64_t env_k;                  /* values so far */
static float    noise;
static bool     on;
static uint64_t on_k;
static int      marker_ms;

typedef struct {
    double t;                           /* a marker, by the clock; NAN none */
    double raw;                         /* its minute's start minus it, s: the nearest minute's, or the code's own */
} reading_t;

static reading_t last_marker = {NAN, 0}, last_code = {NAN, 0};
static struct {
    double pos, t;                      /* the marker, in samples since the start and by the clock */
} minutes[MINUTES_N];                   /* whose code is coming in */
static int      minutes_n;
static double   clock_set = NAN;        /* CLOCK_REALTIME - CLOCK_MONOTONIC */
static int      advance_ms, cur_station;
static float    peak;                   /* the tone's peak over the last 200 values (0.2 s) */
static int      peak_n;
static volatile float delay_now;        /* time_station_delay's */

static void reset(int station) {
    idx       = 0;
    base_cur  = base_prev = INFINITY;
    block_t0  = NAN;
    osc       = 1.0;
    rot       = cexp(I * 2.0 * M_PI * time_stations[station].tone_hz / FS);
    marker_ms = time_stations[station].marker_ms;
    advance_ms  = time_stations[station].advance_ms;
    cur_station = station;
    peak        = 0;
    peak_n      = 0;
    memset(box, 0, sizeof(box));
    box_sum   = 0;
    box_pos   = 0;
    ms_acc    = 0;
    env_k     = 0;
    noise     = 0;
    on        = false;
    last_marker.t = NAN;
    last_code.t   = NAN;
    minutes_n     = 0;
    if (time_stations[station].code_hz)
        time_code_start(time_stations[station].code_hz);
}

static int cmp_float(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;

    return (x > y) - (x < y);
}

static float at(uint64_t k) {
    return env[k % ENV_N];
}

/* The rule for every reading, a marker alone or one with its minute's time code: the clock moves only on two of them,
 * whole minutes apart, that say the same of it */
static bool agree(const reading_t *a, const reading_t *b) {
    double gap = b->t - a->t;
    double m   = round(gap / 60.0);

    return isfinite(a->t) && m >= 1 && m <= APART && fabs(gap - 60.0 * m) < GAP_TOL && fabs(b->raw - a->raw) < AGREE;
}

/* Under lock */
static void result(const reading_t *a, const reading_t *b) {
    pub.raw    = (a->raw + b->raw) / 2;
    pub.result = true;
    pub.result_id++;
}

/* Two markers can't tell which minute it is. They keep quiet while the last code read puts the clock on another one
 * (its own second reading settles it), and when the code agreed in the minute that just ended (it is said) */
static bool code_speaks(const reading_t *marker) {
    double age = marker->t - last_code.t;

    return age < APART * 60.0 + GAP_TOL && (fabs(last_code.raw - marker->raw) > 1.0 || (pub.code_agree && age < 90.0));
}

/* A marker's minute is in: its code */
static void minute_in(double pos, double t) {
    time_t utc;
    bool   read = time_code_read(pos, &utc);

    pthread_mutex_lock(&lock);
    if (restart) {      /* another station, or the clock set since: of no use now */
        pthread_mutex_unlock(&lock);
        return;
    }
    if (read) {
        reading_t now = {t, (double)utc - t};

        pub.code_read++;
        pub.code_utc   = utc;
        pub.code_agree = agree(&last_code, &now);
        if (pub.code_agree)
            result(&last_code, &now);
        last_code = now;
    } else {
        pub.code_missed++;
    }
    pthread_mutex_unlock(&lock);
}

/* A run of the tone from on_k to k, maybe the marker */
static void run_over(uint64_t k) {
    uint64_t len = k - on_k;

    if (len + MARKER_TOL < (uint64_t)marker_ms || len > (uint64_t)marker_ms + MARKER_TOL || on_k < 40 ||
        k - on_k + 40 >= ENV_N)
        return;

    float lvl[1000];
    int   n = 0;

    for (uint64_t i = on_k + 20; i + 20 < k && n < 1000; i++)
        lvl[n++] = at(i);
    if (n < 10)
        return;
    qsort(lvl, n, sizeof(float), cmp_float);

    float    level = lvl[n / 2], half = (noise + level) / 2;
    uint64_t edge  = on_k;

    for (uint64_t i = on_k - 30; i <= on_k + 30; i++)
        if (at(i) >= half) {
            edge = i;
            break;
        }

    double t   = env_t[edge % ENV_N] + advance_ms / 1000.0;    /* when it stands for */
    double raw = round(t / 60.0) * 60.0 - t;
    float  snr = 20.0f * log10f(level / fmaxf(noise, 1e-9f));

    /* before the minutes without one are left out: which minute it is is the clock's word, and the code may differ */
    if (time_stations[cur_station].code_hz && minutes_n < MINUTES_N) {
        minutes[minutes_n].pos = env_pos[edge % ENV_N];
        minutes[minutes_n++].t = t;
    }

    /* a minute the station marks no UTC in (BPM's UT1, RWM's quiet ones) */
    if (!time_station_minute_ok(cur_station, (int)((long long)llround(t / 60.0) % 60)))
        return;

    reading_t now  = {t, raw};
    bool      same = agree(&last_marker, &now);

    pthread_mutex_lock(&lock);
    if (restart) {
        pthread_mutex_unlock(&lock);
        return;
    }
    pub.snr_db    = snr;
    pub.markers++;
    pub.marker_at = t;
    if (same && !code_speaks(&now))
        result(&last_marker, &now);
    if (pub.hist_n == TIME_STATION_HIST) {
        memmove(&pub.hist[0], &pub.hist[1], (TIME_STATION_HIST - 1) * sizeof(pub.hist[0]));
        pub.hist_n--;
    }
    pub.hist[pub.hist_n++] = (time_station_marker_t){round(t / 60.0) * 60.0, (float)raw, (float)-raw - delay_now, snr,
                                                     same};
    pthread_mutex_unlock(&lock);
    last_marker = now;
}

static void put_env(float a, double t, double pos) {
    env[env_k % ENV_N]     = a;
    env_t[env_k % ENV_N]   = t;
    env_pos[env_k % ENV_N] = pos;
    env_k++;

    if (env_k % FLOOR_EVERY == 0 && env_k >= FLOOR_N) {
        static float v[FLOOR_N];

        for (int i = 0; i < FLOOR_N; i++)
            v[i] = at(env_k - FLOOR_N + i);
        qsort(v, FLOOR_N, sizeof(float), cmp_float);
        noise = v[FLOOR_N / 2];
    }
    if (noise <= 0)
        return;
    if (a > peak)
        peak = a;
    if (++peak_n >= 200) {          /* the tone's level for the screen, five times a second */
        pthread_mutex_lock(&lock);
        pub.tone_db = peak > noise ? 20.0f * log10f(peak / noise) : 0;
        pthread_mutex_unlock(&lock);
        peak   = 0;
        peak_n = 0;
    }
    if (!on && a > 3.0f * noise) {
        on   = true;
        on_k = env_k - 1;
    } else if (on && a < 2.0f * noise) {
        on = false;
        run_over(env_k - 1);
    }
}

void time_station_audio_at(unsigned int n, const float *samples, double now, double up) {
    if (!listening)
        return;
    if (fabs(now - up - clock_set) > GAP_TOL)
        time_station_restart();     /* set by another hand */
    clock_set = now - up;
    if (restart) {
        pthread_mutex_lock(&lock);
        restart = false;
        int station = pub.station;
        pub.markers = 0;
        pub.result  = false;
        pub.hist_n  = 0;     /* their offsets were of the clock before */
        pub.code_read   = 0;
        pub.code_missed = 0;
        pub.code_agree  = false;
        pthread_mutex_unlock(&lock);
        reset(station);
    }

    double cand = now - (idx + n) / FS;

    if (!isfinite(block_t0) || now - block_t0 > BASE_BLOCK) {
        base_prev = base_cur;
        base_cur  = INFINITY;
        block_t0  = now;
    }
    if (cand < base_cur)
        base_cur = cand;

    double base = fmin(base_cur, base_prev);
    bool   code = time_stations[cur_station].code_hz != 0;

    for (unsigned int i = 0; i < n; i++, idx++) {
        if (code)
            time_code_sample(samples[i]);

        double complex v = samples[i] * osc;

        osc *= rot;
        box_sum += v - box[box_pos];
        box[box_pos] = v;
        box_pos      = (box_pos + 1) % BOX;

        ms_acc += 1000.0;
        if (ms_acc >= FS) {
            ms_acc -= FS;
            if ((idx & 0xfff) == 0)
                osc /= cabs(osc);       /* the oscillator kept on the unit circle */
            if (idx >= BOX)
                put_env((float)(2.0 * cabs(box_sum) / BOX), base + (idx - BOX / 2.0) / FS, idx - BOX / 2.0);
        }
    }
    while (minutes_n && time_code_whole(minutes[0].pos)) {
        minute_in(minutes[0].pos, minutes[0].t);
        memmove(&minutes[0], &minutes[1], (size_t)--minutes_n * sizeof(minutes[0]));
    }
    if ((idx & 0x3ffff) < n) {      /* the running sum summed again: no rounding left to pile up */
        box_sum = 0;
        for (int i = 0; i < BOX; i++)
            box_sum += box[i];
    }
}

void time_station_audio(unsigned int n, float *samples) {
    struct timespec ts, up;

    if (!listening)
        return;
    clock_gettime(CLOCK_REALTIME, &ts);
    clock_gettime(CLOCK_MONOTONIC, &up);
    time_station_audio_at(n, samples, ts.tv_sec + ts.tv_nsec / 1e9, up.tv_sec + up.tv_nsec / 1e9);
}

/* ---- any thread ---- */

void time_station_start(int i) {
    pthread_mutex_lock(&lock);
    unsigned id = pub.result_id;    /* counted on: the page knows a new result by it */

    memset(&pub, 0, sizeof(pub));
    pub.on        = true;
    pub.station   = i >= 0 && i < time_stations_n ? i : 0;
    pub.result_id = id;
    restart       = true;
    pthread_mutex_unlock(&lock);
    listening = true;
}

void time_station_stop(void) {
    listening = false;
    pthread_mutex_lock(&lock);
    pub.on = false;
    pthread_mutex_unlock(&lock);
}

void time_station_restart(void) {
    pthread_mutex_lock(&lock);
    pub.result = false;
    restart    = true;
    pthread_mutex_unlock(&lock);
}

void time_station_get(time_station_state_t *st) {
    pthread_mutex_lock(&lock);
    *st = pub;
    pthread_mutex_unlock(&lock);
}

bool time_station_minute_ok(int i, int minute) {
    return i >= 0 && i < time_stations_n && minute >= 0 && minute < 60 && (time_stations[i].minutes >> minute & 1);
}

int time_station_quiet_until(const time_station_t *s, int minute) {
    int i = s ? (int)(s - time_stations) : -1;

    if (i < 0 || i >= time_stations_n || time_station_minute_ok(i, minute))
        return -1;
    for (int m = 1; m < 60; m++)
        if (time_station_minute_ok(i, (minute + m) % 60))
            return (minute + m) % 60;
    return -1;
}

int time_station_next_s(int i, time_t now) {
    for (int s = 1; s <= 3600; s++)
        if ((now + s) % 60 == 0 && time_station_minute_ok(i, (int)((now + s) / 60 % 60)))
            return s;
    return -1;
}

void time_station_delay(float delay) {
    delay_now = delay;
}
