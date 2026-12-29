/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE's memory of the channels (MIL-STD-188-141D A.5.4; #272): how each station was heard on each of them, how it
 *  heard this one when it said so, and where a call to it failed. From that the order in which a call tries them: the
 *  best one first. No radio in here; ale_link.c writes and asks, tools/ale tests it.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "ale.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- The order of the channels ---- */

#define ALE_COST_NONE   (-1)    /* not known */
#define ALE_COST_FAILED (-2)    /* a call failed there */

/* One station on one channel, the smaller the better: how it was heard here, and how it heard us */
typedef struct {
    int16_t from, to;
} ale_cost_t;

/* The channels, best first, for a call to these stations: cost[station * channels + channel]. The best is the one where
 * no call failed, the most is known, the sum is the smallest and the two directions are the closest. one_way: nobody
 * will reply, so only how they hear us counts, and how they were heard where that is equal. What is equal stays in the
 * order it came */
void ale_order(const ale_cost_t *cost, int stations, int channels, bool one_way, int *order);

/* ---- The memory ---- */

#define ALE_LQA_MAX      4000                   /* a station on a channel each; the standard asks for as many */
#define ALE_LQA_KEEP_S   (12 * 3600)            /* the ionosphere is another one by then */
#define ALE_LQA_WORSE_S  (20 * 60)              /* a point worse for each of these */
#define ALE_LQA_FAILED_S 3600                   /* a failed call counts for as long */

typedef struct {
    char    addr[ALE_ADDR_LEN];
    int32_t hz;
    uint8_t rx_sinad, rx_ber;       /* how it was heard here (ale_read_quality) */
    uint8_t tx_sinad, tx_ber;       /* how it heard us, from its report */
    int64_t rx_at, tx_at, fail_at;  /* when, in seconds; 0 never */
} ale_lqa_entry_t;

typedef struct {
    ale_lqa_entry_t *e;
    int              n;
    bool             changed;       /* since it was read or saved */
} ale_lqa_t;

bool ale_lqa_open(ale_lqa_t *l);    /* empty; false: no memory */
void ale_lqa_close(ale_lqa_t *l);

void ale_lqa_heard(ale_lqa_t *l, const char *addr, int32_t hz, uint8_t sinad, uint8_t ber, int64_t now);
void ale_lqa_told(ale_lqa_t *l, const char *addr, int32_t hz, uint8_t sinad, uint8_t ber, int64_t now);
void ale_lqa_failed(ale_lqa_t *l, const char *addr, int32_t hz, int64_t now);
void ale_lqa_linked(ale_lqa_t *l, const char *addr, int32_t hz);    /* a failure before it no longer counts */

const ale_lqa_entry_t *ale_lqa_get(const ale_lqa_t *l, const char *addr, int32_t hz);     /* NULL: none */
ale_cost_t ale_lqa_cost(const ale_lqa_t *l, const char *addr, int32_t hz, int64_t now);

/* The order for a call to an address: a station's, a pattern's (the stations known that it means, the last heard
 * first), or a net's, given as ALE_ALLCALL. Its best channel's place is order[0]. How many stations it went by */
int ale_lqa_order(const ale_lqa_t *l, const char *to, const int32_t *hz, int channels, bool one_way, int64_t now,
                  int *order);

/* The stations heard, the last one first, each with the channel it was heard best on */
typedef struct {
    char    addr[ALE_ADDR_LEN];
    int32_t hz;
    uint8_t sinad;
    int64_t at;         /* heard last, on any channel */
} ale_station_t;

int ale_lqa_stations(const ale_lqa_t *l, int64_t now, ale_station_t *out, int max);

/* A line of text each. Read adds to what there is; a line that makes no sense is left out */
bool ale_lqa_save(ale_lqa_t *l, const char *path);
bool ale_lqa_read(ale_lqa_t *l, const char *path);

#ifdef __cplusplus
}
#endif
