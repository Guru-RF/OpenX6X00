/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 */
#pragma once

#include "lvgl/lvgl.h"
#include "map_geo.h"

lv_point_t map_draw_project(const map_view_t *view, double lat, double lon);

/* Break a projected coastline or great-circle path at the edge of the world. */
void map_draw_path(lv_obj_t *canvas, const map_view_t *view, const lv_point_t *p, int n, const lv_draw_line_dsc_t *dsc);

/* Draw the base layer's coastlines, using the optional DATA file from x4. */
void map_draw_coast(lv_obj_t *canvas, const map_view_t *view, const lv_draw_line_dsc_t *dsc);
