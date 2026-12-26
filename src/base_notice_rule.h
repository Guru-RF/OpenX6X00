/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - when the X6200's notice comes up that its base is not the one OpenX6X00 goes with (base_notice.c)
 *
 *  Once in a start of the GUI, when the base reports any other version than BASE_OURS_VER (base_ours.h): Xiegu's, or
 *  another of ours. The text the base reports says it, not whose base it is: an older one of ours has the extended
 *  page too (RADIO_BASE_OURS). Whose it is says when: not while the reads that tell the bases apart go on, and never
 *  on a radio it does not apply to. Until it is settled, and while the base is being written or the screen is taken,
 *  the notice waits. Shown, it is over for this start, whichever way it is closed; nothing of it is saved, so the next
 *  start has it again. Here only the decision, for the host test (tools/x6200_ext_page); base_notice.c shows it.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include "base_ours.h"
#include "radio_types.h"

#include <stdbool.h>
#include <string.h>

/* All false at the start of the GUI */
typedef struct {
    bool over;      /* shown already, or never to be shown in this start */
} base_notice_t;

/* The base's version was read (radio_base_ver_str): there is a figure in it, as the boot logo asks too (base_seen.h).
 * "?" is the GUI's own, for a read that failed */
static inline bool base_ver_known(const char *ver) {
    return strpbrk(ver, "0123456789") != NULL;
}

/* Asked again and again from the start on: true once, when the notice is to come up now. kind: whose base it is, as
 * known now (radio_base_kind); ver: the version it reports, the whole text (radio_base_ver_str); flashing: a write to
 * the base goes on, or is done and the power-off is awaited; screen_free: nothing else has the screen */
static inline bool base_notice_due(base_notice_t *n, radio_base_kind_t kind, const char *ver, bool flashing,
                                   bool screen_free) {
    if (kind == RADIO_BASE_LOOKING) {
        return false;
    }
    /* One of ours whose version was not read may be this very one: nothing is said then, and the next start reads it
     * again. A base that is not ours can't be, whatever was read */
    if (kind == RADIO_BASE_NA || !strcmp(ver, BASE_OURS_VER) || (kind == RADIO_BASE_OURS && !base_ver_known(ver))) {
        n->over = true;
    }
    if (n->over || flashing || !screen_free) {
        return false;
    }
    n->over = true;
    return true;
}
