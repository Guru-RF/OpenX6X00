/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the SvxLink repeater's own rules. See node_rules.h.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "node_rules.h"

#include "cfg/ham_bands.h"

#include <stddef.h>

#define BAND_4M_LO 70000000
#define BAND_4M_HI 70500000

bool node_to_rf(node_mode_t m) {
    return m == NODE_TRANSMIT || m == NODE_SIMPLEX;
}

bool node_to_net(node_mode_t m) {
    return m == NODE_RECEIVE || m == NODE_SIMPLEX;
}

static bool in_4m(int32_t hz) {
    return hz >= BAND_4M_LO && hz <= BAND_4M_HI;
}

bool node_band(int32_t hz, bool xvtr) {
    int32_t lo;

    if (in_4m(hz)) return xvtr;
    if (!ham_band_of(hz, &lo, NULL)) return false;
    return lo == 28000000 || lo == 40000000 || lo == 50000000;      /* 10 m, 8 m, 6 m */
}

const char *node_band_refusal(node_mode_t m, const node_now_t *n) {
    bool rx = !node_to_net(m) || node_band(n->rx_hz, n->rx_xvtr);
    bool tx = !node_to_rf(m) || (node_band(n->tx_hz, n->tx_xvtr) && node_band(n->key_hz, n->key_xvtr));

    if (rx && tx) return NULL;
    if ((!rx && in_4m(n->rx_hz)) || (!tx && in_4m(n->tx_hz))) {
        return "On 4 m only through a transverter (Settings > General)";
    }
    if (rx && node_to_net(m)) return "The transmit frequency is not on 10 m, 8 m, 6 m or 4 m";
    return "Only on 10 m, 8 m, 6 m and 4 m";
}

const char *node_refusal(node_mode_t m, const node_now_t *n) {
    const char *why;

    if (m == NODE_OFF) return NULL;
    if ((why = node_band_refusal(m, n))) return why;
    if (node_to_rf(m) && n->no_tx) return n->no_tx;
    if (!n->reflector) return "Set the reflector's address first";
    if (!n->talkgroup) return "Set the talkgroup first";
    if (!n->call_ok) return "Set the node callsign first";
    if (node_to_net(m) && !n->squelch) return "Set the squelch (SQL) first, it tells when a station is on";
    if (node_to_rf(m) && !n->voice) return "It transmits in LSB, USB, AM or FM only";
    if (node_to_rf(m) && n->id && !n->callsign) return "Set your callsign first, it is sent as the CW ID";
    return NULL;
}
