// SPDX-License-Identifier: LGPL-2.1-or-later
#include "wefax_bulletin.c"

bool fixture_wefax(void) {
    char buf[16];
    chart_time("wefax-20260102-180530", buf, sizeof(buf));
    return !strcmp(buf, "6:05 PM");
}
