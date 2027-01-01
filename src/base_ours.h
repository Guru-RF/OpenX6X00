/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - which X6200 base firmware file is named as OpenX6X00's own, for the Base firmware screen
 *  (dialog_base_update.c) and the writer (tools/base_update/base_flash.c), and which of our releases the start's notice
 *  offers (base_notice.c). The host tests are tools/base_update/test/units.c and
 *  tools/x6200_ext_page/base_notice_test.c.
 *
 *  The name is only the claim. Such a file is OpenX6X00's when its size and SHA-256 are a line of the list of our
 *  releases (base_releases.txt and base_flash's known[]; a newer release's line is in the card's ours.txt, once
 *  x6x00-base-fetch has it from GitHub and checked). Any other file with the name is refused and never written:
 *  another build, gdyuldin's own releases of x6200_bb_fw, a damaged copy.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include <stdbool.h>
#include <string.h>
#include <strings.h>

/* The releases of Guru-RF/X6200-Baseband, RF.Guru's builds of gdyuldin's x6200_bb_fw, are named so */
#define BASE_OURS_NAME  "x6200_bb_fw"

/* The release of them this OpenX6X00 goes with, as its base reports it, the whole text: the first of ours in
 * base_releases.txt, which is also the one a card image brings. A new release's line there goes with its version here:
 * the host tests compare the two. The start's notice offers it to an older base only (base_notice_rule.h), and to none
 * older than Xiegu's 1.0.8, which has to be written first (base_gate.h) */
#define BASE_OURS_VER   "1.2.4-rfg10"

/* By the start of the file's name, in capitals or not: the card is FAT */
static inline bool base_file_ours(const char *name) {
    return !strncasecmp(name, BASE_OURS_NAME, strlen(BASE_OURS_NAME));
}

/* A release of the list, by its file's name and its version, is that one: the row the start's Flash now chooses */
static inline bool base_ours_now(const char *name, const char *ver) {
    return base_file_ours(name) && !strcmp(ver, BASE_OURS_VER);
}
