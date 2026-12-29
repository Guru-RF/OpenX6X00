/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE's modem (MIL-STD-188-141D A.5.1, A.5.2.6; #272): a frame's words to audio, audio to words, and whether a
 *  channel is in use. No radio and no threads: ale_tx.c sends, dialog_ale.c feeds the receiver.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "ale.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Frames to audio ---- */

typedef struct {
    ale_frame_t frame;
    uint8_t     tone[ALE_WORD_TONES];   /* of the word being sent */
    int         word;                   /* which one that is, -1 none yet */
    int         rate;
    uint64_t    at, end;                /* samples made, and how many it takes */
} ale_mod_t;

void   ale_mod_start(ale_mod_t *m, const ale_frame_t *f, int rate);
/* The next samples, at most n; 0 at the end */
size_t ale_mod_fill(ale_mod_t *m, int16_t *buf, size_t n);

/* ---- Audio to words ---- */

#define ALE_RX_RATE 11025       /* the apps' audio: AUDIO_CAPTURE_RATE / AUDIO_DECIM */

typedef enum {
    ALE_HEARD_TONES,        /* ALE's tones, with no word of them yet: a scan waits a moment longer for one */
    ALE_HEARD_WORD,
    ALE_HEARD_GAP           /* the next word was due and did not come */
} ale_heard_type_t;

typedef struct {
    ale_heard_type_t type;
    uint64_t         at;        /* the sample it ended at, counted from the first one given (ale_rx_samples) */
    bool             fresh;     /* a word: not in step with the ones before, so a frame begins, or one came over another */
    bool             tones;     /* a gap: a signal is there all the same */
    ale_word_t       word;
    int              votes;     /* of its 48 bits, those the three copies did not agree on */
    float            noise;     /* noise and distortion over the whole, 0 to 1 */
    float            off_hz;    /* how far off the tones are */
} ale_heard_t;

/* On the thread that gives the audio */
typedef void (*ale_heard_fn_t)(const ale_heard_t *h, void *ctx);

typedef struct ale_rx ale_rx_t;

ale_rx_t *ale_rx_new(ale_heard_fn_t fn, void *ctx);     /* NULL: no memory */
void      ale_rx_free(ale_rx_t *rx);
void      ale_rx_put(ale_rx_t *rx, const float *x, size_t n);
/* Another channel, or our own transmission over: what was heard is forgotten, and the next ms of audio not looked at */
void      ale_rx_restart(ale_rx_t *rx, int ms);
uint64_t  ale_rx_samples(const ale_rx_t *rx);

/* ---- Is the channel in use? (A.5.4.7) ----
 *
 * What there is to hear in the audio alone, whatever the level (the AGC hides it): a line that stands out of its
 * surroundings (a carrier, CW, PSK31, RTTY, FT8, ALE itself), or a loudness that comes and goes as speech does. A flat
 * signal as wide as the filter (VARA, a PSK modem) sounds like noise: the S-meter has to tell that one (ale_link.c) */

#define ALE_BUSY_BLOCKS 200     /* of 20 ms: the last four seconds */
#define ALE_BUSY_BINS   43      /* of 50 Hz: 500 to 2600 Hz */

typedef struct {
    int      osc[ALE_BUSY_BINS];
    float    sum[ALE_BUSY_BINS][2];
    float    power[ALE_BUSY_BLOCKS][ALE_BUSY_BINS];
    int      fill;              /* samples in the block under way */
    unsigned blocks;            /* blocks done */
} ale_busy_t;

void ale_busy_start(ale_busy_t *b);
void ale_busy_put(ale_busy_t *b, const float *x, size_t n);
/* Somebody was there in the last ms of it, 4000 at most: 1, or 0. -1: less than half a second was heard */
int  ale_busy_heard(const ale_busy_t *b, int ms);

#ifdef __cplusplus
}
#endif
