/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of src/cfg/cursor_tune.h, the arithmetic of Settings > Display > WATERFALL Cursor (#243). The dial is
 *  walked up and down over several spans at every zoom, in steps from 1 Hz to more than a span:
 *  - a step that stays within the room: the LO stays at its place, to the Hz with steps of 100 Hz, within 50 Hz of it
 *    with finer ones; the shift is always whole steps of 100 Hz
 *  - a step that would leave the room: the LO goes to the dial (less the band's own IF shift) at once, the line is
 *    inside again, and the next step leaves the LO alone
 *  - the room is as wide as on_if_shift_zoom() (screen_main.c) lets a shift be without zooming out, and no wider
 *  - a band's own shift out of the room: the line comes back in the middle
 *  See the Makefile.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "cfg/cursor_tune.h"

#include <stdio.h>
#include <stdlib.h>

static int fails, checks;

static void check(int ok, const char *what, long a, long b) {
    checks++;
    if (!ok && fails++ < 20) {
        printf("FAIL %s: %ld, %ld\n", what, a, b);
    }
}

/* n detents of step Hz from the dial with the shift own. How often the LO's place moved */
static int walk(int32_t dial, int32_t step, int n, int32_t zoom, int32_t own) {
    int32_t room = cursor_tune_room(zoom), shift = own;
    int     moves = 0;

    for (int i = 0; i < n; i++) {
        int32_t lo = cursor_tune_grid(dial - shift), was = dial - shift;

        dial += step;
        shift = cursor_tune_shift(lo, dial, zoom, own);

        int32_t now = dial - shift;

        check(shift % CURSOR_TUNE_STEP == 0, "the shift in whole steps", shift, dial);
        check(abs(shift) <= room, "the line inside", shift, room);
        if (cursor_tune_grid(dial - shift) != lo) {
            moves++;
            check(abs(cursor_tune_grid(dial - lo)) > room, "the LO moved with room left", dial - lo, room);
            check(shift == own, "back inside", shift, own);
        } else {
            check(now - lo >= -50 && now - lo < 50, "the LO at its place", now, lo);
            check(step % CURSOR_TUNE_STEP || now == was, "the LO still, to the Hz", now, was);
        }
    }
    return moves;
}

int main(void) {
    static const int32_t steps[] = {1, 10, 50, 100, 500, 1000, 2500, 5000};
    const int32_t        dial = 14074000;

    for (int32_t z = 1; z <= 8; z++) {
        int32_t room = cursor_tune_room(z);

        check(room * z < 40000 && (room + CURSOR_TUNE_STEP) * z >= 40000, "the room", z, room);
        for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
            int32_t step = steps[i];

            for (int dir = -1; dir <= 1; dir += 2) {
                /* twelve rooms: the LO moves at the first detent past the edge and not again until the next edge. A step
                 * finer than the shift's gets half of that further, 50 Hz */
                int n = 12 * room / step, moves = walk(dial, dir * step, n, z, 0);
                int each = step % CURSOR_TUNE_STEP ? (room + 50 + step - 1) / step : room / step + 1;

                check(moves == n / each, "how often the LO moves", moves, n / each);
                walk(dial + 37, dir * step, n, z, 0);       /* a dial off the 100 Hz */
                walk(dial, dir * step, n, z, dir * 300);    /* an IF shift of the band's own, on either side */
                walk(dial, dir * step, n, z, -dir * 300);
            }
        }
        check(walk(dial, 100000, 5, z, 0) == 5, "a step past the span: the LO with it", z, 5);
    }
    /* Zoom 1, 100 Hz a detent: 399 of them with the LO still, the 400th moves it */
    check(walk(dial, 100, 399, 1, 0) == 0, "399 detents", walk(dial, 100, 399, 1, 0), 0);
    check(walk(dial, 100, 400, 1, 0) == 1, "the 400th", walk(dial, 100, 400, 1, 0), 1);
    check(walk(dial, -100, 400, 1, 0) == 1, "the 400th, down", walk(dial, -100, 400, 1, 0), 1);

    /* The band's own shift out of the room at zoom 8 (4900 Hz): the middle; not of 100 Hz: the nearest */
    check(cursor_tune_shift(dial, dial + 6000, 8, 7000) == 0, "own shift out", 0, 0);
    check(cursor_tune_shift(dial, dial + 6000, 8, -1530) == -1500, "own shift on the grid", 0, 0);
    /* The dial still, zoomed in: a line left out of the room comes in, one inside stays */
    check(cursor_tune_shift(dial, dial + 15000, 4, 0) == 0, "zoomed in, outside", 0, 0);
    check(cursor_tune_shift(dial, dial + 9900, 4, 0) == 9900, "zoomed in, inside", 0, 0);
    /* Half a step goes up on both sides, so that no dial has two places */
    check(cursor_tune_grid(50) == 100 && cursor_tune_grid(49) == 0 && cursor_tune_grid(-50) == 0 &&
              cursor_tune_grid(-51) == -100, "halves", cursor_tune_grid(-50), cursor_tune_grid(-51));

    printf("cursor_tune: %d checks, %d failed\n", checks, fails);
    return fails ? EXIT_FAILURE : EXIT_SUCCESS;
}
