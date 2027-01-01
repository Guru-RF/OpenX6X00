/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the two rules before an X6200's base firmware is written. Two X6200s went dark in a write of ours
 *  (#775); the one that left a log ran Xiegu's 1.0.7 and was on its battery alone:
 *
 *   1. An X6200 whose base is older than Xiegu's 1.0.8 takes Xiegu's 1.0.8 and no other file: none of ours, no other
 *      one of Xiegu's, no unknown one. Once its base runs 1.0.8 or newer it takes what it always took. A base whose
 *      version was not read is not known to be that new, so it counts as an older one.
 *   2. No write without an external supply of 13.0 V or more, as the base measures it. On the battery alone the base
 *      reads 0.0 V there. Xiegu's 1.0.8 is no exception.
 *
 *  An X6100 has neither rule: Xiegu's 1.0.8 is an X6200's file, and gdyuldin's r13 for the X6100 reports its supply as
 *  0.0 V.
 *
 *  The writer (tools/base_update/base_flash.c), the same program on both radios, asks them on an X6200 only. It holds
 *  both against what the base itself says just before the write, whoever started it: the radio's screen or a computer
 *  over SSH. The start's notice (base_notice.c) and the Base firmware screen (dialog_base_update.c) offer by the first
 *  and say both; both are in the X6200's GUI only. Here only the decisions, for all three and for the host tests
 *  (tools/base_update/test, tools/x6200_ext_page/base_notice_test.c).
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include "base_ours.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* Xiegu's release that comes first, as its base reports it and as the release list has it (base_releases.txt) */
#define BASE_FIRST_VER  "1.0.8"

/* The least a write starts with at the DC input, in 0.1 V as the base's packets have it: 13.0 V */
#define BASE_SUPPLY_MIN 130

/* The three numbers a base's version starts with, whatever comes after them: "1.0.8", "1.2.4-rfg10", "1.2.4-f57b812" (a
 * build of somebody's own); a V before them is passed over. False when it does not start with three: "?" (the GUI's,
 * for a version it did not read), "", "1.3" */
static inline bool base_gate_numbers(const char *ver, unsigned long v[3]) {
    if (*ver == 'V' || *ver == 'v') {
        ver++;
    }
    for (int i = 0; i < 3; i++) {
        char *end;

        if (*ver < '0' || *ver > '9') {
            return false;
        }
        v[i] = strtoul(ver, &end, 10);
        if (i < 2 && *end++ != '.') {
            return false;
        }
        ver = end;
    }
    return true;
}

/* A base that says ver takes Xiegu's 1.0.8 before anything else: an older one, or one whose version is not known */
static inline bool base_gate_first(const char *ver) {
    unsigned long base[3], first[3];

    if (!base_gate_numbers(ver, base) || !base_gate_numbers(BASE_FIRST_VER, first)) {
        return true;
    }
    for (int i = 0; i < 3; i++) {
        if (base[i] != first[i]) {
            return base[i] < first[i];
        }
    }
    return false;
}

/* The release offered to a base that says ver, when one is (base_notice_rule.h) */
static inline const char *base_gate_offer(const char *ver) {
    return base_gate_first(ver) ? BASE_FIRST_VER : BASE_OURS_VER;
}

/* A file may go into an X6200's base that says ver. file: what it is by its size and SHA-256, never by its name or by
 * what a file beside it says, so "1.0.8" is Xiegu's release and nothing else */
static inline bool base_gate_file(const char *ver, const char *file) {
    return !base_gate_first(ver) || !strcmp(file, BASE_FIRST_VER);
}

/* A write of an X6200's base may start on this supply, in 0.1 V */
static inline bool base_gate_supply(int vext) {
    return vext >= BASE_SUPPLY_MIN;
}
