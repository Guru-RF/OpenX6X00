/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - a small backtracking regular expression engine that finds
 *  what Python's re finds (same order of trying: greedy / lazy, leftmost, alternatives
 *  in order), for the NAVTEX rules ported from the Python prototype (navtr_tr.c).
 *
 *  UTF-8 text, a character is a code point. Supported: literals, . [...] [^...] with
 *  ranges and \d \D \s \S \w \W, ^ $ \b \B, ( ) (?: ) |, * + ? {m} {m,} {m,n} and their
 *  lazy forms, back-references \1..\9. No look-around, no flags.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rx rx_t;

#define RX_MAXGROUPS 10   /* the whole match and \1..\9 */

typedef struct {
    int so[RX_MAXGROUPS], eo[RX_MAXGROUPS];   /* byte offsets, -1 not set */
} rx_caps_t;

/* NULL when the pattern is not understood (or out of memory) */
rx_t *rx_compile(const char *pattern);
void rx_free(rx_t *rx);
int rx_groups(const rx_t *rx);   /* capturing groups */

typedef enum { RX_SEARCH, RX_MATCH, RX_FULL } rx_mode_t;   /* re.search, re.match, re.fullmatch */

/* From byte from of s (len bytes); true and caps when it matches */
bool rx_exec(const rx_t *rx, const char *s, int len, int from, rx_mode_t mode, rx_caps_t *caps);

#ifdef __cplusplus
}
#endif
