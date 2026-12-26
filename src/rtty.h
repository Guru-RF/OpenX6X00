/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#pragma once

#include "helpers.h"

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <liquid/liquid.h>

typedef enum {
    RTTY_OFF = 0,
    RTTY_RX,
    RTTY_TX
} rtty_state_t;

void rtty_init();
void rtty_put_audio_samples(unsigned int n, float *samples);

void rtty_set_state(rtty_state_t state);
/* RTTY's next opening on this rate (in 1/100 baud: 4545), shift (Hz) and reverse, as a shortcut opens it (GhostNet's
 * RTTY window): set when it opens (rtty_set_state from RTTY_OFF), not saved, and the operator's own back when it
 * closes. Before main_screen_action(ACTION_APP_RTTY). LVGL thread */
void rtty_open_with(uint16_t rate, uint16_t shift, bool reverse);

/* Tuning scope: the last RTTY_SCOPE_LEN samples through the mark (x) and space (y) filters,
 * the tones' offset from the centre in Hz; false when no symbol was decided lately */
#define RTTY_SCOPE_LEN 512
bool rtty_scope_get(float *x, float *y, float *offset);
rtty_state_t rtty_get_state();

/* TX (#312): text sent as a line of its own (a '\n' added), after what is being sent or queued already. False: not
 * queued (RTTY not open, not in LSB or USB, the queue full), and the screen says why. LVGL thread */
bool rtty_tx_send(const char *text);
/* Stop TX: unkeyed at once (the next block of audio), the rest not sent. Any thread */
void rtty_tx_stop(void);
/* A transmission is on, or lines are waiting for one. Any thread */
bool rtty_tx_on(void);

/* The preset (rtty_tx.h) the rate, shift and reverse are now, -1 none. LVGL thread */
int rtty_preset_now(void);
/* A preset's rate, shift and reverse at once, kept as the knobs keep them: the decoder follows at once, the
 * transmitter from its next transmission (as after a knob). LVGL thread */
void rtty_preset_set(int preset);

/* What the dial shows while RTTY is open (#495), saved: true the mark's radio frequency, which is then the logged one
 * too, the carrier the mark's tone off it, below in USB and above in LSB; false, the default, the carrier's, as in SSB.
 * Set, the number on the dial stays and the carrier moves (at the end of a transmission of ours). LVGL thread */
bool rtty_mark_dial(void);
void rtty_mark_dial_set(bool on);

float rtty_change_rate(int16_t df);
uint16_t rtty_change_shift(int16_t df);
/* The RTTY signal's frequency for a log, on the VFO that transmits: the middle of mark and space, or the mark with the
 * dial on it (rtty_mark_dial) */
uint32_t rtty_log_freq(void);
uint16_t rtty_change_center(int16_t df);
bool rtty_change_reverse(int16_t df);

