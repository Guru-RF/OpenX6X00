/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - the MAPS tile's map (field_zone.h)
 *
 *  The picture under the rings is made on a thread: the z13 tiles in view, decoded by libjpeg at 1/8 to 1/1 of their
 *  size (it does the shrinking, fast), put together into one image the size of the map. A zone wider than some 50 km
 *  would take too many tiles: it is drawn without them. The places, the rings and the disc are drawn over it.
 */

#include "field_zone.h"

#include "gui_styles.h"
#include "scheduler.h"
#include "theme.h"
#include "board.h"

#include <math.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jpeglib.h>

#define TILES_DIR   BOARD_DATA "/field/tiles"
#define Z           13
#define TILE        256
#define MAX_TILES   1600        /* more than that in view (some 55 km): no picture under the rings */
#define MAX_PTS     400
#define VIEW_MARGIN 1.12        /* the radius and a little round it */

static lv_obj_t       *zone;
static double          c_lat, c_lon;
static int             r_km, r_inner;
static field_zone_pt_t pts[MAX_PTS];
static int             npts;
static float           done = -1;
static char            caption[64];
static lv_img_dsc_t    bg;          /* the tiles, w x h, or no data */
static bool            bg_none;     /* too wide for the tiles: say so */
static unsigned        gen;         /* the last picture asked for: an older one coming back is dropped */

static double wx(double lon) {
    return (lon + 180.0) / 360.0 * TILE * (double)(1 << Z);
}

static double wy(double lat) {
    double r = lat * M_PI / 180.0;
    return (1.0 - log(tan(r) + 1.0 / cos(r)) / M_PI) / 2.0 * TILE * (double)(1 << Z);
}

/* World pixels at z13 a screen pixel, for the radius to fill the map */
static double scale_of(lv_coord_t w, lv_coord_t h, double lat, int km) {
    double m_px13 = 156543.03 * cos(lat * M_PI / 180) / (1 << Z);   /* metres a z13 pixel */
    double m_px   = km * 1000.0 * VIEW_MARGIN / (LV_MIN(w, h) / 2.0);
    return m_px / m_px13;
}

struct jerr {
    struct jpeg_error_mgr pub;
    jmp_buf               back;
};

static void jerr_exit(j_common_ptr c) {
    longjmp(((struct jerr *)c->err)->back, 1);
}

/* A tile shrunk by libjpeg to about side px (1/8, 1/4, 1/2 or 1/1): RGB, its size in *n; NULL none */
static uint8_t *decode_small(const char *path, int side, int *n) {
    FILE                         *f = fopen(path, "rb");
    struct jpeg_decompress_struct c;
    struct jerr                   e;
    uint8_t                      *out = NULL;

    if (!f) return NULL;
    c.err = jpeg_std_error(&e.pub);
    e.pub.error_exit = jerr_exit;
    if (setjmp(e.back)) {
        jpeg_destroy_decompress(&c);
        fclose(f);
        free(out);
        return NULL;
    }
    jpeg_create_decompress(&c);
    jpeg_stdio_src(&c, f);
    jpeg_read_header(&c, TRUE);
    c.out_color_space = JCS_RGB;
    c.scale_num       = 1;
    c.scale_denom     = side <= 32 ? 8 : side <= 64 ? 4 : side <= 128 ? 2 : 1;
    c.dct_method      = JDCT_IFAST;
    jpeg_start_decompress(&c);
    if (c.output_width != c.output_height || c.output_components != 3) longjmp(e.back, 1);
    *n  = c.output_width;
    out = malloc((size_t)*n * *n * 3);
    if (!out) longjmp(e.back, 1);
    while (c.output_scanline < c.output_height) {
        uint8_t *row = out + (size_t)c.output_scanline * *n * 3;
        jpeg_read_scanlines(&c, &row, 1);
    }
    jpeg_finish_decompress(&c);
    jpeg_destroy_decompress(&c);
    fclose(f);
    return out;
}

typedef struct {
    unsigned gen;
    double   lat, lon;
    int      km;
    lv_coord_t w, h;
    uint8_t *data;              /* BGRA, w x h; NULL: too wide */
} job_t;

