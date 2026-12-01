/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - the FT8 decoder's record of each slot (#228)
 *
 *  Copyright (c) 2026
 */

/*
 *  Off unless asked for on the radio: X6100_FT8_DIAG=1 in the GUI's environment, or an empty file
 *  FT8_SLOT_DIAG_FILE there as the decoder starts (the FT8, FT4 or FT2 app opens, its dial or mode changes).
 *  Off, the decoder reads no clock and keeps nothing for it, and nothing is written.
 *
 *  On, the decoder thread (audio_worker.c) makes one record a slot, numbers only: no call, no message. It goes into
 *  a ring of the decoder's own, never waited on: a record with no room is dropped and counted, and its number is
 *  missing from the ones after. The GUI thread takes them (ft8_window.c, once a second) and writes each as one line
 *  "ft8d {...}" to the GUI's log (stderr, /tmp/x6100_log.txt) and to the Panel's clients, beside "ft8 {...}". The
 *  decoder's stop adds a line with "close":1, the records made and dropped.
 *
 *  A slot's record covers its audio from the drain that began it to the drain after its last pass (audio_worker.c:
 *  the waterfall of a slot starts with the first sample fed after the drain), and the decoder thread's turns up to
 *  the end of the one that ran that last pass. Times in ms; null where not known. The fields, in the line's order:
 *
 *    v      1, this format          run   the decoder's start this GUI run, from 1   seq   the record, from 1
 *    drop   records dropped so far in this run (no room in the ring)                proto 0 FT4, 1 FT8, 2 FT2
 *    utc    the slot's start, s since 1970 (UTC)
 *    first  1: the run's first, its audio began as the decoder started (a part of a slot)
 *    drain  its audio kept from this long after the slot's start (null for the first)
 *    wf     the waterfall's first sample, by its time stamp, from the slot's start (null: not known)
 *    det    the decoder thread saw the slot's end this long after it (its 100 ms pace, a long turn before)
 *    end    the drain after the slot's last pass, from the slot's end: the next slot's drain
 *    fed    samples taken into the 3 s buffer;  fdrop, sdrop: fragments, samples refused, the buffer full
 *    lost   1: audio was refused before the slot's last block: its decodes after that have no time stamp
 *    blk    blocks (symbols) put into the decoder;  full: waterfalls decoded on filling up, before the slot's end
 *    bblk   blocks of the waterfall decoded at the slot's end
 *    srch   candidate searches;  cand: candidates found;  dsrch, disc: searches made by a last pass, whose
 *           candidates are not decoded, and those candidates
 *    try    candidates decoded;  ok: of which passed LDPC and CRC;  dup: already had;  tfull: lost, the table of
 *           the slot's messages full;  unp: not unpacked;  out: messages handed on
 *    dec    time in the decoder's passes (their callbacks too);  last, lastc: in its last passes, wall and the thread's
 *           CPU;  cb, lcb: in the app's callback for each message, all and in last passes
 *    turn, turnc  the longest turn of the decoder thread (one pass of its loop, not its sleep), wall and CPU
 *    cpu    the thread's CPU over the record's turns
 *    rows   decodes' rows offered to the GUI's queue;  rref: refused (the queue full: the row is lost)
 *    wfref  waterfall rows refused;  gpn, gpw, gpd: GUI jobs that found the queue full, the decoder's wait for room,
 *           those dropped after it
 *    pan    the Panel's clients as the line was written
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "worker.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FT8_SLOT_DIAG_VERSION 1
#define FT8_SLOT_DIAG_ENV     "X6100_FT8_DIAG"
#define FT8_SLOT_DIAG_FILE    "/tmp/x6100-ft8-diag"
#define FT8_SLOT_DIAG_NONE    INT64_MIN       /* a time not known */
#define FT8_SLOT_DIAG_LINE    1024            /* room for a line, its NUL too */

typedef struct {
    uint32_t           run, seq, drop;
    int                proto;
    bool               first, lost;
    int64_t            utc_ns;                /* the slot's start, CLOCK_REALTIME */
    int64_t            drain_ns, wf_ns;       /* from the slot's start; FT8_SLOT_DIAG_NONE */
    int64_t            det_ns, end_ns;        /* from the slot's end */
    uint32_t           fed, fdrop, sdrop;
    uint32_t           blk, full, bblk;
    ftx_worker_stats_t dec;
    int64_t            dec_ns, last_ns, lastc_ns, cb_ns, lcb_ns, turn_ns, turnc_ns, cpu_ns;
    uint32_t           rows, rref, wfref, gpn, gpd;
    int64_t            gpw_ns;
} ft8_slot_diag_t;

struct audio_worker_s;

/* Asked for: env's value "1", or the file there. ft8_slot_diag_wanted() with the radio's: X6100_FT8_DIAG, the file
 * FT8_SLOT_DIAG_FILE. As the decoder starts, not after */
bool ft8_slot_diag_wanted_in(const char *env, const char *file);
bool ft8_slot_diag_wanted(void);

/* The line of a record, "ft8d {...}", with the Panel's clients now; its length (cut short if n is too small) */
size_t ft8_slot_diag_format(char *buf, size_t n, const ft8_slot_diag_t *r, int pan);

/* The records the decoder made since the last call, each to line() as its line; how many. On the thread that takes
 * the records (the GUI's): nothing when its record is off */
int ft8_slot_diag_flush(struct audio_worker_s *w, int pan, void (*line)(const char *text, void *ctx), void *ctx);

/* After audio_worker_stop(): the records still in, then the run's last line, "close":1 with the records made and
 * dropped (the slot under way has none) */
void ft8_slot_diag_close(struct audio_worker_s *w, int pan, void (*line)(const char *text, void *ctx), void *ctx);

#ifdef __cplusplus
}
#endif
