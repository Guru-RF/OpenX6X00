/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE's memory of the channels (ale_lqa.h).
 */

#include "ale_lqa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NOT_KNOWN   31      /* a SINAD or a BER */
#define RANKED      32      /* stations a call to many goes by */

/* ---- The order (A.5.4.5) ---- */

typedef struct {
    int failed, missing, sum;
    int tie_missing, tie;       /* where those are equal */
} rank_t;

static void count(rank_t *r, int cost) {
    if (cost == ALE_COST_FAILED) r->failed++;
    else if (cost == ALE_COST_NONE) r->missing++;
    else r->sum += cost;
}

static bool better(const rank_t *a, const rank_t *b) {
    if (a->failed != b->failed) return a->failed < b->failed;
    if (a->missing != b->missing) return a->missing < b->missing;
    if (a->sum != b->sum) return a->sum < b->sum;
    if (a->tie_missing != b->tie_missing) return a->tie_missing < b->tie_missing;
    return a->tie < b->tie;
}

void ale_order(const ale_cost_t *cost, int stations, int channels, bool one_way, int *order) {
    rank_t *rank = calloc((size_t)(channels > 0 ? channels : 1), sizeof(*rank));

    for (int c = 0; c < channels; c++) {
        order[c] = c;
        if (!rank) continue;
        for (int s = 0; s < stations; s++) {
            const ale_cost_t *k = &cost[s * channels + c];

            count(&rank[c], k->to);
            if (one_way) {
                if (k->from >= 0) rank[c].tie += k->from;
                else rank[c].tie_missing++;
                continue;
            }
            count(&rank[c], k->from);
            if (k->from >= 0 && k->to >= 0) rank[c].tie += abs(k->from - k->to);
        }
    }
    for (int i = 1; rank && i < channels; i++)          /* few of them, and equals stay as they were */
        for (int k = i; k > 0 && better(&rank[order[k]], &rank[order[k - 1]]); k--) {
            int was = order[k];

            order[k]     = order[k - 1];
            order[k - 1] = was;
        }
    free(rank);
}

/* ---- The memory ---- */

bool ale_lqa_open(ale_lqa_t *l) {
    l->e       = calloc(ALE_LQA_MAX, sizeof(*l->e));
    l->n       = 0;
    l->changed = false;
    return l->e != NULL;
}

void ale_lqa_close(ale_lqa_t *l) {
    free(l->e);
    l->e = NULL;
    l->n = 0;
}

static int64_t newest(const ale_lqa_entry_t *e) {
    int64_t t = e->rx_at > e->tx_at ? e->rx_at : e->tx_at;

    return t > e->fail_at ? t : e->fail_at;
}

static ale_lqa_entry_t *find(const ale_lqa_t *l, const char *addr, int32_t hz) {
    for (int i = 0; i < l->n; i++)
        if (l->e[i].hz == hz && !strcmp(l->e[i].addr, addr)) return &l->e[i];
    return NULL;
}

/* Its place, a new one when it has none: when all are taken the one longest not heard of makes room */
static ale_lqa_entry_t *place(ale_lqa_t *l, const char *addr, int32_t hz) {
    ale_lqa_entry_t *e;

    if (!l->e || ale_addr_type(addr) != ALE_ADDR_PLAIN) return NULL;
    l->changed = true;
    e = find(l, addr, hz);
    if (e) return e;
    if (l->n < ALE_LQA_MAX) {
        e = &l->e[l->n++];
    } else {
        e = l->e;
        for (int i = 1; i < l->n; i++)
            if (newest(&l->e[i]) < newest(e)) e = &l->e[i];
    }
    memset(e, 0, sizeof(*e));
    strcpy(e->addr, addr);
    e->hz       = hz;
    e->rx_sinad = e->rx_ber = e->tx_sinad = e->tx_ber = NOT_KNOWN;
    return e;
}

