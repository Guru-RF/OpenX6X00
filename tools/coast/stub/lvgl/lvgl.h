/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Only the canvas line interface is needed to record the projected paths. */
#pragma once
#include <stdint.h>

typedef int16_t lv_coord_t;
typedef struct { lv_coord_t x, y; } lv_point_t;
typedef struct lv_obj_t lv_obj_t;
typedef struct lv_draw_line_dsc_t lv_draw_line_dsc_t;

void lv_canvas_draw_line(lv_obj_t *, const lv_point_t *, uint32_t, const lv_draw_line_dsc_t *);
