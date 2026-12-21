/*
 * Host test of the X6200's extended page (src/hw/x6200/ext_page.c, see the Makefile), on a base of the test's that
 * keeps every write as it came:
 *  - which base: the info block of gdyuldin's firmware (layout 1, 24000 Hz), and what is not one: no answer, zeros,
 *    0xFF, another rate, layout 0, a later layout, a short read
 *  - the CESSB word: on in bit 0, the level in 0.1 dB in bits 8-15: +2.0 dB is 0x00001401 on and 0x00001400 off;
 *    rounded to 0.1 dB, kept within 0 to 6 dB, nothing in the other bits
 *  - the command block: 32 bytes, the lowest byte first, 0xFFFFFFFF in every word but word 1
 *  - the order: nothing before both settings have come; then the magic "R2RFE_FW" at 0x4000 first, once, then the
 *    block at 0x4100; later changes the block alone, always whole; a word the base has already is not sent again
 *  - the count in bits 16-23 of the word as sent: one up with every magic, the same between two; bits 24-31 at 0, so
 *    never the "not sent" word
 *  - after a restart of the base: the magic and the word as they are now again, on the next change or by themselves
 *    (ext_page_settle); nothing written when nothing is due
 *  - a write that fails, the magic's or the block's: false, due again, the magic first the next time
 *  - a restart that comes in from another thread while a send runs: still due after it
 *  - a base that does as the firmware does (a word to a closed page remembered, not applied): started again
 *    unnoticed, a setting sent to its closed page, then the restart noticed: the base has the setting all the same
 *  - the page found only later: the settings that came before go then
 *  - Xiegu's base: no write at all, whatever is called
 */
#include "ext_page.h"

#include <math.h>
#include <stdio.h>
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

static bool base_write(void *ctx, uint16_t reg, const uint8_t *buf, uint16_t len) {
    base_t *b = ctx;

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

static uint32_t word(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Write i is the magic: 8 bytes at 0x4000 */
static bool is_magic(const base_t *b, unsigned i) {
    return i < b->n && b->reg[i] == 0x4000 && b->len[i] == 8 && !memcmp(b->data[i], "R2RFE_FW", 8);
}

/* Write i is the whole command block with this CESSB word, whatever its count: 32 bytes at 0x4100, bits 24-31 of
 * the word at 0, 0xFFFFFFFF in the seven others */
static bool is_block(const base_t *b, unsigned i, uint32_t cessb) {
    if (i >= b->n || b->reg[i] != 0x4100 || b->len[i] != 32) {
        return false;
    }
    for (unsigned w = 0; w < 8; w++) {
        uint32_t v = word(b->data[i] + 4 * w);

        if (w == 1 ? (v & 0xFF00FFFFu) != cessb : v != 0xFFFFFFFFu) {
            return false;
        }
    }
    return true;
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
              && e.sent == 0xFFFFFFFFu && atomic_load(&e.stale),
          "the start: no page yet, on at +2.0 dB, neither said, nothing sent, the magic due");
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
    ext_page_block(0x00001401u, blk);
    for (int w = 0; w < 8; w++) {
        CHECK(word(blk + 4 * w) == (w == 1 ? 0x00001401u : 0xFFFFFFFFu), "the block's word %d: 0x%08x", w,
              word(blk + 4 * w));
    }
    CHECK(blk[4] == 0x01 && blk[5] == 0x14 && blk[6] == 0 && blk[7] == 0, "word 1 the lowest byte first");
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
              && e.sent == 0xFFFFFFFFu && e.failed, "the block failing: false, due (%u writes)", b.n);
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
}

/* A base that does as gdyuldin's firmware does (its App/app_hostlink_ext.c): the page closed and CESSB on at +2.0 dB
 * at its start, a word taken when it differs from the last one written there, and applied only with the page open */
typedef struct {
    bool     open, on;
    unsigned tenths;
    uint32_t shadow;
    bool     deaf;      /* the base lent, say: every write fails */
} fw_t;

static void fw_start(fw_t *f) {
    f->open   = false;
    f->on     = true;
    f->tenths = 20;
    f->shadow = 0xFFFFFFFFu;
}

static bool fw_write(void *ctx, uint16_t reg, const uint8_t *buf, uint16_t len) {
    fw_t *f = ctx;

    if (f->deaf) {
        return false;
    }
    if (reg == 0x4000 && len == 8 && !memcmp(buf, "R2RFE_FW", 8)) {
        f->open = true;
    } else if (reg == 0x4100 && len == 32 && word(buf + 4) != f->shadow) {
        f->shadow = word(buf + 4);
        if (f->open && f->shadow != 0xFFFFFFFFu) {
            f->on     = f->shadow & 1;
            f->tenths = f->shadow >> 8 & 0xFF;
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
    CHECK(ext_page_cessb_level(&e, 3.0f, fw_write, &f) && !f.open && f.tenths == 20 && f.shadow != 0xFFFFFFFFu,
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
        ext_page_restarted(&e);
        CHECK(ext_page_settle(&e, base_write, &b), "kind %d: nothing due", kind);
        CHECK(!ext_page_found(&e, kind ? blk : NULL, 12), "kind %d: read again: no page", kind);
        CHECK(!ext_page_cessb_level(&e, 1.0f, base_write, &b) && ext_page_settle(&e, base_write, &b), "kind %d", kind);
        CHECK(b.n == 0, "kind %d: %u writes to a base without the page", kind, b.n);
    }
}

int main(void) {
    detection();
    words();
    order();
    failures();
    unnoticed();
    found_later();
    xiegu();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
