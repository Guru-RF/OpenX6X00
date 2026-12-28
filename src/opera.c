/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - Opera, sent (#71). Written from a published description of what Opera sends, "Opera Protocol
 *  Specification" by Guido PE1NNZ (2012), its text and tables; from no program. tools/beacon/opera_test.c holds it
 *  against the example worked out there and against a station received.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "opera.h"

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

/* The message, 51 bits: 4 zeros, the callsign in 28, its checksum in 16, 3 bits of the checksum of both. It goes out
 * as 17 words of 3 bits, each by its code word of 7 */
#define WORDS       17
#define CODE_BITS   7
#define SCRAMBLE    0x70ABF3680C8ABULL

/* A-Z are 0-25, 0-9 are 26-35; -1: neither */
static int char_of(char c) {
    c = (char)toupper((unsigned char)c);
    return c >= 'A' && c <= 'Z' ? c - 'A' : c >= '0' && c <= '9' ? 26 + c - '0' : -1;
}

/* The callsign as one number, its digit on the third of six places, blanks before and after; -1: not one it carries */
static int32_t pack(const char *call) {
    int     len = (int)strlen(call);
    int     dig, v;
    int32_t n;

    if (len < 4 || len > 6) {
        return -1;
    }
    dig = char_of(call[2]) >= 26 ? 2 : 1;
    if (char_of(call[dig]) < 26 || len - dig < 3 || len - dig > 4) {
        return -1;
    }
    n = 0;                                              /* the first place: a blank, a letter or a digit */
    if (dig == 2) {
        if ((v = char_of(call[0])) < 0) return -1;
        n = 1 + v;
    }
    if ((v = char_of(call[dig - 1])) < 0) return -1;    /* the second: a letter or a digit */
    n = n * 36 + v;
    n = n * 10 + char_of(call[dig]) - 26;
    for (int i = dig + 1; i < dig + 4; i++) {           /* the last three: a letter or a blank */
        v = i < len ? char_of(call[i]) : -1;
        if (i < len && (v < 0 || v >= 26)) return -1;
        n = n * 27 + 1 + v;
    }
    return n;
}

/* CRC-16 (x^16 + x^15 + x^2 + 1) of the lowest n bits of v written as the characters 0 and 1; a zero byte of it is
 * replaced, then its bytes change places */
static uint32_t checksum(uint64_t v, int n) {
    uint32_t crc = 0;

    while (n--) {
        crc ^= '0' + (uint32_t)(v >> n & 1);
        for (int i = 0; i < 8; i++) {
            crc = crc & 1 ? crc >> 1 ^ 0xA001 : crc >> 1;
        }
    }

    uint32_t hi = crc >> 8 ? crc >> 8 : 0x2B, lo = crc & 0xFF ? crc & 0xFF : 0x1B;

    return lo << 8 | hi;
}

/* The symbols of call, true the key down; false: not a callsign it carries */
static bool symbols(const char *call, bool sym[OPERA_SYMBOLS]) {
    static const uint8_t code[8] = {0x00, 0x55, 0x33, 0x66, 0x0F, 0x5A, 0x3C, 0x69};
    int32_t              packed  = pack(call);
    uint64_t             msg;
    int                  n = 0;

    if (packed < 0) {
        return false;
    }
    msg = (uint64_t)packed;
    msg = msg << 16 | checksum(msg, 28);
    msg = msg << 3 | (checksum(msg, 44) & 7);
    msg ^= SCRAMBLE;

    /* The first bit of every code word, then the second of every one... Each bit is two symbols, up and down for a 1,
     * down and up for a 0; two with the key down go before them all, and the very last one is left out */
    sym[n++] = true;
    sym[n++] = true;
    for (int bit = CODE_BITS - 1; bit >= 0; bit--) {
        for (int word = WORDS - 1; word >= 0; word--) {
            bool one = code[msg >> (3 * word) & 7] >> bit & 1;

            sym[n++] = !one;
            if (n < OPERA_SYMBOLS) {
                sym[n++] = one;
            }
        }
    }
    return true;
}

int opera_plan(const char *call, int op, cw_el_t *out, int max) {
    bool sym[OPERA_SYMBOLS];
    int  n = 0;

    if ((op != 1 && op != 2 && op != 4 && op != 8) || !symbols(call, sym)) {
        return 0;
    }
    for (int i = 0; i < OPERA_SYMBOLS; n++) {
        uint32_t on = 0, off = 0;

        for (; i < OPERA_SYMBOLS && sym[i]; i++) on += OPERA_SYMBOL_MS(op);
        for (; i < OPERA_SYMBOLS && !sym[i]; i++) off += OPERA_SYMBOL_MS(op);
        if (out && n < max) {
            out[n].on_ms  = on;
            out[n].off_ms = i < OPERA_SYMBOLS ? off : 0;
        }
    }
    return n;
}
