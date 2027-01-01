/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the X6200's base firmware written from the radio's own screen (Settings > Info > Base firmware)
 */

#pragma once

#include "app_window.h"

#ifdef __cplusplus
extern "C" {
#endif

extern dialog_t *dialog_base_update;

/* The window opened with the release chosen that the start's notice offers (base_gate_offer, base_gate.h: OpenX6X00's
 * own base, or Xiegu's 1.0.8 on an older base), and a line when its file is not in /mnt/base_update. It only chooses:
 * Flash asks before it writes (base_notice.c) */
void base_update_open_offered(void);

/* The base is being written, or was and the radio's power-off is awaited, the window open or closed. LVGL thread */
bool base_update_flashing(void);

/* The last check's word for Settings > Info: "1.0.9 out", "latest", or "" before any check (check.json); on a base
 * older than Xiegu's 1.0.8 "1.0.8 first" */
void base_update_status(char *buf, size_t n);

/* A newer release the daily check found said on the screen once (a minute after the start, then every ten), while
 * the daily check is on (params.base_daily_check, off until the owner turns it on) */
void base_update_watch_init(void);

#ifdef __cplusplus
}
#endif
