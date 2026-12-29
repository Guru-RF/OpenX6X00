/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - WWV's time code: the date and the time of a minute, read from that minute's audio (time_station.c,
 *  #275). The minute marker says when a minute starts; this says which minute it is, so a clock that is hours or years
 *  off can be set too.
 *
 *  Written from the station's own description, NIST Special Publication 250-67, "NIST Time and Frequency Radio
 *  Stations: WWV, WWVH, and WWVB" (Nelson, Lombardi and Okayama, January 2005), "100 Hz Time Code", pages 46 to 49:
 *
 *    - One bit a second, on a 100 Hz tone that modulates the carrier: how long the tone is at its high level, from
 *      30 ms into the second. 170 ms is a 0, 470 ms a 1, 770 ms a position marker.
 *    - Second 0 has no pulse. The position markers are seconds 9, 19, 29, 39, 49 and 59.
 *    - Decimal digits of four bits, the lowest first. The year's units are seconds 4 to 7 and its tens 51 to 54, the
 *      minute 10 to 13 and 15 to 17, the hour 20 to 23 and 25 to 26, the day of the year 30 to 33, 35 to 38 and 40 to
 *      41. Seconds 2 and 55 are daylight saving time, 3 is the leap second warning, 50 and 56 to 58 are UT1. The
 *      others are 0, "reserved for future use": whatever they are, they change nothing here.
 *    - The code is UTC at the start of its own minute, the edge of the minute marker.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdbool.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The date and the time in a minute's 60 seconds, each '0', '1', 'P' (a position marker), '-' (no pulse) or '?' (not
 * read): the minute's start in *utc. False when it is not a minute of the code: a second that counts not read, a
 * position marker that is not where it has to be, a digit or a date there is not.
 *
 * The voice that says the time (from 52.5 s) is over three bits of the year's tens, 20, 40 and 80. So the year is the
 * one of the twenty from year_from on that the other bits say, and those three, where read, have to be that year's */
bool time_code_frame(const char sec[60], int year_from, time_t *utc);

/* The audio (at TIME_STATION_FS), one sample after another from the start, the station's carrier as a tone of
 * carrier_hz (a multiple of 25) in it. The carrier is what the code's level is measured by, so neither the AGC nor a
 * fade of the whole signal changes it. The audio thread only, as the two below */
void time_code_start(int carrier_hz);
void time_code_sample(float x);

/* The minute that began at sample `start` since the start: whether it is all in, and then what its code says (false:
 * not read). To be asked as soon as it is in, the audio is kept for 64 s */
bool time_code_whole(double start);
bool time_code_read(double start, time_t *utc);

#ifdef __cplusplus
}
#endif
