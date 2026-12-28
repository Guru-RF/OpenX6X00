/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  CW receiver: 4 kHz audio in, text out.
 *
 *  tone finder (FFT) -> tone lock (NCO, PLL) -> key detector -> element
 *  timer -> Morse text
 *
 *  The design (FFT tone search, coherent lock with a PLL, Schmitt detector
 *  following the mark peak, histogram of mark and gap lengths) is the one of
 *  Georgy Dyuldin's receiver in x6100_gui; this is a new implementation of it.
 */

#pragma once

#include <array>
#include <functional>

#include "element_timer.h"
#include "key_detector.h"
#include "morse_text.h"
#include "rx_defs.h"
#include "tone_finder.h"
#include "tone_lock.h"

namespace cw {

class Receiver {
  public:
    using TextFn = MorseText::Out;
    using KeyFn  = std::function<void(bool)>;
    using StepFn = std::function<void()>;

    static constexpr float RATE = RX_RATE;   /* feed() wants this rate */

    /* text: each decoded character, and whether it holds our own keying
     * (own()); key: key down/up; step: after every detector step (8 ms) */
    Receiver(TextFn text, KeyFn key, StepFn step = {});

    void feed(const float *x, size_t n);

    float wpm() const { return timer_.wpm(); }
    float peak_hz() const { return playing_ ? playing_->peak : finder_.peak_hz(); }   /* FFT peak of the last frame */
    float lock_hz() const { return playing_ ? playing_->hz : lock_.hz(); }          /* the tone being decoded */
    bool  locked() const { return playing_ ? playing_->locked : lock_.holding(); }
    float snr_db() const { return snr_db_; }              /* last step, on the locked tone */
    /* How long ago the step being delivered was heard: 40 ms by the filters (measured), and the first marks after a
     * pause wait up to 960 ms more */
    int   late_ms() const { return 40 + late_ * STEP_MS; }

    void  set_floor_db(float db) { keyer_.set_floor_db(db); }
    void  set_band(float lo_hz, float hi_hz) { finder_.set_band(lo_hz, hi_hz); }
    /* The radio's peak filter (APF) is on: its colour is taken out of the noise */
    void  set_apf(bool on, float tone_hz, float q);
    /* The VFO moved: the station is df Hz further up in the audio */
    void  follow_vfo(float df) { flush_timing(); lock_.shift(df); }
    /* The next n dits and dahs are our own keying (MorseText::own), not
     * learned (ElementTimer::ours) */
    void  own(int n) { flush_timing(); text_.own(n); }
    /* Our own keying follows at wpm (the CW trainer's, ElementTimer::expect) */
    void  expect(float wpm) { flush_timing(); timer_.expect(wpm); }
    /* The CW trainer is open: down to 5 WPM (ElementTimer::trainer_range), its
     * long dahs no carrier (KeyDetector::trainer_range) */
    void  trainer_range(bool on) {
        flush_timing();
        trainer_open_ = on;
        timer_.trainer_range(on);
        keyer_.trainer_range(on);
    }

  private:
    friend struct ReceiverPeek;   /* tests only */

    void detector_step(float power);

    struct TimedFrame {
        KeyEdge edge;
        float snr, hz, peak;
        bool locked, moved;
    };
    void deliver(const TimedFrame &frame);
    void flush_timing(bool estimate = false);
    float initial_unit() const;

    // Fixed memory. At most 120 detector steps (960 ms), four marks.
    std::array<TimedFrame, 120> pending_{};
    std::array<float, 7> intervals_{};
    size_t queued_ = 0, intervals_n_ = 0;
    int late_ = 0;
    bool collecting_ = false, trainer_open_ = false;
    float since_edge_ = 6000.0f, previous_back_ = 0.0f;
    const TimedFrame *playing_ = nullptr;

    ToneFinder   finder_;
    ToneLock     lock_;
    KeyDetector  keyer_;
    ElementTimer timer_;
    MorseText    text_;
    KeyFn        key_fn_;
    StepFn       step_fn_;

    float step_noise_ = -1.0f;   /* noise of one integrator step, < 0 = not known */
    float snr_db_     = 0.0f;
    bool  moved_      = false;   /* the lock moved since the last step (for the tests) */
    PeakReport peak_{};
};

} // namespace cw