static void job_done_cb(void *arg) {
    job_t *j = arg;

    if (j->gen != gen || !zone) {
        free(j->data);
        return;
    }
    free((void *)bg.data);
    memset(&bg, 0, sizeof(bg));
    bg_none = !j->data;
    if (j->data) {
        bg.header.cf = LV_IMG_CF_TRUE_COLOR;
        bg.header.w  = j->w;
        bg.header.h  = j->h;
        bg.data_size = (uint32_t)j->w * j->h * 4;
        bg.data      = j->data;
    }
    lv_obj_invalidate(zone);
}

static void *job_thread(void *arg) {
    job_t *j  = arg;
    double s  = scale_of(j->w, j->h, j->lat, j->km);      /* z13 pixels a screen pixel */
    double ox = wx(j->lon) - j->w / 2.0 * s, oy = wy(j->lat) - j->h / 2.0 * s;
    int    tx0 = (int)floor(ox / TILE), ty0 = (int)floor(oy / TILE);
    int    tx1 = (int)floor((ox + j->w * s) / TILE), ty1 = (int)floor((oy + j->h * s) / TILE);

    j->data = NULL;
    if ((tx1 - tx0 + 1) * (ty1 - ty0 + 1) <= MAX_TILES)
        j->data = calloc((size_t)j->w * j->h, 4);   /* black, then the theme's panel shows through: see draw_cb */
    for (int ty = ty0; j->data && ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            char     path[256];
            int      n;
            int      side = (int)ceil(TILE / s);
            snprintf(path, sizeof(path), TILES_DIR "/%d/%d/%d.jpg", Z, tx, ty);
            uint8_t *t = decode_small(path, side, &n);
            if (!t) continue;
            /* the screen pixels this tile covers, each from its nearest pixel of the shrunk tile */
            int x0 = (int)ceil((tx * TILE - ox) / s), x1 = (int)floor(((tx + 1) * TILE - ox) / s);
            int y0 = (int)ceil((ty * TILE - oy) / s), y1 = (int)floor(((ty + 1) * TILE - oy) / s);
            for (int y = LV_MAX(y0, 0); y <= LV_MIN(y1, j->h - 1); y++)
                for (int x = LV_MAX(x0, 0); x <= LV_MIN(x1, j->w - 1); x++) {
                    int      sx = (int)((ox + x * s - tx * TILE) / TILE * n), sy = (int)((oy + y * s - ty * TILE) / TILE * n);
                    uint8_t *p  = t + ((size_t)LV_CLAMP(0, sy, n - 1) * n + LV_CLAMP(0, sx, n - 1)) * 3;
                    uint8_t *d  = j->data + ((size_t)y * j->w + x) * 4;
                    d[0] = p[2] * 3 / 5;    /* darkened, for the rings and the dots over it */
                    d[1] = p[1] * 3 / 5;
                    d[2] = p[0] * 3 / 5;
                    d[3] = 0xff;
                }
            free(t);
        }
    scheduler_put(job_done_cb, j, sizeof(*j));
    free(j);
    return NULL;
}

static void picture_again(void) {
    pthread_t t;
    job_t    *j = calloc(1, sizeof(*j));

    if (!zone || !j) {
        free(j);
        return;
    }
    lv_obj_update_layout(zone);
    j->gen = ++gen;
    j->lat = c_lat;
    j->lon = c_lon;
    j->km  = r_km;
    j->w   = lv_obj_get_width(zone);
    j->h   = lv_obj_get_height(zone);
    if (pthread_create(&t, NULL, job_thread, j) == 0)
        pthread_detach(t);
    else
        free(j);
}

static void text_box(lv_draw_ctx_t *ctx, lv_coord_t x, lv_coord_t y, const char *s, const lv_font_t *font, lv_color_t col) {
    lv_draw_label_dsc_t t;
    lv_draw_rect_dsc_t  r;
    lv_point_t          sz;

    lv_txt_get_size(&sz, s, font, 0, 0, LV_COORD_MAX, 0);
    lv_area_t a = {x - 4, y - 2, x + sz.x + 3, y + sz.y + 1};
    lv_draw_rect_dsc_init(&r);
    r.bg_color = lv_color_black();
    r.bg_opa   = LV_OPA_60;
    r.radius   = 3;
    lv_draw_rect(ctx, &r, &a);
    lv_draw_label_dsc_init(&t);
    t.font  = font;
    t.color = col;
    a       = (lv_area_t){x, y, x + sz.x, y + sz.y};
    lv_draw_label(ctx, &t, &a, s, NULL);
}

