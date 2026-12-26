/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the two halves of the test of PulseAudio's patches: hfp_test.c and hfp_source_test.c.
 */
#pragma once

#include <stdbool.h>

extern int checks, failed;

void check_(bool ok, const char *what, int line);
#define check(ok, what) check_(ok, what, __LINE__)

void test_source(void);
