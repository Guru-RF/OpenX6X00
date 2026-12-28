/* SPDX-License-Identifier: LGPL-2.1-or-later
 * No display in the CAT test. */
#pragma once
#include <stdint.h>
typedef struct lv_obj_t lv_obj_t;
typedef struct lv_draw_ctx_t lv_draw_ctx_t;
typedef struct lv_event_t lv_event_t;
typedef uint32_t lv_event_code_t;
typedef uint32_t lv_color_t;
typedef int16_t lv_coord_t;
#define LV_KEY_BACKSPACE 8
#define LV_KEY_UP 17
#define LV_KEY_DOWN 18
#define LV_LOG_ERROR(...) ((void)0)
#define LV_LOG_USER(...) ((void)0)
#define LV_MIN(a, b) ((a) < (b) ? (a) : (b))
