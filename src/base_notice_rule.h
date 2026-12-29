/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - when the X6200's notice comes up that its base is older than the one OpenX6X00 goes with (base_notice.c)
 *
 *  Once in a start of the GUI, when the base reports an older version than BASE_OURS_VER (base_ours.h): Xiegu's, or an
 *  older one of ours. Never on that one or a later one: what the notice offers would be a step back there. The text the
 *  base reports says it, not whose base it is: an older one of ours has the extended page too (RADIO_BASE_OURS). Whose
 *  it is says when: not while the reads that tell the bases apart go on, and never on a radio it does not apply to.
 *  Until it is settled, and while the base is being written or the screen is taken, the notice waits. Shown, it is over
 *  for this start, whichever way it is closed. Cancel and ESC save nothing, so the next start has it again; Skip this
 *  version saves the release it offered (params.base_notice_skip), and it stays away until OpenX6X00 goes with a later
 *  one. Here only the decision, for the host test (tools/x6200_ext_page); base_notice.c shows it.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include "base_ours.h"
#include "radio_types.h"

#include <stdbool.h>
#include <stdlib.h>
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

/* The number *s starts with, and *s past it; false without one. strtol alone would take a sign or a space before it.
 * One too long is the greatest there is */
static inline bool base_ver_number(const char **s, long *n) {
    char *end;

    if (**s < '0' || **s > '9') {
        return false;
    }
    *n = strtol(*s, &end, 10);
    *s = end;
    return true;
}

/* A release's version as four numbers, from the whole text: "1.2.4-rfg1", or "1.2.4" without the -rfg. v[3] is -1 then,
 * so 1.2.4 comes before 1.2.4-rfg0. False for any other form ("1.2.4-rfg", "1.2.4-rfg1-test", "V1.2.4-rfg1") */
static inline bool base_ver_split(const char *s, long v[4]) {
    v[3] = -1;
    if (!base_ver_number(&s, &v[0]) || *s++ != '.' || !base_ver_number(&s, &v[1]) || *s++ != '.' ||
        !base_ver_number(&s, &v[2])) {
        return false;
    }
    if (!strncmp(s, "-rfg", 4)) {
        s += 4;
        if (!base_ver_number(&s, &v[3])) {
            return false;
        }
    }
    return *s == '\0';
}

/* A later release than BASE_OURS_VER, number by number: 1.2.4-rfg4, 1.2.4-rfg10, 1.2.5. A text in no release's form is
 * not one */
static inline bool base_ver_later(const char *ver) {
    long base[4], ours[4];

    if (!base_ver_split(ver, base) || !base_ver_split(BASE_OURS_VER, ours)) {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        if (base[i] != ours[i]) {
            return base[i] > ours[i];
        }
    }
    return false;
}

/* The owner chose Skip this version for BASE_OURS_VER. skipped: the release it was chosen for, "" none. A later one than
 * BASE_OURS_VER counts too: OpenX6X00 was put back to an older version since, whose base is no news */
static inline bool base_notice_skipped(const char *skipped) {
    return !strcmp(skipped, BASE_OURS_VER) || base_ver_later(skipped);
}

/* Asked again and again from the start on: true once, when the notice is to come up now. kind: whose base it is, as
 * known now (radio_base_kind); ver: the version it reports, the whole text (radio_base_ver_str); skipped: the release
 * the owner wants no notice of (params.base_notice_skip), "" none; flashing: a write to the base goes on, or is done
 * and the power-off is awaited; screen_free: nothing else has the screen */
static inline bool base_notice_due(base_notice_t *n, radio_base_kind_t kind, const char *ver, const char *skipped,
                                   bool flashing, bool screen_free) {
    if (kind == RADIO_BASE_LOOKING) {
        return false;
    }
    /* One of ours whose version was not read may be this very one or a later one: nothing is said then, and the next
     * start reads it again. Any other base has the notice then */
    if (kind == RADIO_BASE_NA || !strcmp(ver, BASE_OURS_VER) || base_ver_later(ver) ||
        (kind == RADIO_BASE_OURS && !base_ver_known(ver)) || base_notice_skipped(skipped)) {
        n->over = true;
    }
    if (n->over || flashing || !screen_free) {
        return false;
    }
    n->over = true;
    return true;
}
