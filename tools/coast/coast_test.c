/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Run in an empty temporary DATA directory. No radio, display or network. */
#include "map_draw.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static map_view_t view;
static uint32_t   hash;
static int        points;
static bool       texel, ijsselmeer, fiji_west, fiji_east;

void lv_canvas_draw_line(lv_obj_t *canvas, const lv_point_t *p, uint32_t n, const lv_draw_line_dsc_t *dsc) {
    (void)canvas;
    (void)dsc;
    assert(n >= 2);
    hash = 31 * hash + n;
    for (unsigned i = 0; i < n; i++) {
        hash = 31 * hash + p[i].x;
        hash = 31 * hash + p[i].y;
        if (p[i].x >= 0 && p[i].x < view.w && p[i].y >= 0 && p[i].y < view.h) points++;
        if (!i) continue;
        assert(abs(p[i].x - p[i - 1].x) <= view.w * view.z / 2);
        /* Segments at x16. Texel (4.74,53.09) to (4.71,53.04) and
         * IJsselmeer (5.87,52.56) to (5.87,52.49). */
        if (p[i - 1].x == 376 && p[i - 1].y == 112 && p[i].x == 375 && p[i].y == 113) texel = true;
        if (p[i - 1].x == 414 && p[i - 1].y == 130 && p[i].x == 414 && p[i].y == 132) ijsselmeer = true;
        /* Separate coastlines on the two sides of longitude 180. */
        if (p[i - 1].x == 385 && p[i - 1].y == 154 && p[i].x == 379 && p[i].y == 156) fiji_west = true;
        if (p[i - 1].x == 385 && p[i - 1].y == 182 && p[i].x == 386 && p[i].y == 180) fiji_east = true;
    }
}

static uint32_t draw(int z) {
    view = map_geo_zoom(771, 300, z, 52, 5);
    hash = points = 0;
    texel = ijsselmeer = false;
    map_draw_coast(NULL, &view, NULL);
    return hash;
}

int main(void) {
    /* Hash of each line length and every projected x,y in order from the
     * original js8_map.c coastlines() at de971166, same view and zoom. */
    assert(draw(16) == 0x0cd18e5e && points == 43);
    int coarse = points;
    assert(symlink("../../coast50.bin", "coast50.bin") == 0);
    assert(draw(1) == 0x15b8bfde);
    assert(draw(2) == 0xec04c06b);
    draw(4);
    assert(points > 250);
    draw(16);
    assert(texel && ijsselmeer && points > coarse);
    printf("x16 visible points: 110m %d, 50m %d\n", coarse, points);

    view = map_geo_zoom(771, 300, 16, -16, 180);
    fiji_west = fiji_east = false;
    map_draw_coast(NULL, &view, NULL);
    assert(fiji_west && fiji_east);

    assert(unlink("coast50.bin") == 0);
    assert(draw(16) == 0x0cd18e5e);
    /* One valid segment followed by a broken count. No partial strokes. */
    const unsigned char broken[] = {'N', 'E', '5', '0', 12, 0, 0, 0, 2, 0, 0, 2, 80, 20, 1, 2, 81, 20, 255, 255};
    FILE *f = fopen("coast50.bin", "wb");
    assert(f && fwrite(broken, 1, sizeof(broken), f) == sizeof(broken));
    assert(fclose(f) == 0);
    assert(draw(16) == 0x0cd18e5e);
    assert(truncate("coast50.bin", sizeof(broken) - 2) == 0);
    assert(draw(16) == 0x0cd18e5e);
    puts("coastlines ok");
    return 0;
}
