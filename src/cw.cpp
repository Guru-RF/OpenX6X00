/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  CW receive: RX audio -> cw::Receiver (src/cw_decoder/) -> squelch -> panel,
 *  trainer or remote clients; the locked tone drives the tuning indicator.
 *
 *  That is the classic decoder. By default the band's text is DeepCW's (cw_deep.c), on the main screen and in the CW
 *  Console alike: it gets the same audio, reads it at the tone the classic decoder follows, and its text goes the same
 *  way in the other's place. The classic decoder then still gives the tone, the speed and our own keying.
 */

// First: the decoder headers bring <complex>, which liquid.h must see before
// it is included anywhere else
#include "cw_decoder/audio_resampler.h"

#include "cw.h"
#include "dsp.h"

#include "cfg/settings_manager.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>

extern "C" {
    #include "audio.h"
    #include "cw_decoder.h"
    #include "cw_deep.h"
    #include "cw_tune_ui.h"
    #include "radio.h"
}

/* Frames (8 ms) between updates of the tune indicator */
#define TUNE_UPDATE_FRAMES  12

static std::atomic<bool> started{false};

/* Settings: written by the LVGL thread (subscriptions), read by the audio thread */
static std::atomic<bool> decode_on{false};
static std::atomic<bool> tune_on{false};
static std::atomic<bool> trainer{false};
static std::atomic<bool> console{false};       /* the CW Console is open: decode whatever the Decoder setting */
static std::atomic<bool> deep{false};          /* DeepCW reads the band (reader_follow) */
static std::atomic<void (*)(const char *)> ahead_sink{nullptr};    /* the CW Console's, for DeepCW's text ahead */
static std::atomic<float> char_snr{0.0f};      /* the last character's SNR (dB), for the console */
static std::atomic<int>  trainer_own{-1};      /* cw_trainer_own's count for the audio thread, -1 none */
static std::atomic<int>  trainer_wpm{0};       /* cw_trainer_speed's for the audio thread, 0 none */
static std::atomic<bool> mode_cw{false};       /* CW, not CW-R */
static std::atomic<int>  key_wpm{0};           /* the KEY Speed, for the audio thread */
static int32_t key_tone = 0;
static int32_t band_lo;
static int32_t band_hi;

/* Receiver settings: stored by the subscriptions (LVGL thread), applied by
 * the audio thread before the next block */
static std::atomic<float> rx_threshold;
static std::atomic<float> rx_hpf;
static std::atomic<float> rx_lpf;
static std::atomic<bool>  rx_peak_on;
static std::atomic<float> rx_peak_tone;
static std::atomic<float> rx_peak_q;
static std::atomic<bool>  rx_dirty{false};

/* Audio thread */
static cw::Receiver       *receiver;
static cw::AudioResampler *resampler;
static bool                keyed = false;
static float               tone_freq;
static float               deep_tone;    /* the one DeepCW reads: see on_frame */
static std::array<float, 3> freq_hist;
static size_t              freq_hist_w = 0;
static size_t              freq_hist_n = 0;
static uint8_t             frame_counter = 0;
static std::atomic<float>  rx_shift{0.0f};   /* audio Hz the VFO moved, for the audio thread */
static int32_t             last_freq;
static int                 wpm_sent = 0;

/* Our own keying's speed (#198): the decoder kept the band's, or what the noise between stations made of it (46 WPM
 * on a quiet band): sending at 15 WPM a dit then read as a dah and VVV as "TTT TTTT". An over's first key-down, after
 * OWN_OVER_GAP_S without the radio in TX, tells it the KEY Speed; not the breaks within an over (QSK: a straight key's
 * own speed, once learned, is kept), nor with the CW trainer open, which tells its own */
#define OWN_OVER_GAP_S  2
static bool                own_tx   = false;
static uint32_t            rx_count = UINT32_MAX;   /* samples since the radio left TX */
static uint32_t            tx_count = 0;            /* samples since it went into TX */

/* While DeepCW reads the band, the classic decoder's text of our own keying (sq_own), which DeepCW does not get: kept
 * until the text of what was heard before it is out (on_frame) */
static std::string         own_wait;

