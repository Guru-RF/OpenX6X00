/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - NAVTEX map, see navtex_map.h
 *
 *  A local equirectangular view (the longitudes shrunk by the cosine of the centre's latitude), the land filled
 *  row by row (even-odd) into an image once per view, the places, the points and the scale drawn over it. Zoom 0
 *  fits every point, not closer than MIN_SPAN_KM; 1 and 2 are twice and four times closer, around the point
 *  selected; -1 four times further (WIDE_SPAN_KM at least, WIDE_MAX_KM at most), -2 the region: REGION_SPAN_KM
 *  at least, and the station's own position with the points when it is within REGION_ME_KM, so the coast and its
 *  towns tell where.
 */

#include "navtex_map.h"

#include "navtex/navcoast.h"
#include "gui_styles.h"
#include "theme.h"
#include "i18n.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MIN_SPAN_KM 24.0     /* the narrowest view across, at zoom 0 */
#define WIDE_SPAN_KM 400.0   /* at zoom -1 */
#define WIDE_MAX_KM 2000.0   /* zoom -1 goes no further than this, or 1.5 times the points' own spread */
#define REGION_SPAN_KM 900.0 /* at zoom -2: a country and its neighbours, and half as far again as zoom -1 */
#define REGION_ME_KM 2500.0  /* the station's position joins the region view when that near the points */
#define MARGIN      36       /* the points stay that far inside the edges */
#define KM_DEG      111.32
#define TOP         34       /* the line over the map (navtex_window.c): the points stay under it */

static struct {
    lv_obj_t       *obj;
    lv_coord_t      w, h;
    navtex_map_pt_t pts[NAVTEX_MAP_PTS];
    bool            odd[NAVTEX_MAP_PTS];   /* far from all the others: a garbled figure, left out of view and outline */
    int             n, sel, zoom;
    navtex_map_shape_t shape;
    bool            have_me;
    double          my_lat, my_lon;
    /* the view: centre, degrees of latitude per pixel */
    double          clat, clon, dpp, k;
    lv_color_t     *land;   /* w x h, made for the view below */
    lv_img_dsc_t    img;
    double          land_clat, land_clon, land_dpp;
} m;

/* ------------------------------------------------------------------ the view */

static void view(void)
{
    double la0 = 90, la1 = -90, lo0 = 180, lo1 = -180;

    for (int i = 0; i < m.n; i++) {
        if (m.odd[i]) continue;
        la0 = fmin(la0, m.pts[i].lat);
        la1 = fmax(la1, m.pts[i].lat);
        lo0 = fmin(lo0, m.pts[i].lon);
        lo1 = fmax(lo1, m.pts[i].lon);
    }
    if (!m.n) {   /* nothing: around the station, or the Channel */
        la0 = la1 = m.have_me ? m.my_lat : 50;
        lo0 = lo1 = m.have_me ? m.my_lon : -1;
    }
    double clat = (la0 + la1) / 2, clon = (lo0 + lo1) / 2, k = cos(clat * M_PI / 180);
    double aw = m.w - 2 * MARGIN, ah = m.h - 2 * MARGIN - TOP;
    double dpp = fmax((lo1 - lo0) * k / aw, (la1 - la0) / ah);

    dpp = fmax(dpp, MIN_SPAN_KM / KM_DEG / m.w);
    /* four times further, less when the points already spread far (a garbled one): wide stays below region */
    double wide = fmax(fmin(dpp * 4, fmax(dpp * 1.5, WIDE_MAX_KM / KM_DEG / m.w)), WIDE_SPAN_KM / KM_DEG / m.w);

    if (m.zoom == -1) dpp = wide;
    if (m.zoom == -2) {
        bool me = false;

        if (m.n && m.have_me) {   /* the station's position in it, when near */
            double dy = (m.my_lat - clat) * KM_DEG, dx = (m.my_lon - clon) * KM_DEG * k;

            if (sqrt(dx * dx + dy * dy) < REGION_ME_KM) {
                la0 = fmin(la0, m.my_lat);
                la1 = fmax(la1, m.my_lat);
                lo0 = fmin(lo0, m.my_lon);
                lo1 = fmax(lo1, m.my_lon);
                clat = (la0 + la1) / 2;
                clon = (lo0 + lo1) / 2;
                k = cos(clat * M_PI / 180);
                /* narrow margins: the map is low, the points and the station only need to be inside; 15 pixels
                 * above them, 45 below, clear of the scale */
                dpp = fmax((lo1 - lo0) * k / (m.w - 60), (la1 - la0) / (m.h - TOP - 60));
                me = true;
            }
        }
        dpp = fmax(dpp, fmax(REGION_SPAN_KM / KM_DEG / m.w, wide * 1.5));
        if (me) clat -= 15 * dpp;
    }
    if (m.zoom > 0 && m.sel >= 0 && m.sel < m.n) {
        dpp /= 1 << m.zoom;
        clat = m.pts[m.sel].lat;
        clon = m.pts[m.sel].lon;
        k = cos(clat * M_PI / 180);
    }
    if (m.zoom <= 0) clat += TOP / 2.0 * dpp;   /* centred in what the line leaves */
    m.clat = clat;
    m.clon = clon;
    m.dpp = dpp;
    m.k = k;
}

static void project(double lat, double lon, double *x, double *y)
{
    *x = m.w / 2.0 + (lon - m.clon) * m.k / m.dpp;
    *y = m.h / 2.0 - (lat - m.clat) / m.dpp;
}

/* ------------------------------------------------------------------ the land */

typedef struct {
    float x0, y0, x1, y1;   /* y0 < y1 */
} edge_t;

static int edge_cmp(const void *a, const void *b)
{
    float d = ((const edge_t *)a)->y0 - ((const edge_t *)b)->y0;

    return d < 0 ? -1 : d > 0;
}

static int float_cmp(const void *a, const void *b)
{
    float d = *(const float *)a - *(const float *)b;

    return d < 0 ? -1 : d > 0;
}

static void land_draw(void)
{
    size_t     npx = (size_t)m.w * (size_t)m.h;
    /* the sea a little blue, the land a little warm: from the theme, far enough apart to read at night */
    lv_color_t sea = lv_color_mix(TC(info), TC(panel), LV_OPA_20), ground = lv_color_mix(TC(text_soft), TC(panel), LV_OPA_30);
    edge_t    *E = NULL;
    int        ne = 0, cap = 0;
    double     u = NAVCOAST_UNIT;
    /* the view in the data's units, a little wider */
    double     hw = (m.w / 2.0 + 2) * m.dpp / m.k, hh = (m.h / 2.0 + 2) * m.dpp;
    int        vx0 = (int)floor((m.clon - hw - NAVCOAST_LON0) * u), vx1 = (int)ceil((m.clon + hw - NAVCOAST_LON0) * u);
    int        vy0 = (int)floor((m.clat - hh - NAVCOAST_LAT0) * u), vy1 = (int)ceil((m.clat + hh - NAVCOAST_LAT0) * u);

    if (!m.land) {
        m.land = malloc(npx * sizeof(lv_color_t));
        if (!m.land) return;
    }
    for (size_t i = 0; i < npx; i++) m.land[i] = sea;
    for (int r = 0; r < navcoast_nrings; r++) {
        const navcoast_bbox_t *b = &navcoast_bbox[r];

        if (b->x1 < vx0 || b->x0 > vx1 || b->y1 < vy0 || b->y0 > vy1) continue;
        int    a = navcoast_ring[r], n = navcoast_ring[r + 1] - a;
        double px, py, qx, qy;

        project(NAVCOAST_LAT0 + navcoast_pts[a + n - 1][1] / u, NAVCOAST_LON0 + navcoast_pts[a + n - 1][0] / u, &px, &py);
        for (int i = 0; i < n; i++) {
            project(NAVCOAST_LAT0 + navcoast_pts[a + i][1] / u, NAVCOAST_LON0 + navcoast_pts[a + i][0] / u, &qx, &qy);
            if (py != qy && !(py < 0 && qy < 0) && !(py >= m.h && qy >= m.h)) {
                if (ne == cap) {
                    int     c = cap ? cap * 2 : 4096;
                    edge_t *v = realloc(E, sizeof(edge_t) * (size_t)c);

                    if (!v) goto done;
                    E = v;
                    cap = c;
                }
                /* far off to the side still counts for the crossings: clamped, kept */
                double ax = fmax(-1e5, fmin(1e5, px)), bx = fmax(-1e5, fmin(1e5, qx));

                E[ne++] = py < qy ? (edge_t){(float)ax, (float)py, (float)bx, (float)qy}
                                  : (edge_t){(float)bx, (float)qy, (float)ax, (float)py};
            }
            px = qx;
            py = qy;
        }
    }
    qsort(E, (size_t)ne, sizeof(edge_t), edge_cmp);
    {
        int   *act = malloc(sizeof(int) * (size_t)(ne + 1)), na = 0, next = 0;
        float *xs = malloc(sizeof(float) * (size_t)(ne + 1));

        if (!act || !xs) {
            free(act);
            free(xs);
            goto done;
        }
        for (int y = 0; y < m.h; y++) {
            float yc = y + 0.5f;
            int   nx = 0, k = 0;

            while (next < ne && E[next].y0 <= yc) act[na++] = next++;
            for (int i = 0; i < na; i++) {   /* the edges still crossing this row */
                edge_t *e = &E[act[i]];

                if (e->y1 <= yc) continue;
                act[k++] = act[i];
                if (e->y0 <= yc) xs[nx++] = e->x0 + (yc - e->y0) * (e->x1 - e->x0) / (e->y1 - e->y0);
            }
            na = k;
            if (nx > 1) qsort(xs, (size_t)nx, sizeof(float), float_cmp);
            lv_color_t *row = m.land + (size_t)y * (size_t)m.w;

            for (int i = 0; i + 1 < nx; i += 2) {
                int x0 = (int)ceilf(xs[i] - 0.5f), x1 = (int)ceilf(xs[i + 1] - 0.5f);

                if (x0 < 0) x0 = 0;
                if (x1 > m.w) x1 = m.w;
                for (int x = x0; x < x1; x++) row[x] = ground;
            }
        }
        free(act);
        free(xs);
    }
done:
    free(E);
    m.land_clat = m.clat;
    m.land_clon = m.clon;
    m.land_dpp = m.dpp;
    memset(&m.img, 0, sizeof(m.img));
    m.img.header.cf = LV_IMG_CF_TRUE_COLOR;
    m.img.header.w = m.w;
    m.img.header.h = m.h;
    m.img.data_size = (uint32_t)(npx * sizeof(lv_color_t));
    m.img.data = (const uint8_t *)m.land;
    lv_img_cache_invalidate_src(&m.img);
}

/* ------------------------------------------------------------------ drawing */

static void text_at(lv_draw_ctx_t *ctx, lv_coord_t x, lv_coord_t y, const char *s, const lv_font_t *f, lv_color_t c,
                    lv_text_align_t align, lv_coord_t *w_out)
{
    lv_draw_label_dsc_t d;
    lv_point_t          sz;
    lv_area_t           a;

    lv_draw_label_dsc_init(&d);
    d.font = f;
    d.color = c;
    lv_txt_get_size(&sz, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (align == LV_TEXT_ALIGN_RIGHT) x -= sz.x;
    else if (align == LV_TEXT_ALIGN_CENTER) x -= sz.x / 2;
    a.x1 = x;
    a.y1 = y;
    a.x2 = x + sz.x;
    a.y2 = y + sz.y;
    lv_draw_label(ctx, &d, &a, s, NULL);
    if (w_out) *w_out = sz.x;
}

static void ring(lv_draw_ctx_t *ctx, lv_coord_t x, lv_coord_t y, lv_coord_t r, lv_coord_t wd, lv_color_t c)
{
    lv_draw_arc_dsc_t d;
    lv_point_t        p = {x, y};

    lv_draw_arc_dsc_init(&d);
    d.color = c;
    d.width = wd;
    lv_draw_arc(ctx, &d, &p, (uint16_t)r, 0, 360);
}

static void dot(lv_draw_ctx_t *ctx, lv_coord_t x, lv_coord_t y, lv_coord_t r, lv_color_t c)
{
    lv_draw_rect_dsc_t d;
    lv_area_t          a = {x - r, y - r, x + r, y + r};

    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(ctx, &d, &a);
}

typedef struct {
    lv_coord_t x0, y0, x1, y1;
} box_t;

static bool clear_of(const box_t *b, const box_t *taken, int n)
{
    for (int i = 0; i < n; i++)
        if (!(b->x1 < taken[i].x0 || b->x0 > taken[i].x1 || b->y1 < taken[i].y0 || b->y0 > taken[i].y1)) return false;
    return true;
}

#define NAVTEX_MAP_CAND 400

static bool latin1(const char *s)
{
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if (*p >= 0xC4) return false;   /* UTF-8 past U+00FF */
    return true;
}

static int place_cmp(const void *a, const void *b)
{
    const navcoast_place_t *p = &navcoast_places[*(const int *)a], *q = &navcoast_places[*(const int *)b];

    if (p->rank != q->rank) return p->rank - q->rank;
    double dp = hypot((p->lon - m.clon) * m.k, p->lat - m.clat), dq = hypot((q->lon - m.clon) * m.k, q->lat - m.clat);

    return dp < dq ? -1 : dp > dq;
}

/* An area's light fill, row by row (even-odd), whatever its shape: lv_draw_polygon only knows convex ones and
 * never returns on others (an area of 10 points, 01/01) */
static void fill_area(lv_draw_ctx_t *ctx, const lv_point_t *Q, int cnt, lv_color_t c, lv_opa_t opa)
{
    const lv_area_t   *clip = ctx->clip_area;
    lv_draw_rect_dsc_t f;
    lv_coord_t         y0 = LV_COORD_MAX, y1 = LV_COORD_MIN;

    for (int j = 0; j < cnt; j++) {
        y0 = LV_MIN(y0, Q[j].y);
        y1 = LV_MAX(y1, Q[j].y);
    }
    y0 = LV_MAX(y0, clip->y1);
    y1 = LV_MIN(y1, clip->y2);
    lv_draw_rect_dsc_init(&f);
    f.bg_color = c;
    f.bg_opa = opa;
    for (lv_coord_t y = y0; y <= y1; y++) {
        double yc = y + 0.5, xs[NAVTEX_MAP_PTS];
        int    nx = 0;

        for (int j = 0; j < cnt; j++) {
            const lv_point_t *a = &Q[j], *b = &Q[(j + 1) % cnt];

            if ((a->y <= yc) != (b->y <= yc)) xs[nx++] = a->x + (yc - a->y) * (b->x - a->x) / (double)(b->y - a->y);
        }
        for (int i = 1; i < nx; i++)   /* a handful: insertion */
            for (int k = i; k > 0 && xs[k - 1] > xs[k]; k--) {
                double t = xs[k];

                xs[k] = xs[k - 1];
                xs[k - 1] = t;
            }
        for (int i = 0; i + 1 < nx; i += 2) {
            lv_area_t r = {(lv_coord_t)ceil(xs[i] - 0.5), y, (lv_coord_t)ceil(xs[i + 1] - 0.5) - 1, y};

            if (r.x2 >= r.x1) lv_draw_rect(ctx, &f, &r);
        }
    }
}

static void draw_cb(lv_event_t *e)
{
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
    lv_area_t      area;
    box_t          taken[NAVTEX_MAP_PTS + 40];
    int            nt = 0;
    char           s[48];

    lv_obj_get_coords(m.obj, &area);
    view();
    if (!m.land || m.land_clat != m.clat || m.land_clon != m.clon || m.land_dpp != m.dpp) land_draw();
    if (m.land) {
        lv_draw_img_dsc_t d;

        lv_draw_img_dsc_init(&d);
        lv_draw_img(ctx, &d, &area, &m.img);
    }
    /* the points, their boxes first so the places keep clear of them */
    lv_point_t P[NAVTEX_MAP_PTS];

    for (int i = 0; i < m.n; i++) {
        double x, y;

        project(m.pts[i].lat, m.pts[i].lon, &x, &y);
        P[i].x = (lv_coord_t)lround(x);
        P[i].y = (lv_coord_t)lround(y);
        taken[nt++] = (box_t){P[i].x - 12, P[i].y - 12, P[i].x + (m.zoom < 0 && i != m.sel ? 12 : 70), P[i].y + 12};
    }
    /* the outlines: each group of points in order, an area closed over a light fill */
    for (int i0 = 0; m.shape != NAVTEX_MAP_DOTS && i0 < m.n;) {
        int i1 = i0;

        while (i1 + 1 < m.n && m.pts[i1 + 1].group == m.pts[i0].group) i1++;
        int        cnt = 0;
        lv_point_t Q[NAVTEX_MAP_PTS];

        for (int j = i0; j <= i1; j++)
            if (!m.odd[j]) Q[cnt++] = (lv_point_t){area.x1 + P[j].x, area.y1 + P[j].y};
        bool area_ = m.shape == NAVTEX_MAP_AREA && cnt >= 3;
        if (area_) fill_area(ctx, Q, cnt, TC(warn), LV_OPA_20);
        if (cnt >= 2) {
            lv_draw_line_dsc_t d;

            lv_draw_line_dsc_init(&d);
            d.color = TC(warn);
            d.width = 2;
            for (int j = 0; j + 1 < cnt + (area_ ? 1 : 0); j++) lv_draw_line(ctx, &d, &Q[j], &Q[(j + 1) % cnt]);
        }
        i0 = i1 + 1;
    }
    /* the station's own position, when in view */
    if (m.have_me) {
        double x, y;

        project(m.my_lat, m.my_lon, &x, &y);
        if (x > 8 && x < m.w - 8 && y > TOP + 8 && y < m.h - 8) {
            lv_coord_t         X = area.x1 + (lv_coord_t)lround(x), Y = area.y1 + (lv_coord_t)lround(y);
            lv_draw_rect_dsc_t d;
            lv_area_t          a = {X - 6, Y - 6, X + 6, Y + 6};

            lv_draw_rect_dsc_init(&d);
            d.bg_color = TC(ok);
            d.border_color = TC(text);
            d.border_width = 2;
            d.radius = 2;
            lv_draw_rect(ctx, &d, &a);
            text_at(ctx, X + 10, Y - 10, _("you"), &sony_16, TC(ok), LV_TEXT_ALIGN_LEFT, NULL);
            taken[nt++] = (box_t){(lv_coord_t)x - 8, (lv_coord_t)y - 12, (lv_coord_t)x + 50, (lv_coord_t)y + 10};
        }
    }
    taken[nt++] = (box_t){m.w - 24 - (lv_coord_t)lround(m.w / 4.0) * 3 / 2, m.h - 40, m.w, m.h};   /* the scale, up to 1.5 times a quarter */
    /* places: the biggest first, those that fit; fewer when far out */
    {
        int    shown = 0, max = 8, rank = m.dpp > 0.06 ? 4 : m.dpp > 0.02 ? 6 : m.dpp > 0.005 ? 8 : 10;
        double lat0 = m.clat - m.h / 2.0 * m.dpp, lat1 = m.clat + m.h / 2.0 * m.dpp;
        double hw = m.w / 2.0 * m.dpp / m.k;

        /* in view, the biggest first and, among equals, the nearest the centre: the towns around the points, not
         * the far corners */
        static int cand[NAVTEX_MAP_CAND];
        int        nc = 0;

        if (m.zoom < 0) max = 12;
        for (int i = 0; i < navcoast_nplaces && nc < NAVTEX_MAP_CAND; i++) {
            const navcoast_place_t *p = &navcoast_places[i];

            if (p->rank > rank || p->lat < lat0 || p->lat > lat1 || p->lon < m.clon - hw || p->lon > m.clon + hw) continue;
            if (!latin1(p->name)) continue;   /* the font has Latin-1 only: no "Iași" with a box */
            cand[nc++] = i;
        }
        qsort(cand, (size_t)nc, sizeof(cand[0]), place_cmp);
        for (int c = 0; c < nc && shown < max; c++) {
            const navcoast_place_t *p = &navcoast_places[cand[c]];
            double                  x, y;
            lv_point_t              sz;

            project(p->lat, p->lon, &x, &y);
            lv_txt_get_size(&sz, p->name, &sony_16, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            box_t b = {(lv_coord_t)x - sz.x / 2 - 4, (lv_coord_t)y - sz.y - 6, (lv_coord_t)x + sz.x / 2 + 4, (lv_coord_t)y + 4};

            if (b.x0 < 4 || b.x1 > m.w - 4 || b.y0 < TOP + 4 || b.y1 > m.h - 4 || !clear_of(&b, taken, nt)) continue;
            taken[nt++] = b;
            dot(ctx, area.x1 + (lv_coord_t)x, area.y1 + (lv_coord_t)y, 2, TC(text_soft));
            text_at(ctx, area.x1 + (lv_coord_t)x, area.y1 + b.y0 + 2, p->name, &sony_16, TC(text_soft), LV_TEXT_ALIGN_CENTER, NULL);
            shown++;
        }
    }
    for (int j = 0; j <= m.n; j++) {   /* the selected one last, over the others */
        int i = j < m.n ? j : m.sel;

        if (i < 0 || i >= m.n || (j < m.n && i == m.sel)) continue;
        lv_coord_t x = area.x1 + P[i].x, y = area.y1 + P[i].y;
        bool       sel = i == m.sel;

        if (P[i].x < -20 || P[i].x > m.w + 20 || P[i].y < -20 || P[i].y > m.h + 20) continue;
        if (sel) ring(ctx, x, y, 15, 3, TC(warn));
        lv_color_t c = m.odd[i] ? TC(text_dim) : m.pts[i].color;

        ring(ctx, x, y, 8, 3, c);
        dot(ctx, x, y, 3, m.odd[i] ? TC(text_dim) : TC(text));
        if (m.zoom < 0 && !sel) continue;   /* far out the points crowd: the selected one's label only */
        if (m.pts[i].name[0]) snprintf(s, sizeof(s), "%s%s", m.pts[i].name, m.odd[i] ? " ?" : "");
        else snprintf(s, sizeof(s), "%d%s", i + 1, m.odd[i] ? " ?" : "");
        text_at(ctx, x + (sel ? 19 : 12), y - 11, s, &sony_18, sel ? TC(warn) : c, LV_TEXT_ALIGN_LEFT, NULL);
    }
    /* the scale, a round length near a quarter of the width */
    {
        double             km = m.w / 4.0 * m.dpp * KM_DEG, nice = 1;
        static const double steps[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000};
        lv_draw_line_dsc_t d;

        for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
            if (fabs(steps[i] - km) < fabs(nice - km)) nice = steps[i];
        lv_coord_t len = (lv_coord_t)lround(nice / KM_DEG / m.dpp);
        lv_point_t a = {area.x2 - 18 - len, area.y2 - 12}, b = {area.x2 - 18, area.y2 - 12};

        lv_draw_line_dsc_init(&d);
        d.color = TC(text);
        d.width = 2;
        lv_draw_line(ctx, &d, &a, &b);
        snprintf(s, sizeof(s), "%g km", nice);
        text_at(ctx, a.x, area.y2 - 36, s, &sony_16, TC(text), LV_TEXT_ALIGN_LEFT, NULL);
    }
}

static void delete_cb(lv_event_t *e)
{
    (void)e;
    navtex_map_gone();
}

lv_obj_t *navtex_map_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h)
{
    if (m.obj) lv_obj_del(m.obj);
    m.obj = lv_obj_create(parent);
    lv_obj_remove_style_all(m.obj);
    lv_obj_set_pos(m.obj, x, y);
    lv_obj_set_size(m.obj, w, h);
    lv_obj_clear_flag(m.obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(m.obj, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(m.obj, delete_cb, LV_EVENT_DELETE, NULL);
    if (m.w != w || m.h != h) {
        free(m.land);
        m.land = NULL;
    }
    m.w = w;
    m.h = h;
    m.land_dpp = 0;
    return m.obj;
}

void navtex_map_gone(void)
{
    m.obj = NULL;
    free(m.land);
    m.land = NULL;
    m.land_dpp = 0;
}

static int dbl_cmp(const void *a, const void *b)
{
    double d = *(const double *)a - *(const double *)b;

    return d < 0 ? -1 : d > 0;
}

/* The odd ones out: from four points, one more than 300 km and five times the median distance from the points'
 * median (a figure garbled by the reception, 31 N among points at 42 N); fewer than a third of them */
static void odd_points(void)
{
    double la[NAVTEX_MAP_PTS], lo[NAVTEX_MAP_PTS], d[NAVTEX_MAP_PTS], ds[NAVTEX_MAP_PTS];
    int    n = m.n, nodd = 0;

    memset(m.odd, 0, sizeof(m.odd));
    if (n < 4) return;
    for (int i = 0; i < n; i++) {
        la[i] = m.pts[i].lat;
        lo[i] = m.pts[i].lon;
    }
    qsort(la, (size_t)n, sizeof(double), dbl_cmp);
    qsort(lo, (size_t)n, sizeof(double), dbl_cmp);
    double mla = la[n / 2], mlo = lo[n / 2], k = cos(mla * M_PI / 180);

    for (int i = 0; i < n; i++) ds[i] = d[i] = hypot(m.pts[i].lat - mla, (m.pts[i].lon - mlo) * k) * KM_DEG;
    qsort(ds, (size_t)n, sizeof(double), dbl_cmp);
    double lim = fmax(300, 5 * ds[n / 2]);

    for (int i = 0; i < n; i++) nodd += d[i] > lim;
    if (nodd * 3 >= n) return;
    for (int i = 0; i < n; i++) m.odd[i] = d[i] > lim;
}

bool navtex_map_odd(int i) { return i >= 0 && i < m.n && m.odd[i]; }

void navtex_map_points(const navtex_map_pt_t *pts, int n, bool have_me, double my_lat, double my_lon)
{
    if (n > NAVTEX_MAP_PTS) n = NAVTEX_MAP_PTS;
    memcpy(m.pts, pts, sizeof(*pts) * (size_t)(n > 0 ? n : 0));
    m.n = n > 0 ? n : 0;
    odd_points();
    m.have_me = have_me;
    m.my_lat = my_lat;
    m.my_lon = my_lon;
    m.sel = m.n ? 0 : -1;
    m.zoom = 0;
    m.shape = NAVTEX_MAP_DOTS;
    if (m.obj) lv_obj_invalidate(m.obj);
}

void navtex_map_select(int i)
{
    m.sel = i >= 0 && i < m.n ? i : -1;
    if (m.obj) lv_obj_invalidate(m.obj);
}

int navtex_map_selected(void) { return m.sel; }

void navtex_map_zoom(int d)
{
    int z = m.zoom + d;

    if (z < NAVTEX_MAP_ZOOM_MIN) z = NAVTEX_MAP_ZOOM_MIN;
    if (z > NAVTEX_MAP_ZOOMS - 1) z = NAVTEX_MAP_ZOOMS - 1;
    if (z == m.zoom) return;
    m.zoom = z;
    if (m.obj) lv_obj_invalidate(m.obj);
}

int navtex_map_zoom_level(void) { return m.zoom; }

void navtex_map_shape(navtex_map_shape_t shape)
{
    m.shape = shape;
    if (m.obj) lv_obj_invalidate(m.obj);
}
