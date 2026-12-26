/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define HFDL_RATE 11025

/* One child for the active channel. Only feed runs on the audio thread.
 * A short write drops samples rather than ever stalling receiver audio. */
bool   hfdl_start(const char *program, int hz);
size_t hfdl_feed(const float *samples, size_t count);
bool   hfdl_read(void (*line)(const char *));
void   hfdl_stop(void);
