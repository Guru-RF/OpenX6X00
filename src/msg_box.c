/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY
 */

/* The message box in the lower middle of the screen: a text fades in, stays, fades out.
 * Updates replace the text at once, scheduled ones wait for the ones before them. Any thread
 * may call: the text goes to the GUI through the event queue. */

#include "msg_box.h"
#include "gui_styles.h"
#include "util.h"
#include "gui_events.h"
#include "voice.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FADE_MS       250
#define SHOW_MS       2000
#define SHOW_LONG_MS  4000

typedef struct {
    encoder_binds_t knob;
    char            text[128];
    bool            queued;     /* after the messages already waiting; else now */
    bool            edit;       /* knob readout: highlight the value instead of the name */
    uint16_t        ms;         /* on screen, fades included */
    bool            quiet;      /* not read out: its poster said it already (voice_msg_hold()) */
} note_t;

static lv_obj_t   *label;
static lv_anim_t   fade;
static lv_timer_t *hide_timer;
static uint32_t    free_at;     /* tick when the last message waiting will be gone */

static void set_opa(void *obj, int32_t opa) {
    lv_obj_set_style_opa(obj, opa, 0);
}

static void fade_to(lv_opa_t opa) {
    lv_anim_set_values(&fade, lv_obj_get_style_opa(label, 0), opa);
    lv_anim_start(&fade);
}

static void hide_cb(lv_timer_t *t) {
    hide_timer = NULL;
    fade_to(LV_OPA_TRANSP);
}

/* Walkie Talkie turns the display to portrait (BOARD_DISP_H x BOARD_DISP_W) while the top layer keeps the
 * landscape size: the layer as the display, the box in it, the text wrapped in portrait */
static void place(void) {
    lv_coord_t w = lv_disp_get_hor_res(NULL), h = lv_disp_get_ver_res(NULL);
    bool       portrait = h > w;

    lv_obj_set_size(lv_obj_get_parent(label), w, h);
    lv_obj_set_width(label, LV_MIN(theme_shape.vision ? 780 : 603, w - 32));   /* VISION's big type: most fit whole */
    lv_label_set_long_mode(label, portrait ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_SCROLL);
    lv_obj_align(label, portrait ? LV_ALIGN_CENTER : LV_ALIGN_TOP_MID, 0, portrait ? 0 : 270);
}

/* Contrast of the solid selection block, its reversed text and the plain field
 * on the popup. Use the theme's ink first, including its ink/paper in 1bit. */
