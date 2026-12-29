/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - WWV's time code (time_code.h).
 *
 *  The audio is mixed down by the carrier's tone. The carrier is the mean of the 10 ms around each sample (the code,
 *  100 Hz beside it, falls in the first null), and the sample on the carrier's phase is what an AM detector gives: a
 *  dial some Hz off changes nothing. From it the 100 Hz, a cycle at a time, and each second's level of it in the four
 *  parts that tell the pulses apart: high in all of them, high in a 1 and a marker, high in a marker, never high. The
 *  other tones the station sends are multiples of 100 Hz too and cancel over a cycle.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "time_code.h"

#include "time_station.h"

#include <complex.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#define TURN        441             /* samples in 40 ms: every multiple of 25 Hz comes round in them */
#define TURN_HZ     25
#define CODE_HZ     100
#define CYCLE       (TIME_STATION_FS / CODE_HZ)
#define BOX         110             /* 10 ms */
#define CYCLES      6400            /* 64 s */
#define NEAR        5               /* the seconds a second's high and low level are taken from */
#define CLEAR       0.3f            /* a second is the pulse it is nearest to, if by this much more than the next one */
#define CONTRAST    1.5f            /* the high level over the low one at least (IRIG-H sends 3.3) */

#define YEAR_FROM   2026            /* the first of the twenty years read: the one this was written in */

_Static_assert(TURN * TURN_HZ == (int)TIME_STATION_FS, "the turn's samples are of another rate");

/* ---- the code ---- */

/* What each second has to be: '-' and 'P' themselves, 'b' a bit of the date or the time, 'x' anything */
static const char form[] = "-xxxbbbbxP" "bbbbxbbbxP" "bbbbxbbxxP" "bbbbxbbbbP" "bbxxxxxxxP" "xbxxxxxxxP";

/* n bits from second s, the lowest first */
static int digit(const char *sec, int s, int n) {
    int v = 0;

    for (int i = 0; i < n; i++)
        v |= (sec[s + i] == '1') << i;
    return v;
}

bool time_code_frame(const char sec[60], int year_from, time_t *utc) {
    for (int s = 0; s < 60; s++)
        if (form[s] == 'b' ? sec[s] != '0' && sec[s] != '1' : form[s] != 'x' && sec[s] != form[s])
            return false;

    int year1 = digit(sec, 4, 4), min1 = digit(sec, 10, 4), hour1 = digit(sec, 20, 4), day1 = digit(sec, 30, 4);
    int day10 = digit(sec, 35, 4), min = digit(sec, 15, 3) * 10 + min1, hour = digit(sec, 25, 2) * 10 + hour1;
    int day   = digit(sec, 40, 2) * 100 + day10 * 10 + day1;
    int year  = 2000 + digit(sec, 51, 1) * 10 + year1;

    while (year < year_from)
        year += 20;
    for (int i = 1; i < 4; i++) {       /* 20, 40 and 80 */
        char bit = sec[51 + i];

        if ((bit == '0' || bit == '1') && bit != '0' + ((year / 10 % 10) >> i & 1))
            return false;
    }
    if (year1 > 9 || min1 > 9 || hour1 > 9 || day1 > 9 || day10 > 9)
        return false;
    if (min > 59 || hour > 23 || day < 1 || day > (year % 4 ? 365 : 366))   /* 2000 to 2099: every fourth */
        return false;

    struct tm tm = {.tm_year = year - 1900, .tm_mday = day, .tm_hour = hour, .tm_min = min};

    *utc = timegm(&tm);             /* the day of the year as a day of January: timegm carries it over */
    return *utc != (time_t)-1;      /* past 2038, where time_t is 32 bits */
}

/* ---- the audio ---- */

static float complex  turn[TURN];
static int            carrier;          /* in TURN_HZ */
static uint64_t       samples;
static float complex  box[BOX];
static double complex box_sum;
static uint64_t       cycle;            /* the one under way */
static float complex  tone[CYCLES];     /* the 100 Hz in each */
static float          power[CYCLES];    /* and the carrier's power */

