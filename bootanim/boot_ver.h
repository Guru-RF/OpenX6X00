/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  The versions on the boot logo, in its two lower corners beside the maintainer's line: the software's, as Settings >
 *  Info has it, and the base firmware's (baseband) as the base last reported it (src/base_seen.h), or "not known". They
 *  are drawn at each start and are not in the picture: the base can be another one tomorrow. Only on our logo: an own
 *  picture (the web's Boot picture) is shown as it is.
 *
 *  No framebuffer and no files here (host test: tools/boot_cw).
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The corners (tools/logo/mklogo.py: the maintainer's line is between them, columns 164 to 634 of rows 424 to 457) */
#define BOOT_VER_TOP    424     /* the first row of both */
#define BOOT_VER_BOTTOM 464     /* the row after the last */
#define BOOT_VER_LEFT   154     /* the left one: columns 22 to 153 */
#define BOOT_VER_RIGHT  646     /* the right one: 646 to 777 */

/* The base's text as the logo has it: its version, the first word ("1.0.8", "1.2.4-rfg0"). An X6100's text goes on
 * with the date and time of its build ("V1.1.8 Sep 15 2024,15:22:37"); a patched or a test base has its mark in place
 * of that time ("V1.1.9 Nov 27 2025,tx1a2-test"), and keeps it: "V1.1.9,tx1a2-test" */
void boot_ver_short(const char *base, char *out, size_t size);

/* Both drawn into logo (w x h, RGB, our logo's layout). base: what the base last reported, NULL or "" when that is not
 * known. A version too wide for its corner is cut, and ends in "...". False when the logo is not of this size */
bool boot_ver_draw(uint8_t *logo, int w, int h, const char *software, const char *base);
