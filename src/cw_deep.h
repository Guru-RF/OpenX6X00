/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the DeepCW reader: e04's neural CW decoder (src/deepcw) on the receiver's audio, in a thread of its own.
 *  There is one. cw.cpp starts and stops it and gives its text to the main screen or the CW Console.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Starts reading: the first time the model is loaded (the image's deepcw/narrow.bin) and the thread started. text gets
 * what is settled (a character about 2 to 3 s after it was heard), ahead what the last stretch reads as for now (""
 * when nothing), both from the reader's thread. False: no weight file, no memory or no thread, and nothing runs. LVGL
 * thread */
bool cw_deep_start(void (*text)(const char *text), void (*ahead)(const char *text));
/* Stops it: once this returns neither is called any more. It does not wait for the thread. LVGL thread */
void cw_deep_stop(void);
bool cw_deep_running(void);
/* It could not start when it was last asked to. LVGL thread */
bool cw_deep_missing(void);

/* Audio thread (cw.cpp): the CW receiver's 4 kHz audio. tx: the radio transmits, the audio is its sidetone: not
 * read. What was heard up to there is given as soon as the reader may work again, and the reading starts anew with the
 * receiver's audio */
void cw_deep_audio(const float *x, size_t n, bool tx);
/* The tone to read (Hz). Any thread */
void cw_deep_tone(float hz);
/* The dial was turned a little: what was heard up to here is read at the tone it had and given, as at the start of a
 * transmission, and the reading starts anew. Any thread */
void cw_deep_break(void);
/* Another frequency: what is not given yet is dropped. LVGL thread */
void cw_deep_reset(void);
/* What was heard before the last transmission or turn of the dial is not given yet. Any thread */
bool cw_deep_behind(void);

/* The last step's time (ms) and how often a step runs (ms): its share of one processor core. Any thread */
int cw_deep_step_ms(void);
int cw_deep_period_ms(void);

#ifdef __cplusplus
}
#endif
