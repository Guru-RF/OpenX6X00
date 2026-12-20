/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the X6200's extended page: gdyuldin's base firmware (x6200_bb_fw, github.com/gdyuldin/x6200_bb_fw)
 *  speaks Xiegu's I2C register protocol and has, on top of it, a page of its own (its App/app_hostlink_ext.h):
 *    - 0x4008, read: the info block, three words (layout version, host audio rate in Hz, samples in a frame). Xiegu's
 *      firmware has no such block: it tells the two bases apart, and it is read without opening the page;
 *    - 0x4000, write: the 8 bytes "R2RFE_FW" open the page. The command words below are ignored until then;
 *    - 0x4100, write: the command words, 4 bytes each. 0xFFFFFFFF in a word is "not sent"; any other value is taken
 *      when it differs from the last one written there.
 *  Of the command words the GUI sets one, word 1: CESSB, on in bit 0, the level in 0.1 dB in bits 8-15 (0 to 6 dB).
 *  Words 0 and 2 are the TX filter and the CW peak filter, not set from here yet. Words 3 to 7 change the format of
 *  the stream the GUI reads and are never to be set.
 *
 *  The words always go as one block, words 0 to 7 (32 bytes), with "not sent" in every word but the CESSB one: a base
 *  before its partial-write fix (Guru-RF/X6200-Baseband#2) takes the words left out of a shorter write as 0, which
 *  would switch off the CW peak and the stream's audio.
 *
 *  The base starts with CESSB on at +2.0 dB and with the page closed, at every start of its own: a power cycle, a
 *  reset, a new firmware. So the magic and the CESSB word go again after each one (ext_page_restarted), the magic
 *  first. Order matters there: a command word that reaches a closed page is not applied but is still remembered as
 *  the last one written, and the same word sent again once the page is open changes nothing.
 *
 *  On Xiegu's base (no info block, or one that is not this layout) nothing here writes anything.
 *
 *  No hardware here: the bits, the detection and the order, tested on the PC (tools/x6200_ext_page). hw_x6200.c has
 *  the I2C transfers.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#define EXT_PAGE_MAGIC_ADDR     0x4000u
#define EXT_PAGE_MAGIC          "R2RFE_FW"
#define EXT_PAGE_MAGIC_LEN      8u
#define EXT_PAGE_INFO_ADDR      0x4008u
#define EXT_PAGE_INFO_LEN       12u         /* three words, the lowest byte first */
#define EXT_PAGE_CMD_ADDR       0x4100u
#define EXT_PAGE_CMD_WORDS      8u          /* words 0 to 7: the ones the base has a handler for */
#define EXT_PAGE_CMD_LEN        (EXT_PAGE_CMD_WORDS * 4u)
#define EXT_PAGE_WORD_CESSB     1u
#define EXT_PAGE_NOT_SENT       0xFFFFFFFFu

/* The info block of a base whose page this file knows: its layout version from 1 on, the host audio at 24 kHz */
#define EXT_PAGE_LAYOUT         1u
#define EXT_PAGE_RATE           24000u

/* What the base starts with, and so what the GUI's settings start with (cfg/settings_manager.h) */
#define EXT_PAGE_CESSB_ON       true
#define EXT_PAGE_CESSB_TENTHS   20u         /* +2.0 dB */
#define EXT_PAGE_CESSB_MAX      60u         /* +6.0 dB: the base takes no more */

typedef struct {
    bool        present;        /* the base has the page (ext_page_start) */
    bool        cessb_on;       /* CESSB as the GUI has it; the base's own start values until it says */
    uint8_t     cessb_tenths;
    uint32_t    sent;           /* the CESSB word the base last got, EXT_PAGE_NOT_SENT for none */
    /* The base may have started again, or a write failed: the magic and the CESSB word are due. Set from any thread
     * (ext_page_restarted); taken under the radio lock by the calls that write */
    atomic_bool stale;
} ext_page_t;

/* One write to the base: len bytes at reg. False: it did not get through */
typedef bool (*ext_page_write_t)(void *ctx, uint16_t reg, const uint8_t *buf, uint16_t len);

/* The 12 bytes read at EXT_PAGE_INFO_ADDR are the info block of a base with this page */
bool ext_page_info_ok(const uint8_t *info, unsigned len);

/* At each start of the GUI on the base: whether it has the page (info: what was read at EXT_PAGE_INFO_ADDR, NULL
 * when the read failed). The CESSB values are the base's own start values again, and the magic is due */
void ext_page_start(ext_page_t *e, const uint8_t *info, unsigned len);

/* Word 1: on in bit 0, the level in 0.1 dB in bits 8-15, kept within 0 to 6 dB */
uint32_t ext_page_cessb_word(bool on, float db);
/* The command block with that CESSB word: words 0 to 7, the lowest byte first, "not sent" in all the others */
void ext_page_block(uint32_t cessb, uint8_t block[EXT_PAGE_CMD_LEN]);

/* CESSB on or off, or its level, to the base: the magic first when it is due, then the whole block. True: the base
 * got a new word. False: no page (nothing written, ever), the word is the one the base has already (nothing
 * written), or a write failed (the magic and the block are due again, ext_page_settle) */
bool ext_page_cessb_on(ext_page_t *e, bool on, ext_page_write_t write, void *ctx);
bool ext_page_cessb_level(ext_page_t *e, float db, ext_page_write_t write, void *ctx);

/* From any thread: the base was reset, or its data stopped (it may have started again) */
void ext_page_restarted(ext_page_t *e);
/* What is due, sent: the magic and the block after a restart or a failed write. Nothing written when nothing is
 * due, or without the page. False: a write failed, still due */
bool ext_page_settle(ext_page_t *e, ext_page_write_t write, void *ctx);
