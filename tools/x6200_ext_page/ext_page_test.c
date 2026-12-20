/*
 * Host test of the X6200's extended page (src/hw/x6200/ext_page.c, see the Makefile), on a base of the test's that
 * keeps every write as it came:
 *  - which base: the info block of gdyuldin's firmware (layout 1, 24000 Hz), a later layout, and what is not one:
 *    no answer, zeros, 0xFF, another rate, layout 0, a short read
 *  - the CESSB word: on in bit 0, the level in 0.1 dB in bits 8-15: +2.0 dB is 0x00001401 on and 0x00001400 off;
 *    rounded to 0.1 dB, kept within 0 to 6 dB, nothing in the other bits
 *  - the command block: 32 bytes, the lowest byte first, 0xFFFFFFFF in every word but word 1
 *  - the order: the magic "R2RFE_FW" at 0x4000 first, once, then the block at 0x4100; later changes the block alone,
 *    always whole; a word the base has already is not sent again
 *  - a start with the settings' own values (on, +2.0 dB): the base still gets the magic and the word
 *  - after a restart of the base: the magic and the word as they are now again, on the next change or by themselves
 *    (ext_page_settle); nothing written when nothing is due
 *  - a write that fails, the magic's or the block's: false, due again, the magic first the next time
 *  - a restart that comes in from another thread while a send runs: still due after it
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

/* Write i is the whole command block with this CESSB word: 32 bytes at 0x4100, 0xFFFFFFFF in the seven others */
static bool is_block(const base_t *b, unsigned i, uint32_t cessb) {
    if (i >= b->n || b->reg[i] != 0x4100 || b->len[i] != 32) {
        return false;
    }
    for (unsigned w = 0; w < 8; w++) {
        if (word(b->data[i] + 4 * w) != (w == 1 ? cessb : 0xFFFFFFFFu)) {
            return false;
        }
    }
    return true;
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
    info(blk, 2, 24000, 64);
    CHECK(ext_page_info_ok(blk, 12), "a later layout: taken");
    info(blk, 1, 24000, 128);
    CHECK(ext_page_info_ok(blk, 12), "the samples in a frame are not looked at");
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

    info(blk, 1, 24000, 64);
    ext_page_start(&e, blk, 12);
    CHECK(e.present && e.cessb_on && e.cessb_tenths == 20 && e.sent == 0xFFFFFFFFu && atomic_load(&e.stale),
          "the start on gdyuldin's base: the page, on at +2.0 dB, nothing sent yet, the magic due");
    ext_page_start(&e, NULL, 12);
    CHECK(!e.present, "the start with no answer: no page");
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
    ext_page_start(e, blk, 12);
    memset(b, 0, sizeof(*b));
    b->e = e;
}

static void order(void) {
    ext_page_t e;
    base_t     b;

    /* The first setting after a start, the settings' own values: the magic, then the block; the level after it is
     * the word the base has now, nothing more */
    start(&e, &b);
    CHECK(ext_page_cessb_on(&e, true, base_write, &b), "on at the start: sent");
    CHECK(b.n == 2 && is_magic(&b, 0) && is_block(&b, 1, 0x00001401u), "the magic first, then the block, on +2.0 dB "
          "(%u writes)", b.n);
    CHECK(!ext_page_cessb_level(&e, 2.0f, base_write, &b) && b.n == 2, "+2.0 dB after it: the base has it (%u)", b.n);

    /* Changes: the block alone, whole each time, no magic again */
    CHECK(ext_page_cessb_on(&e, false, base_write, &b) && b.n == 3 && is_block(&b, 2, 0x00001400u), "off: the block");
    CHECK(ext_page_cessb_level(&e, 4.5f, base_write, &b) && b.n == 4 && is_block(&b, 3, 0x00002D00u), "+4.5 dB, off");
    CHECK(ext_page_cessb_on(&e, true, base_write, &b) && b.n == 5 && is_block(&b, 4, 0x00002D01u), "on, +4.5 dB");
    CHECK(ext_page_cessb_level(&e, 9.0f, base_write, &b) && b.n == 6 && is_block(&b, 5, 0x00003C01u), "9 dB: 6 dB");
    CHECK(!ext_page_cessb_level(&e, 7.0f, base_write, &b) && b.n == 6, "7 dB: 6 dB again, not sent");
    CHECK(!ext_page_cessb_on(&e, true, base_write, &b) && b.n == 6, "on again: not sent");
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 6, "nothing due: nothing written");
    for (unsigned i = 0; i < b.n; i++) {
        CHECK(i == 0 ? is_magic(&b, i) : b.reg[i] == 0x4100 && b.len[i] == 32, "write %u: the magic once, then only "
              "whole blocks (0x%04x, %u bytes)", i, b.reg[i], b.len[i]);
    }

    /* A start with the owner's own values, off and +3.0 dB: off goes first (at the base's +2.0 dB), then the level */
    start(&e, &b);
    CHECK(ext_page_cessb_on(&e, false, base_write, &b) && ext_page_cessb_level(&e, 3.0f, base_write, &b), "off, +3.0");
    CHECK(b.n == 3 && is_magic(&b, 0) && is_block(&b, 1, 0x00001400u) && is_block(&b, 2, 0x00001E00u),
          "the magic, off at +2.0 dB, off at +3.0 dB (%u writes)", b.n);

    /* The base started again: by itself (the keepalive's settle), the magic and the word as it is now */
    ext_page_restarted(&e);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 5 && is_magic(&b, 3) && is_block(&b, 4, 0x00001E00u),
          "after a restart: the magic and the word again (%u writes)", b.n);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 5, "once");

    /* Or with the next change, the word the base had before included */
    ext_page_restarted(&e);
    CHECK(ext_page_cessb_on(&e, false, base_write, &b) && b.n == 7 && is_magic(&b, 5) && is_block(&b, 6, 0x00001E00u),
          "a restart, then the same setting: sent all the same, the magic first (%u writes)", b.n);
}

