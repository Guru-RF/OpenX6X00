/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Field Ops: the FT8 free text supplied by the SOTAmat phone app.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SOTAMAT_LEN 13
#define SOTAMAT_SENDS 3

/* LVGL thread. NULL on success, otherwise a reason to show the operator.
 * Only start tunes the radio or schedules a transmission. */
const char *sotamat_check(const char *text);
const char *sotamat_start(const char *text, int32_t dial_hz);
bool sotamat_active(void);
int  sotamat_sent(void);
/* Poll until true to put the dial back after the last slot. With stop, cancel
 * and join the sender before leaving the activation screen. */
bool sotamat_finish(bool stop);
