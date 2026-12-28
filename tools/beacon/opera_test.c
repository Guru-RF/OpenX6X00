/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of Opera's coding (src/opera.c, #71); see the Makefile.
 *
 *  Two callsigns' symbols are not ours: the example worked out in the description opera.c is written from ("Opera
 *  Protocol Specification", Guido PE1NNZ, 2012), and a station as received, from the recording of an OP05 transmission
 *  at sigidwiki.com/wiki/OPERA_Beacon_and_Data (Op05.mp3), each symbol on or off by the carrier's level.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cw_beacon.h"
#include "opera.h"

/* From what Opera is, not from the sources */
#define SYMBOLS     239
#define SYMBOL_MS   256     /* in OP1; twice as long in OP2 */

static int cases, good;

static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    cases++;
    good += ok;
    printf("%s ", ok ? "  ok " : "  BAD");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

/* A transmission as its symbols, 1 the key down */
static const char *symbols(const char *call) {
    static char s[SYMBOLS + 1];
    cw_el_t     el[128];
    int         n   = opera_plan(call, 1, el, 128);
    int         len = 0;

    for (int i = 0; i < n; i++) {
        for (uint32_t ms = 0; ms < el[i].on_ms && len < SYMBOLS; ms += SYMBOL_MS) s[len++] = '1';
        for (uint32_t ms = 0; ms < el[i].off_ms && len < SYMBOLS; ms += SYMBOL_MS) s[len++] = '0';
    }
    while (n && len < SYMBOLS && len >= SYMBOLS - 2) s[len++] = '0';     /* after the last key-down, two at most */
    s[len] = 0;
    return s;
}

static bool sends(const char *call, const char *want) {
    const char *got = symbols(call);
    size_t      i   = 0;

    if (strcmp(got, want)) {
        while (got[i] && got[i] == want[i]) i++;
        printf("        %s: %zu symbols, number %zu is the first other one\n", call, strlen(got), i + 1);
    }
    return !strcmp(got, want);
}

static void test_symbols(void) {
    puts("Opera's symbols (opera.c)");
    check(sends("AA1AA",
          "1101101001011001011001101001100101010110010110011010010101100110011001101001100101010101100110101010"
          "0110011010100101101001010110100110100110101001100101010110011001010101101010010101101010101010100101"
          "011010011001101010010110011010100110010"),
          "AA1AA: the 239 symbols of the description's example");
    check(sends("G0NBD",
          "1101101010100101011001100101100110010110011001011001100110101010011001101001100110011010101001011010"
          "1010011010011001101001011010010110011010101001101001010110100110010101011010010101101001011010100101"
          "010101011001010101011001011001100110011"),
          "G0NBD: the 239 symbols received from that station");

    /* A zero byte of a checksum is replaced: neither of the two has one. These come from a second program written from
     * the same description, not from elsewhere */
    check(sends("ON6AAF",
          "1101011010100101011010100110100110100110010110101010100110010110010101100101011001010110011010011010"
          "0101011001100101101010100110011001010110010110011001011010010101101001011010100101011010100101011010"
          "101010010110010110010110010110101001101"),
          "ON6AAF: the high byte of its checksum is zero");
    check(sends("ON6FTC",
          "1101011010101010101001101001010110010110010110101001011001101001010110100101011010100101010110011010"
          "0101011001100101010101101010101010010110010110010101010101101001010101101010100101010110101001101001"
          "011001010110010101011010010110011010101"),
          "ON6FTC: the low byte of its checksum is zero");
}

/* The longest key-down and gap, and the whole send, ms */
static void times(const char *call, int op, uint32_t *on, uint32_t *off, uint32_t *all) {
    cw_el_t el[128];
    int     n = opera_plan(call, op, el, 128);

    *on = *off = 0;
    for (int i = 0; i < n; i++) {
        if (el[i].on_ms > *on) *on = el[i].on_ms;
        if (el[i].off_ms > *off) *off = el[i].off_ms;
    }
    *all = cw_plan_ms(el, n);
}

static void test_calls(void) {
    static const char *const takes[] = {"ON6URE", "EA5JTT", "W1AW",  "M0ABC", "2E0ABC",
                                        "9A1AA",  "S59ABC", "E21AB", "LX0HQ"};
    static const char *const not[]   = {"", "K1", "K1A", "ONURE", "ON6UR3", "ON6URE/P", "F/ON6URE", "3DA0AB", "II0ABCD",
                                        "TM100A", "N0CALL", "ON6 RE", "ON6UR ", " W1AW", "W-1AW", "\xc3\x89" "A1AA"};
    bool     ok = true;
    uint32_t on, off, all;

    puts("The callsigns it takes");
    for (size_t i = 0; i < sizeof(takes) / sizeof(takes[0]); i++) {
        for (int op = 1; op <= 8; op *= 2) {
            uint32_t sym = SYMBOL_MS * op;

            times(takes[i], op, &on, &off, &all);
            if (on != 2 * sym || off != 2 * sym || all > SYMBOLS * sym || all < (SYMBOLS - 2) * sym || all % sym) {
                printf("        %s in OP%d: down %u ms, up %u ms, %u ms in all\n", takes[i], op, on, off, all);
                ok = false;
            }
        }
        for (size_t k = 0; k < i; k++) {
            char other[SYMBOLS + 1];

            strcpy(other, symbols(takes[k]));
            ok &= strcmp(other, symbols(takes[i])) != 0;
        }
    }
    check(ok, "one or two letters or digits, a digit, two or three letters: 239 symbols, no two callsigns alike, "
          "the key never down or up for more than two");
    times("ON6URE", 8, &on, &off, &all);
    check(on == 4096, "the longest key-down, in OP8: 4.1 s, inside the TX time limit of 10 s");

    ok = true;
    for (size_t i = 0; i < sizeof(not) / sizeof(not[0]); i++) {
        if (opera_plan(not[i], 2, NULL, 0)) {
            printf("        \"%s\" taken\n", not[i]);
            ok = false;
        }
    }
    check(ok, "nothing else: no /P, no prefix before a /, no other shape");

    char upper[SYMBOLS + 1];

    strcpy(upper, symbols("ON6URE"));
    check(!strcmp(upper, symbols("on6ure")), "lower case as upper case");
    ok = true;
    for (int op = -2; op <= 65; op++) {
        ok &= (opera_plan("ON6URE", op, NULL, 0) > 0) == (op == 1 || op == 2 || op == 4 || op == 8);
    }
    check(ok, "OP1, OP2, OP4 and OP8 only: a key-down of OP32 lasts 16 s");
}

int main(void) {
    test_symbols();
    test_calls();
    printf("%d of %d cases ok\n", good, cases);
    return good == cases ? 0 : 1;
}
