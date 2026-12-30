/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the IF shift NFM needs on a base that leaves the receiver's own 0 Hz in what it demodulates
 *  (HW_CAP_FM_ZERO_HZ: Xiegu's X6100 base from 1.1.9 on; #727, #734). With the LO on the dial that 0 Hz is in the
 *  middle of the channel, and the discriminator makes a loud rattle of it, on any frequency, antenna or not. Xiegu's
 *  own app never has it there: its Center mode is off as delivered, so the LO is not on the dial. Here the same, in
 *  NFM alone: SettingsManager::fm_look() puts the shift there and takes it away; tools/cursor_tune checks it.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The dial this far above the LO, Hz. The rattle on #734's radio went at 7600 Hz with the 4 kHz filter, 1.9 times its
 * edge: 11400 Hz for the widest NFM filter, 6 kHz. At 12500 what a mixer lets through from the other side of the LO,
 * 25 kHz below the dial, is between two channels of a 10 or 20 kHz raster, and the line and the filter are still on the
 * waterfall at zoom 2 (screen_main.c's on_if_shift_zoom goes no closer) */
#define FM_SHIFT     12500
/* From here on a shift that is there already, the band's own or Cursor's, will do */
#define FM_SHIFT_MIN 12000

static inline bool fm_shift_clear(int32_t shift) {
    return shift >= FM_SHIFT_MIN || shift <= -FM_SHIFT_MIN;
}

/* The shift for NFM where `shift` is what there is: that one if it will do, else FM_SHIFT on its side of the LO */
static inline int32_t fm_shift(int32_t shift) {
    return fm_shift_clear(shift) ? shift : shift < 0 ? -FM_SHIFT : FM_SHIFT;
}