/* Squelch: noise keys the detector now and then and prints lone Es, Ts and Is. A character counts
 * when its keyed frames average SQ_MARGIN_DB over the Dec SNR threshold: on 40 m the noise's
 * characters averaged 6-11 dB, a real station's 14-28 dB (Dec SNR 8). The text opens after
 * SQ_OPEN such characters in a row, closes after SQ_CLOSE that are not, or after SQ_IDLE_FRAMES
 * with nothing keyed. The trainer (own keying) is not squelched.
 * ponytail: margin from one evening on 40 m; tune here if weak real signals stay closed */
#define SQ_MARGIN_DB    5.0f
#define SQ_OPEN         3
#define SQ_CLOSE        2
#define SQ_IDLE_FRAMES  375     /* 3 s of 8 ms frames */
static int         sq_keyed;              /* frames since the last character */
static int         sq_tx;                 /* those heard while we transmitted: our sidetone */
static float       sq_snr;                /* sum of the keyed frames' SNR (dB) */
static int         sq_idle;
static bool        sq_open = false;
static int         sq_good, sq_bad;
static std::string sq_pending;
static bool        sq_own;                /* the last character was our own keying. By its marks: it comes only after
                                           * the pause that ends it, at 10 WPM a second later */

/* Whose a text is, and what the last one on the panel or the console was: they come from two threads */
enum who_t { WHO_NONE, WHO_CLASSIC, WHO_DEEP, WHO_OWN };
static std::mutex  out_lock;
static who_t       out_who  = WHO_NONE;
static char        out_last = ' ';        /* its last character */

static void on_flag(Subject *subj, void *user_data);
static void on_key_speed(Subject *subj, void *user_data);
static void on_rx_param_change(Subject *subj, void *user_data);
static void on_freq_change(Subject *subj, void *user_data);
static void on_mode_change(Subject *subj, void *user_data);
static void on_reader_change(Subject *subj, void *user_data);

static void reader_follow();
static void on_text(const char *text, bool own);
static void deep_tap(const float *x, size_t n);
static void on_keyed(bool on);
static void on_frame();

void cw_init(void) {
    cfg_sm.p_cw_decoder.subscribe_and_notify(on_flag, &decode_on);
    cfg_sm.p_cw_tune.subscribe_and_notify(on_flag, &tune_on);
    cfg_sm.p_key_speed.subscribe_and_notify(on_key_speed);

    cfg_sm.p_key_tone.subscribe(on_rx_param_change);
    cfg_sm.p_cw_decoder_snr.subscribe(on_rx_param_change);
    cfg_sm.p_cw_peak_on.subscribe(on_rx_param_change);
    cfg_sm.p_cw_peak_q.subscribe(on_rx_param_change);
    cfg_sm.cp_cur_filter_low.subscribe(on_rx_param_change);
    cfg_sm.cp_cur_filter_high.subscribe_and_notify(on_rx_param_change);
    last_freq = cfg_sm.cp_fg_freq.get();
    cfg_sm.cp_fg_freq.subscribe(on_freq_change);
    cfg_sm.cp_cur_mode.subscribe_and_notify(on_mode_change);
    tone_freq = deep_tone = key_tone;

    receiver  = new cw::Receiver(on_text, on_keyed, on_frame);
    resampler = new cw::AudioResampler((float)AUDIO_CAPTURE_RATE / AUDIO_DECIM);
    resampler->tap = deep_tap;
    started   = true;

    /* after the flags' own subscriptions, which are called first */
    cfg_sm.p_cw_decoder.subscribe(on_reader_change);
    cfg_sm.p_cw_deep.subscribe(on_reader_change);
    cfg_sm.cp_cur_mode.subscribe(on_reader_change);
    reader_follow();
}

/* The tone moves in the audio as the VFO turns: CW on the X6100 is the upper sideband
 * (a higher VFO lowers the tone), CW-R the lower one, and so is CW on the X6200 (#115:
 * there the tone of a dial step of +150 Hz was followed 150 Hz down; it went 150 Hz up).
 * Big jumps (band, memory) are left to the tracker: the station is gone anyway. */
static void on_freq_change(Subject *subj, void *user_data) {
    int32_t freq = cfg_sm.cp_fg_freq.get();
    int32_t d    = freq - last_freq;
    int     dir  = radio_cw_tone_dir((radio_mode_t)cfg_sm.cp_cur_mode.get());

    last_freq = freq;
    if (d == 0) {
        return;
    }
    /* DeepCW reads its last 8 s of audio again at each step, at one tone: they end where the dial moved */
    if (dir && d >= -1500 && d <= 1500) {
        cw_deep_break();
        float s = rx_shift.load();
        while (!rx_shift.compare_exchange_weak(s, s + dir * d)) {}
    } else {
        cw_deep_reset();
    }
}

