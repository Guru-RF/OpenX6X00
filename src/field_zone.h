/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - the MAPS tile's map (dialog_field.c): the zone x6100-maps would download, round a position,
 *  at the scale of its radius. Under it the z13 tiles the card has already (shrunk; dark where there are none, so
 *  the map shows what is missing), the places of the lists as dots, the radius as a dashed ring, the radius of z15 as
 *  a ring inside it, and while downloading the part done as a disc growing from the middle (nearest first).
 */

#pragma once

#include "lvgl/lvgl.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float      lat, lon;
    lv_color_t color;
} field_zone_pt_t;

lv_obj_t *field_zone_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h);
void      field_zone_gone(void);          /* its parent is being deleted */

/* The zone: its middle, its radius and the inner ring's (0 none); the tiles under it are read again on a thread */
void field_zone_set(double lat, double lon, int km, int km_inner);
void field_zone_points(const field_zone_pt_t *pts, int n);
/* The part downloaded, 0 to 1; below 0 none */
void field_zone_done(float frac);
/* One line in the top left corner, "" none */
void field_zone_caption(const char *text);
/* The tiles under it read again (a download brings them) */
void field_zone_reload(void);

#ifdef __cplusplus
}
#endif
