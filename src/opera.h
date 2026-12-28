/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - Opera, sent (#71): a callsign as a carrier keyed on and off, read by the Opera program on a PC. Sent
 *  only, the radio does not read it. cw_encoder.c keys it, tools/beacon tests it on the PC.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "cw_beacon.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A transmission is 239 symbols, the key down or up; OPop's last op times 256 ms: OP1 takes 61 s, OP2 about 2 minutes,
 * OP4 4, OP8 8 */
#define OPERA_SYMBOLS       239
#define OPERA_SYMBOL_MS(op) (256 * (op))

/* The key-downs of call in OPop (op 1, 2, 4 or 8), in order, at most max of them into out (NULL: only counted); the
 * number there are. 0: another speed, or a callsign Opera does not carry. It carries 4 to 6 characters: one or two
 * letters or digits, a digit, two or three letters (upper or lower case), so no /P. The key is never down or up for
 * longer than two symbols */
int opera_plan(const char *call, int op, cw_el_t *out, int max);

#ifdef __cplusplus
}
#endif
