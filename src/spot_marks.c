/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "spot_marks.h"
#include "band_plan.h"
#include "calling_marks.h"
#include "custom_markers.h"
#include "birdie.h"

#include "board.h"
#include "cluster/client.h"
#include "cluster_column.h"
#include "dxcc.h"
#include "flags.h"
#include "cfg/cfg_api.h"
#include "styles.h"
#include "theme.h"
#include "fonts/font_select.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WIDTH    BOARD_DISP_W
#define ROWS     2
#define ROW_H    (SPOT_MARKS_H / ROWS)
#define SPOT_LIMIT 24
#define POOL     (SPOT_LIMIT + MARKER_LIMIT)
#define GAP      6      /* between labels of a row */
#define LINE_W   4      /* the line from a call to its frequency */
#define SPOT_COLOR theme_hex(TC_spot)
/* line height 17: fits ROW_H; VISION: the size of the other themes, its bigger one ran the two rows into each other */
#define SPOT_FONT  (*(theme_shape.vision ? font_down(&sony_22, VISION_FONT_STEPS) : &sony_22))

typedef struct {
    lv_obj_t *label;
    lv_obj_t *line;
} mark_t;

#define BIRDIE_POOL 24      /* the birdies' ticks at the top of the waterfall */
#define BIRDIE_H    9
static lv_obj_t      *bticks[BIRDIE_POOL];
static mark_t         marks[POOL];
static int32_t        shown_hz[SPOT_LIMIT];   /* the spots drawn now, for the tuning snap */
static int            shown_n;
static bool           ready;
static lv_coord_t     line_y0, tag_y0;
static int32_t        span_center, span_half;
static cluster_spot_t spots[CLUSTER_MAX_SPOTS];
static int            spots_n;
static uint32_t       spots_gen;
static uint16_t       last_min = 0xFFFF;
static uint32_t       last_fgen;

static int            last_calling_plan;
static int            last_custom_region;
static uint32_t       last_plan_gen;

/* band_plan_now() returns the resolved plan even in Auto. Zero means
 * the ordinary DX display. Keep the class, not just its region. */
static int calling_plan(void) {
    if (!param_i_get(cfg_call_marks)) return 0;
    int plan = band_plan_now();
    return plan >= BP_PLAN_R1 && plan < BP_PLAN_COUNT ? plan : 0;
}

static bool mark_in_plan(const calling_mark_t *mark, int plan) {
    switch (plan) {
        case BP_PLAN_R1: return (mark->plans & CM_R1) != 0;
        case BP_PLAN_R2: return (mark->plans & CM_R2) != 0;
        case BP_PLAN_R3: return (mark->plans & CM_R3) != 0;
        case BP_PLAN_US_EXTRA:
        case BP_PLAN_US_ADVANCED:
        case BP_PLAN_US_GENERAL:
        case BP_PLAN_US_TECH: {
            if (!(mark->plans & CM_US)) return false;
            /* The active US plan accounts for class and location, including
             * the additional 40 m phone window. Never infer class from the VFO. */
            int type = band_plan_type(mark->hz);
            switch (mark->kind) {
                case CM_CW:    return type == BP_CW || type == BP_ALL;
                case CM_PHONE: return type == BP_ALL;
                case CM_DATA:
                    if (type == BP_DIG || type == BP_ALL) return true;
                    /* The strip labels these two FT4 dials CW. US data
                     * privileges extend past its preferred data windows
                     * (47 CFR 97.305(c), 97.307(f)(9)). Technician has
                     * data on 10 m, but only CW on 15 m. */
                    if (type != BP_CW) return false;
                    return mark->hz == 28180000 ||
                           (mark->hz == 21140000 && plan != BP_PLAN_US_TECH);
                default: return false;
            }
        }
        default: return false;
    }
}

const char *spot_marks_next_calling(int plan, unsigned *cursor, int32_t *hz) {
    while (*cursor < CALLING_MARK_COUNT) {
        const calling_mark_t *mark = &calling_marks[(*cursor)++];
        if (mark_in_plan(mark, plan)) {
            *hz = mark->hz;
            return mark->label;
        }
    }
    return NULL;
}

static uint16_t utc_now_min(void) {
    time_t    now = time(NULL);
    struct tm tm;

    gmtime_r(&now, &tm);
    return (uint16_t)(tm.tm_hour * 60 + tm.tm_min);
}

