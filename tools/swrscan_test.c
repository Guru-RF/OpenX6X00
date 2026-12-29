/* SPDX-License-Identifier: LGPL-2.1-or-later
 * cc -std=c11 -Wall -Wextra -Werror tools/swrscan_test.c -o /tmp/swrscan_test && /tmp/swrscan_test
 */
#include "../src/swrscan_reading.h"
#include <string.h>
#include <assert.h>

static void check_span(swr_span_t span, int low, int high, int points) {
    assert(span.points == points);
    assert(swr_frequency(span.lo, span.hi, points, 0) == low);
    assert(swr_frequency(span.lo, span.hi, points, points - 1) == high);
    for (int i = 1; i < points; i++)
        assert(swr_frequency(span.lo, span.hi, points, i) >
               swr_frequency(span.lo, span.hi, points, i - 1));
}

static void check_reading(void) {
    swr_reading_t r = {.move_ms = 10000};
    swr_sample_t s;
    /* A late power rise delays the first of three readings. A dropout
     * invalidates that partial average and the ramp must settle again. */
    assert(!swr_reading(&r, 10000, true, true, 10, 2, &s));
    assert(!swr_reading(&r, 10800, true, true, 10, 7, &s));
    assert(!swr_reading(&r, 11099, true, true, 15, 7, &s));
    assert(!swr_reading(&r, 11100, true, true, 15, 7, &s));
    assert(!swr_reading(&r, 11135, true, true, 10, 0, &s));
    assert(!swr_reading(&r, 11170, true, true, 10, 9, &s));
    assert(!swr_reading(&r, 11984, true, true, 10, 9, &s));
    assert(!swr_reading(&r, 11985, true, true, 19, 9, &s));
    assert(!swr_reading(&r, 12020, true, true, 20, 10, &s));
    assert(swr_reading(&r, 12055, true, true, 21, 11, &s));
    assert(s.vswr == 2.0f && s.watts == 1.0f);

    for (int carrier = 0; carrier <= 1; carrier++) {
        r = (swr_reading_t){.move_ms = 10000};
        assert(!swr_reading(&r, 12999, carrier, false, 10, 10, &s));
        assert(swr_reading(&r, 13000, carrier, false, 10, 10, &s));
        assert(isnan(s.vswr) && isnan(s.watts));
    }
}

int main(void) {
    check_reading();
    const swr_band_t bands[] = {
        {"40m", 7000000, 7200000}, {"30m", 10100000, 10150000}, {"20m", 14000000, 14350000}
    };
    bool allowed[] = {true, false, true};
    swr_span_t span;

    assert(!strcmp(swr_header_band(bands, 3, 7100000, 2, true), "40m"));
    assert(!strcmp(swr_header_band(bands, 3, 7100000, 2, false), "20m"));
    assert(!strcmp(swr_header_band(bands, 3, 7100000, -1, false), "40m"));
    assert(!strcmp(swr_header_band(bands, 3, 9000000, -1, true), ""));

    assert(swr_next_band(bands, allowed, 3, 0, &span));
    assert(span.band == 0);
    check_span(span, 7000000, 7200000, 32);
    assert(swr_next_band(bands, allowed, 3, span.band + 1, &span));
    assert(span.band == 2);
    check_span(span, 14000000, 14350000, 32);
    assert(!swr_next_band(bands, allowed, 3, span.band + 1, &span));
    allowed[0] = allowed[2] = false;
    assert(!swr_next_band(bands, allowed, 3, 0, &span));

    check_span(swr_band_span(bands, 2), 14000000, 14350000, 160);
    check_span(swr_segment_span(7060000, 7120000), 7060000, 7120000, 160);

    swr_sample_t sample;
    assert(!swr_sample(true, 10, 0, &sample));
    assert(!swr_sample(false, 10, 25, &sample));
    assert(swr_sample(true, 10, 25, &sample));
    assert(sample.vswr == 1.0f && sample.watts == 2.5f);
    assert(swr_sample(true, 18, 7, &sample));
    assert(sample.vswr > 1.79f && sample.vswr < 1.81f);
    assert(sample.watts > 0.69f && sample.watts < 0.71f);
    return 0;
}
