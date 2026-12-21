/*
 * Host test of the X6200's extended page (src/hw/x6200/ext_page.c, see the Makefile), on a base of the test's that
 * keeps every write as it came:
 *  - which base: the info block of gdyuldin's firmware (layout 1, 24000 Hz), and what is not one: no answer, zeros,
 *    0xFF, another rate, layout 0, a later layout, a short read
 *  - the CESSB word: on in bit 0, the level in 0.1 dB in bits 8-15: +2.0 dB is 0x00001401 on and 0x00001400 off;
 *    rounded to 0.1 dB, kept within 0 to 6 dB, nothing in the other bits
 *  - the TX filter's word: the low edge in bits 16-31, the high one in bits 0-15: 180 to 2900 Hz is 0x00B40B54; each
 *    kept within 50 to 5900 Hz; no word for two edges less than 50 Hz apart, or the wrong way round
 *  - the CW peak's word: on in bit 0, the Q in tenths in bits 8-15: on at Q 2.0 is 0x00001401; the Q kept within 1.0
 *    to 10.0, nothing in the other bits
 *  - the GUI's own defaults (src/cfg/settings_manager.h), which go to the base at every start: for the TX filter and
 *    the CW peak the base's own start values, so nothing changes there until the owner moves one; their ranges what
 *    the base takes; the texts in Settings what the base starts with
 *  - the command block: 32 bytes, the lowest byte first, 0xFFFFFFFF in every word but the one it is for, and in words
 *    3 to 7 whatever happens: looked at in every write of every case here
 *  - the order: nothing before both settings have come; then the magic "R2RFE_FW" at 0x4000 first, once, then the
 *    block at 0x4100; later changes the block alone, always whole; a word the base has already is not sent again
 *  - the TX filter and the CW peak: the same, each word in a block of its own, but the magic before every one; words
 *    that are due all in one block
 *  - the count in bits 16-23 of the word as sent: one up with every magic, the same between two; bits 24-31 at 0, so
 *    never the "not sent" word
 *  - after a restart of the base: the magic and the word as they are now again, on the next change or by themselves
 *    (ext_page_settle); nothing written when nothing is due
 *  - a write that fails, the magic's or the block's: false, due again, the magic first the next time
 *  - a restart that comes in from another thread while a send runs: still due after it
 *  - a base that does as the firmware does (a word to a closed page remembered, not applied): started again
 *    unnoticed, a setting sent to its closed page, then the restart noticed: the base has the setting all the same;
 *    the TX filter's and the CW peak's at once, their magic opening the page
 *  - the page found only later: the settings that came before go then
 *  - Xiegu's base: no write at all, whatever is called
 */
#include "ext_page.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;

#define CHECK(cond, ...)                                                    \
    do {                                                                    \
        checks++;                                                           \
        if (!(cond)) {                                                      \
            fails++;                                                        \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                     \
            printf(__VA_ARGS__);                                            \
            printf("\n");                                                   \
        }                                                                   \
    } while (0)

/* A stand-in base: the writes as they came, the one to fail (0: none), and the one a restart comes in at */
#define WRITES 16

typedef struct {
    uint16_t    reg[WRITES];
    uint16_t    len[WRITES];
    uint8_t     data[WRITES][64];
    unsigned    n;
    unsigned    fail_at;        /* 1-based */
    unsigned    restart_at;     /* 1-based: the base is reset (another thread's) as this write goes */
    ext_page_t *e;
} base_t;

