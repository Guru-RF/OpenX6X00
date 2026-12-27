/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of the tone the CW Tuner's bars, ZAP and the decoder follow, with the base's CW peak filter in the audio
 *  (#606). See the Makefile
 */

#include "receiver.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

static constexpr double FS   = 12000.0;     /* the base's CW rate; every third sample is the receiver's 4 kHz */
static constexpr double KEY  = 600.0;
static constexpr int    UNIT = 720;         /* a dit, 60 ms (20 WPM) */

struct Biquad {
    double b0, b1, b2, a1, a2;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;

    double run(double x) {
        double y = b0 * x + b1 * x1 + b2 * x2 + a1 * y1 + a2 * y2;
        x2 = x1, x1 = x, y2 = y1, y1 = y;
        return y;
    }
};

static Biquad edge(double hz, double q, bool high_pass) {
    double w = 2 * M_PI * hz / FS, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
    double b = (high_pass ? 1 + c : 1 - c) / a0;
    return {b / 2, high_pass ? -b : b, b / 2, 2 * c / a0, -(1 - al) / a0};
}

/* The CW peak as gdyuldin's base makes it: peak_design() of its sdr_cw.c */
static Biquad cw_peak(double tone, double q) {
    double w = 2 * M_PI * tone / FS, g = 1 / (1 + std::sin(w / q * 0.5)), b0 = (1 - g) * (1 + std::log10(q));
    return {b0, 0, -b0, 2 * g * std::cos(w), 1 - 2 * g};
}

/* A keyed station at tone in noise, through the CW filter (width Hz around the key tone) and the peak (q; 0: none),
 * then the noise and the offset of the way after them. The share of the key-down time the receiver is within 15 Hz
 * of it */
static int heard(int width, double tone, double q, double after, double offset) {
    static const char pattern[] = "1110100011101000";
    double lo = std::max(0.0, KEY - width / 2), hi = lo + width;
    int    down = 0, on_it = 0, n_down = 0;

    cw::Receiver *self = nullptr;
    cw::Receiver  rx([](const char *, bool) {}, [&](bool k) { down = k; }, [&] {
        on_it += down && self->locked() && std::fabs(self->lock_hz() - tone) < 15;
    });
    self = &rx;
    rx.set_floor_db(8);
    rx.set_band(lo, hi);
    rx.set_apf(q > 0, KEY, q);

    std::mt19937               gen(7);
    std::normal_distribution<> noise;
    std::vector<Biquad>        chain;
    for (double s : {0.54, 1.31}) {
        chain.push_back(edge(hi, s, false));
        if (lo > 5) chain.push_back(edge(lo, s, true));
    }
    if (q > 0) chain.push_back(cw_peak(KEY, q));
    Biquad alias[] = {edge(1700, 0.54, false), edge(1700, 1.31, false)};

    for (int k = 0; k < FS * 10; k++) {
        bool   mark = pattern[k / UNIT % 16] == '1';
        double x    = 0.02 * noise(gen) + (mark ? 0.05 * std::sin(2 * M_PI * tone * k / FS) : 0);

        for (Biquad &b : chain) x = b.run(x);
        x += after * noise(gen) + offset;
        for (Biquad &b : alias) x = b.run(x);
        if (k % 3 == 0) {
            float y = x;
            rx.feed(&y, 1);
        }
        n_down += mark && k % 96 == 0;      /* the receiver's 8 ms steps */
    }
    return 100 * on_it / n_down;
}

int main(void) {
    int cases = 0, bad = 0;

    /* The peak off, then the X6200's Qs. 1160 Hz: the widest that worked before #606; from 1180 on the filter reaches
     * down to the FFT's first bin */
    for (double q : {0.0, 1.0, 2.0, 5.0, 10.0})
        for (int width : {200, 500, 1160, 1180, 1200, 3000, 6000})
            for (double tone : {KEY, KEY - 40, KEY + 80})
                for (double after : {1e-3, 5e-3})
                    for (double offset : {0.0, 3e-3}) {
                        int pct = heard(width, tone, q, after, offset);

                        cases++;
                        if (pct < 75) {
                            bad++;
                            printf("FAIL: peak Q %.0f, filter %d Hz, station at %.0f Hz, then noise %.0e, offset %.0e: "
                                   "on the station %d %% of its keying (75)\n", q, width, tone, after, offset, pct);
                        }
                    }
    printf("cw_tune: %d of %d passed\n", cases - bad, cases);
    return bad != 0;
}
