/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  CW Trainer: the GUI's key line, timed at the pin (#749).
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* GUI thread: start a fresh answer or Practice, or stop and discard even a partial character. */
void cwt_key_reset(bool listen);

/* Keying thread: a change of the key, in monotonic milliseconds. */
void cwt_key_edge(bool down, uint32_t ms, int wpm);

/* From the first key-down the sidetone is a duplicate. */
bool cwt_key_used(void);

/* GUI thread: finish a trailing gap and deliver the text in order, one character or space at a time. */
void cwt_key_poll(uint32_t ms, void (*give)(const char *));

#ifdef __cplusplus
}
#endif