static uint32_t word(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Every write of every case: the 8 bytes of the magic at 0x4000, or a whole block of 32 bytes at 0x4100 with words 3
 * to 7 at 0xFFFFFFFF. Anything else is counted, and none may be */
static unsigned writes, odd;

static void look(uint16_t reg, const uint8_t *buf, uint16_t len) {
    bool ok = reg == 0x4000 ? len == 8 && !memcmp(buf, "R2RFE_FW", 8) : reg == 0x4100 && len == 32;

    for (unsigned w = 3; ok && reg == 0x4100 && w < 8; w++) {
        ok = word(buf + 4 * w) == 0xFFFFFFFFu;
    }
    writes++;
    odd += !ok;
}

static bool base_write(void *ctx, uint16_t reg, const uint8_t *buf, uint16_t len) {
    base_t *b = ctx;

    look(reg, buf, len);
    if (b->n < WRITES) {
        b->reg[b->n] = reg;
        b->len[b->n] = len;
        memcpy(b->data[b->n], buf, len > 64 ? 64 : len);
    }
    b->n++;
    if (b->restart_at == b->n && b->e) {
        ext_page_restarted(b->e);
    }
    return b->fail_at != b->n;
}

/* Write i is the magic: 8 bytes at 0x4000 */
static bool is_magic(const base_t *b, unsigned i) {
    return i < b->n && b->reg[i] == 0x4000 && b->len[i] == 8 && !memcmp(b->data[i], "R2RFE_FW", 8);
}

/* A word that is not in a block */
#define NONE 0xFFFFFFFFu

/* Write i is the whole command block with these words 0 to 2, CESSB's whatever its count: 32 bytes at 0x4100, bits
 * 24-31 of the CESSB word at 0, 0xFFFFFFFF in words 3 to 7 */
static bool is_block3(const base_t *b, unsigned i, uint32_t tx, uint32_t cessb, uint32_t cw) {
    const uint32_t want[3] = {tx, cessb, cw};

    if (i >= b->n || b->reg[i] != 0x4100 || b->len[i] != 32) {
        return false;
    }
    for (unsigned w = 0; w < 8; w++) {
        uint32_t v = word(b->data[i] + 4 * w);

        if (w == 1 && cessb != NONE ? (v & 0xFF00FFFFu) != cessb : v != (w < 3 ? want[w] : NONE)) {
            return false;
        }
    }
    return true;
}

/* The block with a CESSB word alone: 0xFFFFFFFF in the seven others */
static bool is_block(const base_t *b, unsigned i, uint32_t cessb) {
    return is_block3(b, i, NONE, cessb, NONE);
}

/* The count in write i's CESSB word */
static unsigned gen(const base_t *b, unsigned i) {
    return word(b->data[i] + 4) >> 16 & 0xFF;
}

static void info(uint8_t out[12], uint32_t layout, uint32_t rate, uint32_t frame) {
    uint32_t w[3] = {layout, rate, frame};

    for (int i = 0; i < 12; i++) {
        out[i] = w[i / 4] >> (8 * (i % 4)) & 0xFF;
    }
}

static void detection(void) {
    uint8_t    blk[12];
    ext_page_t e;

    info(blk, 1, 24000, 64);
    CHECK(ext_page_info_ok(blk, 12), "layout 1, 24000 Hz, 64 samples: gdyuldin's base");
    CHECK(blk[0] == 1 && blk[4] == 0xC0 && blk[5] == 0x5D && blk[8] == 64, "the test's block, the lowest byte first");
    info(blk, 1, 24000, 128);
    CHECK(ext_page_info_ok(blk, 12), "the samples in a frame are not looked at");
    info(blk, 2, 24000, 64);
    CHECK(!ext_page_info_ok(blk, 12), "a later layout: not one this file knows");
    CHECK(!ext_page_info_ok(NULL, 12), "no answer: not one");
    info(blk, 1, 24000, 64);
    CHECK(!ext_page_info_ok(blk, 11), "a short read: not one");
    info(blk, 0, 24000, 64);
    CHECK(!ext_page_info_ok(blk, 12), "layout 0: not one");
    info(blk, 1, 48000, 64);
    CHECK(!ext_page_info_ok(blk, 12), "another rate: not one");
    info(blk, 1, 0x5DC00000u, 64);
    CHECK(!ext_page_info_ok(blk, 12), "24000 the highest byte first: not one");
    memset(blk, 0, 12);
    CHECK(!ext_page_info_ok(blk, 12), "zeros: not one");
    memset(blk, 0xFF, 12);
    CHECK(!ext_page_info_ok(blk, 12), "0xFF: not one");
    memcpy(blk, "V1.0.8\0\0\0\0\0\0", 12);
    CHECK(!ext_page_info_ok(blk, 12), "a piece of Xiegu's own map: not one");

    ext_page_start(&e, 7);
    CHECK(!e.present && e.cessb_on && e.cessb_tenths == 20 && !e.on_set && !e.level_set && e.gen == 7
              && e.sent[1] == NONE && atomic_load(&e.stale),
          "the start: no page yet, on at +2.0 dB, neither said, nothing sent, the magic due");
    CHECK(e.tx_low == 180 && e.tx_high == 2900 && !e.tx_low_set && !e.tx_high_set && e.sent[0] == NONE
              && e.cw_on && e.cw_tenths == 20 && !e.cw_on_set && !e.cw_q_set && e.sent[2] == NONE,
          "the start: the TX filter %d to %d Hz (180 to 2900) and the CW peak on at Q %u.%u (2.0), the base's own, "
          "none said nor sent", (int)e.tx_low, (int)e.tx_high, e.cw_tenths / 10, e.cw_tenths % 10);
    CHECK(!ext_page_found(&e, NULL, 12) && !e.present, "no answer: no page");
    info(blk, 1, 24000, 64);
    CHECK(ext_page_found(&e, blk, 12) && e.present, "gdyuldin's block: the page");
    CHECK(ext_page_found(&e, NULL, 12) && e.present, "a read failing after it: still the page");
}

static void words(void) {
    uint8_t blk[32];

    CHECK(ext_page_cessb_word(true, 2.0f) == 0x00001401u, "on, +2.0 dB: 0x%08x", ext_page_cessb_word(true, 2.0f));
    CHECK(ext_page_cessb_word(false, 2.0f) == 0x00001400u, "off, +2.0 dB: 0x%08x", ext_page_cessb_word(false, 2.0f));
    CHECK(ext_page_cessb_word(true, 0.0f) == 0x00000001u, "on, 0 dB: 0x%08x", ext_page_cessb_word(true, 0.0f));
    CHECK(ext_page_cessb_word(false, 0.0f) == 0u, "off, 0 dB: 0x%08x", ext_page_cessb_word(false, 0.0f));
    CHECK(ext_page_cessb_word(true, 6.0f) == 0x00003C01u, "on, +6.0 dB: 0x%08x", ext_page_cessb_word(true, 6.0f));
    CHECK(ext_page_cessb_word(true, 3.7f) == 0x00002501u, "+3.7 dB: 37, rounded: 0x%08x",
          ext_page_cessb_word(true, 3.7f));
    CHECK(ext_page_cessb_word(true, 0.3f) == 0x00000301u, "+0.3 dB: 3, not 2: 0x%08x",
          ext_page_cessb_word(true, 0.3f));
    CHECK(ext_page_cessb_word(true, 5.96f) == 0x00003C01u, "+5.96 dB: 60: 0x%08x", ext_page_cessb_word(true, 5.96f));
    CHECK(ext_page_cessb_word(true, 6.1f) == 0x00003C01u, "above 6 dB: 6 dB: 0x%08x", ext_page_cessb_word(true, 6.1f));
    CHECK(ext_page_cessb_word(false, 25.6f) == 0x00003C00u, "25.6 dB (256 would not fit the byte): 6 dB, off: 0x%08x",
          ext_page_cessb_word(false, 25.6f));
    CHECK(ext_page_cessb_word(true, 1e9f) == 0x00003C01u, "far above: 6 dB: 0x%08x", ext_page_cessb_word(true, 1e9f));
    CHECK(ext_page_cessb_word(true, -1.0f) == 0x00000001u, "below 0: 0 dB, still on: 0x%08x",
          ext_page_cessb_word(true, -1.0f));
    CHECK(ext_page_cessb_word(true, NAN) == 0x00000001u, "not a number: 0 dB: 0x%08x", ext_page_cessb_word(true, NAN));
    for (int t = 0; t <= 60; t++) {
        uint32_t w = ext_page_cessb_word(true, (float)t / 10.0f);

        CHECK(w == ((uint32_t)t << 8 | 1u), "%d.%d dB on: 0x%08x", t / 10, t % 10, w);
        CHECK((w & 0xFFFF00FEu) == 0, "%d.%d dB: only bits 0 and 8-15: 0x%08x", t / 10, t % 10, w);
    }

    memset(blk, 0, sizeof(blk));
    ext_page_block((const uint32_t[3]){NONE, 0x00001401u, NONE}, blk);
    for (int w = 0; w < 8; w++) {
        CHECK(word(blk + 4 * w) == (w == 1 ? 0x00001401u : 0xFFFFFFFFu), "the block's word %d: 0x%08x", w,
              word(blk + 4 * w));
    }
    CHECK(blk[4] == 0x01 && blk[5] == 0x14 && blk[6] == 0 && blk[7] == 0, "word 1 the lowest byte first");
}

static void tx_filter_words(void) {
    uint8_t blk[32];

    CHECK(ext_page_tx_filter_word(180, 2900) == 0x00B40B54u, "180 to 2900 Hz, the base's own start: 0x%08x",
          ext_page_tx_filter_word(180, 2900));
    CHECK(ext_page_tx_filter_word(160, 3000) == 0x00A00BB8u, "160 to 3000 Hz, JS8's: 0x%08x",
          ext_page_tx_filter_word(160, 3000));
    CHECK(ext_page_tx_filter_word(50, 5900) == 0x0032170Cu, "50 to 5900 Hz, the widest: 0x%08x",
          ext_page_tx_filter_word(50, 5900));
    CHECK(ext_page_tx_filter_word(49, 3000) == 0x00320BB8u && ext_page_tx_filter_word(0, 3000) == 0x00320BB8u
              && ext_page_tx_filter_word(-300, 3000) == 0x00320BB8u, "a low edge under 50 Hz: 50: 0x%08x",
          ext_page_tx_filter_word(-300, 3000));
    CHECK(ext_page_tx_filter_word(160, 5901) == 0x00A0170Cu && ext_page_tx_filter_word(160, 70000) == 0x00A0170Cu,
          "a high edge over 5900 Hz: 5900, never into the low one's bits: 0x%08x", ext_page_tx_filter_word(160, 70000));
    CHECK(ext_page_tx_filter_word(300, 350) == 0x012C015Eu, "50 Hz apart: 0x%08x", ext_page_tx_filter_word(300, 350));
    CHECK(ext_page_tx_filter_word(300, 349) == NONE && ext_page_tx_filter_word(300, 300) == NONE
              && ext_page_tx_filter_word(3000, 160) == NONE && ext_page_tx_filter_word(6000, 7000) == NONE
              && ext_page_tx_filter_word(-10, -5) == NONE, "less than 50 Hz apart, or the wrong way round: not sent");

    /* Every pair Settings can make (50 to 400 and 2000 to 4000 Hz, in steps of 10) */
    for (int low = 50; low <= 400; low += 10) {
        for (int high = 2000; high <= 4000; high += 10) {
            uint32_t w = ext_page_tx_filter_word(low, high);

            CHECK(w >> 16 == (uint32_t)low && (w & 0xFFFF) == (uint32_t)high, "%d to %d Hz: 0x%08x", low, high, w);
        }
    }

    memset(blk, 0, sizeof(blk));
    ext_page_block((const uint32_t[3]){0x00A00BB8u, NONE, NONE}, blk);
    for (int w = 0; w < 8; w++) {
        CHECK(word(blk + 4 * w) == (w == 0 ? 0x00A00BB8u : NONE), "the TX filter's block, word %d: 0x%08x", w,
              word(blk + 4 * w));
    }
    CHECK(blk[0] == 0xB8 && blk[1] == 0x0B && blk[2] == 0xA0 && blk[3] == 0x00, "word 0 the lowest byte first");
}

static void cw_peak_words(void) {
    uint8_t blk[32];

    CHECK(ext_page_cw_peak_word(true, 20) == 0x00001401u, "on, Q 2.0, the base's own start: 0x%08x",
          ext_page_cw_peak_word(true, 20));
    CHECK(ext_page_cw_peak_word(true, 40) == 0x00002801u, "on, Q 4.0: 0x%08x", ext_page_cw_peak_word(true, 40));
    CHECK(ext_page_cw_peak_word(false, 40) == 0x00002800u, "off, Q 4.0: 0x%08x", ext_page_cw_peak_word(false, 40));
    CHECK(ext_page_cw_peak_word(true, 10) == 0x00000A01u && ext_page_cw_peak_word(true, 100) == 0x00006401u,
          "Q 1.0 and Q 10.0: 0x%08x, 0x%08x", ext_page_cw_peak_word(true, 10), ext_page_cw_peak_word(true, 100));
    CHECK(ext_page_cw_peak_word(true, 9) == 0x00000A01u && ext_page_cw_peak_word(true, 1) == 0x00000A01u
              && ext_page_cw_peak_word(true, 0) == 0x00000A01u && ext_page_cw_peak_word(true, -40) == 0x00000A01u,
          "below Q 1.0: Q 1.0: 0x%08x", ext_page_cw_peak_word(true, -40));
    CHECK(ext_page_cw_peak_word(true, 101) == 0x00006401u && ext_page_cw_peak_word(true, 256) == 0x00006401u
              && ext_page_cw_peak_word(false, 1 << 30) == 0x00006400u,
          "above Q 10.0 (256 would not fit the byte): Q 10.0: 0x%08x", ext_page_cw_peak_word(true, 256));
    for (int q = 10; q <= 100; q++) {
        uint32_t on = ext_page_cw_peak_word(true, q), off = ext_page_cw_peak_word(false, q);

        CHECK(on == ((uint32_t)q << 8 | 1u) && off == (uint32_t)q << 8, "Q %d.%d: 0x%08x on, 0x%08x off", q / 10,
              q % 10, on, off);
    }

    memset(blk, 0, sizeof(blk));
    ext_page_block((const uint32_t[3]){NONE, NONE, 0x00002801u}, blk);
    for (int w = 0; w < 8; w++) {
        CHECK(word(blk + 4 * w) == (w == 2 ? 0x00002801u : NONE), "the CW peak's block, word %d: 0x%08x", w,
              word(blk + 4 * w));
    }
    CHECK(blk[8] == 0x01 && blk[9] == 0x28 && blk[10] == 0 && blk[11] == 0, "word 2 the lowest byte first");
}

static void start(ext_page_t *e, base_t *b) {
    uint8_t blk[12];

    info(blk, 1, 24000, 64);
    ext_page_start(e, 0);
    ext_page_found(e, blk, 12);
    memset(b, 0, sizeof(*b));
    b->e = e;
}

static void order(void) {
    ext_page_t e;
    base_t     b;

    /* The settings as radio.c sends them at a start, the base's own values: nothing with the first, then the magic
     * and the block */
    start(&e, &b);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 0, "before any setting: nothing (%u writes)", b.n);
    CHECK(!ext_page_cessb_on(&e, true, base_write, &b) && b.n == 0, "on alone: nothing yet (%u writes)", b.n);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 0, "the keepalive between the two: nothing (%u writes)", b.n);
    CHECK(ext_page_cessb_level(&e, 2.0f, base_write, &b), "the level after it: sent");
    CHECK(b.n == 2 && is_magic(&b, 0) && is_block(&b, 1, 0x00001401u), "the magic first, then the block, on +2.0 dB "
          "(%u writes)", b.n);
    CHECK(gen(&b, 1) == 1, "the count one up from the start's: %u", gen(&b, 1));

    /* Changes: the block alone, whole each time, no magic again, the count as it was */
    CHECK(ext_page_cessb_on(&e, false, base_write, &b) && b.n == 3 && is_block(&b, 2, 0x00001400u), "off: the block");
    CHECK(ext_page_cessb_level(&e, 4.5f, base_write, &b) && b.n == 4 && is_block(&b, 3, 0x00002D00u), "+4.5 dB, off");
    CHECK(ext_page_cessb_on(&e, true, base_write, &b) && b.n == 5 && is_block(&b, 4, 0x00002D01u), "on, +4.5 dB");
    CHECK(ext_page_cessb_level(&e, 9.0f, base_write, &b) && b.n == 6 && is_block(&b, 5, 0x00003C01u), "9 dB: 6 dB");
    CHECK(!ext_page_cessb_level(&e, 7.0f, base_write, &b) && b.n == 6, "7 dB: 6 dB again, not sent");
    CHECK(!ext_page_cessb_on(&e, true, base_write, &b) && b.n == 6, "on again: not sent");
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 6, "nothing due: nothing written");
    for (unsigned i = 0; i < b.n; i++) {
        CHECK(i == 0 ? is_magic(&b, i) : b.reg[i] == 0x4100 && b.len[i] == 32 && gen(&b, i) == 1, "write %u: the magic "
              "once, then only whole blocks with the same count (0x%04x, %u bytes)", i, b.reg[i], b.len[i]);
    }

    /* A start with the owner's own values, off and +3.0 dB: one block, with both; never off at the base's +2.0 dB */
    start(&e, &b);
    CHECK(!ext_page_cessb_on(&e, false, base_write, &b) && ext_page_cessb_level(&e, 3.0f, base_write, &b), "off, +3.0");
    CHECK(b.n == 2 && is_magic(&b, 0) && is_block(&b, 1, 0x00001E00u), "the magic, off at +3.0 dB (%u writes)", b.n);

    /* The base started again: by itself (the keepalive's settle), the magic and the word as it is now, its count up */
    ext_page_restarted(&e);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 4 && is_magic(&b, 2) && is_block(&b, 3, 0x00001E00u),
          "after a restart: the magic and the word again (%u writes)", b.n);
    CHECK(gen(&b, 3) == 2, "after a restart: the count %u (2)", gen(&b, 3));
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 4, "once");

    /* Or with the next change, the word the base had before included */
    ext_page_restarted(&e);
    CHECK(ext_page_cessb_on(&e, false, base_write, &b) && b.n == 6 && is_magic(&b, 4) && is_block(&b, 5, 0x00001E00u)
              && gen(&b, 5) == 3, "a restart, then the same setting: sent all the same, the magic first (%u writes)",
          b.n);

    /* The count goes round: never into bits 24-31, never the "not sent" word */
    ext_page_start(&e, 254);
    ext_page_found(&e, (const uint8_t *)"\1\0\0\0\xC0\x5D\0\0\100\0\0\0", 12);
    memset(&b, 0, sizeof(b));
    ext_page_cessb_on(&e, true, base_write, &b);
    ext_page_cessb_level(&e, 6.0f, base_write, &b);
    ext_page_restarted(&e);
    ext_page_settle(&e, base_write, &b);
    ext_page_restarted(&e);
    ext_page_settle(&e, base_write, &b);
    CHECK(b.n == 6 && gen(&b, 1) == 255 && gen(&b, 3) == 0 && gen(&b, 5) == 1, "the count from 254: %u, %u, %u (255, 0, "
          "1)", gen(&b, 1), gen(&b, 3), gen(&b, 5));
    CHECK(is_block(&b, 1, 0x00003C01u) && is_block(&b, 3, 0x00003C01u) && word(b.data[1] + 4) == 0x00FF3C01u,
          "at 255: 0x%08x, not the \"not sent\" word", word(b.data[1] + 4));
}

