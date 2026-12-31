/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The saved contests.ics, as written by x6100-field. No clock or network needed. */
#include "field/contests.h"

#include <assert.h>
#include <string.h>

int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *f = fopen(argv[1], "r");
    assert(f);
    const time_t now = 1798707600;   /* 31 Dec 2026 09:00 UTC */
    time_t change = 0;
    field_contest_t c;

    assert(field_contest_next(f, now, &c, &change));
    assert(!strcmp(c.name, "Winter Field Day") && c.start == now - 15 * 3600 && c.end == now + 3 * 3600);
    assert(field_contest_next(f, now, &c, &change));
    assert(!strcmp(c.name, "Overnight Test") && c.start == now + 14 * 3600 && c.end == now + 15 * 3600 + 1800);
    assert(field_contest_next(f, now, &c, &change));
    assert(!strcmp(c.name, "New Year, CW; SSB District Sprint"));
    assert(!field_contest_next(f, now, &c, &change));
    assert(change == now + 1);   /* the fourth starts exactly eight days from now */

    rewind(f);
    change = 0;
    time_t later = now + 3 * 3600;   /* the first has just ended */
    assert(field_contest_next(f, later, &c, &change) && !strcmp(c.name, "Overnight Test"));
    assert(field_contest_next(f, later, &c, &change) && !strcmp(c.name, "New Year, CW; SSB District Sprint"));
    assert(field_contest_next(f, later, &c, &change) && !strcmp(c.name, "Eight days away"));
    assert(!field_contest_next(f, later, &c, &change));
    assert(change == now + 14 * 3600);

    rewind(f);
    change = 0;
    assert(!field_contest_next(f, now + 9 * 86400, &c, &change) && !change);
    fclose(f);
    puts("OK: offline eight-day contest window");
}
