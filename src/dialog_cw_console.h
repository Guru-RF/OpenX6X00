/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the CW Console (dialog_cw_console.c)
 */

#pragma once

#include "dialog.h"

#ifdef __cplusplus
extern "C" {
#endif

extern dialog_t *dialog_cw_console;

/* CapsLock+1 through 8, in MSG > CW order. True if the console has the keyboard. */
bool dialog_cw_console_message(int n);

#ifdef __cplusplus
}
#endif