/* The TX filter and the CW peak, with CESSB beside them */
static void order_two(void) {
    ext_page_t e;
    base_t     b;

    /* As radio.c sends them at a start, the GUI's defaults: the TX filter's edges, CESSB, the CW peak. Nothing with the
     * first half of each; then the magic and a block with that word alone, but no magic for CESSB, the page being
     * open */
    start(&e, &b);
    CHECK(!ext_page_tx_filter_low(&e, 180, base_write, &b) && b.n == 0, "the low edge alone: nothing yet (%u writes)",
          b.n);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 0, "the keepalive between the two: nothing (%u writes)", b.n);
    CHECK(ext_page_tx_filter_high(&e, 2900, base_write, &b) && b.n == 2 && is_magic(&b, 0)
              && is_block3(&b, 1, 0x00B40B54u, NONE, NONE), "the high edge after it: the magic, then word 0 alone (%u "
          "writes)", b.n);
    CHECK(!ext_page_cessb_on(&e, true, base_write, &b) && ext_page_cessb_level(&e, 5.0f, base_write, &b) && b.n == 3
              && is_block(&b, 2, 0x00003201u), "CESSB after it: the block alone, word 1 alone (%u writes)", b.n);
    CHECK(!ext_page_cw_peak_on(&e, true, base_write, &b) && b.n == 3, "the CW peak on alone: nothing yet (%u writes)",
          b.n);
    CHECK(ext_page_cw_peak_q(&e, 20, base_write, &b) && b.n == 5 && is_magic(&b, 3)
              && is_block3(&b, 4, NONE, NONE, 0x00001401u), "its Q after it: the magic, then word 2 alone (%u writes)",
          b.n);
    CHECK(gen(&b, 2) == e.gen && e.gen == 1, "the count: one magic was due (%u)", e.gen);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 5, "nothing due after them (%u writes)", b.n);

    /* The same again: nothing. A change: its word alone, the magic before it */
    CHECK(!ext_page_tx_filter_low(&e, 180, base_write, &b) && !ext_page_tx_filter_high(&e, 2900, base_write, &b)
              && !ext_page_cw_peak_on(&e, true, base_write, &b) && !ext_page_cw_peak_q(&e, 20, base_write, &b)
              && b.n == 5, "the same settings again: not sent (%u writes)", b.n);
    CHECK(ext_page_tx_filter_low(&e, 200, base_write, &b) && b.n == 7 && is_magic(&b, 5)
              && is_block3(&b, 6, 0x00C80B54u, NONE, NONE), "200 Hz: the magic, 200 to 2900 (%u writes)", b.n);
    CHECK(ext_page_cw_peak_on(&e, false, base_write, &b) && b.n == 9 && is_magic(&b, 7)
              && is_block3(&b, 8, NONE, NONE, 0x00001400u), "the CW peak off, its Q kept (%u writes)", b.n);
    CHECK(ext_page_cw_peak_q(&e, 21, base_write, &b) && b.n == 11 && is_block3(&b, 10, NONE, NONE, 0x00001500u),
          "Q 2.1, off (%u writes)", b.n);
    CHECK(ext_page_cw_peak_q(&e, 500, base_write, &b) && b.n == 13 && is_block3(&b, 12, NONE, NONE, 0x00006400u)
              && !ext_page_cw_peak_q(&e, 101, base_write, &b) && b.n == 13, "Q 50: Q 10.0; then Q 10.1: not sent (%u "
          "writes)", b.n);

    /* Edges that make no filter: nothing sent, the base keeps what it has; put right, sent again */
    CHECK(!ext_page_tx_filter_high(&e, 210, base_write, &b) && b.n == 13, "200 to 210 Hz: not sent (%u writes)", b.n);
    CHECK(!ext_page_tx_filter_high(&e, 2900, base_write, &b) && b.n == 13, "back to 2900 Hz: the base has it already");
    CHECK(ext_page_tx_filter_high(&e, 2700, base_write, &b) && b.n == 15 && is_block3(&b, 14, 0x00C80A8Cu, NONE, NONE),
          "200 to 2700 Hz (%u writes)", b.n);

    /* The base started again: all three words as they are now, in one block, after one magic; once */
    b.n = 0;
    ext_page_restarted(&e);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 2 && is_magic(&b, 0)
              && is_block3(&b, 1, 0x00C80A8Cu, 0x00003201u, 0x00006400u) && gen(&b, 1) == 2,
          "after a restart: the magic and one block with all three (%u writes)", b.n);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 2, "once (%u writes)", b.n);

    /* Or with the next setting, whichever it is, the same value included */
    ext_page_restarted(&e);
    CHECK(ext_page_cw_peak_q(&e, 100, base_write, &b) && b.n == 4 && is_magic(&b, 2)
              && is_block3(&b, 3, 0x00C80A8Cu, 0x00003201u, 0x00006400u) && gen(&b, 3) == 3,
          "a restart, then the same Q: all three (%u writes)", b.n);

    /* One word alone has come: only that one is ever due */
    start(&e, &b);
    ext_page_cw_peak_on(&e, false, base_write, &b);
    ext_page_cw_peak_q(&e, 10, base_write, &b);
    ext_page_tx_filter_low(&e, 100, base_write, &b);
    ext_page_cessb_on(&e, false, base_write, &b);
    ext_page_restarted(&e);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 4 && is_magic(&b, 2)
              && is_block3(&b, 3, NONE, NONE, 0x00000A00u), "the others half said: not in the block (%u writes)", b.n);
}

