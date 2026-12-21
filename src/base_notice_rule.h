/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - when the X6200's notice that its base is not OpenX6X00's comes up (base_notice.c)
 *
 *  Once in a start of the GUI, and only when it is settled that the base is not ours (RADIO_BASE_NOT_OURS): not while
 *  the reads that tell the bases apart go on, never on our base, never on a radio it does not apply to. Until then,
 *  and while the base is being written or the screen is taken, it waits. Shown, it is over for this start, whichever
 *  way it is closed; nothing of it is saved, so the next start has it again. Here only the decision, for the host test
 *  (tools/x6200_ext_page); base_notice.c shows it.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include "radio_types.h"

#include <stdbool.h>

/* All false at the start of the GUI */
typedef struct {
    bool over;      /* shown already, or never to be shown in this start */
} base_notice_t;

/* Asked again and again from the start on: true once, when the notice is to come up now. kind: whose base it is, as
 * known now (radio_base_kind); flashing: a write to the base goes on, or is done and the power-off is awaited;
 * screen_free: nothing else has the screen */
static inline bool base_notice_due(base_notice_t *n, radio_base_kind_t kind, bool flashing, bool screen_free) {
    if (kind == RADIO_BASE_NA || kind == RADIO_BASE_OURS) {
        n->over = true;
    }
    if (n->over || kind != RADIO_BASE_NOT_OURS || flashing || !screen_free) {
        return false;
    }
    n->over = true;
    return true;
}
