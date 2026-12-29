/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the arithmetic of the waterfall's Cursor (Settings > Display > WATERFALL, #243): the main dial moves
 *  where the radio listens within the span it receives, the LO staying where it is, as with Center mode off in Xiegu's
 *  1.2.0. The base listens at its LO plus its IF shift (radio.c sends the dial less the shift), so the shift takes the
 *  dial's steps. SettingsManager::cursor_move uses it; tools/cursor_tune checks it. The X6100's zooms, 1 to 8.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdint.h>

/* The shift goes in whole steps of this: a base can cut the shift it receives with to 100 Hz (gdyuldin's patched one
 * does, if_shift_setup() in its if_shift.c). A 10 Hz step in the shift would leave the radio listening up to 99 Hz off
 * the frequency shown. The LO takes what is left of a finer step instead, at most half of this from its place */
#define CURSOR_TUNE_STEP 100

/* The nearest whole step, half a step upwards. The LO's place is the LO (the dial less the shift) on this: the picture
 * is centred on it, and it stays the same while the dial turns within the room, a finer step moving the LO around it */
static inline int32_t cursor_tune_grid(int32_t hz) {
    int32_t rest = (hz + CURSOR_TUNE_STEP / 2) % CURSOR_TUNE_STEP;

    return hz + CURSOR_TUNE_STEP / 2 - (rest < 0 ? rest + CURSOR_TUNE_STEP : rest);
}

/* How far the line may go from the LO at a zoom, Hz: 40% of the span, less a step. The base's shift ends at 40 kHz,
 * and past 40 kHz over the zoom on_if_shift_zoom() (screen_main.c) zooms out */
static inline int32_t cursor_tune_room(int32_t zoom) {
    return (40000 / zoom - 1) / CURSOR_TUNE_STEP * CURSOR_TUNE_STEP;
}

/* The IF shift for the dial with the LO left at its place `lo`. Where the line would leave the room, the band's own
 * shift: the LO goes where it is with Cursor off, once, and the line is back inside (in the middle where that shift is
 * itself out of the room) */
static inline int32_t cursor_tune_shift(int32_t lo, int32_t dial, int32_t zoom, int32_t own) {
    int32_t room = cursor_tune_room(zoom), shift = cursor_tune_grid(dial - lo);

    if (shift > room || shift < -room) {
        shift = cursor_tune_grid(own);
    }
    return shift > room || shift < -room ? 0 : shift;
}
