/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE window (dialog_ale.c; #272), opened from APP > Modes.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "dialog.h"

#ifdef __cplusplus
extern "C" {
#endif

extern dialog_t *dialog_ale;

/* The operator's PTT is about to key the radio (screen_main.c): what ALE has on the air stops first, and its call and
 * its scan with it; in a link it is the talk. Nothing with the window closed */
void dialog_ale_ptt_pressed(void);

/* Before the saved dial (possibly another mode) comes back and settings are flushed. */
void dialog_ale_poweroff(void);

#ifdef __cplusplus
}
#endif
