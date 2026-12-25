/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *
 *  Xiegu X6100 LVGL GUI - WSPR receive helpers
 */

#include "wspr.h"

#include <complex.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <liquid/liquid.h>

#include "wsprd.h"

struct wspr_bb {
    nco_crcf        nco;
    msresamp_crcf   rs;
    float           *i, *q;
    unsigned        n;
    pthread_mutex_t lock;
};

wspr_bb_t *wspr_bb_create(uint32_t audio_rate) {
    wspr_bb_t *bb = calloc(1, sizeof(*bb));

    bb->nco = nco_crcf_create(LIQUID_NCO);
    nco_crcf_set_frequency(bb->nco, 2.0f * M_PI * WSPR_AUDIO_HZ / audio_rate);
    /* Keeps +-150 Hz around WSPR_AUDIO_HZ, 60 dB down outside */
    bb->rs = msresamp_crcf_create((float)WSPR_RATE / audio_rate, 60.0f);
    bb->i  = malloc(sizeof(float) * WSPR_SAMPLES);
    bb->q  = malloc(sizeof(float) * WSPR_SAMPLES);
    pthread_mutex_init(&bb->lock, NULL);
    return bb;
}

void wspr_bb_destroy(wspr_bb_t *bb) {
    if (!bb) {
        return;
    }
    nco_crcf_destroy(bb->nco);
    msresamp_crcf_destroy(bb->rs);
    free(bb->i);
    free(bb->q);
    pthread_mutex_destroy(&bb->lock);
    free(bb);
}

void wspr_bb_reset(wspr_bb_t *bb) {
    pthread_mutex_lock(&bb->lock);
    msresamp_crcf_reset(bb->rs);
    bb->n = 0;
    pthread_mutex_unlock(&bb->lock);
}

void wspr_bb_feed(wspr_bb_t *bb, const float *samples, unsigned n) {
    float complex in[256], out[256];

    pthread_mutex_lock(&bb->lock);
    while (n && bb->n < WSPR_SAMPLES) {
        unsigned part = n < 256 ? n : 256;
        unsigned got;

        for (unsigned k = 0; k < part; k++) {
            nco_crcf_mix_down(bb->nco, samples[k], &in[k]);
            nco_crcf_step(bb->nco);
        }
        msresamp_crcf_execute(bb->rs, in, part, out, &got);
        for (unsigned k = 0; k < got && bb->n < WSPR_SAMPLES; k++, bb->n++) {
            bb->i[bb->n] = crealf(out[k]);
            bb->q[bb->n] = cimagf(out[k]);
        }
        samples += part;
        n -= part;
    }
    pthread_mutex_unlock(&bb->lock);
}

unsigned wspr_bb_take(wspr_bb_t *bb, float *i, float *q) {
    unsigned n;

    pthread_mutex_lock(&bb->lock);
    n = bb->n;
    memcpy(i, bb->i, sizeof(float) * n);
    memcpy(q, bb->q, sizeof(float) * n);
    pthread_mutex_unlock(&bb->lock);
    return n;
}

/* wsprd keeps its FFT plan in a global */
static pthread_mutex_t decode_lock = PTHREAD_MUTEX_INITIALIZER;

int wspr_decode_iq(float *i, float *q, unsigned n, uint32_t dial_hz, wspr_spot_t *out, int max) {
    static struct decoder_results res[MAX_UNIQUES];
    struct decoder_options        opt = {0};
    float                         peak = 1e-24f;
    int                           n_res = 0;

    /* Silence after the samples, then the level wsprd expects (-3 dB) */
    for (unsigned k = n; k < WSPR_SAMPLES; k++) {
        i[k] = q[k] = 0.0f;
    }
    for (unsigned k = 0; k < n; k++) {
        peak = fmaxf(peak, fmaxf(fabsf(i[k]), fabsf(q[k])));
    }
    for (unsigned k = 0; k < n; k++) {
        i[k] *= 0.5f / peak;
        q[k] *= 0.5f / peak;
    }

    opt.freq        = dial_hz;
    opt.npasses     = 2;
    opt.subtraction = 1;

    pthread_mutex_lock(&decode_lock);
    wspr_decode(i, q, WSPR_SAMPLES, opt, res, &n_res);
    if (n_res > max) {
        n_res = max;
    }
    for (int k = 0; k < n_res; k++) {
        wspr_spot_t *s = &out[k];

        s->snr     = lroundf(res[k].snr);
        s->dt      = res[k].dt;
        s->drift   = lroundf(res[k].drift);
        s->freq_hz = res[k].freq * 1e6;
        snprintf(s->call, sizeof(s->call), "%s", res[k].call);
        snprintf(s->loc, sizeof(s->loc), "%s", res[k].loc);
        s->dbm = atoi(res[k].pwr);
    }
    pthread_mutex_unlock(&decode_lock);
    return n_res;
}
