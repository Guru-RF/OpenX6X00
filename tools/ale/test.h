/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  What the tests of 2G ALE share: checks that count, noise, and frames written out as text.
 */

#pragma once

#include "ale.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;

#define CHECK(cond, ...)                                          \
    do {                                                          \
        checks++;                                                 \
        if (!(cond)) {                                            \
            failures++;                                           \
            printf("  FAILED %s:%d: ", __FILE__, __LINE__);       \
            printf(__VA_ARGS__);                                  \
            printf("\n");                                         \
        }                                                         \
    } while (0)

static inline int result(const char *name) {
    printf("%s: %d checks, %d failed\n", name, checks, failures);
    return failures ? 1 : 0;
}

/* ---- Chance, the same on every run ---- */

static uint64_t rng = 88172645463325252u;

static inline uint64_t rnd(void) {
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return rng;
}

static inline double rnd01(void) {
    return (double)(rnd() >> 11) / 9007199254740992.0;
}

static inline double gauss1(void) {
    return sqrt(-2.0 * log(rnd01() + 1e-300)) * cos(2.0 * M_PI * rnd01());
}

/* White noise of power 1, from a table: a test hears hours of it */
static inline float noise(void) {
    static float tab[65536];
    static bool  made;

    if (!made) {
        for (int i = 0; i < 65536; i++) tab[i] = (float)gauss1();
        made = true;
    }
    return tab[rnd() >> 48];
}

/* ---- Frames as text: "TO SAM, DATA UEL, TIS JOE" ---- */

static const char *const pre_name[8] = {"DATA", "THRU", "TO", "TWAS", "FROM", "TIS", "CMD", "REP"};

static inline const char *frame_text(const ale_frame_t *f) {
    static char out[4096];
    size_t      n = 0;

    out[0] = '\0';
    for (int i = 0; i < f->n && n < sizeof(out) - 32; i++) {
        char ch[4];

        ale_word_chars(f->w[i], ch);
        n += (size_t)snprintf(out + n, sizeof(out) - n, "%s%s %s", i ? ", " : "", pre_name[ale_word_pre(f->w[i])], ch);
    }
    return out;
}
