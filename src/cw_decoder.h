/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Where the CW text and speed go, DeepCW's or the classic decoder's (cw.cpp):
 *  the panel (and the remote clients), or the CW Trainer or the CW Console
 *  while it is open.
 */

#pragma once

#include <stdbool.h>

#include "cw_decoder/morse_code.h"

/* Redirects the decoded text and the WPM estimate (called from the audio
 * thread, DeepCW's text from its own) instead of the panel; NULL, NULL
 * restores the panel. own: our own keying: a character of the CW trainer's
 * (cw_trainer_own), or while DeepCW reads what the classic decoder makes of
 * our sidetone */
void cw_decoder_set_sink(void (*text)(const char *text, bool own), void (*wpm)(int));

/* Decoder output (audio thread, DeepCW's thread): to the sink if set, else to
 * the panel */
void cw_decoder_text(const char *text, bool own);
void cw_decoder_wpm(int wpm);
