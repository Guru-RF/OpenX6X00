/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Waterfall references, ordered by dial frequency. Frequencies are in Hz,
 * labels in MHz. A shared frequency has at most one label per plan.
 * Sources and selection notes are in tools/calling_marks/README.md.
 * The entries for FT8 and FT4 are the stock OpenX dial references.
 * These records are never tuning targets or transmit permissions.
 */
#pragma once

#include <stdint.h>

enum {
    CM_R1 = 1, CM_R2 = 2, CM_R3 = 4, CM_US = 8,
    CM_ALL = CM_R1 | CM_R2 | CM_R3 | CM_US
};
enum { CM_CW, CM_DATA, CM_PHONE };

typedef struct {
    int32_t     hz;
    const char *label;
    uint8_t     plans;
    uint8_t     kind;  /* For filtering the US licence presets only */
} calling_mark_t;

static const calling_mark_t calling_marks[] = {
    {  1812000, "1.812 CW QRP",       CM_R2 | CM_US,         CM_CW },
    {  1836000, "1.836 CW QRP",       CM_R1,                 CM_CW },
    {  1836000, "1.836 QRP",          CM_R3,                 CM_CW },
    {  1840000, "1.840 FT8",          CM_ALL,                CM_DATA },
    {  1910000, "1.910 SSB QRP",      CM_R2 | CM_US,         CM_PHONE },

    {  3555000, "3.555 CW QRS",       CM_R2 | CM_US,         CM_CW },
    {  3560000, "3.560 CW QRP",       CM_R1 | CM_R2 | CM_US, CM_CW },
    {  3560000, "3.560 QRP",          CM_R3,                 CM_CW },
    {  3573000, "3.573 FT8",          CM_ALL,                CM_DATA },
    {  3575000, "3.575 FT4",          CM_ALL,                CM_DATA },
    {  3630000, "3.630 DV",           CM_R1,                 CM_PHONE },
    {  3690000, "3.690 SSB QRP",      CM_R1 | CM_R2 | CM_US, CM_PHONE },
    {  3690000, "3.690 SSB QRP/DV",   CM_R3,                 CM_PHONE },
    {  3735000, "3.735 IMAGE",        CM_R2 | CM_R3 | CM_US, CM_PHONE },
    {  3795000, "3.795 DX PHONE",     CM_R3,                 CM_PHONE },
    {  3845000, "3.845 IMAGE",        CM_R2 | CM_R3 | CM_US, CM_PHONE },
    {  3885000, "3.885 AM",           CM_R2 | CM_US,         CM_PHONE },

    {  5357000, "5.357 FT8",          CM_ALL,                CM_DATA },

    {  7030000, "7.030 CW QRP",       CM_R1 | CM_R2 | CM_US, CM_CW },
    {  7030000, "7.030 QRP",          CM_R3,                 CM_CW },
    {  7047500, "7.0475 FT4",         CM_ALL,                CM_DATA },
    {  7070000, "7.070 DV",           CM_ALL,                CM_PHONE },
    {  7074000, "7.074 FT8",          CM_ALL,                CM_DATA },
    {  7090000, "7.090 SSB QRP",      CM_ALL,                CM_PHONE },
    {  7095000, "7.095 DX PHONE",     CM_R3,                 CM_PHONE },
    {  7165000, "7.165 IMAGE",        CM_R2 | CM_R3,         CM_PHONE },
    {  7171000, "7.171 SSTV",         CM_US,                 CM_PHONE },
    {  7285000, "7.285 SSB QRP",      CM_R2 | CM_US,         CM_PHONE },
    {  7290000, "7.290 AM",           CM_R2 | CM_US,         CM_PHONE },

    { 10116000, "10.116 CW QRP",      CM_ALL,                CM_CW },
    { 10136000, "10.136 FT8",         CM_ALL,                CM_DATA },
    { 10140000, "10.140 FT4",         CM_ALL,                CM_DATA },

    { 14055000, "14.055 CW QRS",      CM_R2 | CM_R3 | CM_US, CM_CW },
    { 14060000, "14.060 CW QRP",      CM_ALL,                CM_CW },
    { 14074000, "14.074 FT8",         CM_ALL,                CM_DATA },
    { 14080000, "14.080 FT4",         CM_ALL,                CM_DATA },
    { 14130000, "14.130 DV",          CM_R1 | CM_R3,         CM_PHONE },
    { 14195000, "14.195 DX PHONE",    CM_R3,                 CM_PHONE },
    { 14230000, "14.230 IMAGE",       CM_R2 | CM_R3 | CM_US, CM_PHONE },
    { 14285000, "14.285 SSB QRP",     CM_R1 | CM_R3 | CM_US, CM_PHONE },
    { 14285000, "14.285 SSB QRP/AM",  CM_R2,                 CM_PHONE },
    { 14286000, "14.286 AM CALL",     CM_US,                 CM_PHONE },

    { 18086000, "18.086 CW QRP",      CM_ALL,                CM_CW },
    { 18100000, "18.100 FT8",         CM_ALL,                CM_DATA },
    { 18104000, "18.104 FT4",         CM_ALL,                CM_DATA },
    { 18130000, "18.130 SSB QRP",     CM_R1 | CM_R3,         CM_PHONE },
    { 18130000, "18.130 QRP",         CM_R2 | CM_US,         CM_PHONE },
    { 18150000, "18.150 DV",          CM_R1,                 CM_PHONE },

    { 21055000, "21.055 CW QRS",      CM_R3,                 CM_CW },
    { 21060000, "21.060 CW QRP",      CM_ALL,                CM_CW },
    { 21074000, "21.074 FT8",         CM_ALL,                CM_DATA },
    { 21140000, "21.140 FT4",         CM_ALL,                CM_DATA },
    { 21180000, "21.180 DV",          CM_R1 | CM_R3,         CM_PHONE },
    { 21285000, "21.285 SSB QRP",     CM_R1 | CM_R2 | CM_US, CM_PHONE },
    { 21295000, "21.295 DX PHONE",    CM_R3,                 CM_PHONE },
    { 21340000, "21.340 IMAGE",       CM_R2 | CM_R3 | CM_US, CM_PHONE },

    { 24906000, "24.906 CW QRP",      CM_ALL,                CM_CW },
    { 24915000, "24.915 FT8",         CM_ALL,                CM_DATA },
    { 24919000, "24.919 FT4",         CM_ALL,                CM_DATA },
    { 24950000, "24.950 SSB QRP",     CM_ALL,                CM_PHONE },
    { 24960000, "24.960 DV",          CM_R1,                 CM_PHONE },
    { 24960000, "24.960 DIG",         CM_R3,                 CM_DATA },

    { 28055000, "28.055 CW QRS",      CM_R2 | CM_R3 | CM_US, CM_CW },
    { 28060000, "28.060 CW QRP",      CM_R1 | CM_R2 | CM_US, CM_CW },
    { 28074000, "28.074 FT8",         CM_ALL,                CM_DATA },
    { 28180000, "28.180 FT4",         CM_ALL,                CM_DATA },
    { 28330000, "28.330 DV",          CM_ALL,                CM_PHONE },
    { 28360000, "28.360 SSB QRP",     CM_R1 | CM_R2 | CM_US, CM_PHONE },
    { 28360000, "28.360 QRP",         CM_R3,                 CM_PHONE },
    { 28495000, "28.495 DX",          CM_R3,                 CM_PHONE },
    { 28680000, "28.680 IMAGE",       CM_R2 | CM_R3 | CM_US, CM_PHONE },
    { 29600000, "29.600 FM CALL",     CM_ALL,                CM_PHONE },

    { 50090000, "50.090 CW DX",       CM_R1,                 CM_CW },
    { 50110000, "50.110 DX",          CM_ALL,                CM_PHONE },
    { 50125000, "50.125 SSB CALL",    CM_US,                 CM_PHONE },
    { 50150000, "50.150 INTL",        CM_R1,                 CM_PHONE },
    { 50305000, "50.305 PSK",         CM_R2 | CM_US,         CM_DATA },
    { 50313000, "50.313 FT8",         CM_ALL,                CM_DATA },
    { 50318000, "50.318 FT4",         CM_ALL,                CM_DATA },
    { 50620000, "50.620 PACKET",      CM_US,                 CM_DATA },
    { 50630000, "50.630 DV CALL",     CM_R1,                 CM_PHONE },
    { 51510000, "51.510 FM CALL",     CM_R1,                 CM_PHONE },
    { 52525000, "52.525 FM SIMPLEX",  CM_US,                 CM_PHONE },
};

#define CALLING_MARK_COUNT ((int)(sizeof(calling_marks) / sizeof(calling_marks[0])))
