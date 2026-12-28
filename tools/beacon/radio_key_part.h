/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the CW key's TX time limit (#71): radio_key_part.c and guard_test.c
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdbool.h>

/* A key-down refused, as where the radio may not transmit (tx_refused, #121) */
extern bool key_refused;

/* The radio thread's turn: its clock read, then the look at the TX time limit (radio_thread) */
void radio_thread_turn(void);

/* The test's: the CW key's line into the base, up or down (hw_pin_set) */
void key_pin(bool on);
