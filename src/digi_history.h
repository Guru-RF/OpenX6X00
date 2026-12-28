/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The text rings in PSK, Olivia and JTTY. Each window owns its lines.
 */
#pragma once

#include <stdbool.h>

#define DIGI_HISTORY_LINES 24
#define DIGI_HISTORY_LABELS 10

typedef struct {
    int head;       /* newest slot, including a line still being written */
    int count;
    int back;       /* slots from head to bottom of panel, zero follows live text */
} digi_history_t;

typedef struct {
    int count;
    int slot[DIGI_HISTORY_LABELS];
    int y[DIGI_HISTORY_LABELS];
} digi_view_t;

static inline int digi_history_slot(const digi_history_t *h, int age)
{
    return (h->head - age + DIGI_HISTORY_LINES) % DIGI_HISTORY_LINES;
}

int digi_history_add(digi_history_t *h);

/* PSK and Olivia leave an empty head after a newline. Skip it both when
 * turning the knob and when placing the newest text at the bottom. */
void digi_history_scroll(digi_history_t *h, bool empty_head, int direction);
digi_view_t digi_history_view(digi_history_t *h, bool empty_head, int height, int (*line_height)(int slot));
