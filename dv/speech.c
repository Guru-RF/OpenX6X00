// SPDX-License-Identifier: GPL-3.0-or-later
// voice_net records are 16 kHz. Each codec consumes 20 ms of 8 kHz mono.
#include "speech.h"
#include "../src/wf_proto.h"
#include <string.h>

void speech_reset(speech_t *s, bool tx) {
    if (tx) {
        if (s->ds) mbe_ambe2400EncoderReset(s->ds);
        if (s->dn) mbe_ambe2450EncoderReset(s->dn);
        mbe_initMbeParms(&s->tx, &s->tx_prev, &s->tx_enh);
    } else {
        mbe_initMbeParms(&s->rx, &s->rx_prev, &s->rx_enh);
    }
}

bool speech_open(speech_t *s, dv_mode_t mode) {
    *s = (speech_t){.mode = mode};
    if (mode == DV_ECHOLINK) {
        s->gsm_tx = gsm_create();
        s->gsm_rx = gsm_create();
        if (!s->gsm_tx || !s->gsm_rx) {
            speech_free(s);
            return false;
        }
    }
    if (mode == DV_DSTAR && !(s->ds = mbe_ambe2400EncoderAlloc())) return false;
    if (mode == DV_FUSION && !(s->dn = mbe_ambe2450EncoderAlloc())) return false;
    speech_reset(s, true);
    speech_reset(s, false);
    return true;
}

void speech_free(speech_t *s) {
    if (s->gsm_tx) gsm_destroy(s->gsm_tx);
    if (s->gsm_rx) gsm_destroy(s->gsm_rx);
    if (s->ds) mbe_ambe2400EncoderFree(s->ds);
    if (s->dn) mbe_ambe2450EncoderFree(s->dn);
}

bool speech_encode(speech_t *s, const int16_t pcm[320], dv_audio_t *out) {
    int16_t samples[160];
    for (int i = 0; i < 160; i++) samples[i] = (pcm[i * 2] + pcm[i * 2 + 1]) / 2;

    if (s->mode == DV_ECHOLINK) {
        gsm_encode(s->gsm_tx, samples, out->gsm[0]);
        return true;
    }
    if (s->mode == DV_ALLSTAR) return wf_encode(1, samples, 160, out->ulaw) == 160;
    if (s->mode == DV_DSTAR) {
        char bits[49], frame[4][24];
        if (mbe_encodeAmbe2400ParmsShort(s->ds, samples, bits, &s->tx, &s->tx_prev) < 0 ||
            mbe_encodeAmbe3600x2400Frame(bits, frame) < 0 || mbe_encodeDStarDVData(frame, out->dstar) < 0)
            return false;
    } else if (mbe_encodeAmbe2450ParmsShort(s->dn, samples, out->fusion[0], &s->tx, &s->tx_prev) < 0) {
        return false;
    }
    mbe_moveMbeParms(&s->tx, &s->tx_prev);
    return true;
}

bool speech_decode(speech_t *s, const dv_audio_t *in, int row, int16_t pcm[320]) {
    int16_t samples[160];
    if (s->mode == DV_ECHOLINK) {
        gsm_frame frame;
        memcpy(frame, in->gsm[row], sizeof(frame));
        if (gsm_decode(s->gsm_rx, frame, samples)) return false;
    } else if (s->mode == DV_ALLSTAR) {
        if (wf_decode(1, in->ulaw, 160, samples) != 160) return false;
    } else if (s->mode == DV_DSTAR) {
        char bits[49], frame[4][24];
        if (mbe_decodeDStarDVData(in->dstar, frame) < 0 ||
            mbe_processAmbe3600x2400Frame(samples, NULL, frame, bits, &s->rx, &s->rx_prev, &s->rx_enh) < 0)
            return false;
    } else if (mbe_processAmbe2450Data(samples, NULL, in->fusion[row], &s->rx, &s->rx_prev, &s->rx_enh) < 0) {
        return false;
    }
    for (int i = 0; i < 160; i++) pcm[i * 2] = pcm[i * 2 + 1] = samples[i];
    return true;
}
