/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { MARKER_LIMIT = 32, MARKER_NAME_BYTES = 24, MARKER_COLOURS = 6 };

typedef struct {
    int32_t hz;
    char    name[MARKER_NAME_BYTES + 1];
    uint8_t region;  /* 0 everywhere, 1..3 as returned by band_plan_region() */
    uint8_t colour;
} custom_marker_t;

typedef struct {
    unsigned        count;
    custom_marker_t rows[MARKER_LIMIT];
} custom_marker_list_t;

extern const uint32_t marker_colours[MARKER_COLOURS];

/* GUI thread only. Keep a copy while editing. A stale copy must never
 * overwrite the other editor. NULL from current means unreadable data. */
const custom_marker_list_t *custom_markers_current(void);
const char *custom_markers_save(const custom_marker_list_t *before, const custom_marker_list_t *after);

typedef struct {
    const struct cJSON *request;
    char               *out;
    size_t              size;
    const char         *error;
} marker_request_t;

void custom_markers_request(void *arg);

#ifdef __cplusplus
}

// The picker reserves zero for a new draft. Opening the shortcut is read-only.
struct MarkerSelection {
    custom_marker_list_t before;
    custom_marker_t draft;
    unsigned selected;
    int active_region;

    // Parse the current keypad text and optionally step it, without accepting
    // the field. Zero means the text is incomplete or invalid.
    static int32_t field_hz(const char *text, int32_t detents = 0, int32_t step_hz = 1);
    const char *open(int32_t hz, int region, bool shortcut);
    const char *save_name(const char *name, int region);
    // Both editors commit the same snapshot. Failed writes leave the draft open.
    const char *commit(int region, bool remove);
};
#endif
