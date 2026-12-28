#pragma once
#include_next "radio.h"
bool radio_get_ptt(void);
int32_t radio_tx_freq(void);
static inline void radio_usb_to_cat(void) {}
