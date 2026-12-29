// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "protocol.h"
#include <mbelib-neo/mbelib.h>
#include <gsm.h>

typedef struct {
    dv_mode_t mode;
    gsm gsm_tx, gsm_rx;
    mbe_ambe2400_encoder *ds;
    mbe_ambe2450_encoder *dn;
    mbe_parms tx, tx_prev, tx_enh, rx, rx_prev, rx_enh;
} speech_t;

bool speech_open(speech_t *s, dv_mode_t mode);
void speech_reset(speech_t *s, bool tx);
void speech_free(speech_t *s);
bool speech_encode(speech_t *s, const int16_t pcm[320], dv_audio_t *out);
bool speech_decode(speech_t *s, const dv_audio_t *in, int row, int16_t pcm[320]);