static void failures(void) {
    ext_page_t e;
    base_t     b;

    /* The magic fails: no block after it, due; the next call sends both */
    start(&e, &b);
    ext_page_cessb_level(&e, 2.0f, base_write, &b);
    b.fail_at = 1;
    CHECK(!ext_page_cessb_on(&e, false, base_write, &b) && b.n == 1 && atomic_load(&e.stale) && e.failed,
          "the magic failing: false, no block, due (%u writes)", b.n);
    CHECK(ext_page_settle(&e, base_write, &b) && !e.failed, "the next send: through");
    CHECK(b.n == 3 && is_magic(&b, 1) && is_block(&b, 2, 0x00001400u) && !atomic_load(&e.stale),
          "then the magic and the block, off as set meanwhile (%u writes)", b.n);

    /* The block fails: due again, the magic first the next time (the base may have started again) */
    b.fail_at = 4;
    CHECK(!ext_page_cessb_level(&e, 1.0f, base_write, &b) && b.n == 4 && atomic_load(&e.stale)
              && e.sent[1] == NONE && e.failed, "the block failing: false, due (%u writes)", b.n);
    b.fail_at = 5;
    CHECK(!ext_page_settle(&e, base_write, &b) && b.n == 5 && atomic_load(&e.stale), "the magic failing after it: due");
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 7 && is_magic(&b, 5) && is_block(&b, 6, 0x00000A00u),
          "then both, +1.0 dB off (%u writes)", b.n);
    CHECK(gen(&b, 6) != gen(&b, 3) && gen(&b, 6) != gen(&b, 2), "its count not the failed block's: %u, %u before",
          gen(&b, 6), gen(&b, 3));

    /* The base reset from another thread while the block goes: this send counts, and it is due after it */
    b.restart_at = 8;
    CHECK(ext_page_cessb_on(&e, true, base_write, &b) && b.n == 8 && atomic_load(&e.stale),
          "a restart during the block: sent, and due again (%u writes)", b.n);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 10 && is_magic(&b, 8) && is_block(&b, 9, 0x00000A01u),
          "the magic and the word after it (%u writes)", b.n);

    /* The TX filter's magic fails, then its block: no word of the three counts as sent any more, all due */
    start(&e, &b);
    ext_page_cessb_on(&e, true, base_write, &b);
    ext_page_cessb_level(&e, 5.0f, base_write, &b);
    ext_page_cw_peak_on(&e, true, base_write, &b);
    ext_page_cw_peak_q(&e, 40, base_write, &b);
    ext_page_tx_filter_low(&e, 160, base_write, &b);
    b.n       = 0;
    b.fail_at = 1;
    CHECK(!ext_page_tx_filter_high(&e, 3000, base_write, &b) && b.n == 1 && is_magic(&b, 0) && atomic_load(&e.stale)
              && e.failed && e.sent[0] == NONE && e.sent[1] == NONE && e.sent[2] == NONE,
          "the magic before the TX filter failing: false, no block, all due (%u writes)", b.n);
    b.fail_at = 3;
    CHECK(!ext_page_settle(&e, base_write, &b) && b.n == 3 && is_block3(&b, 2, 0x00A00BB8u, 0x00003201u, 0x00002801u)
              && atomic_load(&e.stale) && e.failed, "the block of all three failing: still due (%u writes)", b.n);
    CHECK(ext_page_settle(&e, base_write, &b) && !e.failed && b.n == 5 && is_magic(&b, 3)
              && is_block3(&b, 4, 0x00A00BB8u, 0x00003201u, 0x00002801u) && gen(&b, 4) != gen(&b, 2),
          "then the magic and all three (%u writes)", b.n);
    b.fail_at = 7;
    CHECK(!ext_page_cw_peak_on(&e, false, base_write, &b) && b.n == 7 && is_block3(&b, 6, NONE, NONE, 0x00002800u)
              && atomic_load(&e.stale), "the CW peak's block failing: due (%u writes)", b.n);
    CHECK(ext_page_cessb_level(&e, 4.0f, base_write, &b) && b.n == 9 && is_magic(&b, 7)
              && is_block3(&b, 8, 0x00A00BB8u, 0x00002801u, 0x00002800u), "a CESSB setting after it takes the others "
          "along (%u writes)", b.n);

    /* The base reset from another thread while the TX filter's block goes: due after it, all three */
    b.restart_at = 11;
    CHECK(ext_page_tx_filter_low(&e, 100, base_write, &b) && b.n == 11 && atomic_load(&e.stale)
              && ext_page_settle(&e, base_write, &b) && b.n == 13
              && is_block3(&b, 12, 0x00640BB8u, 0x00002801u, 0x00002800u), "a restart during the TX filter's block: all "
          "three after it (%u writes)", b.n);
}

