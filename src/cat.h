/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void cat_init();

#define CAT_ADDRESS 0xA4

/* One CI-V request from a network client. Its PTT writes always go to the
 * supplied audio session, never to the serial port's microphone PTT. */
typedef bool (*cat_ptt_fn)(bool on);
size_t cat_network_request(const uint8_t *frame, size_t len, uint8_t *out, size_t capacity, cat_ptt_fn ptt);

#ifdef __cplusplus
}
#endif