void ale_lqa_heard(ale_lqa_t *l, const char *addr, int32_t hz, uint8_t sinad, uint8_t ber, int64_t now) {
    ale_lqa_entry_t *e = place(l, addr, hz);

    if (!e) return;
    e->rx_sinad = sinad;
    e->rx_ber   = ber;
    e->rx_at    = now;
}

void ale_lqa_told(ale_lqa_t *l, const char *addr, int32_t hz, uint8_t sinad, uint8_t ber, int64_t now) {
    ale_lqa_entry_t *e;

    if (sinad == NOT_KNOWN && ber == NOT_KNOWN) return;
    e = place(l, addr, hz);
    if (!e) return;
    e->tx_sinad = sinad;
    e->tx_ber   = ber;
    e->tx_at    = now;
}

void ale_lqa_failed(ale_lqa_t *l, const char *addr, int32_t hz, int64_t now) {
    ale_lqa_entry_t *e = place(l, addr, hz);

    if (e) e->fail_at = now;
}

void ale_lqa_linked(ale_lqa_t *l, const char *addr, int32_t hz) {
    ale_lqa_entry_t *e = l->e ? find(l, addr, hz) : NULL;

    if (!e || !e->fail_at) return;
    e->fail_at = 0;
    l->changed = true;
}

/* 0 for a clean signal, to 60: the SINAD that lacks to its 30 dB, the votes that were not unanimous, and the age */
static int16_t cost_of(uint8_t sinad, uint8_t ber, int64_t at, int64_t now) {
    int64_t age = now > at ? now - at : 0;

    if (!at || age > ALE_LQA_KEEP_S || (sinad == NOT_KNOWN && ber == NOT_KNOWN)) return ALE_COST_NONE;
    return (int16_t)((sinad == NOT_KNOWN ? 15 : 30 - sinad) + (ber == NOT_KNOWN ? 15 : ber) + age / ALE_LQA_WORSE_S);
}

const ale_lqa_entry_t *ale_lqa_get(const ale_lqa_t *l, const char *addr, int32_t hz) {
    return l->e ? find(l, addr, hz) : NULL;
}

ale_cost_t ale_lqa_cost(const ale_lqa_t *l, const char *addr, int32_t hz, int64_t now) {
    const ale_lqa_entry_t *e = ale_lqa_get(l, addr, hz);
    ale_cost_t             c = {ALE_COST_NONE, ALE_COST_NONE};

    if (!e) return c;
    c.from = cost_of(e->rx_sinad, e->rx_ber, e->rx_at, now);
    c.to   = cost_of(e->tx_sinad, e->tx_ber, e->tx_at, now);
    if (e->fail_at && now - e->fail_at < ALE_LQA_FAILED_S) c.to = ALE_COST_FAILED;
    return c;
}

int ale_lqa_stations(const ale_lqa_t *l, int64_t now, ale_station_t *out, int max) {
    int n = 0;

    for (int i = 0; i < l->n; i++) {
        const ale_lqa_entry_t *e = &l->e[i];
        ale_station_t         *s = NULL;
        int                    k;

        if (!e->rx_at || now - e->rx_at > ALE_LQA_KEEP_S) continue;
        for (k = 0; k < n; k++)
            if (!strcmp(out[k].addr, e->addr)) s = &out[k];
        if (!s) {
            if (n < max) {
                s = &out[n++];
            } else {                        /* full: in place of the one heard the longest ago */
                s = &out[0];
                for (k = 1; k < n; k++)
                    if (out[k].at < s->at) s = &out[k];
                if (s->at >= e->rx_at) continue;
            }
            memset(s, 0, sizeof(*s));
            strcpy(s->addr, e->addr);
        }
        if (!s->hz || (e->rx_sinad != NOT_KNOWN && (s->sinad == NOT_KNOWN || e->rx_sinad > s->sinad))) {
            s->hz    = e->hz;
            s->sinad = e->rx_sinad;
        }
        if (e->rx_at > s->at) s->at = e->rx_at;
    }
    for (int i = 1; i < n; i++)
        for (int k = i; k > 0 && out[k].at > out[k - 1].at; k--) {
            ale_station_t was = out[k];

            out[k]     = out[k - 1];
            out[k - 1] = was;
        }
    return n;
}

