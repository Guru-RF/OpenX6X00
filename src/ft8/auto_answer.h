// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "qso.h"

#ifdef __cplusplus
extern "C" {
#endif

/* FT8/FT4 AA CQ only. The window holds qso_mux across each step. */
void ft8_aa_heard(const ftx_msg_meta_t *cq);
void ft8_aa_completed(const char *call);

/* After the final decode and the QSO processor's slot change. When ready, finish
 * the previous attempt and choose from this slot. now_ns is CLOCK_MONOTONIC. */
ftx_msg_meta_t ft8_aa_end_slot(FTxQsoProcessor *qso, bool ready, int64_t now_ns, void (*skipped)(const char *call));

/* Stopping AA cancels the attempt. Only leaving the app or band clears failures. */
void ft8_aa_stop(void);
void ft8_aa_clear(void);

#ifdef __cplusplus
}
#endif
