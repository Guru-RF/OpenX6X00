/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  CW receiver.
 */

#include "receiver.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace cw {

Receiver::Receiver(TextFn text, KeyFn key, StepFn step)
    : text_(std::move(text)), key_fn_(std::move(key)), step_fn_(std::move(step)) {
    set_floor_db(5.0f);
}

void Receiver::set_apf(bool on, float tone_hz, float q) {
    flush_timing();
    finder_.set_apf(on, tone_hz, q);
    step_noise_ = -1.0f;
    keyer_.restart();
}

void Receiver::feed(const float *x, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (finder_.push(x[i], lock_.hz(), peak_) && finder_.noise() > 0.0f) {
            step_noise_ = finder_.noise() * NOISE_TO_STEP;
            lock_.set_noise(step_noise_);
            if (lock_.follow(peak_)) {
                keyer_.new_tone();
                moved_ = true;
            }
        }

        float power = lock_.push(x[i]);
        if (power >= 0.0f && step_noise_ > 0.0f)
            detector_step(power);
    }
}

float Receiver::initial_unit() const {
    // Require three or four complete marks. Durations alternate mark and gap.
    if (intervals_n_ != 5 && intervals_n_ != 7)
        return -1.0f;
    auto sorted = intervals_;
    std::sort(sorted.begin(), sorted.begin() + intervals_n_);
    float ref = sorted[1];
    if (ref < 16.0f)
        return -1.0f;
    int n = 0;
    float sum = 0.0f;
    bool mark = false, gap = false;
    for (size_t i = 0; i < intervals_n_; ++i) {
        float v = intervals_[i];
        if (std::fabs(v - ref) <= 0.30f * ref) {
            sum += v;
            ++n;
            if (i % 2 == 0) mark = true;
            else gap = true;
        }
    }
    if (n < 3 || !mark || !gap || n == static_cast<int>(intervals_n_))
        return -1.0f;
    const float dot = sum / n;
    for (size_t i = 0; i < intervals_n_; ++i) {
        float v = intervals_[i];
        if (std::fabs(v - ref) <= 0.30f * ref)
            continue;
        if (std::fabs(v - 3.0f * dot) >= 0.8f * dot)
            return -1.0f;
        sum += v / 3.0f;
    }
    float unit = sum / intervals_n_;
    if (unit < 19.0f || unit > 135.0f)
        return -1.0f;
    return std::clamp(unit, DOT_MIN_MS, DOT_MAX_MS);
}

void Receiver::flush_timing(bool estimate) {
    if (!collecting_)
        return;
    collecting_ = false;
    float unit = estimate ? initial_unit() : -1.0f;
    // expect() retains the current estimate for differences within 25%.
    if (unit > 0.0f)
        timer_.expect(static_cast<float>(PARIS_MS) / unit);
    size_t count = queued_;
    queued_ = intervals_n_ = 0;
    for (size_t i = 0; i < count; ++i) {
        late_ = static_cast<int>(count - 1 - i);
        deliver(pending_[i]);
    }
}

void Receiver::detector_step(float power) {
    const auto e = keyer_.step(power, step_noise_);
    TimedFrame f{e, 10.0f * std::log10(keyer_.power() / step_noise_ + 1e-12f),
                 lock_.hz(), finder_.peak_hz(), lock_.holding(), moved_};
    moved_ = false;
    since_edge_ = std::min(since_edge_ + static_cast<float>(STEP_MS), 6000.0f);
    const float duration = std::max(0.0f, since_edge_ + previous_back_ - e.back_ms);
    const float dot = static_cast<float>(PARIS_MS) / timer_.wpm();
    if (e.dir) {
        since_edge_ = 0.0f;
        previous_back_ = e.back_ms;
    }
    const bool bypass = trainer_open_ || text_.owning();
    const bool first = e.dir > 0 && duration >= 4.8f * dot;
    if (collecting_ && (bypass || first))
        flush_timing(!bypass);
    if (!collecting_) {
        deliver(f);
        if (!bypass && first)
            collecting_ = true;
        return;
    }

    pending_[queued_++] = f;
    if (e.dir)
        intervals_[intervals_n_++] = duration;

    // Finish early after three complete marks if they already agree.
    // Silence, the end of one word, and the hard time limit all drain the queue.
    const bool enough = intervals_n_ == 5 && e.dir < 0 && initial_unit() > 0.0f;
    const bool silence = !keyer_.down() && since_edge_ >= 4.8f * dot;
    if (enough || intervals_n_ == intervals_.size() || queued_ == pending_.size() || silence)
        flush_timing(true);
}

void Receiver::deliver(const TimedFrame &frame) {
    playing_ = &frame;
    const auto &e = frame.edge;
    if (frame.moved)
        timer_.new_tone();

    /* Our own keying is not learned: its speed is known (expect), and its dah heard in pieces while the lock
     * finds the tone would only move it */
    if (text_.owning())
        timer_.ours();
    Sym s = timer_.step(e.dir, e.back_ms, e.strong);

    if (s != SYM_NONE) {
        text_.put(s);
        /* After our own last dit or dah the other sender's turn begins */
        if (text_.own_ended())
            timer_.turn();
    }
    if (e.dir != 0 && key_fn_)
        key_fn_(e.dir > 0);

    snr_db_ = frame.snr;
    if (step_fn_)
        step_fn_();
    playing_ = nullptr;
}

} // namespace cw
