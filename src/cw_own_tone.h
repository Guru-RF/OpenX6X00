/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the X6200's own CW sidetone for the decoder and the CW Trainer (#198, #199)
 *
 *  While Xiegu's X6200 base keys in CW (KEY Train or a transmission) it cuts the receiver's audio to the processor
 *  and puts its sidetone there instead, at the KEY Volume's level, the Moni level not counting. Measured on our
 *  X6200 (base 1.0.8) at 700 Hz: -89 dBFS at Volume 10 (the default), -66 at 40, -48 at 63, about -96.8 + 0.77 dB a
 *  step, with the cut audio at -108. The X6100's base puts it in at full scale. The decoder's noise reference, taken
 *  from the band before the key-down, follows the audio down by 1 % a frame (tone_finder.cpp), about 9 s for the
 *  50-odd dB from a band's noise to Volume 10's sidetone: the decoder and the Trainer read nothing of the radio's
 *  own keying, and at Volume 63 lost its first dits. While the base keys, dsp.cpp raises the decoder's audio by
 *  cw_own_tone_gain() to put the sidetone near CW_OWN_TONE_DB, and limits it there: a block of the band's audio
 *  coming back as the base unkeys stays the size of a mark.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define CW_OWN_TONE_DB      -30.0f     /* where the sidetone goes, dBFS */
#define CW_OWN_TONE_LIMIT   0.1f       /* -20 dBFS: the most it lets through */
#define CW_OWN_GAIN_MAX_DB  60.0f      /* Volume 0, no sidetone: its silence not raised into noise */

/* The sidetone's level in the processor's audio, dBFS, at KEY Volume key_vol (0..63) */
static inline float cw_own_tone_db(int32_t key_vol) {
    return -96.8f + 0.77f * (float)key_vol;
}

/* The factor that puts it at CW_OWN_TONE_DB: never under 1, never over CW_OWN_GAIN_MAX_DB */
static inline float cw_own_tone_gain(int32_t key_vol) {
    float db = CW_OWN_TONE_DB - cw_own_tone_db(key_vol);

    if (db < 0.0f) db = 0.0f;
    if (db > CW_OWN_GAIN_MAX_DB) db = CW_OWN_GAIN_MAX_DB;
    return powf(10.0f, db / 20.0f);
}

/* One sample of the decoder's audio (after the DC blocker: the codec's offset is not raised) */
static inline float cw_own_tone_apply(float x, float gain) {
    x *= gain;
    return x > CW_OWN_TONE_LIMIT ? CW_OWN_TONE_LIMIT : x < -CW_OWN_TONE_LIMIT ? -CW_OWN_TONE_LIMIT : x;
}

/*
 *  The CW Trainer wants only the radio's own keying (#718). Xiegu's base returns to RX after each character,
 *  and the TX state does not come in step with the audio: raised by the state, 100 ms at a time, the band's noise
 *  was raised as a mark and parts of the sidetone were not. On a recording from an X6200 the two had to be within
 *  about 15 ms, and the band's noise silent, for the answers to come out right.
 *
 *  So while the trainer is open the audio says it, not the state: a mark of the sidetone has next to nothing beside
 *  its own tone, the band's noise has most of it there. Only audio that is nearly all KEY Tone is let through, whatever
 *  the band's level, and not a station's far over the sidetone's. A little noise is always added: the decoder measures
 *  its floor on it, the same in TX and RX.
 */
#define CW_OWN_GATE_PART    0.06f      /* beside the tone at most, of the power: -12 dB */
#define CW_OWN_GATE_MIXED   0.16f      /* -8 dB: x6200_bb_fw leaves the receiver on under the sidetone */
#define CW_OWN_GATE_LSB     1.0e-10f   /* ... and the codec's 16 bits, -100 dBFS: at Volume 10 the sidetone is 2 of them */
#define CW_OWN_GATE_MOST    0.25f      /* never more: noise has more */
#define CW_OWN_GATE_STEP    22         /* samples a step at 11025 Hz: 2 ms */
#define CW_OWN_GATE_STEPS   3          /* the levels are the last steps', nothing older: the band is up to 50 dB louder */
#define CW_OWN_GATE_HOLD    8          /* steps it must stay so: 16 ms */
#define CW_OWN_GATE_OVER    16.0f      /* dB over cw_own_tone_db() at most: measured 10 over it on an X6200 */
#define CW_OWN_GATE_WAIT    17         /* steps the audio waits for the decision, 34 ms: the levels settle, and hold */
#define CW_OWN_GATE_BAND    0.5f       /* a step with more beside the tone is the band's: never let through */
#define CW_OWN_GATE_LEAD    (CW_OWN_GATE_WAIT * CW_OWN_GATE_STEP)
#define CW_OWN_NOTCH_HZ     120.0f
#define CW_OWN_FLOOR        1.0e-3f    /* the added noise's peak: 30 dB under the raised sidetone's */