void time_code_start(int carrier_hz) {
    for (int i = 0; i < TURN; i++)
        turn[i] = cexp(-I * 2.0 * M_PI * i / TURN);
    carrier = carrier_hz / TURN_HZ;
    samples = 0;
    memset(box, 0, sizeof(box));
    box_sum = 0;
    cycle   = 0;
    memset(tone, 0, sizeof(tone));
    memset(power, 0, sizeof(power));
}

void time_code_sample(float x) {
    uint64_t      i  = samples++;
    int           at = (int)(i % BOX);
    float complex z  = x * turn[i * carrier % TURN];

    box_sum += z - box[at];
    box[at]  = z;
    if (i < BOX)
        return;

    uint64_t      m  = i - BOX / 2, c = m * (CODE_HZ / TURN_HZ) / TURN;     /* the box's middle, its cycle */
    float complex on = box[(at + BOX / 2) % BOX], ref = box_sum;
    float         am = crealf(on) * crealf(ref) + cimagf(on) * cimagf(ref);

    if (c != cycle) {
        cycle             = c;
        tone[c % CYCLES]  = 0;
        power[c % CYCLES] = 0;
    }
    tone[c % CYCLES]  += am * turn[m * (CODE_HZ / TURN_HZ) % TURN];
    power[c % CYCLES] += crealf(ref) * crealf(ref) + cimagf(ref) * cimagf(ref);
}

/* The parts of a second, ms: inside every pulse (30 to 200), a 1 or a marker (to 500), a marker (to 800), none. Clear
 * of the edges: the receiver's filter and the paths of a signal round them off */
static const int part_from[4] = {40, 215, 515, 815}, part_to[4] = {190, 490, 790, 980};

static double part_at(double start, int s, int ms) {
    return (start + (s + ms / 1000.0) * TIME_STATION_FS) / CYCLE;
}

bool time_code_whole(double start) {
    return cycle >= (uint64_t)part_at(start, 59, part_to[3]);
}

/* The code's level against the carrier's in a part of a second */
static float level(double start, int s, int part) {
    uint64_t      from = (uint64_t)ceil(part_at(start, s, part_from[part]));
    uint64_t      to   = (uint64_t)part_at(start, s, part_to[part]);
    float complex v    = 0;
    float         p    = 0;

    for (uint64_t c = from; c < to; c++) {
        v += tone[c % CYCLES];
        p += power[c % CYCLES];
    }
    return p > 0 ? cabsf(v) / p : 0;
}

/* The middle one of the NEAR seconds' levels around second s in that part */
static float around(float lv[60][4], int s, int part) {
    int   first = s < 3 ? 1 : s > 57 ? 60 - NEAR : s - NEAR / 2;    /* second 0 has no pulse */
    float v[NEAR];

    for (int i = 0; i < NEAR; i++) {
        float x = lv[first + i][part];
        int   k = i;

        for (; k > 0 && v[k - 1] > x; k--)
            v[k] = v[k - 1];
        v[k] = x;
    }
    return v[NEAR / 2];
}

/* A second as the pulse its levels are nearest to: the first `high` parts high, the others low */
static char second(float lv[60][4], int s) {
    float hi = around(lv, s, 0), lo = around(lv, s, 3), best = INFINITY, next = INFINITY;
    char  is = '?';

    if (!(hi > CONTRAST * lo))      /* nor in silence */
        return '?';
    for (int high = 0; high < 4; high++) {
        float off = 0;

        for (int part = 0; part < 4; part++) {
            float x = (lv[s][part] - lo) / (hi - lo) - (part < high);

            off += x * x;
        }
        if (off < best) {
            next = best;
            best = off;
            is   = "-01P"[high];
        } else if (off < next) {
            next = off;
        }
    }
    return next - best < CLEAR ? '?' : is;
}

bool time_code_read(double start, time_t *utc) {
    float lv[60][4];
    char  sec[60];

    for (int s = 0; s < 60; s++)
        for (int part = 0; part < 4; part++)
            lv[s][part] = level(start, s, part);
    for (int s = 0; s < 60; s++)
        sec[s] = second(lv, s);
    return time_code_frame(sec, YEAR_FROM, utc);
}
