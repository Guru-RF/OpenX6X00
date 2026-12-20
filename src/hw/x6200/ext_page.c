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
    return info && len >= EXT_PAGE_INFO_LEN && word_at(info) >= EXT_PAGE_LAYOUT && word_at(info + 4) == EXT_PAGE_RATE;
}

void ext_page_start(ext_page_t *e, const uint8_t *info, unsigned len) {
    e->present      = ext_page_info_ok(info, len);
    e->cessb_on     = EXT_PAGE_CESSB_ON;
    e->cessb_tenths = EXT_PAGE_CESSB_TENTHS;
    e->sent         = EXT_PAGE_NOT_SENT;
    atomic_store(&e->stale, true);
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

void ext_page_block(uint32_t cessb, uint8_t block[EXT_PAGE_CMD_LEN]) {
    uint8_t *w = block + EXT_PAGE_WORD_CESSB * 4u;

    memset(block, 0xFF, EXT_PAGE_CMD_LEN);
    w[0] = cessb & 0xFF;
    w[1] = cessb >> 8 & 0xFF;
    w[2] = cessb >> 16 & 0xFF;
    w[3] = cessb >> 24 & 0xFF;
}

void ext_page_restarted(ext_page_t *e) {
    atomic_store(&e->stale, true);
}

/* The magic when it is due, then the block. A restart that comes in from another thread while this runs stays due:
 * the flag is taken before the first write, not cleared after the last */
static bool send(ext_page_t *e, ext_page_write_t write, void *ctx) {
    uint8_t  block[EXT_PAGE_CMD_LEN];
    uint32_t word = cessb_word(e->cessb_on, e->cessb_tenths);

    if (atomic_exchange(&e->stale, false)
        && !write(ctx, EXT_PAGE_MAGIC_ADDR, (const uint8_t *)EXT_PAGE_MAGIC, EXT_PAGE_MAGIC_LEN)) {
        e->sent = EXT_PAGE_NOT_SENT;
        atomic_store(&e->stale, true);
        return false;
    }
    ext_page_block(word, block);
    if (!write(ctx, EXT_PAGE_CMD_ADDR, block, EXT_PAGE_CMD_LEN)) {
        /* The base may have part of it, or have started again: the magic too next time */
        e->sent = EXT_PAGE_NOT_SENT;
        atomic_store(&e->stale, true);
        return false;
    }
    e->sent = word;
    return true;
}

/* The word as it is now: sent when the base does not have it, or may have lost it */
static bool changed(ext_page_t *e, ext_page_write_t write, void *ctx) {
    if (!atomic_load(&e->stale) && e->sent == cessb_word(e->cessb_on, e->cessb_tenths)) {
        return false;
    }
    return send(e, write, ctx);
}

bool ext_page_cessb_on(ext_page_t *e, bool on, ext_page_write_t write, void *ctx) {
    if (!e->present) {
        return false;
    }
    e->cessb_on = on;
    return changed(e, write, ctx);
}

bool ext_page_cessb_level(ext_page_t *e, float db, ext_page_write_t write, void *ctx) {
    if (!e->present) {
        return false;
    }
    e->cessb_tenths = tenths(db);
    return changed(e, write, ctx);
}

bool ext_page_settle(ext_page_t *e, ext_page_write_t write, void *ctx) {
    if (!e->present || !atomic_load(&e->stale)) {
        return true;
    }
    return send(e, write, ctx);
}
