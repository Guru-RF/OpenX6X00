/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Network TX audio, from tci_server.c
 * Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "network_tx.h"
#include "audio.h"
#include "radio.h"

static network_tx_t *owner;

bool network_tx_begin(network_tx_t *tx) {
    if (owner || radio_get_state() != RADIO_RX || radio_get_modem() || !audio_play_lowlat_begin())
        return false;
    /* The radio checks the actual TX frequency, ranges and hardware interlocks.
     * Publish a keyed session only after the modem bit took. */
    radio_set_modem(true);
    if (!radio_get_modem()) {
        audio_play_lowlat_end();
        return false;
    }
    *tx   = (network_tx_t){0};
    owner = tx;
    return true;
}

void network_tx_end(network_tx_t *tx, bool drain) {
    if (owner != tx)
        return;
    if (drain)
        audio_play_wait();
    else
        audio_play_flush();
    radio_set_modem(false);
    audio_play_lowlat_end();
    owner = NULL;
}

/* Linear interpolation from in_rate to AUDIO_PLAY_RATE, carried over between frames. 48 kHz
 * (WSJT-X, a browser's microphone) goes in as it is: simulated, a halfband down to 24 kHz first
 * changed nothing in the passband, where the worst product is this interpolation's own (-48 dBc
 * for a 2.9 kHz tone, the same from the knob's 24 kHz), and left 15 dB more above it */
static size_t resample(network_tx_t *tx, const int16_t *in, size_t n, uint32_t in_rate, int16_t *out, size_t out_max) {
    double step = (double)in_rate / AUDIO_PLAY_RATE;
    size_t k    = 0;

    while (k < out_max) {
        double p = tx->pos;
        size_t i = (size_t)p;
        if (i >= n)
            break;
        double  fr = p - i;
        int16_t a  = i == 0 ? tx->prev : in[i - 1];
        int16_t b  = in[i];
        /* p lies between in[i-1] (a) and in[i] (b); prev is the last sample of the previous frame */
        out[k++] = (int16_t)(a + (b - a) * fr);
        tx->pos += step;
    }
    tx->pos -= n;
    if (tx->pos < 0)
        tx->pos = 0;
    tx->prev = in[n - 1];
    return k;
}

void network_tx_play(network_tx_t *tx, const int16_t *pcm, size_t frames, uint32_t rate) {
    int16_t out[2048 * 6 + 2];

    if (!frames || frames > 2048 || rate < 8000 || rate > 48000)
        return;
    size_t n = resample(tx, pcm, frames, rate, out, sizeof(out) / sizeof(out[0]));
    if (n)
        audio_play_if_room(out, n); /* full: drop to bound the delay */
}