int ale_lqa_order(const ale_lqa_t *l, const char *to, const int32_t *hz, int channels, bool one_way, int64_t now,
                  int *order) {
    ale_station_t *known = NULL;
    ale_cost_t    *cost;
    int            n = 0, used = 0;

    if (ale_addr_type(to) != ALE_ADDR_PLAIN) {
        known = calloc(ALE_LQA_MAX, sizeof(*known));
        n     = known && l->e ? ale_lqa_stations(l, now, known, ALE_LQA_MAX) : 0;
    }
    cost = calloc((size_t)RANKED * (size_t)(channels > 0 ? channels : 1), sizeof(*cost));
    if (!known && cost) {
        for (int c = 0; c < channels; c++) cost[c] = ale_lqa_cost(l, to, hz[c], now);
        used = 1;
    }
    for (int i = 0; cost && i < n && used < RANKED; i++) {
        ale_self_t it = {0};

        strcpy(it.addr, known[i].addr);
        if (ale_call_for(&it, to, NULL) == ALE_CALL_OTHER) continue;
        for (int c = 0; c < channels; c++)
            cost[used * channels + c] = ale_lqa_cost(l, it.addr, hz[c], now);
        used++;
    }
    ale_order(cost, cost ? used : 0, channels, one_way, order);
    free(cost);
    free(known);
    return used;
}

/* ---- On the card ---- */

bool ale_lqa_save(ale_lqa_t *l, const char *path) {
    char  tmp[256];
    FILE *f;
    bool  ok;

    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "w");
    if (!f) return false;
    fprintf(f, "# address Hz | heard here: SINAD BER when | as it heard us: SINAD BER when | call failed when\n");
    for (int i = 0; i < l->n; i++) {
        const ale_lqa_entry_t *e = &l->e[i];

        fprintf(f, "%s %d %u %u %lld %u %u %lld %lld\n", e->addr, (int)e->hz, e->rx_sinad, e->rx_ber,
                (long long)e->rx_at, e->tx_sinad, e->tx_ber, (long long)e->tx_at, (long long)e->fail_at);
    }
    ok = !ferror(f) && !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok && !rename(tmp, path);
    if (ok) l->changed = false;
    else unlink(tmp);
    return ok;
}

bool ale_lqa_read(ale_lqa_t *l, const char *path) {
    char  line[160];
    FILE *f = fopen(path, "r");
    bool  was = l->changed;

    if (!f) return false;
    while (fgets(line, sizeof(line), f)) {
        char             addr[32];
        int              hz;
        unsigned         q[4];
        long long        t[3];
        ale_lqa_entry_t *e;

        if (sscanf(line, "%31s %d %u %u %lld %u %u %lld %lld", addr, &hz, &q[0], &q[1], &t[0], &q[2], &q[3], &t[1],
                   &t[2]) != 9 || strlen(addr) >= ALE_ADDR_LEN || hz <= 0 || q[0] > 31 || q[1] > 31 || q[2] > 31 ||
            q[3] > 31 || t[0] < 0 || t[1] < 0 || t[2] < 0)
            continue;
        e = place(l, addr, hz);
        if (!e) continue;
        e->rx_sinad = (uint8_t)q[0];
        e->rx_ber   = (uint8_t)q[1];
        e->tx_sinad = (uint8_t)q[2];
        e->tx_ber   = (uint8_t)q[3];
        e->rx_at    = t[0];
        e->tx_at    = t[1];
        e->fail_at  = t[2];
    }
    fclose(f);
    l->changed = was;
    return true;
}
