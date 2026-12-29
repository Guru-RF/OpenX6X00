/* SPDX-License-Identifier: LGPL-2.1-or-later
 * cc -std=c11 -Wall -Wextra -Werror tools/swrscan_test.c -o /tmp/swrscan_test && /tmp/swrscan_test
 */
#include "../src/swrscan.h"
#include <assert.h>

static void check_span(swr_span_t span, int low, int high, int points) {
    assert(span.points == points);
    assert(swr_frequency(span.lo, span.hi, points, 0) == low);
    assert(swr_frequency(span.lo, span.hi, points, points - 1) == high);
    for (int i = 1; i < points; i++)
        assert(swr_frequency(span.lo, span.hi, points, i) >
               swr_frequency(span.lo, span.hi, points, i - 1));
}

int main(void) {
    const swr_band_t bands[] = {
        {"40m", 7000000, 7200000}, {"30m", 10100000, 10150000}, {"20m", 14000000, 14350000}
    };
    bool allowed[] = {true, false, true};
    swr_span_t span;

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
