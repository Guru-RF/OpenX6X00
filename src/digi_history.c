/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "digi_history.h"

int digi_history_add(digi_history_t *h)
{
    h->head = (h->head + 1) % DIGI_HISTORY_LINES;
    if (h->count < DIGI_HISTORY_LINES)
        h->count++;
    /* Keep the same line in view until the ring overwrites it. */
    if (h->back && h->back < h->count - 1)
        h->back++;
    return h->head;
}

void digi_history_scroll(digi_history_t *h, bool empty_head, int direction)
{
    int bottom = h->back ? h->back : empty_head;

    if (direction < 0 && bottom + 1 < h->count)
        h->back = bottom + 1;
    if (direction > 0)
        h->back = bottom > empty_head + 1 ? bottom - 1 : 0;
}

digi_view_t digi_history_view(digi_history_t *h, bool empty_head, int height, int (*line_height)(int slot))
{
    digi_view_t view = {0};

    /* Stop at the first full screen, even after the ring wraps. Count
     * whole logical lines since a wrapped line takes more than one row. */
    if (h->back && h->count - h->back < DIGI_HISTORY_LABELS) {
        int room = height;
        int max_back = h->count;
        while (max_back > empty_head && h->count - max_back < DIGI_HISTORY_LABELS) {
            room -= line_height(digi_history_slot(h, max_back - 1));
            if (room < 0)
                break;
            max_back--;
        }
        if (h->back > max_back)
            h->back = max_back;
        if (h->back <= empty_head)
            h->back = 0;
    }

    /* Bottom up, leaving out the first line that would be cut in half. */
    int bottom = h->back ? h->back : empty_head;
    for (int age = bottom; age < h->count && view.count < DIGI_HISTORY_LABELS; age++) {
        int slot = digi_history_slot(h, age);
        height -= line_height(slot);
        if (height < 0)
            break;
        view.slot[view.count] = slot;
        view.y[view.count++] = height;
    }
    return view;
}
