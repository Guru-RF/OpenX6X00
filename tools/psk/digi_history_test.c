/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <assert.h>
#include <stdio.h>

#include "digi_history.h"

static int lines[DIGI_HISTORY_LINES];
static int wrapped = -1;

static int line_height(int slot)
{
    assert(slot >= 0 && slot < DIGI_HISTORY_LINES);
    return lines[slot] == wrapped ? 2 : 1;
}

static int bottom(digi_history_t *h, bool empty)
{
    digi_view_t v = digi_history_view(h, empty, 3, line_height);
    assert(v.count > 0);
    assert(v.y[0] + line_height(v.slot[0]) == 3);
    return lines[v.slot[0]];
}

/* JTTY adds messages. A later frame can extend one in place. */
static void messages(void)
{
    digi_history_t h = {.head = -1};
    digi_history_scroll(&h, false, -1);
    assert(digi_history_view(&h, false, 3, line_height).count == 0);

    for (int i = 1; i <= 30; i++) {
        lines[digi_history_add(&h)] = i;
        assert(bottom(&h, false) == i);
    }
    int newest = h.head;
    digi_history_scroll(&h, false, -1);
    assert(bottom(&h, false) == 29);
    assert(h.head == newest && lines[newest] == 30);
    lines[digi_history_add(&h)] = 31;
    assert(bottom(&h, false) == 29);
    wrapped = 29;
    digi_view_t v = digi_history_view(&h, false, 3, line_height);
    assert(v.count == 2 && v.y[0] == 1 && v.y[1] == 0);
    assert(lines[v.slot[1]] == 28);
    digi_history_scroll(&h, false, 1);
    assert(bottom(&h, false) == 30);
    digi_history_scroll(&h, false, 1);
    assert(bottom(&h, false) == 31 && !h.back);

    /* Oldest screen stays full, then moves when its top line expires. */
    wrapped = 8;
    for (int i = 0; i < 50; i++)
        digi_history_scroll(&h, false, -1);
    assert(bottom(&h, false) == 9);
    lines[digi_history_add(&h)] = 32;
    assert(bottom(&h, false) == 11);
    for (int i = 0; i < 50; i++)
        digi_history_scroll(&h, false, 1);
    assert(bottom(&h, false) == 32 && !h.back);
}

/* PSK and Olivia start with an empty line and leave another after each newline. */
static void text(void)
{
    digi_history_t h = {.count = 1};
    wrapped = -1;
    assert(digi_history_view(&h, true, 3, line_height).count == 0);
    for (int i = 1; i <= 6; i++) {
        lines[h.head] = i;
        assert(bottom(&h, false) == i);
        lines[digi_history_add(&h)] = 0;
        assert(bottom(&h, true) == i);
    }
    digi_history_scroll(&h, true, -1);
    assert(bottom(&h, true) == 5);
    lines[h.head] = 7;
    assert(bottom(&h, false) == 5);
    lines[digi_history_add(&h)] = 0;
    assert(bottom(&h, true) == 5);
    digi_history_scroll(&h, true, 1);
    assert(bottom(&h, true) == 6);
    digi_history_scroll(&h, true, 1);
    assert(bottom(&h, true) == 7 && !h.back);
    lines[h.head] = 8;
    assert(bottom(&h, false) == 8);
}

int main(void)
{
    messages();
    text();
    puts("digi_history_test passed");
}
