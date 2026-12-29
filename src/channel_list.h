// SPDX-License-Identifier: LGPL-2.1-or-later
//
// Xiegu X6100 LVGL GUI - named channel lists, one active at a time.
//
// Shared with the web configurator (apps.py). The walkie channels file (walkie.c)
// uses the same mode and AGC names.
//
// Copyright (c) 2026 Giovanni Ricciardi IU1WXY, own code of the IU1WXY firmware

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "radio_types.h"

#define CHANNELS_MAX        100
#define CHANNEL_NAME_MAX    32
#define CHANNEL_APP_MAX     12
#define CHANNEL_LIST_ID_MAX 17

typedef struct {
    char            name[CHANNEL_NAME_MAX];
    uint32_t        freq;
    radio_mode_t    mode;
    radio_agc_t     agc;
    bool            pre;
    bool            att;
    /* The app a recall from the CHANNELS window opens before it tunes (#346): "RTTY", "WEFAX", "NAVTEX" or "SSTV",
     * "" none. A word this version does not know (a later one's) is kept and written back, and opens nothing */
    char            app[CHANNEL_APP_MAX];
} channel_t;

/* The Memories page owns the names. IDs stay the same across a rename. */
typedef struct {
    char id[CHANNEL_LIST_ID_MAX];
    char name[CHANNEL_NAME_MAX];
} channel_list_info_t;

size_t channels_catalog(channel_list_info_t **out);    /* caller frees *out, zero on error */
const char *channels_active_id(void);
bool channels_select(const char *id);               /* read and remember, or leave the active list alone */

/* All the calls below that write the file return false when that fails, with the list in
 * memory as it was before the call */

/* The active file into memory. Only the original channels.json starts with presets */
bool channels_load(void);                           /* also false on a bad file: the list stays */
bool channels_save(void);                           /* the list in memory to the file */

/* Read the file again if someone else (the web configurator) wrote it.
   Indexes taken before this call may no longer be valid */
void channels_reload_if_changed(void);

uint16_t channels_count(void);                      /* entries in memory */
int16_t channels_relative(int16_t recalled, int8_t step);  /* mic keys, -1 if unavailable */
void channels_for_scan(void (*add)(int32_t freq, radio_mode_t mode, const char *name));
const channel_t *channels_get(uint16_t i);          /* NULL past the end */

/* GUI thread. Unnamed channels use "CHANNEL n" in a shared buffer. */
const char *channels_display_name(uint16_t i);
const char *channels_current_name(void);            /* first exact match, NULL off channel */
void channels_on_change(void (*cb)(void));          /* after a successful load or save */

bool channels_add_current(void);                    /* the current settings, no name, at the end */
/* The file read first, then the current settings at the end with that name (the HF Air Band and CB apps' Save): false
 * when either write fails, the list then as it was */
bool channels_add_named(const char *name);
bool channels_delete(uint16_t i);                   /* the ones after it move up; saved */
bool channels_set_name(uint16_t i, const char *name);   /* saved */
bool channels_set_app(uint16_t i, const char *app);     /* saved; "" or NULL: no app */
bool channels_move(uint16_t i, uint16_t to);        /* memory only: the dialog saves on Drop */

/* The apps a channel may open, as the file's "app" has them: the i-th (NULL past the last), whether this version
 * knows one, and the one after it going round ("" after the last, the first after "" or an unknown one) */
const char *channels_app_id(uint8_t i);
bool channels_app_known(const char *app);
const char *channels_app_next(const char *app);

/* Mode and AGC as written in the file ("USB-D", "SLOW"), and back */
const char *channels_mode_name(radio_mode_t mode);
bool channels_mode_parse(const char *value, radio_mode_t *mode);
const char *channels_agc_name(radio_agc_t agc);
bool channels_agc_parse(const char *value, radio_agc_t *agc);