static void apply_rx_params() {
    static bool  peak_on;
    static float peak_tone, peak_q;

    /* The audio has the base's CW peak in it, when the base has one: looked at each time, as an X6200's may turn out
     * to have it only some seconds after the start (hw_x6200.c, ext_detect) */
    bool on = rx_peak_on && (radio_caps() & HW_CAP_CW_PEAK);

    float shift = rx_shift.exchange(0.0f);
    if (shift != 0.0f) {
        receiver->follow_vfo(shift);
        tone_freq += shift;
        deep_tone += shift;
        for (auto &f : freq_hist) f += shift;
    }

    if (!rx_dirty.exchange(false) && on == peak_on) {
        return;
    }
    receiver->set_floor_db(rx_threshold);
    receiver->set_band(rx_hpf, rx_lpf);

    /* Changing the peak filter re-seeds the noise floor: only on a change */
    if (peak_on != on || peak_tone != rx_peak_tone || peak_q != rx_peak_q) {
        peak_on = on;
        peak_tone = rx_peak_tone;
        peak_q = rx_peak_q;
        receiver->set_apf(peak_on, peak_tone, peak_q);
    }
}

bool cw_audio_wanted(void) {
    return started && (decode_on || tune_on || trainer || console);
}

void cw_put_audio_samples(unsigned int n, float *samples) {
    static bool trainer_range = false;   /* the receiver has the trainer's speed range */
    bool        tr     = trainer;
    bool        wanted = decode_on || tune_on || tr || console;

    if (!started || !wanted)
        return;
    apply_rx_params();
    if (!deep)
        own_wait.clear();
    /* The trainer's speed range (down to 5 WPM) while it is open, the band's (10 WPM) again from the first block
     * after it closed; set before the trainer's speed, which the range clamps */
    if (tr != trainer_range) {
        receiver->trainer_range(tr);
        trainer_range = tr;
        sq_keyed = sq_tx = 0;   /* not squelched, so still counting */
        sq_snr   = 0.0f;
    }
    int wpm = trainer_wpm.exchange(0);
    if (wpm > 0)
        receiver->expect(wpm);
    int own = trainer_own.exchange(-1);
    if (own >= 0)
        receiver->own(own);

    bool tx = radio_get_state() == RADIO_TX;
    if (tx && !own_tx && !tr && rx_count >= OWN_OVER_GAP_S * (AUDIO_CAPTURE_RATE / AUDIO_DECIM))
        receiver->expect(key_wpm);
    own_tx   = tx;
    rx_count = tx ? 0 : rx_count > UINT32_MAX - n ? UINT32_MAX : rx_count + n;
    tx_count = tx ? tx_count + n : 0;

    resampler->process(n, samples, *receiver);
}

/* A text out: to the browser, the voice and the panel or an app (cw_decoder.c), from the audio thread or DeepCW's. A
 * space goes between two that are not of the same reader; the trainer, which has one reader, gets what was decoded */
static void give(std::string text, bool own, who_t who) {
    std::lock_guard<std::mutex> l(out_lock);

    if (text.empty())
        return;
    if (!trainer) {
        if (who != out_who && out_last != ' ' && text[0] != ' ')
            text.insert(0, 1, ' ');
        out_who  = who;
        out_last = text.back();
    }
    cw_decoder_text(text.c_str(), own);
}

/* The classic decoder's text, as the squelch lets it through. While DeepCW reads, only our own keying */
static void classic_text(const char *text, bool own) {
    if (!deep)
        give(text, own, WHO_CLASSIC);
    else if (sq_own)
        own_wait += text;
}

/* DeepCW's thread. A word at a time: the panel breaks its lines between two texts */
static void deep_text(const char *text) {
    while (*text) {
        size_t n = strcspn(text, " ");

        n += strspn(text + n, " ");
        give(std::string(text, n), false, WHO_DEEP);
        text += n;
    }
}

static void deep_ahead(const char *text) {
    auto to = ahead_sink.load();

    if (to)
        to(text);
}

/* LVGL thread. DeepCW runs while the band's text is wanted in CW and it is the reader chosen (p_cw_deep), whichever
 * screen shows it: this is the one place that starts and stops it. Not under the CW Trainer, which has its own keying
 * decoded as it is keyed. Where it cannot run, without its weight file, the text is the classic decoder's */