/* Match the label outline drawn by outline_cb. Outdoor has a white panel,
 * Outdoor-Negative a dark one. Keep the saved colour indices in both. */
static const uint32_t *marker_palette(void) {
    /* Yellow, green, orange, pink, blue, white. */
    static const uint32_t on_dark[MARKER_COLOURS] = {
        0xffdf42, 0x58ed91, 0xff983d, 0xff83c5, 0x79baff, 0xffffff
    };
    static const uint32_t on_light[MARKER_COLOURS] = {
        0x594600, 0x00522a, 0x772e00, 0x7d144c, 0x003e83, 0x1b2530
    };
    uint32_t bg = theme_hex(TC_panel);
    unsigned luma = 299 * ((bg >> 16) & 255) + 587 * ((bg >> 8) & 255) + 114 * (bg & 255);
    return luma >= 128000 ? on_light : on_dark;
}

static void redraw(void) {
    int      n = 0;
    lv_coord_t end[ROWS][POOL];
    lv_coord_t start[ROWS][POOL];
    int      cnt[ROWS] = {0};
    int32_t  left = span_center - span_half;
    uint16_t now  = utc_now_min();
    const cluster_filter_t *flt = cluster_filter();
    lv_area_t col;
    /* The cluster column covers the calls' rows on the right: calls keep out of it */
    bool      has_col = cluster_column_area(&col) && tag_y0 + ROWS * ROW_H > col.y1;

    last_fgen = flt->gen;

    int  plan    = calling_plan();
    bool calling = plan != 0;
    last_calling_plan = plan;
    last_plan_gen = band_plan_gen();
    const custom_marker_list_t *list = param_i_get(cfg_custom_marks) ? custom_markers_current() : NULL;
    int own = list ? (int)list->count : 0;
    last_custom_region = own ? band_plan_region() : 0;
    int other = calling ? CALLING_MARK_COUNT : (param_i_get(cfg_cluster_spots_wf) ? spots_n : 0);
    shown_n = 0;
    if (span_half > 0) {
        /* Personal labels first. A matching frequency gets one tick. Only
         * DX spots that survive layout can enter the tuning snap list. */
        const uint32_t *colours = marker_palette();
        int32_t personal[MARKER_LIMIT];
        int used = 0;
        int count = own + other;
        for (int i = 0; i < count && n < POOL; i++) {
            const custom_marker_t *user = i < own ? &list->rows[i] : NULL;
            const calling_mark_t *ref = !user && calling ? &calling_marks[i - own] : NULL;
            const cluster_spot_t *s = !user && !calling ? &spots[count - i - 1] : NULL;
            int32_t     hz   = user ? user->hz : ref ? ref->hz : s->freq_hz;
            const char *text = user ? user->name : ref ? ref->label : s->dx;
            int64_t     off  = (int64_t)hz - left;
            int64_t     span = 2 * (int64_t)span_half;
            if (off < 0 || off >= span) continue;
            if (user) {
                if (user->region && user->region != last_custom_region) continue;
                personal[used++] = hz;
            } else {
                /* Personal ticks do not consume the DX/calling mark budget. */
                if (n - used >= SPOT_LIMIT) break;
                int k = 0;
                while (k < used && personal[k] != hz) k++;
                if (k < used) continue;
                if (ref ? !mark_in_plan(ref, plan) : !cluster_filter_pass(flt, s, now)) continue;
            }
            lv_coord_t x = (lv_coord_t)(off * WIDTH / span);
            lv_coord_t w = lv_txt_get_width(text, strlen(text), &SPOT_FONT, 0, LV_TEXT_FLAG_NONE) + 4;
            lv_coord_t lx = x + w > WIDTH ? x - w + 1 : x;
            int        row;

            bool     alert = s && cluster_alert_match(flt, s) >= 0;
            uint32_t color = user && !theme_shape.mono ? colours[user->colour] :
                             alert ? theme_hex(TC_alert) : SPOT_COLOR;

            if (has_col && lx + w > col.x1) {
                if (x < col.x1) {
                    lx = x - w + 1;     /* ends at its frequency, left of the column */
                } else {
                    /* Under the column (which lists it): only the tick down to the column top */
                    mark_t *m = &marks[n++];

                    lv_obj_add_flag(m->label, LV_OBJ_FLAG_HIDDEN);
                    if (s) shown_hz[shown_n++] = hz;
                    lv_obj_set_pos(m->line, x - LINE_W / 2, line_y0);
                    lv_obj_set_height(m->line, LV_MAX(col.y1 - line_y0, 1));
                    lv_obj_set_style_bg_color(m->line, lv_color_hex(color), 0);
                    lv_obj_clear_flag(m->line, LV_OBJ_FLAG_HIDDEN);
                    continue;
                }
            }

            /* At a crowded reference (e.g. FT8/FT4), try the other
             * side of the tick as well. Keep clear of the cluster column. */
            int bound = has_col ? col.x1 : WIDTH;
            row = ROWS;
            for (int side = 0; side < (s ? 1 : 2) && row == ROWS; side++) {
                if (side) lx = x - w + 1;
                if (lx < 0 || lx + w > bound) continue;
                for (row = 0; row < ROWS; row++) {
                    int k;
                    for (k = 0; k < cnt[row]; k++) {
                        if (lx < end[row][k] + GAP && lx + w + GAP > start[row][k]) break;
                    }
                    if (k == cnt[row]) break;
                }
            }
            if (row == ROWS) {
                if (!s) {
                    /* Keep the frequency tick if neither label position fits. */
                    mark_t *m = &marks[n++];
                    lv_obj_add_flag(m->label, LV_OBJ_FLAG_HIDDEN);
                    lv_obj_set_pos(m->line, x - LINE_W / 2, line_y0);
                    lv_obj_set_height(m->line, LV_MAX(tag_y0 - line_y0, 1));
                    lv_obj_set_style_bg_color(m->line, lv_color_hex(color), 0);
                    lv_obj_clear_flag(m->line, LV_OBJ_FLAG_HIDDEN);
                }
                continue;
            }
            start[row][cnt[row]] = lx;
            end[row][cnt[row]++] = lx + w;

            /* Cyan on the waterfall; an alert call stays pink */
            mark_t  *m     = &marks[n++];

            (lv_label_set_text)(m->label, text);    /* user labels and DX calls bypass i18n_hook.h */
            lv_obj_set_pos(m->label, lx, tag_y0 + row * ROW_H);
            lv_obj_set_style_text_color(m->label, lv_color_hex(color), 0);
            if (theme_shape.mono) {     /* 1bit: an alert call inverted, not in its own colour */
                lv_obj_set_style_bg_color(m->label, TC(text), 0);
                lv_obj_set_style_bg_opa(m->label, alert ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
            }
            lv_obj_clear_flag(m->label, LV_OBJ_FLAG_HIDDEN);

            if (s) shown_hz[shown_n++] = hz;
            /* From the frequency on the top bar down to its call, either row */
            lv_obj_set_pos(m->line, x - LINE_W / 2, line_y0);
            lv_obj_set_height(m->line, tag_y0 + row * ROW_H - line_y0 + 2);
            lv_obj_set_style_bg_color(m->line, lv_color_hex(color), 0);
            lv_obj_clear_flag(m->line, LV_OBJ_FLAG_HIDDEN);
        }
    }
    for (; n < POOL; n++) {
        lv_obj_add_flag(marks[n].label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(marks[n].line, LV_OBJ_FLAG_HIDDEN);
    }

    /* The birdies in the span: short ticks in the error colour, no tag */
    int b = 0;
    if (span_half > 0 && param_i_get(cfg_birdie_marks) > 0) {
        for (int i = 0; i < birdie_count() && b < BIRDIE_POOL; i++) {
            int64_t dx = (int64_t)(birdie_at(i) - left) * WIDTH / (2 * span_half);
            if (dx < 0 || dx >= WIDTH) continue;
            lv_obj_set_pos(bticks[b], (lv_coord_t)dx - LINE_W / 2, line_y0);
            lv_obj_set_style_bg_color(bticks[b], TC(err), 0);
            lv_obj_clear_flag(bticks[b], LV_OBJ_FLAG_HIDDEN);
            b++;
        }
    }
    for (; b < BIRDIE_POOL; b++) lv_obj_add_flag(bticks[b], LV_OBJ_FLAG_HIDDEN);
}

/* 1 Hz: new spots or a new minute (the colours age) */
static void timer_cb(lv_timer_t *t) {
    int      n   = cluster_client_snapshot(spots, CLUSTER_MAX_SPOTS, &spots_gen);
    uint16_t min = utc_now_min();
    /* Both Auto and the location used by a US preset can change while
     * the dial is stationary. A filtered-out mark must disappear too. */
    int      plan = calling_plan();
    bool     changed = plan != last_calling_plan ||
                       (last_custom_region && band_plan_region() != last_custom_region) ||
                       (plan && band_plan_gen() != last_plan_gen) ||
                       (!plan && (n >= 0 || min != last_min || cluster_filter()->gen != last_fgen));

    if (n >= 0) {
        spots_n = n;
    }
    if (changed) {
        last_min = min;
        redraw();
    }
}

/* The call drawn 1 px around in the panel colour (black, white in Outdoor) before the label
 * draws it in colour */
static void outline_cb(lv_event_t *e) {
    static const int8_t off[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
    lv_obj_t           *l = lv_event_get_target(e);
    lv_draw_label_dsc_t dsc;
    lv_area_t           a;

    if (lv_event_get_code(e) == LV_EVENT_REFR_EXT_DRAW_SIZE) {
        lv_event_set_ext_draw_size(e, 1);
        return;
    }
    if (lv_event_get_code(e) != LV_EVENT_DRAW_MAIN_BEGIN) {
        return;
    }
    lv_draw_label_dsc_init(&dsc);
    lv_obj_init_draw_label_dsc(l, LV_PART_MAIN, &dsc);
    dsc.color = TC(panel);
    for (int i = 0; i < 8; i++) {
        lv_obj_get_content_coords(l, &a);
        lv_area_move(&a, off[i][0], off[i][1]);
        (lv_draw_label)(lv_event_get_draw_ctx(e), &dsc, &a, lv_label_get_text(l), NULL);
    }
}

void spot_marks_layout(lv_coord_t line_y, lv_coord_t tag_y) {
    line_y0 = line_y;
    tag_y0  = tag_y;
    if (ready) {
        redraw();
    }
}

void spot_marks_init(lv_obj_t *parent, lv_coord_t line_y, lv_coord_t tag_y) {
    line_y0 = line_y;
    tag_y0  = tag_y;

    /* All the lines first: every call is drawn over the lines that cross its row */
    for (int i = 0; i < POOL; i++) {
        lv_obj_t *l = lv_obj_create(parent);
        lv_obj_remove_style_all(l);
        lv_obj_set_width(l, LINE_W);
        lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
        lv_obj_clear_flag(l, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
        marks[i].line = l;
    }
    for (int i = 0; i < BIRDIE_POOL; i++) {
        lv_obj_t *t = lv_obj_create(parent);
        lv_obj_remove_style_all(t);
        lv_obj_set_size(t, LINE_W, BIRDIE_H);
        lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
        lv_obj_clear_flag(t, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(t, LV_OBJ_FLAG_HIDDEN);
        bticks[i] = t;
    }
    for (int i = 0; i < POOL; i++) {
        lv_obj_t *l = lv_label_create(parent);
        lv_obj_set_style_text_font(l, &SPOT_FONT, 0);
        lv_obj_set_style_pad_hor(l, 2, 0);
        /* Readable on the waterfall in every theme: an outline */
        lv_obj_add_event_cb(l, outline_cb, LV_EVENT_ALL, NULL);
        lv_obj_refresh_ext_draw_size(l);
        lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
        marks[i].label = l;
    }
    /* Again on a theme change: drawn by spot_marks_layout(), once the cluster column is there too */
    if (!ready) {
        lv_timer_create(timer_cb, 1000, NULL);
        ready = true;
        timer_cb(NULL);
    }
}

bool spot_marks_crossed(int32_t from, int32_t to, int32_t *spot_hz) {
    bool found = false;

    for (int i = 0; i < shown_n; i++) {
        int32_t f = shown_hz[i];
        bool    past = to > from ? (f > from && f <= to) : (f < from && f >= to);

        /* The first one on the way */
        if (past && (!found || abs(f - from) < abs(*spot_hz - from))) {
            *spot_hz = f;
            found    = true;
        }
    }
    return found;
}

void spot_marks_update(int32_t center, int32_t half_width) {
    if (!ready || (center == span_center && half_width == span_half)) {
        return;
    }
    span_center = center;
    span_half   = half_width;
    redraw();
}

void spot_marks_refresh(void) {
    if (ready) redraw();
}
