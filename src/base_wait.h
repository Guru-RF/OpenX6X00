/* SPDX-License-Identifier: LGPL-2.1-or-later
 * X6200: the wait after a successful base write (dialog_base_update.c).
 */
#pragma once

#include <stdbool.h>
#include <stdio.h>

/* The base cuts power itself after about three minutes. This is only an estimate,
 * measured from the write's end, even if the window was closed and opened again. */
static inline void base_wait_time(char *s, size_t n, double elapsed) {
    const int seconds = 3 * 60;
    int       left = elapsed >= seconds ? 0 : seconds - (int)elapsed;

    snprintf(s, n, "%d:%02d", left / 60, left % 60);
}

/* The wait lasts until power-off, even if the estimate reaches zero. Any thread. */
#ifdef BOARD_X6200
bool base_update_waiting(void);
#else
static inline bool base_update_waiting(void) { return false; }
#endif