/* A base that does as gdyuldin's firmware does (its App/app_hostlink_ext.c): the page closed and its own values at
 * its start (CESSB on at +2.0 dB, the TX filter 180 to 2900 Hz, the CW peak on at Q 2.0), a word taken when it differs
 * from the last one written there, and applied only with the page open */
typedef struct {
    bool     open, on;
    unsigned tenths;
    unsigned low, high;
    bool     cw_on;
    unsigned cw_tenths;
    uint32_t shadow[8];
    bool     deaf;      /* the base lent, say: every write fails */
} fw_t;

static void fw_start(fw_t *f) {
    f->open      = false;
    f->on        = true;
    f->tenths    = 20;
    f->low       = 180;
    f->high      = 2900;
    f->cw_on     = true;
    f->cw_tenths = 20;
    memset(f->shadow, 0xFF, sizeof(f->shadow));
}

static bool fw_write(void *ctx, uint16_t reg, const uint8_t *buf, uint16_t len) {
    fw_t *f = ctx;

    look(reg, buf, len);
    if (f->deaf) {
        return false;
    }
    if (reg == 0x4000 && len == 8 && !memcmp(buf, "R2RFE_FW", 8)) {
        f->open = true;
    }
    for (unsigned i = 0; reg == 0x4100 && len == 32 && i < 8; i++) {
        uint32_t w = word(buf + 4 * i);

        if (w == f->shadow[i]) {
            continue;
        }
        f->shadow[i] = w;
        if (!f->open || w == 0xFFFFFFFFu) {
            continue;
        }
        if (i == 0) {
            f->low  = w >> 16;
            f->high = w & 0xFFFF;
        } else if (i == 1) {
            f->on     = w & 1;
            f->tenths = w >> 8 & 0xFF;
        } else if (i == 2) {
            f->cw_on     = w & 1;
            f->cw_tenths = w >> 8 & 0xFF;
        }
    }
    return true;
}