static void ring(lv_draw_ctx_t *ctx, lv_coord_t x, lv_coord_t y, lv_coord_t r, lv_color_t c, int width, bool dashed) {
    lv_draw_arc_dsc_t a;
    lv_point_t        p = {x, y};

    lv_draw_arc_dsc_init(&a);
    a.color = c;
    a.width = width;
    if (!dashed) {
        lv_draw_arc(ctx, &a, &p, r, 0, 360);
        return;
    }
    int n = LV_CLAMP(16, r / 4, 72);    /* dashes some 8 px long */
    for (int i = 0; i < n; i++)
        lv_draw_arc(ctx, &a, &p, r, (uint16_t)(i * 360 / n), (uint16_t)(i * 360 / n + 180 / n));
}

static void disc(lv_draw_ctx_t *ctx, lv_coord_t x, lv_coord_t y, lv_coord_t r, lv_color_t fill, lv_opa_t opa,
                 lv_color_t border, int bw) {
    lv_draw_rect_dsc_t d;
    lv_area_t          a = {x - r, y - r, x + r, y + r};

    lv_draw_rect_dsc_init(&d);
    d.radius       = LV_RADIUS_CIRCLE;
    d.bg_color     = fill;
    d.bg_opa       = opa;
    d.border_color = border;
    d.border_width = bw;
    lv_draw_rect(ctx, &d, &a);
}

static void draw_cb(lv_event_t *e) {
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
    lv_area_t      area;

    lv_obj_get_coords(zone, &area);
    lv_coord_t w = lv_area_get_width(&area), h = lv_area_get_height(&area);
    lv_coord_t cx = area.x1 + w / 2, cy = area.y1 + h / 2;
    double     s = scale_of(w, h, c_lat, r_km);
    lv_color_t teal = lv_color_mix(TC(ok), TC(vfo), LV_OPA_50);

    if (bg.data) {
        lv_draw_img_dsc_t d;
        lv_draw_img_dsc_init(&d);
        lv_draw_img(ctx, &d, &area, &bg);
    }
#define SX(lon) (cx + (lv_coord_t)lround((wx(lon) - wx(c_lon)) / s))
#define SY(lat) (cy + (lv_coord_t)lround((wy(lat) - wy(c_lat)) / s))
    for (int i = 0; i < npts; i++) {
        lv_coord_t x = SX(pts[i].lon), y = SY(pts[i].lat);
        if (x > area.x1 + 3 && x < area.x2 - 3 && y > area.y1 + 3 && y < area.y2 - 3)
            disc(ctx, x, y, 3, pts[i].color, LV_OPA_COVER, lv_color_black(), 1);
    }
    double     m_px = 156543.03 * cos(c_lat * M_PI / 180) / (1 << Z) * s;
    lv_coord_t r    = (lv_coord_t)lround(r_km * 1000.0 / m_px);
    lv_coord_t ri   = (lv_coord_t)lround(r_inner * 1000.0 / m_px);

    if (done >= 0) {    /* nearest first: the part done is about a disc of that share of the area */
        lv_coord_t rd = (lv_coord_t)lround(r * sqrt(LV_MIN(done, 1.0f)));
        disc(ctx, cx, cy, r, lv_color_black(), LV_OPA_40, lv_color_black(), 0);
        if (rd > 0)
            disc(ctx, cx, cy, rd, teal, LV_OPA_20, teal, 2);
    }
    ring(ctx, cx, cy, r, teal, 2, true);
    if (ri > 6 && ri < r)
        ring(ctx, cx, cy, ri, teal, 2, false);
    /* the middle: the crosshair of Field Ops' map */
    lv_color_t         c = TC(vfo_line);
    lv_draw_line_dsc_t l;
    lv_draw_line_dsc_init(&l);
    l.color = c;
    l.width = 3;
    disc(ctx, cx, cy, 9, c, LV_OPA_TRANSP, c, 3);
    lv_point_t a1 = {cx - 16, cy}, a2 = {cx - 6, cy}, b1 = {cx + 6, cy}, b2 = {cx + 16, cy};
    lv_point_t c1 = {cx, cy - 16}, c2 = {cx, cy - 6}, d1 = {cx, cy + 6}, d2 = {cx, cy + 16};
    lv_draw_line(ctx, &l, &a1, &a2);
    lv_draw_line(ctx, &l, &b1, &b2);
    lv_draw_line(ctx, &l, &c1, &c2);
    lv_draw_line(ctx, &l, &d1, &d2);

    char t[32];
    snprintf(t, sizeof(t), "%d km - z13", r_km);
    text_box(ctx, LV_MIN(cx + (lv_coord_t)(r * 0.71) + 4, area.x2 - 100), LV_MAX(cy - (lv_coord_t)(r * 0.71) - 10, area.y1 + 6),
             t, &sony_16, TC(text_value));
    if (ri > 6 && ri < r) {
        snprintf(t, sizeof(t), "%d km - z15", r_inner);
        text_box(ctx, cx + (lv_coord_t)(ri * 0.71) + 4, cy - (lv_coord_t)(ri * 0.71) - 10, t, &sony_16, TC(text_value));
    }
    text_box(ctx, area.x2 - 20, area.y1 + 6, "N", &sony_16, TC(vfo_line));
    if (caption[0])
        text_box(ctx, area.x1 + 8, area.y1 + 6, caption, &sony_16, TC(text_head));
    if (bg_none)
        text_box(ctx, area.x1 + 8, area.y2 - 24, "Too wide to show the tiles on the card", &sony_14, TC(text_dim));
#undef SX
#undef SY
}

