/* Only the read side of the radio. A command that tried to key it would not link. */
#pragma once
#include "radio_types.h"
#include <stdbool.h>

uint32_t radio_caps(void);
bool radio_get_modem(void);
bool radio_get_ptt(void);

typedef struct lv_timer lv_timer_t;
lv_timer_t *lv_timer_create(void (*fn)(lv_timer_t *), uint32_t ms, void *data);
void lv_timer_del(lv_timer_t *timer);
#define LV_LOG_ERROR(...) fprintf(stderr, __VA_ARGS__)
