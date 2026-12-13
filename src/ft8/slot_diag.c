/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - the FT8 decoder's record of each slot (#228): the switch and the lines (slot_diag.h)
 *
 *  Copyright (c) 2026
 */

#include "slot_diag.h"
#include "audio_worker.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool ft8_slot_diag_wanted_in(const char *env, const char *file) {
    if (env && env[0] == '1' && !env[1]) return true;
    return file && access(file, F_OK) == 0;
}

bool ft8_slot_diag_wanted(void) {
    return ft8_slot_diag_wanted_in(getenv(FT8_SLOT_DIAG_ENV), FT8_SLOT_DIAG_FILE);
}

/* ---- the line ---- */

typedef struct {
    char  *buf;
    size_t n, k;        /* k: the line's length so far, past n when cut short */
} out_t;

static void put(out_t *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void put(out_t *o, const char *fmt, ...) {
    va_list ap;
    int     r;

    if (o->k >= o->n) return;
    va_start(ap, fmt);
    r = vsnprintf(o->buf + o->k, o->n - o->k, fmt, ap);
    va_end(ap);
    if (r > 0) o->k += (size_t)r;
}

/* A time in ms, rounded half away from 0, or null */
static void put_ms(out_t *o, const char *key, int64_t ns) {
    if (ns == FT8_SLOT_DIAG_NONE) put(o, ",\"%s\":null", key);
    else put(o, ",\"%s\":%lld", key, (long long)((ns >= 0 ? ns + 500000 : ns - 500000) / 1000000));
}

size_t ft8_slot_diag_format(char *buf, size_t n, const ft8_slot_diag_t *r, int pan) {
    out_t     o      = {buf, n, 0};
    long long utc_ms = (long long)(r->utc_ns / 1000000);

    if (!n) return 0;
    buf[0] = '\0';
    put(&o, "ft8d {\"v\":%d,\"run\":%u,\"seq\":%u,\"drop\":%u,\"proto\":%d,\"utc\":%lld.%03lld,\"first\":%d",
        FT8_SLOT_DIAG_VERSION, r->run, r->seq, r->drop, r->proto, utc_ms / 1000, utc_ms % 1000, r->first);
    put_ms(&o, "drain", r->drain_ns);
    put_ms(&o, "wf", r->wf_ns);
    put_ms(&o, "det", r->det_ns);
    put_ms(&o, "end", r->end_ns);
    put(&o, ",\"fed\":%u,\"fdrop\":%u,\"sdrop\":%u,\"lost\":%d,\"blk\":%u,\"full\":%u,\"bblk\":%u", r->fed, r->fdrop,
        r->sdrop, r->lost, r->blk, r->full, r->bblk);
    put(&o, ",\"srch\":%u,\"cand\":%u,\"dsrch\":%u,\"disc\":%u,\"try\":%u,\"ok\":%u,\"dup\":%u,\"tfull\":%u,\"unp\":%u"
        ",\"out\":%u", r->dec.searches, r->dec.candidates, r->dec.last_searches, r->dec.last_dropped, r->dec.tried,
        r->dec.decoded, r->dec.duplicates, r->dec.table_full, r->dec.unpack_errors, r->dec.delivered);
    put_ms(&o, "dec", r->dec_ns);
    put_ms(&o, "last", r->last_ns);
    put_ms(&o, "lastc", r->lastc_ns);
    put_ms(&o, "cb", r->cb_ns);
    put_ms(&o, "lcb", r->lcb_ns);
    put_ms(&o, "turn", r->turn_ns);
    put_ms(&o, "turnc", r->turnc_ns);
    put_ms(&o, "cpu", r->cpu_ns);
    put(&o, ",\"rows\":%u,\"rref\":%u,\"wfref\":%u,\"gpn\":%u", r->rows, r->rref, r->wfref, r->gpn);
    put_ms(&o, "gpw", r->gpw_ns);
    put(&o, ",\"gpd\":%u,\"pan\":%d}", r->gpd, pan);
    return o.k < n ? o.k : n - 1;
}

int ft8_slot_diag_flush(struct audio_worker_s *w, int pan, void (*line)(const char *text, void *ctx), void *ctx) {
    ft8_slot_diag_t r;
    char            buf[FT8_SLOT_DIAG_LINE];
    int             n = 0;

    while (audio_worker_diag_take(w, &r)) {
        ft8_slot_diag_format(buf, sizeof(buf), &r, pan);
        if (line) line(buf, ctx);
        n++;
    }
    return n;
}

void ft8_slot_diag_close(struct audio_worker_s *w, int pan, void (*line)(const char *text, void *ctx), void *ctx) {
    uint32_t run, made, dropped;
    char     buf[FT8_SLOT_DIAG_LINE];

    ft8_slot_diag_flush(w, pan, line, ctx);
    if (!audio_worker_diag_totals(w, &run, &made, &dropped)) return;
    snprintf(buf, sizeof(buf), "ft8d {\"v\":%d,\"run\":%u,\"close\":1,\"made\":%u,\"drop\":%u,\"pan\":%d}",
             FT8_SLOT_DIAG_VERSION, run, made, dropped, pan);
    if (line) line(buf, ctx);
}