static void failures(void) {
    ext_page_t e;
    base_t     b;

    /* The magic fails: no block after it, due; the next call sends both */
    start(&e, &b);
    b.fail_at = 1;
    CHECK(!ext_page_cessb_on(&e, false, base_write, &b) && b.n == 1 && atomic_load(&e.stale),
          "the magic failing: false, no block, due (%u writes)", b.n);
    CHECK(ext_page_settle(&e, base_write, &b), "the next send: through");
    CHECK(b.n == 3 && is_magic(&b, 1) && is_block(&b, 2, 0x00001400u) && !atomic_load(&e.stale),
          "then the magic and the block, off as set meanwhile (%u writes)", b.n);

    /* The block fails: due again, the magic first the next time (the base may have started again) */
    b.fail_at = 4;
    CHECK(!ext_page_cessb_level(&e, 1.0f, base_write, &b) && b.n == 4 && atomic_load(&e.stale)
              && e.sent == 0xFFFFFFFFu, "the block failing: false, due (%u writes)", b.n);
    b.fail_at = 5;
    CHECK(!ext_page_settle(&e, base_write, &b) && b.n == 5 && atomic_load(&e.stale), "the magic failing after it: due");
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 7 && is_magic(&b, 5) && is_block(&b, 6, 0x00000A00u),
          "then both, +1.0 dB off (%u writes)", b.n);

    /* The base reset from another thread while the block goes: this send counts, and it is due after it */
    b.restart_at = 8;
    CHECK(ext_page_cessb_on(&e, true, base_write, &b) && b.n == 8 && atomic_load(&e.stale),
          "a restart during the block: sent, and due again (%u writes)", b.n);
    CHECK(ext_page_settle(&e, base_write, &b) && b.n == 10 && is_magic(&b, 8) && is_block(&b, 9, 0x00000A01u),
          "the magic and the word after it (%u writes)", b.n);
}

static void xiegu(void) {
    uint8_t    blk[12];
    ext_page_t e;
    base_t     b;

    /* Xiegu's base: the read failed, or it answered with something else. Nothing is ever written */
    for (int kind = 0; kind < 3; kind++) {
        memset(blk, kind == 1 ? 0 : 0xFF, 12);
        ext_page_start(&e, kind ? blk : NULL, 12);
        memset(&b, 0, sizeof(b));
        b.e = &e;
        CHECK(!e.present, "kind %d: no page", kind);
        CHECK(!ext_page_cessb_on(&e, false, base_write, &b), "kind %d: CESSB off: false", kind);
        CHECK(!ext_page_cessb_on(&e, true, base_write, &b), "kind %d: CESSB on: false", kind);
        CHECK(!ext_page_cessb_level(&e, 4.0f, base_write, &b), "kind %d: the level: false", kind);
        ext_page_restarted(&e);
        CHECK(ext_page_settle(&e, base_write, &b), "kind %d: nothing due", kind);
        CHECK(b.n == 0, "kind %d: %u writes to a base without the page", kind, b.n);
    }
}

int main(void) {
    detection();
    words();
    order();
    failures();
    xiegu();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
