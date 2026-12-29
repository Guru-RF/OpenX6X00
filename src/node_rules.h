/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the SvxLink repeater's own rules (node.h, #193), apart from the GUI so a PC can test them
 *  (tools/svxnode): what each of its three choices does, where it may run, and why it does not start. What happens on
 *  the air from there on is the voice links' (voice_link.h).
 *
 *  - Transmit: the transmit site. What the reflector sends goes on the air. The receiver goes nowhere, and does not
 *    hold a transmission back either: at a site that only transmits it may be on another frequency, the one the
 *    receive site hears its stations on.
 *  - Receive: the receive site. What the receiver hears goes to the reflector. It keys nothing, not an ID either.
 *  - Simplex: one radio does both in turn, on the frequency it is on.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* In the order of the choice in Settings */
typedef enum { NODE_OFF, NODE_TRANSMIT, NODE_RECEIVE, NODE_SIMPLEX } node_mode_t;

bool node_to_rf(node_mode_t m);         /* it transmits what the reflector sends */
bool node_to_net(node_mode_t m);        /* it sends the reflector what it hears */

/* 10 m, 8 m and 6 m as the amateur bands have them (ham_bands.h), and 4 m, 70.0-70.5 MHz, where a transverter that is
 * on covers hz (xvtr). Nowhere else, whatever TX outside ham bands says */
bool node_band(int32_t hz, bool xvtr);

typedef struct {
    int32_t rx_hz, tx_hz, key_hz;           /* it listens on, transmits on, and the base keys (radio_key_freq) */
    bool    rx_xvtr, tx_xvtr, key_xvtr;     /* a transverter that is on covers it */
    const char *no_tx;                      /* why the radio does not transmit there (cfg_tx_refusal), NULL it does */
    bool    voice;                          /* LSB, USB, AM or FM */
    bool    squelch;                        /* set */
    bool    callsign;                       /* the station's, for the CW ID */
    bool    id;                             /* the CW ID is on */
    bool    reflector, talkgroup, call_ok;  /* filled in; the reflector takes the callsign */
} node_now_t;

/* Why m cannot be where the radio is now, NULL it can. In English for the screen (i18n.h) */
const char *node_band_refusal(node_mode_t m, const node_now_t *n);
/* Why m does not start, the band first; NULL it starts */
const char *node_refusal(node_mode_t m, const node_now_t *n);

#ifdef __cplusplus
}
#endif