static void unnoticed(void) {
    ext_page_t e;
    base_t     b;
    fw_t       f = {0};

    start(&e, &b);
    fw_start(&f);
    ext_page_cessb_on(&e, true, fw_write, &f);
    ext_page_cessb_level(&e, 2.0f, fw_write, &f);
    CHECK(f.open && f.on && f.tenths == 20, "the start: the page open, on at +2.0 dB");

    /* The base starts again and nobody has noticed: +3.0 dB goes to its closed page, the block alone. The base
     * remembers the word and does not apply it. Then its silence is noticed: the magic and the same setting, which
     * the base must take */
    fw_start(&f);
    CHECK(ext_page_cessb_level(&e, 3.0f, fw_write, &f) && !f.open && f.tenths == 20 && f.shadow[1] != 0xFFFFFFFFu,
          "a setting to the closed page: remembered, not applied (+%u.%u dB)", f.tenths / 10, f.tenths % 10);
    ext_page_restarted(&e);
    CHECK(ext_page_settle(&e, fw_write, &f) && f.open && f.on && f.tenths == 30,
          "the restart noticed: the base at +%u.%u dB (+3.0), the page %s", f.tenths / 10, f.tenths % 10,
          f.open ? "open" : "closed");

    /* The same with on/off, and noticed by the next setting instead of the keepalive */
    fw_start(&f);
    ext_page_cessb_on(&e, false, fw_write, &f);
    ext_page_restarted(&e);
    CHECK(!f.open && f.on, "off to the closed page: not applied");
    ext_page_cessb_on(&e, false, fw_write, &f);
    CHECK(f.open && !f.on && f.tenths == 30, "off again, the restart noticed: the base off at +%u.%u dB (off, +3.0)",
          f.tenths / 10, f.tenths % 10);

    /* A setting while nothing can be written (the base lent to base_flash): kept, and sent once it can */
    f.deaf = true;
    CHECK(!ext_page_cessb_level(&e, 1.5f, fw_write, &f) && atomic_load(&e.stale), "the base lent: kept, due");
    CHECK(!ext_page_settle(&e, fw_write, &f), "still lent: still due");
    f.deaf = false;
    CHECK(ext_page_settle(&e, fw_write, &f) && !f.on && f.tenths == 15, "given back: the base at +%u.%u dB (+1.5)",
          f.tenths / 10, f.tenths % 10);
}

