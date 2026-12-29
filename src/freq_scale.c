/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Frequency row under the spectrum: the edges of the displayed span and
 *  round reference frequencies in between, lined up with the waterfall.
 */

#include "freq_scale.h"

#include "board.h"
#include "styles.h"
#include "theme.h"
#include "util.h"

#define WIDTH    BOARD_DISP_W
#define LABEL_W  150    /* freq_style width */
#define MAX_REFS 8
#define EDGE_GAP 100    /* no reference this close to an edge label */

static lv_obj_t *edges[2];
static lv_obj_t *refs[MAX_REFS];
static lv_obj_t *lines[MAX_REFS];  /* dashed, down the waterfall */
static lv_point_t line_pts[2];     /* theirs: from the top of the waterfall to lines_bottom */
static lv_coord_t lines_bottom;
static int32_t    ref_x[MAX_REFS], ref_hz[MAX_REFS];  /* the references shown (freq_scale_refs()) */
static int        ref_n;
static int64_t    offset;          /* freq_scale_set_offset() */
static bool       lines_hidden;

/* The satellite's frequencies are wider (freq_scale_set_offset()) */
static lv_coord_t edge_gap(void) {
    if (!offset) return EDGE_GAP;

    lv_coord_t w = lv_txt_get_width("10489.745", 9, lv_obj_get_style_text_font(edges[0], 0), 0, LV_TEXT_FLAG_NONE);

    return 10 + w + w / 2 + 8;
}

static lv_obj_t *make_label(lv_obj_t *parent, lv_coord_t x, lv_coord_t y) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_add_style(l, &freq_style, 0);
    lv_obj_set_pos(l, x, y);
    return l;
}

static void set_freq(lv_obj_t *l, int64_t f, uint32_t color) {
    /* The 384 kHz view can cross zero near the bottom of the tuning range. */
    if (f < 0) {
        lv_label_set_text(l, "");
        return;
    }
    lv_label_set_text_fmt(l, "%i.%03i", (int)(f / 1000000), (int)(f / 1000 % 1000));
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
}

void freq_scale_init(lv_obj_t *parent, lv_coord_t y) {
    edges[0] = make_label(parent, 0, y);
    lv_obj_set_style_text_align(edges[0], LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_pad_left(edges[0], 10, 0);

    edges[1] = make_label(parent, WIDTH - LABEL_W, y);
    lv_obj_set_style_text_align(edges[1], LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_pad_right(edges[1], 10, 0);

    for (int i = 0; i < MAX_REFS; i++) {
        refs[i] = make_label(parent, 0, y);
        lv_obj_add_flag(refs[i], LV_OBJ_FLAG_HIDDEN);
    }
}

void freq_scale_set_width(lv_coord_t w) {
    lv_obj_set_x(edges[1], w - LABEL_W);
}

void freq_scale_foreground(void) {
    lv_obj_move_foreground(edges[0]);
    lv_obj_move_foreground(edges[1]);
}

void freq_scale_set_y(lv_coord_t y) {
    lv_obj_set_y(edges[0], y);
    lv_obj_set_y(edges[1], y);
    for (int i = 0; i < MAX_REFS; i++) {
        lv_obj_set_y(refs[i], y);
    }
}

void freq_scale_lines_init(lv_obj_t *parent, lv_coord_t y, lv_coord_t h) {
    line_pts[1].y = h;
    lines_bottom = y + h;
    for (int i = 0; i < MAX_REFS; i++) {
        lines[i] = lv_line_create(parent);
        lv_line_set_points(lines[i], line_pts, 2);
        lv_obj_set_style_line_color(lines[i], TC(text), 0);
        lv_obj_set_style_line_opa(lines[i], LV_OPA_40, 0);
        lv_obj_set_style_line_width(lines[i], 1, 0);
        lv_obj_set_style_line_dash_width(lines[i], 4, 0);
        lv_obj_set_style_line_dash_gap(lines[i], 4, 0);
        lv_obj_clear_flag(lines[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_y(lines[i], y);
        lv_obj_add_flag(lines[i], LV_OBJ_FLAG_HIDDEN);
    }
}

void freq_scale_lines_set_y(lv_coord_t y) {
    line_pts[1].y = lines_bottom - y;   /* the bottom stays */
    for (int i = 0; i < MAX_REFS; i++) {
        if (lines[i]) {
            lv_obj_set_y(lines[i], y);
            lv_line_set_points(lines[i], line_pts, 2);
        }
    }
}

void freq_scale_set_offset(int64_t hz) {
    offset = hz;
}

int64_t freq_scale_offset(void) {
    return offset;
}

int freq_scale_refs(int32_t *x, int32_t *hz, int max) {
    int n = ref_n < max ? ref_n : max;

    for (int i = 0; i < n; i++) {
        x[i] = ref_x[i];
        hz[i] = ref_hz[i];
    }
    return n;
}

void freq_scale_lines_hide(bool hide) {
    if (hide == lines_hidden) {
        return;
    }
    lines_hidden = hide;
    for (int i = 0; i < MAX_REFS; i++) {
        if (!lines[i]) continue;
        if (hide) lv_obj_add_flag(lines[i], LV_OBJ_FLAG_HIDDEN);
        else if (i < ref_n) lv_obj_clear_flag(lines[i], LV_OBJ_FLAG_HIDDEN);
    }
}

void freq_scale_update(int32_t center, int32_t half_width, uint32_t color) {
    static const int32_t mult[] = {1, 2, 5};
    int64_t              left   = offset + center - half_width;     /* as the labels show it */
    int32_t              span   = 2 * half_width;
    int32_t              step   = 0;
    lv_coord_t           gap    = edge_gap();
    int                  n      = 0;

    set_freq(edges[0], left, color);
    set_freq(edges[1], left + span, color);

    /* Round step (1, 2, 5 x 10^n Hz, at least 1 kHz): at most 7 per span */
    for (int32_t dec = 1000; !step; dec *= 10) {
        for (int i = 0; i < 3 && !step; i++) {
            if (dec * mult[i] * 7 >= span) {
                step = dec * mult[i];
            }
        }
    }

    /* Deck: the edges only, in the spectrum's top corners */
    int64_t first = left < 0 ? 0 : (left / step + 1) * step;
    for (int64_t f = first; f < left + span && n < MAX_REFS && !theme_shape.deck; f += step) {
        lv_coord_t x = (f - left) * WIDTH / span;

        if (x < gap || x > WIDTH - gap) {
            continue;
        }
        set_freq(refs[n], f, color);
        lv_obj_set_x(refs[n], x - LABEL_W / 2);
        lv_obj_clear_flag(refs[n], LV_OBJ_FLAG_HIDDEN);
        if (lines[n]) {
            lv_obj_set_x(lines[n], x);
            if (!lines_hidden) lv_obj_clear_flag(lines[n], LV_OBJ_FLAG_HIDDEN);
        }
        ref_x[n] = x;
        ref_hz[n] = (int32_t)(f - offset);
        n++;
    }
    ref_n = n;
    for (; n < MAX_REFS; n++) {
        lv_obj_add_flag(refs[n], LV_OBJ_FLAG_HIDDEN);
        if (lines[n]) {
            lv_obj_add_flag(lines[n], LV_OBJ_FLAG_HIDDEN);
        }
    }
}
