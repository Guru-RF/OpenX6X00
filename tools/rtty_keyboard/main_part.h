/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the main screen's side for the RTTY keyboard test (#498): see main_part.c.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "gui_events.h"

#include <stdbool.h>

/* What the keys did on the main screen, counted */
typedef struct {
    int pages;      /* a group's button page loaded (GEN, APP, KEY...) */
    int actions;    /* a long press's action */
    int buttons;    /* one of F1-F5 pressed its button */
    int windows;    /* a window opened over the main screen: the app grid, CHANNELS */
    int others;     /* any other job: PTT, band, mode and the like */
} main_did_t;

extern main_did_t main_did;

/* The main screen: the spectrum, which has the knob, and the five buttons over F1-F5 */
void main_init(void);

/* RTTY opened as main_screen_start_app() does, its page 2 (Send..., Stop TX, DX call, RST snt) on the buttons */
void main_rtty_open(void);
bool main_rtty_is_open(void);

/* A front key, through screen_main.c's front_key_cb */
void main_front_key(keypad_key_t key, keypad_state_t state);

/* The hand mic: FIL, which is DFL's tap (page_key), and V/M, the CHANNELS window, which RTTY stays open under */
void main_mic_fil(void);
void main_mic_vm(void);

/* How many of the five buttons something lies over: what a touch at the middle of each would not reach */
int main_covered(void);

/* The knob is the spectrum's: a turn goes there. main_knob_presses: its presses that went there */
bool main_has_knob(void (*turn)(int));
extern int main_knob_presses;