/* The same base, with the TX filter and the CW peak */
static void unnoticed_two(void) {
    ext_page_t e;
    base_t     b;
    fw_t       f = {0};

    /* The GUI's defaults, in radio.c's order: the base as it started, but for CESSB's level */
    start(&e, &b);
    fw_start(&f);
    ext_page_tx_filter_low(&e, 180, fw_write, &f);
    ext_page_tx_filter_high(&e, 2900, fw_write, &f);
    ext_page_cessb_on(&e, true, fw_write, &f);
    ext_page_cessb_level(&e, 5.0f, fw_write, &f);
    ext_page_cw_peak_on(&e, true, fw_write, &f);
    ext_page_cw_peak_q(&e, 20, fw_write, &f);
    CHECK(f.open && f.low == 180 && f.high == 2900 && f.on && f.tenths == 50 && f.cw_on && f.cw_tenths == 20,
          "the defaults: %u to %u Hz, CESSB +%u.%u dB, CW peak Q %u.%u (180 to 2900, +5.0, 2.0)", f.low, f.high,
          f.tenths / 10, f.tenths % 10, f.cw_tenths / 10, f.cw_tenths % 10);

    /* Settings the owner has moved: the base has all of them */
    start(&e, &b);
    fw_start(&f);
    ext_page_tx_filter_low(&e, 160, fw_write, &f);
    CHECK(f.low == 180 && f.high == 2900, "one edge: the base's own filter still (%u to %u Hz)", f.low, f.high);
    ext_page_tx_filter_high(&e, 3000, fw_write, &f);
    ext_page_cessb_on(&e, true, fw_write, &f);
    ext_page_cessb_level(&e, 5.0f, fw_write, &f);
    ext_page_cw_peak_on(&e, true, fw_write, &f);
    ext_page_cw_peak_q(&e, 40, fw_write, &f);
    CHECK(f.open && f.low == 160 && f.high == 3000 && f.on && f.tenths == 50 && f.cw_on && f.cw_tenths == 40,
          "the start: %u to %u Hz, CESSB +%u.%u dB, CW peak Q %u.%u", f.low, f.high, f.tenths / 10, f.tenths % 10,
          f.cw_tenths / 10, f.cw_tenths % 10);

    /* The base starts again and nobody has noticed: a filter setting opens its page and is applied at once. The rest
     * comes when the restart is noticed */
    fw_start(&f);
    CHECK(ext_page_tx_filter_low(&e, 200, fw_write, &f) && f.open && f.low == 200 && f.high == 3000,
          "the TX filter to a base started again unnoticed: applied (%u to %u Hz)", f.low, f.high);
    CHECK(f.cw_tenths == 20 && f.tenths == 20, "the others its own still");
    ext_page_restarted(&e);
    CHECK(ext_page_settle(&e, fw_write, &f) && f.low == 200 && f.high == 3000 && f.tenths == 50 && f.cw_tenths == 40,
          "the restart noticed: all three as set (%u to %u Hz, +%u.%u dB, Q %u.%u)", f.low, f.high, f.tenths / 10,
          f.tenths % 10, f.cw_tenths / 10, f.cw_tenths % 10);

    /* The CW peak the same way, and the same value sent again after the restart */
    fw_start(&f);
    CHECK(ext_page_cw_peak_on(&e, false, fw_write, &f) && f.open && !f.cw_on && f.cw_tenths == 40,
          "the CW peak off to a base started again unnoticed: applied");
    fw_start(&f);
    ext_page_restarted(&e);
    CHECK(ext_page_cw_peak_on(&e, false, fw_write, &f) && !f.cw_on && f.low == 200 && f.tenths == 50,
          "off again after a restart that was noticed: applied, the others with it");

    /* CESSB's block, the only one without a magic, to a closed page has no other word in it: nothing the base could
     * remember unapplied but its own, whose count takes care of it */
    fw_start(&f);
    ext_page_cessb_level(&e, 3.0f, fw_write, &f);
    CHECK(!f.open && f.shadow[0] == 0xFFFFFFFFu && f.shadow[2] == 0xFFFFFFFFu, "CESSB to a closed page: words 0 and 2 "
          "not in it (0x%08x, 0x%08x)", f.shadow[0], f.shadow[2]);
    ext_page_restarted(&e);
    ext_page_settle(&e, fw_write, &f);
    CHECK(f.low == 200 && f.high == 3000 && f.on && f.tenths == 30 && !f.cw_on && f.cw_tenths == 40,
          "then the restart noticed: all three as set");

    /* The base lent: all kept, the last value of each; one block when it is given back */
    f.deaf = true;
    CHECK(!ext_page_tx_filter_low(&e, 300, fw_write, &f) && !ext_page_tx_filter_low(&e, 250, fw_write, &f)
              && !ext_page_tx_filter_high(&e, 2500, fw_write, &f) && !ext_page_cw_peak_on(&e, true, fw_write, &f)
              && !ext_page_cw_peak_q(&e, 75, fw_write, &f) && atomic_load(&e.stale), "the base lent: kept, due");
    CHECK(!ext_page_settle(&e, fw_write, &f) && f.low == 200 && f.cw_tenths == 40, "still lent: still due");
    f.deaf = false;
    fw_start(&f);       /* what the flasher wrote starts */
    CHECK(ext_page_settle(&e, fw_write, &f) && f.low == 250 && f.high == 2500 && f.cw_on && f.cw_tenths == 75
              && f.on && f.tenths == 30, "given back: %u to %u Hz (250 to 2500), Q %u.%u (7.5)", f.low, f.high,
          f.cw_tenths / 10, f.cw_tenths % 10);
}

static void found_later(void) {
    uint8_t    blk[12];
    ext_page_t e;
    base_t     b;

    /* The start's read of the info block failed: the settings come to no page, and are kept; the page found with a
     * later read, they go: the magic and one block */
    ext_page_start(&e, 0);
    memset(&b, 0, sizeof(b));
    b.e = &e;
    CHECK(!ext_page_found(&e, NULL, 12), "the read failing: no page");
    CHECK(!ext_page_cessb_on(&e, false, base_write, &b) && !ext_page_cessb_level(&e, 3.5f, base_write, &b)
              && ext_page_settle(&e, base_write, &b) && b.n == 0, "the settings to no page: %u writes", b.n);
    info(blk, 1, 24000, 64);
    CHECK(ext_page_found(&e, blk, 12), "a later read: the page");
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 2 && is_magic(&b, 0) && is_block(&b, 1, 0x00002300u),
          "then the magic and the settings kept, off at +3.5 dB (%u writes)", b.n);

    /* All three */
    ext_page_start(&e, 0);
    memset(&b, 0, sizeof(b));
    b.e = &e;
    CHECK(!ext_page_tx_filter_low(&e, 170, base_write, &b) && !ext_page_tx_filter_high(&e, 2800, base_write, &b)
              && !ext_page_cessb_on(&e, true, base_write, &b) && !ext_page_cessb_level(&e, 5.0f, base_write, &b)
              && !ext_page_cw_peak_on(&e, true, base_write, &b) && !ext_page_cw_peak_q(&e, 33, base_write, &b)
              && ext_page_settle(&e, base_write, &b) && b.n == 0, "all of them to no page: %u writes", b.n);
    CHECK(ext_page_found(&e, blk, 12) && ext_page_settle(&e, base_write, &b) && b.n == 2 && is_magic(&b, 0)
              && is_block3(&b, 1, 0x00AA0AF0u, 0x00003201u, 0x00002101u), "the page found: one block with all three (%u "
          "writes)", b.n);
}

