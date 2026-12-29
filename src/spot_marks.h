/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Main screen marks. DX spots, calling frequencies, custom labels and
 *  memory channels share two rows on the waterfall. Channel names also
 *  appear at the bottom of the spectrum when enabled.
 */

#pragma once

#include "lvgl/lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Height of the two label rows */
#define SPOT_MARKS_H 44

/* Marks on parent (BOARD_DISP_W px wide); call after the waterfall is created so
 * they are on top. Lines from line_y down to their tag; tags: from tag_y. */
void spot_marks_init(lv_obj_t *parent, lv_coord_t line_y, lv_coord_t tag_y);
void spot_marks_layout(lv_coord_t line_y, lv_coord_t tag_y);

/* Span shown: center - half_width .. center + half_width */
void spot_marks_update(int32_t center, int32_t half_width);

/* The operator's own marks and channels only: on QO-100 (#394) the dial is the converter's IF, whose band the DX spots
 * and the calling frequencies there are of */
void spot_marks_own_only(bool on);

/* Memory channels on the main spectrum, using its own span in Hz. */
void spot_marks_spectrum(lv_draw_ctx_t *ctx, const lv_area_t *area, int32_t span);

/* Built-in labels for the resolved plan, including those outside the current
 * span or hidden by a personal label. Start at cursor zero. GUI thread only. */
const char *spot_marks_next_calling(int plan, unsigned *cursor, int32_t *hz);

/* Drawn again (the birdies changed, or their setting) */
void spot_marks_refresh(void);

/* A spot drawn on the waterfall on the way from `from` (excluded) to `to`
 * (included), the nearest to `from`: the tuning snap (main_screen.c) */
bool spot_marks_crossed(int32_t from, int32_t to, int32_t *spot_hz);

#ifdef __cplusplus
}
#endif
