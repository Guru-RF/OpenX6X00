/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY
 */

/* App windows: one at a time over the main screen, with their own button page */

#ifndef X6100_DIALOG_H
#define X6100_DIALOG_H

#include "lvgl/lvgl.h"
#include <liquid/liquid.h>
#include "helpers.h"
#include "button_bar.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*dialog_construct_cb_t)(lv_obj_t *parent);    /* builds the window in parent */
typedef void (*dialog_destruct_cb_t)(void);                 /* before its object is deleted */
typedef void (*dialog_audio_cb_t)(unsigned int count, float *samples);
typedef void (*dialog_rotary_cb_t)(int32_t steps);          /* the main knob */

typedef struct {
    lv_obj_t              *obj;             /* set by construct_cb, deleted on close */
    dialog_construct_cb_t  construct_cb;
    dialog_destruct_cb_t   destruct_cb;
    dialog_audio_cb_t      audio_cb;        /* wants the receiver's audio */
    dialog_rotary_cb_t     rotary_cb;
    bool                 (*rotary_only)(void);   /* true now: the main knob goes to rotary_cb only, the frequency stays */
    buttons_page_t        *btn_page;        /* shown while open */
    buttons_page_t        *prev_page;       /* given back on close */
    lv_event_cb_t          key_cb;          /* keys of its controls (dialog_item()) */
    bool                   restore_radio;   /* frequency and mode saved on open, back on close */
    bool                   run;             /* open now */
} dialog_t;

/* Open dialog over parent (nothing if it is open already); close the open one */
void dialog_construct(dialog_t *dialog, lv_obj_t *parent);
void dialog_destruct();

/* The open app changed the mode from mode to forced: back to mode when it closes */
void dialog_restore_mode_on_close(int32_t mode, int32_t forced);
/* The app just opened (one without restore_radio) gives back frequency and mode when it closes */
void dialog_restore_radio_on_close(void);
/* The window open now does so: a mode set meanwhile does not stay (the digital apps too, main_screen_digital_app) */
bool dialog_restores_radio(void);

/* Digital apps remember their frequency and mode in /mnt/app_freqs. With decoder_open_here,
 * app_mem_load leaves the dial and mode in place for RTTY, WeFax and NavTex, and on QO-100 for all of them. Otherwise
 * the next dialog_construct() tunes to name's after saving the radio, its close keeps
 * the app's last ones for the next time. The two calls for an app without a dialog (RTTY) */
void dialog_app_memory(const char *name);
bool app_mem_load(const char *name, int32_t *freq, int32_t *mode);
void app_mem_save(const char *name);
/* The same with a frequency and mode of the caller's, the radio left alone (GhostNet's RTTY shortcut) */
void app_mem_set(const char *name, int32_t freq, int32_t mode);

/* d is opened next as a step of the window open now (the first-start guide's WiFi): once d has closed, by ESC, GEN or
 * another app, back runs (after the close is over), to open that window again or let it go */
void dialog_on_close(dialog_t *d, lv_async_cb_t back);

/* An event to the open window (queued, from any thread) */
void dialog_send(lv_event_code_t code, void *param);
bool dialog_is_run();
/* The open window's object, NULL with none (the power key reads it aloud) */
lv_obj_t *dialog_obj(void);
bool dialog_type_is_run(dialog_t *which);

/* The window's object, and each of its controls */
lv_obj_t *dialog_init(lv_obj_t *parent);
void dialog_item(dialog_t *dialog, lv_obj_t *item);

/* The receiver's audio and the main knob, passed to the open window */
bool dialog_need_audio();
void dialog_audio_samples(unsigned int count, float *samples);
void dialog_rotary(int32_t steps);
bool dialog_rotary_only(void);   /* the open app holds the main knob now (dialog_t rotary_only) */

/* A window that has no APP action (Settings > Info > Base firmware), opened as the APP grid is (screen_main.c) */
void main_screen_open_dialog(dialog_t *d);

#ifdef __cplusplus
}
#endif

#endif
