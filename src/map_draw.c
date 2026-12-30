/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Natural Earth coastlines shared by the station and propagation maps.
 */
#include "map_draw.h"

#include "board.h"
#include "world_map.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DETAIL_ZOOM 4
#define CHUNK_MAX   128
#define DATA_MAX    (512 * 1024)

void map_draw_path(lv_obj_t *canvas, const map_view_t *view, const lv_point_t *p, int n, const lv_draw_line_dsc_t *dsc) {
    int start = 0;
    for (int i = 1; i <= n; i++) {
        if (i == n || abs(p[i].x - p[i - 1].x) > view->w * view->z / 2) {
            if (i - start >= 2) lv_canvas_draw_line(canvas, p + start, i - start, dsc);
            start = i;
        }
    }
}

lv_point_t map_draw_project(const map_view_t *view, double lat, double lon) {
    double x, y;
    map_geo_project(view, lat, lon, &x, &y);
    return (lv_point_t){(lv_coord_t)fmax(-30000, fmin(30000, x)), (lv_coord_t)fmax(-30000, fmin(30000, y))};
}

/* tools/coast/generate.py: NE50, payload size (u32), then chunks of a u16 count and
 * that many signed lon/lat pairs in hundredths of a degree. All little endian. */
static uint16_t u16(const uint8_t *p) {
    return p[0] | (p[1] << 8);
}

static bool valid(const uint8_t *data, size_t size) {
    while (size) {
        if (size < 2) return false;
        int n = u16(data);
        if (n < 2 || n > CHUNK_MAX || size < 2u + 4u * n) return false;
        data += 2;
        for (int i = 0; i < n; i++, data += 4) {
            if (abs((int16_t)u16(data)) > 18000 || abs((int16_t)u16(data + 2)) > 9000) return false;
        }
        size -= 2 + 4 * n;
    }
    return true;
}

/* Validate before the first stroke so a short copy can't leave a partial map. */
static uint8_t *load_detail(size_t *size) {
    FILE *f = fopen(BOARD_DATA "/coast50.bin", "rb");
    if (!f) return NULL;
    uint8_t header[8], *data = NULL;
    if (fread(header, 1, sizeof(header), f) == sizeof(header) && !memcmp(header, "NE50", 4)) {
        *size = u16(header + 4) | ((uint32_t)u16(header + 6) << 16);
        if (*size && *size <= DATA_MAX) data = malloc(*size);
        if (data && (fread(data, 1, *size, f) != *size || fgetc(f) != EOF || ferror(f) || !valid(data, *size))) {
            free(data);
            data = NULL;
        }
    }
    fclose(f);
    return data;
}

/* Skip whole chunks before projecting them or asking LVGL to draw. Wrap the
 * midpoint like a station so a view over the date line sees both sides. */
static bool visible(const map_view_t *view, const uint8_t *p, int n) {
    int west = 18000, east = -18000, south = 9000, north = -9000;
    for (int i = 0; i < n; i++, p += 4) {
        int lon = (int16_t)u16(p), lat = (int16_t)u16(p + 2);
        if (lon < west) west = lon;
        if (lon > east) east = lon;
        if (lat < south) south = lat;
        if (lat > north) north = lat;
    }
    double half = view->lat_span / (2.0 * view->z);
    if (north / 100.0 < view->clat - half || south / 100.0 > view->clat + half) return false;
    return fabs(map_geo_dlon((west + east) / 200.0, view->clon)) <= 180.0 / view->z + (east - west) / 200.0;
}

void map_draw_coast(lv_obj_t *canvas, const map_view_t *view, const lv_draw_line_dsc_t *dsc) {
    size_t   size;
    uint8_t *data = view->z >= DETAIL_ZOOM ? load_detail(&size) : NULL;
    if (data) {
        lv_point_t p[CHUNK_MAX];
        for (const uint8_t *chunk = data; chunk < data + size;) {
            int n = u16(chunk);
            chunk += 2;
            if (visible(view, chunk, n)) {
                for (int i = 0; i < n; i++) {
                    const uint8_t *v = chunk + 4 * i;
                    p[i] = map_draw_project(view, (int16_t)u16(v + 2) / 100.0, (int16_t)u16(v) / 100.0);
                }
                map_draw_path(canvas, view, p, n, dsc);
            }
            chunk += 4 * n;
        }
        free(data);
        return;
    }

    for (int k = 0; k < WORLD_MAP_RINGS; k++) {
        int        a = world_map_rings[k], n = world_map_rings[k + 1] - a;
        lv_point_t p[n + 1];
        for (int i = 0; i <= n; i++) {
            const int16_t *v = world_map_pts[a + (i % n)];
            p[i]             = map_draw_project(view, v[1] / 10.0, v[0] / 10.0);
        }
        map_draw_path(canvas, view, p, n + 1, dsc);
    }
}
