/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  The versions on the boot logo: see boot_ver.h
 *
 *  Copyright (c) 2026 RF.Guru
 */

#include "boot_ver.h"

#include "verfont.h"

#include <stdio.h>
#include <string.h>

#define MARGIN      22      /* from the screen's sides */
#define LABEL_BASE  438     /* the baselines: the labels', the versions' (the maintainer's mark ends on it) */
#define VER_BASE    458
#define CUT         "..."

/* The colours of the logo's other lines (tools/logo/mklogo.py) */
static const uint8_t white[3] = {241, 245, 249};
static const uint8_t muted[3] = {148, 163, 184};

/* A glyph or a word drawn, its left edge at x and its baseline at row base */
static void ink(uint8_t *logo, int w, const ver_ink_t *g, int x, int base, const uint8_t rgb[3]) {
    for (int i = 0; i < g->w * g->h; i++) {
        char     c = g->px[i];
        int      a = c == '.' ? 0 : (c <= '9' ? c - '0' : c - 'a' + 10) * 17;
        uint8_t *p = logo + ((base - g->up + i / g->w) * w + x + i % g->w) * 3;

        for (int k = 0; a && k < 3; k++) p[k] = (uint8_t)((p[k] * (255 - a) + rgb[k] * a) / 255);
    }
}

static const ver_ink_t *glyph(char c) {
    return &verfont[(c >= ' ' && c <= '~' ? c : '?') - ' '];
}

/* A glyph's image has an empty column on each side: the next one starts on the last of them */
static int width(const char *s) {
    int n = 1;

    for (; *s; s++) n += glyph(*s)->w - 1;
    return n;
}

/* A label and the version under it in their corner, on the left, or on the right ending at the margin. No version:
 * "not known" in the label's colour */
static void corner(uint8_t *logo, int w, const ver_ink_t *label, const char *version, int room, bool right) {
    char   s[64];
    size_t n;
    int    x;

    ink(logo, w, label, right ? w - MARGIN - label->w : MARGIN, LABEL_BASE, muted);
    if (!version[0]) {
        ink(logo, w, &ver_unknown, right ? w - MARGIN - ver_unknown.w : MARGIN, VER_BASE, muted);
        return;
    }
    snprintf(s, sizeof(s), "%s", version);
    n = strlen(s);
    if (n > sizeof(s) - sizeof(CUT)) n = sizeof(s) - sizeof(CUT);
    while (width(s) > room && n > 1) strcpy(s + --n, CUT);
    x = right ? w - MARGIN - width(s) : MARGIN;
    for (const char *c = s; *c; c++) {
        ink(logo, w, glyph(*c), x, VER_BASE, white);
        x += glyph(*c)->w - 1;
    }
}

void boot_ver_short(const char *base, char *out, size_t size) {
    size_t      n    = strcspn(base, " ");
    const char *mark = strrchr(base + n, ',');      /* after the build's date: its time, or the base's mark */

    snprintf(out, size, "%.*s%s", (int)n, base, mark && !strchr(mark, ':') ? mark : "");
}

bool boot_ver_draw(uint8_t *logo, int w, int h, const char *software, const char *base) {
    char s[64] = "";

    if (w != 800 || h != 480) return false;
    if (base) boot_ver_short(base, s, sizeof(s));
    corner(logo, w, &ver_software, software, BOOT_VER_LEFT - MARGIN, false);
    corner(logo, w, &ver_baseband, s, w - MARGIN - BOOT_VER_RIGHT, true);
    return true;
}