typedef struct {
    float    tone;                      /* the notch's, Hz: 0 before the first */
    float    b0, b1, a2;                /* H = (b0 + b1/z + b0/z^2) / (1 + b1/z + a2/z^2) */
    float    z[2];
    float    all[CW_OWN_GATE_STEPS];    /* each step's energy: all of it */
    float    beside[CW_OWN_GATE_STEPS]; /* ... and beside the tone */
    int      step, n;                   /* the step now, its samples */
    int      held;                      /* steps it has been the tone alone */
    int      open;                      /* samples left let through */
    float    wait[CW_OWN_GATE_LEAD];
    bool     mark[CW_OWN_GATE_WAIT];    /* each waiting step: not the band's */
    int      at;
    uint32_t rnd;
} cw_own_gate_t;

static inline void cw_own_gate_init(cw_own_gate_t *g, float tone, float rate) {
    float k = tanf(3.14159265f * CW_OWN_NOTCH_HZ / rate);

    memset(g, 0, sizeof(*g));
    g->tone = tone;
    g->b0   = 1.0f / (1.0f + k);
    g->b1   = -2.0f * cosf(2.0f * 3.14159265f * tone / rate) * g->b0;
    g->a2   = (1.0f - k) * g->b0;
    g->rnd  = 1;
}

/* The most power that is still the sidetone's, at KEY Volume key_vol: cw_own_gate()'s limit */
static inline float cw_own_gate_limit(int32_t key_vol) {
    return powf(10.0f, (cw_own_tone_db(key_vol) + CW_OWN_GATE_OVER) / 10.0f);
}

/* The open X6200 base mixes the sidetone with RX in training (#763). In x6200_bb_fw 1.2.4-rfg10,
 * Sdr_CW_SetSidetoneVolume sets the peak, app_radio_state.c scales the host DAC by -10 dB.
 * Allow for the analogue path either side of the nominal RMS level. */
typedef struct {
    float gain, least, limit, part;
} cw_own_levels_t;

static inline cw_own_levels_t cw_own_levels(int32_t key_vol, bool open_base) {
    if (!open_base) return (cw_own_levels_t){cw_own_tone_gain(key_vol), 0, cw_own_gate_limit(key_vol), CW_OWN_GATE_PART};
    if (!key_vol) return (cw_own_levels_t){0, 0, 0, 0};

    /* Peak to mean square for a sine costs 3.01 dB. */
    float db = 0.5f * (key_vol - 57) - 10.0f - 3.01f;
    return (cw_own_levels_t){powf(10.0f, (CW_OWN_TONE_DB - db) / 20.0f),
                             powf(10.0f, (db - CW_OWN_GATE_OVER) / 10.0f),
                             powf(10.0f, (db + CW_OWN_GATE_OVER) / 10.0f), CW_OWN_GATE_MIXED};
}

/* One sample of the trainer's audio (after the DC blocker), CW_OWN_GATE_LEAD late */
static inline float cw_own_gate(cw_own_gate_t *g, float x, cw_own_levels_t levels) {
    float r = g->b0 * x + g->z[0];

    g->z[0] = g->b1 * (x - r) + g->z[1];
    g->z[1] = g->b0 * x - g->a2 * r;
    g->all[g->step]    += x * x;
    g->beside[g->step] += r * r;

    int  slot = g->at / CW_OWN_GATE_STEP;
    bool mark = g->mark[slot];         /* the step going out; the one coming in takes its place at its end */

    if (++g->n == CW_OWN_GATE_STEP) {
        float all = 0.0f, beside = 0.0f;

        float power = g->all[g->step];
        g->mark[slot] = power >= levels.least * CW_OWN_GATE_STEP && power < levels.limit * CW_OWN_GATE_STEP &&
                        g->beside[g->step] < power * CW_OWN_GATE_BAND;

        for (int i = 0; i < CW_OWN_GATE_STEPS; i++) {
            all    += g->all[i] / (CW_OWN_GATE_STEPS * CW_OWN_GATE_STEP);
            beside += g->beside[i] / (CW_OWN_GATE_STEPS * CW_OWN_GATE_STEP);
        }
        float most = fminf(all * levels.part + CW_OWN_GATE_LSB, all * CW_OWN_GATE_MOST);

        g->held            = all >= levels.least && all < levels.limit && beside < most ? g->held + 1 : 0;
        g->n               = 0;
        g->step            = (g->step + 1) % CW_OWN_GATE_STEPS;
        g->all[g->step]    = 0.0f;
        g->beside[g->step] = 0.0f;
    }
    if (g->held >= CW_OWN_GATE_HOLD)
        g->open = CW_OWN_GATE_LEAD;
    else if (g->open > 0)
        g->open--;

    float out = g->wait[g->at];

    g->wait[g->at] = x;
    g->at          = (g->at + 1) % CW_OWN_GATE_LEAD;
    g->rnd         = g->rnd * 1664525u + 1013904223u;
    float noise = CW_OWN_FLOOR * ((float)(g->rnd >> 16) / 32768.0f - 1.0f);
    return (g->open > 0 && mark ? cw_own_tone_apply(out, levels.gain) : 0.0f) + noise;
}
