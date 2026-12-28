/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "aprs.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* KISS data, destination APRS, source N0AAA-7, UI, no layer 3, no FCS */
#define HEADER "\xc0\x00\x82\xa0\xa4\xa6\x40\x40\xe0\x9c\x60\x82\x82\x82\x40"
#define UI "\x03\xf0"
static const uint8_t sample[] = HEADER "\x6f" UI "!5115.00N/00130.00W-\xc0";
static const uint8_t path[] =
    HEADER "\x6e"
           "\xae\x92\x88\x8a\x62\x40\xe3" UI "@192359z3459.40S\\14700.60E>comment\xdb\xdc\xdb\xdd\xc0";

static void beacon_test(void) {
    uint8_t b[APRS_BEACON_SIZE];
    assert(sizeof(sample) - 1 == sizeof(b));
    assert(aprs_beacon(b, "N0AAA-7", 51.25, -1.5));
    assert(!memcmp(b, sample, sizeof(b)));
    assert(aprs_beacon(b, "AB1CDE-15", -89.999999, 179.999999));
    assert(!memcmp(b + 18, "!9000.00S/18000.00E-", 20));
    assert(!aprs_beacon(b, "AB1CDE-16", 0, 0));
    assert(!aprs_beacon(b, "AB1CDE-", 0, 0));
    assert(!aprs_beacon(b, "AB1CDE/P", 0, 0));
    assert(!aprs_beacon(b, "TOOLONG", 0, 0));
    assert(!aprs_beacon(b, "", 0, 0));
    assert(!aprs_beacon(b, "N0AAA", NAN, 0));
    assert(!aprs_beacon(b, "N0AAA", 0, INFINITY));
    assert(!aprs_beacon(b, "N0AAA", 90.01, 0));
    assert(!aprs_beacon(b, "N0AAA", 0, -180.01));
}

static void receive_test(void) {
    aprs_rx_t rx = {0};
    for (size_t i = 0; i < sizeof(path) - 1; i++)
        assert(aprs_receive(&rx, path + i, 1, 41) == (i == sizeof(path) - 2));
    assert(rx.count == 1 && !strcmp(rx.heard[0].call, "N0AAA-7"));
    assert(fabs(rx.heard[0].lat + 34.99) < 1e-6 && fabs(rx.heard[0].lon - 147.01) < 1e-6);
    uint8_t both[2 * APRS_BEACON_SIZE];
    assert(aprs_beacon(both, "N0AAA", 0, 0));
    memcpy(both + APRS_BEACON_SIZE, sample, APRS_BEACON_SIZE);
    assert(aprs_receive(&rx, both, sizeof(both), 42));
    assert(rx.count == 2 && !strcmp(rx.heard[1].call, "N0AAA"));
    assert(!strcmp(rx.heard[0].call, "N0AAA-7") && rx.heard[0].at == 42);
    assert(rx.heard[0].lat == 51.25 && rx.heard[0].lon == -1.5);

    /* APRS 1.0.1, chapter 9 example. */
    const uint8_t compressed[] = HEADER "\x6f" UI "=/5L!!<*e7>7P[\xc0";
    assert(aprs_receive(&rx, compressed, sizeof(compressed) - 1, 43));
    assert(fabs(rx.heard[0].lat - 49.5) < 1e-5 && fabs(rx.heard[0].lon + 72.75) < 1e-5);

    for (int i = 0; i < APRS_HEARD + 1; i++) {
        char call[16];
        snprintf(call, sizeof(call), "N%dA", i);
        assert(aprs_beacon(both, call, i, 0));
        assert(aprs_receive(&rx, both, APRS_BEACON_SIZE, i));
    }
    assert(rx.count == APRS_HEARD && !strcmp(rx.heard[APRS_HEARD - 1].call, "N1A"));
}

static void reject_test(void) {
    aprs_rx_t rx       = {0};
    const int bad[][2] = {
        {1,  2   },
        {1,  3   },
        {2,  1   },
        {8,  0xe1},
        {15, 0x6e},
        {16, 1   },
        {17, 0xcf},
        {18, '>' },
        {19, '9' },
        {21, '6' },
        {23, ',' },
        {26, 'W' },
        {28, '2' },
        {31, '6' },
        {36, 'N' },
        {37, 0xdb}
    };
    uint8_t buf[160];
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
        memcpy(buf, sample, APRS_BEACON_SIZE);
        buf[bad[i][0]] = bad[i][1];
        assert(!aprs_receive(&rx, buf, APRS_BEACON_SIZE, 1));
    }
    memcpy(buf, sample, APRS_BEACON_SIZE);
    for (int n = 1; n < APRS_BEACON_SIZE - 1; n++) {
        assert(!aprs_receive(&rx, buf, n, 2));
        assert(!aprs_receive(&rx, sample, 1, 2));
    }
    memset(buf + APRS_BEACON_SIZE - 1, 'a', sizeof(buf) - APRS_BEACON_SIZE + 1);
    buf[sizeof(buf) - 1] = 0xc0;
    assert(!aprs_receive(&rx, buf, sizeof(buf), 3));
    buf[40] = 0xdb;
    assert(!aprs_receive(&rx, buf, sizeof(buf), 3));
    const uint8_t bad_time[]       = HEADER "\x6f" UI "/252300h5115.00N/00130.00W-\xc0";
    const uint8_t bad_compressed[] = HEADER "\x6f" UI "=/{{{{<*e7>7P[\xc0";
    assert(!aprs_receive(&rx, bad_time, sizeof(bad_time) - 1, 3));
    assert(!aprs_receive(&rx, bad_compressed, sizeof(bad_compressed) - 1, 3));
    assert(!rx.count);
    assert(aprs_receive(&rx, sample, APRS_BEACON_SIZE, 4));
}

int main(void) {
    beacon_test();
    receive_test();
    reject_test();
    puts("APRS OK");
}
