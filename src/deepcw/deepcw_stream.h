/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - DeepCW on running audio: text out of the receiver's audio as it comes (deepcw_stream.c)
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "deepcw_model.h"

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DEEPCW_RATE     4000    /* deepcw_feed() wants this rate: the CW receiver's (cw_decoder/rx_defs.h) */
#define DEEPCW_WINDOW_S 8       /* the audio a step reads again, at most */

typedef struct deepcw deepcw_t;

/* On a loaded model, which stays the caller's. NULL: no memory */
deepcw_t *deepcw_new(deepcw_model_t *model);
void      deepcw_free(deepcw_t *d);

/* The audio and the text not yet given are forgotten: a new station, a new frequency */
void deepcw_reset(deepcw_t *d);

/* Audio at DEEPCW_RATE, kept for the next steps (the last 16 s) */
void deepcw_feed(deepcw_t *d, const float *x, size_t n);

/* Samples fed since the last step */
size_t deepcw_waiting(const deepcw_t *d);

/* One step: the model over the last DEEPCW_WINDOW_S of audio, reading the station at tone_hz (the three 12.5 Hz bins
 * around it), and where nothing is keyed there one within 50 Hz of it, joined with the steps before. text gets what
 * is settled now, in order, never given twice: characters of deepcw_chars, a ' ' between words (a word's as soon as
 * its pause is settled). A character settles about 2 s after it was heard: until then later audio may still change it.
 * pending (or NULL) gets the reading of that last stretch as it stands, to show ahead of the text; it is replaced at
 * every step. Returns text's length. With less than a second of audio since a reset nothing is read. One thread at a
 * time with deepcw_feed() */
int deepcw_step(deepcw_t *d, float tone_hz, char *text, size_t size, char *pending, size_t psize);

/* The end of a listening period (we start to transmit): a last step in which everything heard so far is settled and
 * given, then a reset. Returns text's length */
int deepcw_flush(deepcw_t *d, float tone_hz, char *text, size_t size);

#ifdef __cplusplus
}
#endif
