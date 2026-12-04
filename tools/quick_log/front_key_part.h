/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the main screen's front keys for the quick log test (#381): see front_key_part.c.
 */

#pragma once

#include "gui_events.h"

/* What the front keys did on the main screen, counted */
typedef struct {
    int pages;      /* a group's button page loaded (GEN, APP, KEY...) */
    int closed;     /* the app closed under a group key's tap */
    int actions;    /* a long press's action */
    int buttons;    /* one of F1-F5 pressed its button */
    int others;     /* any other job: PTT, band, mode and the like */
} main_did_t;

extern main_did_t main_did;

/* One event of a front key, through screen_main.c's front_key_cb */
void front_key_event(keypad_key_t key, keypad_state_t state);
