/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  The headset mic's gain kept for each headset (Settings > Bluetooth > Mic gain): a speaker held at 20 cm wants
 *  +4 dB where earbuds want -6 dB (F4OLI, 13/12/2026). Kept in BOARD_DATA "/bt_mic_gains", one "MAC gain" a line.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The headset of this PulseAudio source (btaudio_mic_source): its kept gain into cfg_bt_mic_gain, true when that
 * changed it. A headset seen the first time keeps the gain in use */
bool micgain_follow(const char *src);

/* cfg_bt_mic_gain kept for the headset followed last */
void micgain_keep(void);

/* The other headsets' gains, "AirPods -6 dB, ..." with their names where bt_dev knows them; false when none */
bool micgain_others(char *out, size_t size);

#ifdef __cplusplus
}
#endif
