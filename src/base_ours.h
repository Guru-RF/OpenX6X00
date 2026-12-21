/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - which X6200 base firmware file is OpenX6X00's own, for the Base firmware screen (dialog_base_update.c).
 *  The host test is tools/base_update/test/units.c.
 *
 *  Only whose it is, by its name: what may be written is told by the size and the SHA-256 (base_flash's known[] and
 *  base_releases.txt), for ours as for Xiegu's.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include <stdbool.h>
#include <string.h>

/* The releases of Guru-RF/X6200-Baseband, RF.Guru's builds of gdyuldin's x6200_bb_fw, are named so */
#define BASE_OURS_NAME  "x6200_bb_fw"
/* gdyuldin's own v1.2.4, the base before them: not in the list, so known by its SHA-256, whatever it is called */
#define BASE_OURS_1_2_4 "e0739981755ff97ec9625c4bcc557b6d7d96a5a5faff547052c38a1fad29594b"

static inline bool base_file_ours(const char *name, const char *sha256) {
    return !strncmp(name, BASE_OURS_NAME, strlen(BASE_OURS_NAME)) || !strcmp(sha256, BASE_OURS_1_2_4);
}
