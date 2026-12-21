/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the X6200's extended page, of gdyuldin's base firmware (ext_page.h)
 *
 *  Copyright (c) 2026 RF.Guru
 */

#include "ext_page.h"

#include <math.h>
#include <string.h>

static uint32_t word_at(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* The samples in a frame (the third word) are not looked at: the GUI does not read the base's audio by them */
bool ext_page_info_ok(const uint8_t *info, unsigned len) {
    return info && len >= EXT_PAGE_INFO_LEN && word_at(info) == EXT_PAGE_LAYOUT && word_at(info + 4) == EXT_PAGE_RATE;
}

void ext_page_start(ext_page_t *e, uint8_t gen) {
    e->present      = false;
    e->cessb_on     = EXT_PAGE_CESSB_ON;
    e->cessb_tenths = EXT_PAGE_CESSB_TENTHS;
    e->on_set       = false;
    e->level_set    = false;
    e->tx_low       = EXT_PAGE_TX_LOW_HZ;
    e->tx_high      = EXT_PAGE_TX_HIGH_HZ;
    e->tx_low_set   = false;
    e->tx_high_set  = false;
    e->cw_on        = EXT_PAGE_CW_PEAK_ON;
    e->cw_tenths    = EXT_PAGE_CW_PEAK_TENTHS;
    e->cw_on_set    = false;
    e->cw_q_set     = false;
    e->gen          = gen;
    e->failed       = false;
    for (unsigned w = 0; w < EXT_PAGE_SET_WORDS; w++) {
        e->sent[w] = EXT_PAGE_NOT_SENT;
    }
    atomic_store(&e->stale, true);
}

bool ext_page_found(ext_page_t *e, const uint8_t *info, unsigned len) {
    if (ext_page_info_ok(info, len)) {
        e->present = true;
    }
    return e->present;
}

radio_base_kind_t ext_page_base(const ext_page_t *e, int left) {
    if (e->present) {
        return RADIO_BASE_OURS;
    }
    return left > 0 ? RADIO_BASE_LOOKING : RADIO_BASE_NOT_OURS;
}

static uint8_t tenths(float db) {
    if (!(db > 0.0f)) {             /* 0 and below, or not a number */
        return 0;
    }
    if (db >= EXT_PAGE_CESSB_MAX / 10.0f) {
        return EXT_PAGE_CESSB_MAX;
    }
    return (uint8_t)lroundf(db * 10.0f);
}

static uint32_t cessb_word(bool on, uint8_t t) {
    return (uint32_t)t << 8 | (on ? 1u : 0u);
}

uint32_t ext_page_cessb_word(bool on, float db) {
    return cessb_word(on, tenths(db));
}

static int32_t within(int32_t v, int32_t min, int32_t max) {
    return v < min ? min : v > max ? max : v;
}

uint32_t ext_page_tx_filter_word(int32_t low_hz, int32_t high_hz) {
    int32_t low  = within(low_hz, EXT_PAGE_TX_MIN_HZ, EXT_PAGE_TX_MAX_HZ);
    int32_t high = within(high_hz, EXT_PAGE_TX_MIN_HZ, EXT_PAGE_TX_MAX_HZ);

    if (high < low + EXT_PAGE_TX_WIDTH_HZ) {
        return EXT_PAGE_NOT_SENT;
    }
    return (uint32_t)low << 16 | (uint32_t)high;
}

static uint8_t q_kept(int32_t q_tenths) {
    return (uint8_t)within(q_tenths, EXT_PAGE_CW_PEAK_MIN, EXT_PAGE_CW_PEAK_MAX);
}

uint32_t ext_page_cw_peak_word(bool on, int32_t q_tenths) {
    return (uint32_t)q_kept(q_tenths) << 8 | (on ? 1u : 0u);
}

void ext_page_block(const uint32_t words[EXT_PAGE_SET_WORDS], uint8_t block[EXT_PAGE_CMD_LEN]) {
    memset(block, 0xFF, EXT_PAGE_CMD_LEN);
    for (unsigned w = 0; w < EXT_PAGE_SET_WORDS; w++) {
        for (unsigned b = 0; b < 4; b++) {
            block[w * 4u + b] = words[w] >> (8u * b) & 0xFF;
        }
    }
}

void ext_page_restarted(ext_page_t *e) {
    atomic_store(&e->stale, true);
}

/* A word as it goes now: the settings, CESSB's with the count of magics sent. EXT_PAGE_NOT_SENT until both of its
 * settings have come since the GUI's start (or for a TX filter that is none) */
static uint32_t word_now(const ext_page_t *e, unsigned w) {
    switch (w) {
        case EXT_PAGE_WORD_TX_FILTER:
            return e->tx_low_set && e->tx_high_set ? ext_page_tx_filter_word(e->tx_low, e->tx_high) : EXT_PAGE_NOT_SENT;
        case EXT_PAGE_WORD_CESSB:
            return e->on_set && e->level_set
                       ? cessb_word(e->cessb_on, e->cessb_tenths) | (uint32_t)e->gen << EXT_PAGE_GEN_SHIFT
                       : EXT_PAGE_NOT_SENT;
        case EXT_PAGE_WORD_CW_PEAK:
            return e->cw_on_set && e->cw_q_set ? ext_page_cw_peak_word(e->cw_on, e->cw_tenths) : EXT_PAGE_NOT_SENT;
        default:
            return EXT_PAGE_NOT_SENT;
    }
}

/* A write did not get through: the base may have part of it, or have started again. The magic and all words next time */
static bool lost(ext_page_t *e) {
    for (unsigned w = 0; w < EXT_PAGE_SET_WORDS; w++) {
        e->sent[w] = EXT_PAGE_NOT_SENT;
    }
    atomic_store(&e->stale, true);
    return false;
}

/* Word `only` in one block, or, when the words are due, every one that has come. The magic first when it is due, and
 * before the TX filter and the CW peak always (ext_page.h). The count goes one up with each magic that was due and
 * was tried: CESSB's word is then not the one the base may remember from a block that reached its closed page. A
 * restart that comes in from another thread while this runs stays due: the flag is taken before the first write, not
 * cleared after the last */
static bool send(ext_page_t *e, unsigned only, ext_page_write_t write, void *ctx) {
    uint32_t words[EXT_PAGE_SET_WORDS];
    uint8_t  block[EXT_PAGE_CMD_LEN];
    bool     due = atomic_exchange(&e->stale, false);

    e->failed = true;
    if (due) {
        e->gen++;
    }
    if ((due || only != EXT_PAGE_WORD_CESSB)
        && !write(ctx, EXT_PAGE_MAGIC_ADDR, (const uint8_t *)EXT_PAGE_MAGIC, EXT_PAGE_MAGIC_LEN)) {
        return lost(e);
    }
    for (unsigned w = 0; w < EXT_PAGE_SET_WORDS; w++) {
        words[w] = due || w == only ? word_now(e, w) : EXT_PAGE_NOT_SENT;
    }
    ext_page_block(words, block);
    if (!write(ctx, EXT_PAGE_CMD_ADDR, block, EXT_PAGE_CMD_LEN)) {
        return lost(e);
    }
    for (unsigned w = 0; w < EXT_PAGE_SET_WORDS; w++) {
        if (words[w] != EXT_PAGE_NOT_SENT) {
            e->sent[w] = words[w];
        }
    }
    e->failed = false;
    return true;
}

/* Something to send to, and to send: the page, and a word whose settings have been said since the GUI's start */
static bool ready(const ext_page_t *e) {
    bool any = false;

    for (unsigned w = 0; w < EXT_PAGE_SET_WORDS; w++) {
        any = any || word_now(e, w) != EXT_PAGE_NOT_SENT;
    }
    return e->present && any;
}

/* The word as it is now: sent when the base does not have it, or may have lost it */
static bool changed(ext_page_t *e, unsigned w, ext_page_write_t write, void *ctx) {
    uint32_t now = word_now(e, w);

    if (!e->present || now == EXT_PAGE_NOT_SENT || (!atomic_load(&e->stale) && e->sent[w] == now)) {
        return false;
    }
    return send(e, w, write, ctx);
}

bool ext_page_cessb_on(ext_page_t *e, bool on, ext_page_write_t write, void *ctx) {
    e->cessb_on = on;
    e->on_set   = true;
    return changed(e, EXT_PAGE_WORD_CESSB, write, ctx);
}

bool ext_page_cessb_level(ext_page_t *e, float db, ext_page_write_t write, void *ctx) {
    e->cessb_tenths = tenths(db);
    e->level_set    = true;
    return changed(e, EXT_PAGE_WORD_CESSB, write, ctx);
}

bool ext_page_tx_filter_low(ext_page_t *e, int32_t hz, ext_page_write_t write, void *ctx) {
    e->tx_low     = hz;
    e->tx_low_set = true;
    return changed(e, EXT_PAGE_WORD_TX_FILTER, write, ctx);
}

bool ext_page_tx_filter_high(ext_page_t *e, int32_t hz, ext_page_write_t write, void *ctx) {
    e->tx_high     = hz;
    e->tx_high_set = true;
    return changed(e, EXT_PAGE_WORD_TX_FILTER, write, ctx);
}

bool ext_page_cw_peak_on(ext_page_t *e, bool on, ext_page_write_t write, void *ctx) {
    e->cw_on     = on;
    e->cw_on_set = true;
    return changed(e, EXT_PAGE_WORD_CW_PEAK, write, ctx);
}

bool ext_page_cw_peak_q(ext_page_t *e, int32_t q_tenths, ext_page_write_t write, void *ctx) {
    e->cw_tenths = q_kept(q_tenths);
    e->cw_q_set  = true;
    return changed(e, EXT_PAGE_WORD_CW_PEAK, write, ctx);
}

bool ext_page_settle(ext_page_t *e, ext_page_write_t write, void *ctx) {
    if (!ready(e) || !atomic_load(&e->stale)) {
        return true;
    }
    return send(e, EXT_PAGE_WORD_CESSB, write, ctx);
}