static void xiegu(void) {
    uint8_t    blk[12];
    ext_page_t e;
    base_t     b;

    /* Xiegu's base: the read failed, or it answered with something else. Nothing is ever written */
    for (int kind = 0; kind < 3; kind++) {
        memset(blk, kind == 1 ? 0 : 0xFF, 12);
        ext_page_start(&e, 0);
        memset(&b, 0, sizeof(b));
        b.e = &e;
        CHECK(!ext_page_found(&e, kind ? blk : NULL, 12) && !e.present, "kind %d: no page", kind);
        CHECK(!ext_page_cessb_on(&e, false, base_write, &b), "kind %d: CESSB off: false", kind);
        CHECK(!ext_page_cessb_on(&e, true, base_write, &b), "kind %d: CESSB on: false", kind);
        CHECK(!ext_page_cessb_level(&e, 4.0f, base_write, &b), "kind %d: the level: false", kind);
        CHECK(!ext_page_tx_filter_low(&e, 160, base_write, &b) && !ext_page_tx_filter_high(&e, 3000, base_write, &b),
              "kind %d: the TX filter: false", kind);
        CHECK(!ext_page_cw_peak_on(&e, true, base_write, &b) && !ext_page_cw_peak_q(&e, 40, base_write, &b),
              "kind %d: the CW peak: false", kind);
        ext_page_restarted(&e);
        CHECK(ext_page_settle(&e, base_write, &b), "kind %d: nothing due", kind);
        CHECK(!ext_page_found(&e, kind ? blk : NULL, 12), "kind %d: read again: no page", kind);
        CHECK(!ext_page_cessb_level(&e, 1.0f, base_write, &b) && !ext_page_tx_filter_low(&e, 200, base_write, &b)
                  && !ext_page_cw_peak_q(&e, 50, base_write, &b) && ext_page_settle(&e, base_write, &b), "kind %d",
              kind);
        CHECK(b.n == 0, "kind %d: %u writes to a base without the page", kind, b.n);
    }
}

/* ---- The GUI's own defaults, as they stand in its source ---- */

/* The numbers after `name` in the source file, up to `max`: a default and its range, commas between; true and false
 * are 1 and 0 */
static int numbers(const char *file, const char *name, long *v, int max) {
    static char text[1 << 20];
    FILE       *f = fopen(file, "r");
    size_t      len;
    char       *p;
    int         n = 0;

    if (!f) {
        return -1;
    }
    len = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[len] = 0;
    p = strstr(text, name);
    if (!p || strstr(p + 1, name)) {        /* not there, or twice */
        return -1;
    }
    for (p += strlen(name); n < max; n++) {
        char *end;

        p += strspn(p, " \n");
        if (!strncmp(p, "true", 4) || !strncmp(p, "false", 5)) {
            v[n] = *p == 't';
            end  = p + (*p == 't' ? 4 : 5);
        } else {
            v[n] = strtol(p, &end, 10);
        }
        if (end == p) {
            break;
        }
        p = end + (*end == ',');
    }
    return n;
}

static bool in_file(const char *file, const char *what) {
    static char line[1024];
    FILE       *f = fopen(file, "r");
    bool        found = false;

    while (f && !found && fgets(line, sizeof(line), f)) {
        found = strstr(line, what) != NULL;
    }
    if (f) {
        fclose(f);
    }
    return found;
}

#define SETTINGS SRC "/cfg/settings_manager.h"
#define WINDOW   SRC "/settings_window.cpp"

static void gui_defaults(void) {
    long v[3] = {-1, -1, -1};
    char text[64];

    CHECK(numbers(SETTINGS, "p_cw_peak_on{\"x6200_cw_peak_on\",", v, 1) == 1 && v[0] == EXT_PAGE_CW_PEAK_ON,
          "the CW peak's default: %ld, the base starts with %d", v[0], EXT_PAGE_CW_PEAK_ON);
    CHECK(numbers(SETTINGS, "p_cw_peak_q{\"x6200_cw_peak_q\",", v, 3) == 3 && v[0] == EXT_PAGE_CW_PEAK_TENTHS
              && v[1] == EXT_PAGE_CW_PEAK_MIN && v[2] == EXT_PAGE_CW_PEAK_MAX,
          "the Q's default %ld of %ld to %ld tenths, the base starts with %u and takes %u to %u", v[0], v[1], v[2],
          EXT_PAGE_CW_PEAK_TENTHS, EXT_PAGE_CW_PEAK_MIN, EXT_PAGE_CW_PEAK_MAX);
    CHECK(numbers(SETTINGS, "p_tx_filter_low{\"x6200_tx_filter_low\",", v, 1) == 1 && v[0] == EXT_PAGE_TX_LOW_HZ,
          "the TX filter's low default: %ld Hz, the base starts with %d", v[0], EXT_PAGE_TX_LOW_HZ);
    CHECK(numbers(SETTINGS, "p_tx_filter_high{\"x6200_tx_filter_high\",", v, 1) == 1 && v[0] == EXT_PAGE_TX_HIGH_HZ,
          "the TX filter's high default: %ld Hz, the base starts with %d", v[0], EXT_PAGE_TX_HIGH_HZ);
    /* CESSB's is the one that is not the base's own (+2.0 dB): the owner's choice */
    CHECK(numbers(SETTINGS, "p_cessb_on{\"x6200_cessb_on\",", v, 1) == 1 && v[0] == 1
              && in_file(SETTINGS, "p_cessb_power_up{\"x6200_cessb_level\", 5.0f,"), "CESSB's default: on, +5.0 dB");

    snprintf(text, sizeof(text), "\"on, Q %u.%u at base start\"", EXT_PAGE_CW_PEAK_TENTHS / 10,
             EXT_PAGE_CW_PEAK_TENTHS % 10);
    CHECK(in_file(WINDOW, text), "Settings: no %s", text);
    snprintf(text, sizeof(text), "\"%d to %d Hz at base start\"", EXT_PAGE_TX_LOW_HZ, EXT_PAGE_TX_HIGH_HZ);
    CHECK(in_file(WINDOW, text), "Settings: no %s", text);
    snprintf(text, sizeof(text), "\"on, +%u.%u dB at base start\"", EXT_PAGE_CESSB_TENTHS / 10,
             EXT_PAGE_CESSB_TENTHS % 10);
    CHECK(in_file(WINDOW, text), "Settings: no %s", text);
}

int main(void) {
    detection();
    words();
    tx_filter_words();
    cw_peak_words();
    gui_defaults();
    order();
    order_two();
    failures();
    unnoticed();
    unnoticed_two();
    found_later();
    xiegu();
    CHECK(writes > 100 && odd == 0, "%u of %u writes neither the magic nor a whole block with words 3 to 7 not sent",
          odd, writes);
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