static void reader_follow() {
    int32_t mode = cfg_sm.cp_cur_mode.get();
    bool    cw   = mode == radio_mode_cw || mode == radio_mode_cwr;

    if (started && cw && (decode_on || console) && !trainer && cfg_sm.p_cw_deep.get()) {
        if (!cw_deep_running()) {
            std::lock_guard<std::mutex> l(out_lock);
            out_who = WHO_NONE;
        }
        deep = cw_deep_start(deep_text, deep_ahead);
    } else {
        cw_deep_stop();
        deep = false;
        deep_ahead("");
    }
}

/* Decoded text: to the panel or the trainer, with the WPM when it changes */
static bool squelch(const char *text) {
    bool space = text[0] == ' ';
    bool good  = sq_keyed > 0 && sq_snr / sq_keyed >= rx_threshold.load() + SQ_MARGIN_DB;

    if (!space) {
        bool own = 2 * sq_tx > sq_keyed;

        if (sq_keyed > 0) {
            char_snr = sq_snr / sq_keyed;
        }
        if (deep && own != sq_own) {    /* what waits is the band's and this one ours, or the other way round */
            sq_good = sq_bad = 0;
            sq_pending.clear();
        }
        sq_own   = own;
        sq_keyed = sq_tx = 0;
        sq_snr   = 0.0f;
    }
    /* Open: a weak character waits in sq_pending; printed only if a good one follows (a weak letter
     * of the station), dropped with the squelch closing if another weak one comes (the gaps' noise) */
    if (sq_open) {
        if (space) {
            if (!sq_bad) {
                return true;
            }
            sq_pending += text;
            return false;
        }
        if (good) {
            sq_bad = 0;
            if (sq_pending.empty()) {
                return true;
            }
            sq_pending += text;
            classic_text(sq_pending.c_str(), false);
            sq_pending.clear();
            return false;
        }
        if (++sq_bad >= SQ_CLOSE) {
            sq_open = false;
            sq_good = 0;
            sq_pending.clear();
            return false;
        }
        sq_pending += text;
        return false;
    }
    if (space) {
        if (!sq_pending.empty()) {
            sq_pending += text;
        }
        return false;
    }
    if (!good) {
        sq_pending.clear();
        sq_good = 0;
        return false;
    }
    sq_pending += text;
    if (++sq_good >= SQ_OPEN) {
        sq_open = true;
        sq_bad  = 0;
        classic_text(sq_pending.c_str(), false);
        sq_pending.clear();
    }
    return false;
}

static void on_text(const char *text, bool own) {
    if (!decode_on && !trainer && !console)
        return;
    if (!trainer && !squelch(text))
        return;
    classic_text(text, own);

    int wpm = lroundf(receiver->wpm());
    if (wpm != wpm_sent) {
        wpm_sent = wpm;
        cw_decoder_wpm(wpm);
    }
}

static void on_keyed(bool on) {
    keyed = on;
}

/* Every 8 ms: follow the tone while keyed and locked (median of 3, then
 * smoothed). The tone the detector is locked on: the FFT peak of a frame jumps
 * to any other station or noise peak in the passband; and only a tone held
 * coherently: noise that keys the detector (the Es of an empty band) does not
 * light the indicator. */
