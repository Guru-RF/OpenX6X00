/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE's ear (ale_ear.h).
 */

#include "ale_ear.h"

#include <string.h>

/* From the receiver, inside ale_ear_put */
static void heard(const ale_heard_t *h, void *ctx) {
    ale_ear_t *e = ctx;

    if (e->n == ALE_EAR_KEEP) {     /* the station has not asked for half a minute: the oldest goes */
        e->n--;
        memmove(e->heard, e->heard + 1, sizeof(e->heard[0]) * (size_t)e->n);
        memmove(e->ended, e->ended + 1, sizeof(e->ended[0]) * (size_t)e->n);
    }
    e->heard[e->n]   = *h;
    e->ended[e->n++] = e->put_at + (int64_t)h->at * 1000 / ALE_RX_RATE;
}

bool ale_ear_open(ale_ear_t *e, int64_t now) {
    memset(e, 0, sizeof(*e));
    e->rx = ale_rx_new(heard, e);
    if (!e->rx) return false;
    pthread_mutex_init(&e->mux, NULL);
    ale_busy_start(&e->busy);
    e->block_at = now;
    return true;
}

void ale_ear_close(ale_ear_t *e) {
    if (!e->rx) return;
    ale_rx_free(e->rx);
    e->rx = NULL;
    pthread_mutex_destroy(&e->mux);
}

void ale_ear_put(ale_ear_t *e, const float *x, size_t n, int64_t now) {
    uint64_t before;

    pthread_mutex_lock(&e->mux);
    before = ale_rx_samples(e->rx);
    /* The time of the receiver's sample 0, so that this block's last one is now */
    e->put_at = now - (int64_t)(before + n) * 1000 / ALE_RX_RATE;
    ale_rx_put(e->rx, x, n);
    if (before + n > e->busy_from) {
        size_t skip = before < e->busy_from ? (size_t)(e->busy_from - before) : 0;

        ale_busy_put(&e->busy, x + skip, n - skip);
    }
    e->block_at = now;
    pthread_mutex_unlock(&e->mux);
}

void ale_ear_fresh(ale_ear_t *e, int ms, int64_t now) {
    pthread_mutex_lock(&e->mux);
    ms += (int)(now - e->block_at);         /* heard since the last block, and not here yet */
    ale_rx_restart(e->rx, ms);
    ale_busy_start(&e->busy);
    e->busy_from = ale_rx_samples(e->rx) + (uint64_t)ms * ALE_RX_RATE / 1000;
    e->n         = 0;
    pthread_mutex_unlock(&e->mux);
}

int ale_ear_busy(ale_ear_t *e, int ms, int64_t now) {
    int r;

    pthread_mutex_lock(&e->mux);
    r = ale_busy_heard(&e->busy, ms - (int)(now - e->block_at));
    pthread_mutex_unlock(&e->mux);
    return r;
}

bool ale_ear_next(ale_ear_t *e, ale_heard_t *h, int64_t *ended) {
    bool any;

    pthread_mutex_lock(&e->mux);
    any = e->n > 0;
    if (any) {
        *h     = e->heard[0];
        *ended = e->ended[0];
        e->n--;
        memmove(e->heard, e->heard + 1, sizeof(e->heard[0]) * (size_t)e->n);
        memmove(e->ended, e->ended + 1, sizeof(e->ended[0]) * (size_t)e->n);
    }
    pthread_mutex_unlock(&e->mux);
    return any;
}
