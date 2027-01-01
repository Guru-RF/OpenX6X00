/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - NAVTEX copies of one message merged into one text: the lines
 *  lined up, then word by word the reading most copies agree on, else the most readable
 *  (known words, positions, numbers). Digits that differ are never chosen: the word of
 *  the best copy is kept with "⁇" (U+2047) after it.
 *
 *  Port of the Python prototype (~/navtex_tr/corpus/fusion.py, difflib's SequenceMatcher
 *  without autojunk), checked against it by tools/navtex_tr.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NAVFU_DOUBT "⁇"

/* How many stored copies have this word: 3 or more makes an unknown word a real one */
typedef int (*navfu_freq_t)(const char *word, void *userdata);

/* The n copies (the first one decides which others are the same message); malloc'd
 * text, NULL out of memory; *used: the copies merged (1: the first one alone) */
char *navfu_merge(const char *const *copies, int n, navfu_freq_t freq, void *userdata, int *used);

/* The readability of a word, twice the prototype's score (4 known ... -2 noise) */
int navfu_score(const char *word, navfu_freq_t freq, void *userdata);

/* The test that tells two copies of one message (the first 400 letters and digits alike enough) */
bool navfu_same(const char *a, const char *b);
/* The first 80 words of part run through whole (60 % of them, in runs of 3 words or more): a copy caught midway
 * and its message */
bool navfu_within(const char *part, const char *whole);
/* A word of the NAVTEX vocabulary (upper case) */
bool navfu_known(const char *word);

#ifdef __cplusplus
}
#endif
