// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* GUI thread. The example calls, names and places belong to the exercise. */
typedef struct {
    const char *station;
    const char *reply;
} mic_shy_turn_t;

typedef struct {
    const char *title;
    const mic_shy_turn_t *turns;
    int count;
} mic_shy_contact_t;

typedef enum {
    MIC_READY, MIC_STATION, MIC_RECORDING, MIC_REVIEW, MIC_PLAYING, MIC_BUSY
} mic_shy_state_t;

typedef struct {
    const mic_shy_contact_t *contact;
    int number, total, turn;
    mic_shy_state_t state;
    const char *notice;
} mic_shy_t;

const mic_shy_t *mic_shy_open(void);
void mic_shy_close(void);
void mic_shy_tick(void);
void mic_shy_change_contact(void);
void mic_shy_repeat(void);
void mic_shy_listen(void);
void mic_shy_next(void);

/* Capture thread. True when this block belongs to practice alone. */
bool mic_shy_capture(size_t n, const int16_t *samples);
