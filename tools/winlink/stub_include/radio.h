/* Host test shim of src/radio.h: what src/winlink.c calls */
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef enum { RADIO_RX = 0, RADIO_TX } radio_state_t;
/* the numbers of src/radio_types.h */
enum { radio_mode_lsb = 0, radio_mode_lsb_dig = 1, radio_mode_usb = 2, radio_mode_usb_dig = 3, radio_mode_cw = 4 };
typedef enum { RADIO_VFO_A = 0, RADIO_VFO_B } radio_vfo_t;
radio_state_t radio_get_state(void);
static inline bool radio_rx_private(void) { return false; }
bool     radio_no_data(void);
bool     radio_get_modem(void);
int32_t  radio_tx_freq(void);
unsigned radio_swr_trips(void);
uint64_t radio_swr_trip_at(void);
uint32_t radio_caps(void);
#define HW_CAP_TX_FILTER (1 << 10)