static void delete_cb(lv_event_t *e) {
    zone = NULL;
}

lv_obj_t *field_zone_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    zone = lv_obj_create(parent);
    lv_obj_remove_style_all(zone);
    lv_obj_set_pos(zone, x, y);
    lv_obj_set_size(zone, w, h);
    lv_obj_set_style_bg_color(zone, TC(panel), 0);
    lv_obj_set_style_bg_opa(zone, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(zone, 6, 0);
    lv_obj_set_style_clip_corner(zone, true, 0);
    lv_obj_clear_flag(zone, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(zone, draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);
    lv_obj_add_event_cb(zone, delete_cb, LV_EVENT_DELETE, NULL);
    free((void *)bg.data);
    memset(&bg, 0, sizeof(bg));
    bg_none = false;
    npts    = 0;
    done    = -1;
    caption[0] = 0;
    r_km    = 0;
    return zone;
}

void field_zone_gone(void) {
    zone = NULL;
    gen++;
}

void field_zone_set(double lat, double lon, int km, int km_inner) {
    bool again = lat != c_lat || lon != c_lon || km != r_km;    /* r_km is 0 on a new map */

    c_lat   = lat;
    c_lon   = lon;
    r_km    = km > 0 ? km : 1;
    r_inner = km_inner;
    if (!zone) return;
    if (again) {
        free((void *)bg.data);
        memset(&bg, 0, sizeof(bg));
        bg_none = false;
        picture_again();
    }
    lv_obj_invalidate(zone);
}

void field_zone_points(const field_zone_pt_t *p, int n) {
    npts = LV_MIN(n, MAX_PTS);
    memcpy(pts, p, sizeof(*p) * npts);
    if (zone) lv_obj_invalidate(zone);
}

void field_zone_done(float frac) {
    if (frac == done) return;
    done = frac;
    if (zone) lv_obj_invalidate(zone);
}

void field_zone_reload(void) {
    if (zone && r_km)
        picture_again();      /* the old picture stays until the new one is made */
}

void field_zone_caption(const char *text) {
    snprintf(caption, sizeof(caption), "%s", text);
    if (zone) lv_obj_invalidate(zone);
}
