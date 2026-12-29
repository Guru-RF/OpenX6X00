/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE's ear (#272): between the audio thread, which hands the receiver's audio over in blocks of a tenth of a
 *  second, and the station's (ale_link.c). It keeps what the receiver heard until the station asks, with the time each
 *  of it ended, and it knows how old the last block is: a time counted back from now is a time on the air.
 *
 *  Times are in milliseconds of one clock, the same for all of them.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "ale_modem.h"

#include <pthread.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ALE_EAR_KEEP 64

typedef struct {
    pthread_mutex_t mux;
    ale_rx_t       *rx;
    ale_busy_t      busy;
    uint64_t        busy_from;      /* the busy detector does not look at the samples before */
    int64_t         block_at;       /* when the last block came, and that is when its last sample was heard */
    int64_t         put_at;         /* the block being looked at */
    ale_heard_t     heard[ALE_EAR_KEEP];
    int64_t         ended[ALE_EAR_KEEP];
    int             n;
} ale_ear_t;

bool ale_ear_open(ale_ear_t *e, int64_t now);       /* false: no memory */
void ale_ear_close(ale_ear_t *e);       /* no more blocks may come then */

/* On the audio thread: at ALE_RX_RATE */
void ale_ear_put(ale_ear_t *e, const float *x, size_t n, int64_t now);

/* What was heard so far is forgotten, and so is all that is heard until ms from now */
void ale_ear_fresh(ale_ear_t *e, int ms, int64_t now);
/* As ale_busy_heard, for the ms before now: what of them has not come in yet is not known, and not made up from before */
int  ale_ear_busy(ale_ear_t *e, int ms, int64_t now);
/* The next thing the receiver heard, and when it ended. False: there is no more */
bool ale_ear_next(ale_ear_t *e, ale_heard_t *h, int64_t *ended);

#ifdef __cplusplus
}
#endif
