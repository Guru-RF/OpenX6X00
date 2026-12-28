/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *
 *  Host test for WSPR compound calls (#513). Reference channel symbols
 *  from WSJT-X 2.7.0 wsprcode, with the messages shown below.
 */

#include "wspr/wspr.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_symbols(const uint8_t *symbols, const char *expected) {
    assert(strlen(expected) == WSPR_SYMBOLS);
    for (int i = 0; i < WSPR_SYMBOLS; i++) {
        assert(symbols[i] == expected[i] - '0');
    }
}

int main(void) {
    uint8_t symbols[WSPR_SYMBOLS];

    /* K1ABC FN42 37 */
    assert(wspr_encode("K1ABC", "FN42ab", 37, symbols));
    check_symbols(symbols, "330020001020131222100323133220200032012322002232110233210221"
                           "321222033030301210212032132003323032203020201023021112330231"
                           "212221332000010320132222202332323320031222");

    /* XX0/XX0XXX 37 */
    assert(wspr_encode("XX0/XX0XXX", "FN42", 37, symbols));
    check_symbols(symbols, "312200223002133000120323113020020010212102020010332011012203"
                           "121220013012123210232210310223103030221220023221201312332211"
                           "210003132020032302332022022112321322211022");

    /* <XX0/XX0XXX> FN42AB 37 */
    assert(wspr_encode_locator("xx0/xx0xxx", "fn42ab", 37, symbols));
    check_symbols(symbols, "312222223002311222302301131002022030232320020010130213012201"
                           "103002031210323230010212110021323012201022203023023332310011"
                           "010201312000210120112220202112101122213202");

    /* NYN/K1ABC 37: prefix code 32768, the first needing the extra bit. */
    assert(wspr_encode("NYN/K1ABC", "FN42", 37, symbols));
    check_symbols(symbols, "310020021220131020120323111220020232010320002010110231010001"
                           "323222033030321012232030132201323010223020221021003310330011"
                           "210221132200012320132002202332123102033020");

    /* K1ABC/12 37 */
    assert(wspr_encode("K1ABC/12", "FN42", 37, symbols));
    check_symbols(symbols, "330222021020113022120123133220220232032122022010130233010001"
                           "321222013032301010032230110201103230203020021023003312310031"
                           "230221332202010322132022202130123122011020");

    assert(wspr_encode("PJ4/K1ABC", "FK52UD", 23, symbols));
    assert(wspr_encode("K1ABC/P", "FN42", 23, symbols));
    assert(!wspr_encode_locator("K1ABC", "FN42AB", 37, symbols));
    /* A portable station returns home with just a square. wsprcode
     * "<PD1EG/P> JO22   37" pads the two missing subsquare letters. */
    uint8_t north[WSPR_SYMBOLS];
    assert(wspr_encode_locator("PD1EG/P", "JO76br", 37, north));
    assert(wspr_encode_locator("PD1EG/P", "JO22", 37, symbols));
    assert(memcmp(north, symbols, WSPR_SYMBOLS) != 0);
    check_symbols(symbols, "332200021022311200102321313202022010032300000030330213212201"
                           "303002011030103032212210110021321032003020203001003312132231"
                           "010203112202030120312000220332103122233222");
    assert(!wspr_encode_locator("PD1EG/P", "JOP22", 37, symbols));
    assert(!wspr_encode_locator("PD1EG/P", "JO", 37, symbols));
    assert(!wspr_encode("XX0/XX0XXX", "ZZ99", 37, symbols));
    assert(!wspr_encode("XX0/XX0XXX", "FN42YZ", 37, symbols));

    const char *bad[] = {"", "NOTACALL", "123456", "K1ABC1", "K1ABCD", "XX0/NOCALL", "XX0/123456",
                         "/K1ABC", "K1ABC/", "XX0//K1ABC", "XX0/K1ABC/P", "ABCD/K1ABC", "K1ABC/01",
                         "K1ABC/MM", "X!0/K1ABC", "K1ABC 37", "<K1ABC>"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        assert(!wspr_call_valid(bad[i]));
        assert(!wspr_encode(bad[i], "FN42AB", 37, symbols));
        assert(!wspr_encode_locator(bad[i], "FN42AB", 37, symbols));
    }
    puts("PASS: WSPR Type 1, Type 2, Type 3 and invalid input");
    return 0;
}