static float linear_channel(uint32_t byte) {
    float c = (byte & 255) / 255.0f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static float luminance(uint32_t rgb) {
    return 0.2126f * linear_channel(rgb >> 16) + 0.7152f * linear_channel(rgb >> 8) + 0.0722f * linear_channel(rgb);
}

static uint32_t legible_ink(uint32_t preferred, float background) {
    uint32_t inks[] = {preferred, theme_hex(TC_text)};
    for (size_t i = 0; i < sizeof(inks) / sizeof(inks[0]); i++) {
        float ink = luminance(inks[i]);
        if (LV_MAX(ink, background) + 0.05f >= 4.5f * (LV_MIN(ink, background) + 0.05f)) {
            return inks[i];
        }
    }
    return background >= 0.175f ? 0x000000 : 0xffffff;
}

static void show_knob(const note_t *note) {
    /* Translate the original whole recolor span exactly once. Only then change
     * its ink and select characters. A literal value such as Manual stays in context. */
    const char *translated = i18n_tr(note->text);
    uint32_t    popup = theme_hex(TC_popup);
    float       bg = luminance(popup);
    bool        edit = note->edit;
    uint32_t    plain = legible_ink(theme_hex(edit ? TC_text : TC_text_soft), bg);
    const size_t prefix = sizeof("#rrggbb ") - 1;
    bool has_prefix = translated[0] == '#' && strlen(translated) >= prefix && translated[prefix - 1] == ' ' &&
                      strncmp(translated, note->text, prefix) == 0;

    if (has_prefix) {
        (lv_label_set_text_fmt)(label, "#%06x %s", plain, translated + prefix);
    } else {
        (lv_label_set_text)(label, translated);   /* a catalog entry for the entire marked-up line */
    }
    const char *text = lv_label_get_text(label);
    const char *name = text + (has_prefix ? prefix : 0);
    const char *sep = strstr(name, ": ");
    if (!sep) return;     /* empty readout */

    /* When the value was kept verbatim, anchor from the end: a translated name
     * may itself contain a colon. Values can contain colons too (compressor ratios). */
    const char *suffix = strstr(note->text, ": ");
    size_t      len = strlen(name);
    if (suffix && strlen(suffix) <= len) {
        const char *tail = name + len - strlen(suffix);
        if (strcmp(tail, suffix) == 0) sep = tail;
    }
    const char *start = edit ? sep + 2 : name;
    if (edit && !*start) start--;    /* empty cluster spot: highlight its space */
    theme_color_t fill = TC_info;
    if (theme_shape.knob_mark_by_encoder) {   /* match make_mark() in button_bar.cpp */
        fill = note->knob == ENCODER_BIND_MFK ? TC_btn_mark_active : TC_warn;
    }
    lv_obj_set_style_bg_color(label, lv_color_hex(legible_ink(theme_hex(fill), bg)), LV_PART_SELECTED);
    lv_obj_set_style_text_color(label, lv_color_hex(popup), LV_PART_SELECTED);
    lv_label_set_text_sel_start(label, _lv_txt_encoded_get_char_id(text, start - text));
    uint32_t end = edit ? _lv_txt_get_encoded_length(text) : _lv_txt_encoded_get_char_id(text, sep - text);
    lv_label_set_text_sel_end(label, end);
}

static void show_cb(lv_timer_t *t) {
    note_t *note = t->user_data;

    t->user_data = NULL;
    if (hide_timer) {
        lv_timer_del(hide_timer);
    }
    place();
    lv_label_set_text_sel_start(label, LV_LABEL_TEXT_SELECTION_OFF);
    lv_label_set_text_sel_end(label, LV_LABEL_TEXT_SELECTION_OFF);
    if (note->knob != ENCODER_BIND_NONE) {
        show_knob(note);
    } else {
        lv_label_set_text(label, note->text);
    }
    lv_obj_move_foreground(label);
    fade_to(LV_OPA_COVER);
    hide_timer = lv_timer_create(hide_cb, note->ms - FADE_MS, NULL);
    lv_timer_set_repeat_count(hide_timer, 1);
    if (!note->quiet) {
        voice_say_msg(note->text);  /* spoken feedback: read out as it is shown, in the order shown */
    }
    free(note);
}

/* In the GUI thread: a timer shows it now, or when the ones waiting are done */
static void arrived_cb(lv_event_t *e) {
    const note_t *in = lv_event_get_param(e);
    note_t       *note = malloc(sizeof(note_t));   /* the event's own is freed after this */
    uint32_t      now = lv_tick_get();
    uint32_t      wait = 0;

    if (free_at < now || !in->queued) {
        free_at = now;
    }
    if (in->queued) {
        wait = free_at - now;
    }
    *note = *in;
    lv_timer_set_repeat_count(lv_timer_create(show_cb, wait, note), 1);
    free_at += in->ms;
}

static void post(bool queued, uint16_t ms, const char *fmt, va_list ap) {
    note_t *note = malloc(sizeof(note_t));

    vsnprintf(note->text, sizeof(note->text), i18n_tr(fmt), ap);   /* the language's, its conversions checked as read */
    note->knob = ENCODER_BIND_NONE;
    note->edit = false;
    note->queued = queued;
    note->ms = ms;
    note->quiet = voice_msg_held();
    if (!note->quiet) {
        voice_count_bump();     /* about to be said: an F-key press that posted it says nothing more */
    }

    event_send(label, EVENT_MSG_UPDATE, note);
}

lv_obj_t *msg_init(lv_obj_t *parent) {
    label = lv_label_create(parent);
    lv_obj_add_style(label, &msg_style, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_SCROLL);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_opa(label, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(label, arrived_cb, EVENT_MSG_UPDATE, NULL);
    lv_label_set_recolor(label, true);   /* "#rrggbb text#" colours words */

    lv_anim_init(&fade);
    lv_anim_set_var(&fade, label);
    lv_anim_set_time(&fade, FADE_MS);
    lv_anim_set_exec_cb(&fade, set_opa);
    return label;
}

void msg_update_text_fmt(const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    post(false, SHOW_MS, fmt, ap);
    va_end(ap);
}

void msg_update_knob(encoder_binds_t knob, const char *line, bool edit) {
    note_t *note = malloc(sizeof(*note));

    snprintf(note->text, sizeof(note->text), i18n_tr("#%06x %s"), theme_hex(edit ? TC_text : TC_text_soft), line);
    note->knob = knob;
    note->edit = edit;
    note->queued = false;
    note->ms = SHOW_MS;
    note->quiet = true;     /* the knob already handled speech */
    event_send(label, EVENT_MSG_UPDATE, note);
}

void msg_schedule_text_fmt(const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    post(true, SHOW_MS, fmt, ap);
    va_end(ap);
}

void msg_schedule_text_ms(uint16_t ms, const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    post(true, ms, fmt, ap);
    va_end(ap);
}

void msg_schedule_long_text_fmt(const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    post(true, SHOW_LONG_MS, fmt, ap);
    va_end(ap);
}