static void on_frame() {
    bool     tuned = keyed && receiver->locked();
    uint32_t late  = receiver->late_ms() * (AUDIO_CAPTURE_RATE / AUDIO_DECIM / 1000);
    bool     tx    = own_tx ? tx_count >= late : rx_count < late;     /* heard while we transmitted */

    if (keyed) {
        sq_keyed++;
        sq_tx += tx;
        sq_snr += receiver->snr_db();
        sq_idle = 0;
    } else if (++sq_idle >= SQ_IDLE_FRAMES && (sq_open || !sq_pending.empty())) {
        sq_open = false;
        sq_good = 0;
        sq_pending.clear();
    }

    if (tuned) {
        float freq = receiver->lock_hz();
        if ((freq >= band_lo) && (freq <= band_hi)) {
            freq_hist[freq_hist_w] = freq;
            freq_hist_w = (freq_hist_w + 1) % freq_hist.size();
            if (freq_hist_n < freq_hist.size()) {
                freq_hist_n++;
            }
            if (freq_hist_n == freq_hist.size()) {
                std::array<float, 3> s = freq_hist;
                std::sort(s.begin(), s.end());
                tone_freq += 0.5f * (s[1] - tone_freq);
            }
        }
        if (!tx)
            deep_tone = tone_freq;
    } else {
        freq_hist_n = 0;
    }

    if (!own_wait.empty() && !cw_deep_behind()) {
        give(own_wait, true, WHO_OWN);
        own_wait.clear();
    }

    if (++frame_counter >= TUNE_UPDATE_FRAMES) {
        frame_counter = 0;
        /* DeepCW reads at the tone last followed on the band (not our sidetone's), which moves with the dial; once
         * that is out of the filter, at the key tone, where a station is tuned to */
        if (deep_tone < band_lo || deep_tone > band_hi)
            deep_tone = key_tone;
        cw_deep_tone(deep_tone);
        if (tuned) {
            /* Asked each time: an X6200's base may be known only some seconds after the start */
            bool turned = mode_cw && radio_cw_tone_dir(radio_mode_cw) > 0;

            cw_tune_set_freq(turned ? tone_freq - key_tone : key_tone - tone_freq);
        }
    }
}

/* The receiver's 4 kHz audio for DeepCW too, while it runs; not our own sidetone */
static void deep_tap(const float *x, size_t n) {
    cw_deep_audio(x, n, own_tx);
}

void cw_console_set(void (*ahead)(const char *text)) {
    ahead_sink = ahead;
    console    = ahead != nullptr;
    reader_follow();

    /* The text goes on in another place: apart from what is there */
    std::lock_guard<std::mutex> l(out_lock);
    out_who  = WHO_NONE;
    out_last = 0;
}

bool cw_reads_deep(void) {
    return cfg_sm.p_cw_deep.get() && !cw_deep_missing();
}

float cw_get_snr(void) {
    return char_snr;
}

void cw_trainer_set(bool on) {
    trainer = on;
    if (!on) {
        trainer_own = 0;
        trainer_wpm = 0;    /* not yet handed over: the trainer's speed, not the band's */
    }
    reader_follow();
}

void cw_trainer_own(int elements) {
    trainer_own = elements > 0 ? elements : 0;
}

void cw_trainer_speed(int wpm) {
    trainer_wpm = wpm;
}

bool cw_trainer_on(void) {
    return trainer;
}

float cw_get_tone_freq(void) {
    return tone_freq;
}

int cw_get_wpm(void) {
    return wpm_sent;
}

static void on_flag(Subject *subj, void *user_data) {
    auto *flag = static_cast<std::atomic<bool> *>(user_data);

    *flag = static_cast<SubjectT<int32_t> *>(subj)->get() != 0;
}

static void on_key_speed(Subject *subj, void *user_data) {
    key_wpm = static_cast<SubjectT<int32_t> *>(subj)->get();
}

/* The tune bars as the X6100 lights them: in CW on the station's side of the dial (the key tone minus the tone,
 * CW's tone falling as the dial goes up), in CW-R the other way round. With Xiegu's base the X6200's CW
 * tone rises as the dial goes up, as CW-R's does: there the offset is turned round in CW, the bars the same way up on
 * both radios (#115) */
static void on_mode_change(Subject *subj, void *user_data) {
    radio_mode_t mode = (radio_mode_t)cfg_sm.cp_cur_mode.get();

    mode_cw = mode == radio_mode_cw;
    if (mode != radio_mode_cw && mode != radio_mode_cwr) {
        std::lock_guard<std::mutex> l(out_lock);
        out_last = ' ';     /* the panel's text goes with the mode (text_panel.cpp) */
    }
}

static void on_reader_change(Subject *subj, void *user_data) {
    reader_follow();
}

static void on_rx_param_change(Subject *subj, void *user_data) {
    key_tone = cfg_sm.p_key_tone.get();
    band_lo  = cfg_sm.cp_cur_filter_low.get();
    band_hi  = cfg_sm.cp_cur_filter_high.get();

    rx_threshold = cfg_sm.p_cw_decoder_snr.get();
    rx_hpf = band_lo;
    rx_lpf = band_hi;
    rx_peak_on = cfg_sm.p_cw_peak_on.get();
    rx_peak_tone = key_tone;
    rx_peak_q = cfg_sm.p_cw_peak_q.get() / (float)BOARD_CW_PEAK_Q_DIV;
    rx_dirty = true;
}
