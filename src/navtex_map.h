/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - NAVTEX map: the positions of one message on the land and sea around them
 *  (src/navtex/navcoast.h), five zooms (the region with the station's own position, wide, all the points, x2 and x4
 *  around the one selected), no free panning: the MFK goes from point to point, the view follows. The points of an
 *  area are joined in its outline.
 */

#pragma once

#include "lvgl/lvgl.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NAVTEX_MAP_PTS  48
#define NAVTEX_MAP_ZOOM_MIN (-2)   /* the region: the country recognisable, the station's position in it when near */
#define NAVTEX_MAP_ZOOMS 3         /* 0 all the points, 1 and 2 closer */

typedef struct {
    double     lat, lon;
    char       name[16];    /* drawn beside it, "" its number */
    lv_color_t color;
    uint8_t    group;       /* the outline it belongs to (navtex_map_shape) */
} navtex_map_pt_t;

/* The map, w x h at x, y on parent; one at a time */
lv_obj_t *navtex_map_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h);
void      navtex_map_gone(void);   /* its parent is being deleted */

/* The points; the station's own position (have_me false: none) for the distance and when all fit */
void navtex_map_points(const navtex_map_pt_t *pts, int n, bool have_me, double my_lat, double my_lon);
void navtex_map_select(int i);     /* -1 none */
int  navtex_map_selected(void);
bool navtex_map_odd(int i);        /* far from all the others (a garbled figure): out of the view and the outline */
void navtex_map_zoom(int d);       /* +1 closer, -1 further, between NAVTEX_MAP_ZOOM_MIN and NAVTEX_MAP_ZOOMS - 1 */
/* How the points of one group are joined: none, a line (a route, a cable), an area (closed and lightly filled) */
typedef enum { NAVTEX_MAP_DOTS, NAVTEX_MAP_LINE, NAVTEX_MAP_AREA } navtex_map_shape_t;
void navtex_map_shape(navtex_map_shape_t shape);
int  navtex_map_zoom_level(void);

#ifdef __cplusplus
}
#endif
