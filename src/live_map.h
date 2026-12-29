/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - a world map for DMR stations and HFDL aircraft. The coastlines of world_map.h and the projection
 *  of map_geo.c, as js8_map.c draws them; one map at a time.
 *
 *  From condoruy's CX8ANM edition of OpenX6X00 (its live_map.h, 6b640aaf).
 */
#pragma once

#include "lvgl/lvgl.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { LIVE_MAP_IDLE, LIVE_MAP_ACTIVE, LIVE_MAP_HIGHLIGHT };

typedef struct {
    float   lat, lon;
    uint8_t kind;        /* LIVE_MAP_*: a faint dot, a bright dot, a larger dot in two rings with its label */
    char    label[16];   /* optional for active and highlighted points */
} live_map_pt_t;

/* The canvas (w x h); deleting it frees the map */
lv_obj_t *live_map_create(lv_obj_t *parent, lv_coord_t w, lv_coord_t h);

/* Zoom 1 shows the world centred on the highlighted point's longitude, or on clon without one.
 * Zoom 0 includes the polar caps if needed. Zoom 2, 4, 8 ... around the highlighted point, or around clat/clon.
 * The optional box goes in the corner away from the highlighted point, with a line to it. Separate lines with \n.
 * The first line is larger. The optional footer goes at the bottom left. LVGL thread only. */
void live_map_draw(const live_map_pt_t *pts, int n, int zoom, double clat, double clon, const char *box,
                   const char *footer);

#ifdef __cplusplus
}
#endif
