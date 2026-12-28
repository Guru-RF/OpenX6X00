/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the CW key's TX time limit (#71): the CW key of src/radio.c, its TX time limit and the look
 *  its radio thread takes at it, as they are there (build/radio_key.inc, taken out by the Makefile), and what they call
 *  in the rest of radio.c stood in for. See guard_test.c.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "cw_beacon.h"
#include "radio.h"
#include "radio_key_part.h"
#include "util.h"

typedef enum { TX_BY_GUI, TX_BY_PTT, TX_BY_MORSE } tx_by_t;
typedef enum { HW_PIN_MORSE_KEY } hw_pin_t;

bool key_refused;

static uint64_t now_time;   /* radio.c's: when its thread last read the clock */

static bool tx_refused(tx_by_t by) {
    return key_refused && by == TX_BY_MORSE;
}

/* The X6200's open TX (#176): nothing due, no write on its way */
static void open_tx_cw_down(void) {
}

static void open_tx_cw_wait(void) {
}

static void hw_pin_set(hw_pin_t pin, bool on) {
    if (pin == HW_PIN_MORSE_KEY) {
        key_pin(on);
    }
}

#include "radio_key.inc"

void radio_thread_turn(void) {
    now_time = get_time();
    morse_limit_check();
}
