/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2026 Giovanni Ricciardi IU1WXY, own code of the IU1WXY firmware
 */

/* What the GUI does with the samples of the base board: the panorama (spectrum and
 * waterfall) from the IQ stream, or from the spectrum a base computes itself (the X6200),
 * the S-meter, the automatic waterfall colours, and the audio for the decoders.
 * Demodulation, filters, AGC and the speaker are on the base. */

#include "dsp.h"
#include "dsp_math.h"
#include "remote_psd.h"
#include "cat.h"

#include "cfg/cursor_tune.h"
#include "cfg/settings_manager.h"

#include "cw.h"
#include "cw_own_tone.h"
#include "util.h"

#include <algorithm>
#include <atomic>
#include <vector>

#include "dialog_msg_voice.h"
#include "dialog_freedv.h"
#include "voice_net.h"
#include "freedv_tx.h"

extern "C" {
    #include "audio.h"
    #include "closeup_view.h"
    #include "meter.h"
    #include "mic_shy.h"
    #include "radio.h"
    #include "recorder.h"
    #include "screen_rec.h"
    #include "rtty.h"
    #include "spectrum.h"
    #include "theme.h"
    #include "waterfall.h"

    #include <math.h>
    #include <pthread.h>
    #include <stdlib.h>
}

#define SPAN_HZ         100000      /* IQ span at zoom 1 */
#define LEVEL_DB        (-34.0f)    /* display level of a bin reading 1.0 */
/* S-meter level of full-scale power: the same reading as the previous code, so the
 * per-band calibrations stay valid */
#define SMETER_DB       (LEVEL_DB + 30.103f)
#define FRAME_MS        (1000 / 15)
#define OEM_SETTLE      4           /* OEM base: frames to drop after a tune */
#define TURNING_MS      500         /* a tune within this of the one before: the dial is turning (#51) */
#define FLOOR_PCT       0.25f       /* noise floor: percentile of the bin groups */
#define FLOOR_GROUP     8
#define COLOUR_BELOW    5.0f        /* waterfall black this far under the noise */
#define COLOUR_RANGE    48.0f

/* Averaged power spectrum of a sliding IQ window: every push of samples runs one FFT of
 * the last nfft samples (they overlap when the pushes are shorter), the powers add up
 * until take() hands out their mean */
class Panorama {
    size_t             nfft;
    windowcf           hist;
    std::vector<float> win;
    cfloat            *t, *f;
    fftplan            plan;
    std::vector<float> acc;
    size_t             filled = 0;
    size_t             count  = 0;
    size_t             hop    = 0;      /* new samples between two FFTs; 0: one at every push */
    size_t             since  = 0;

  public:
    explicit Panorama(size_t n, size_t hop_n = 0) : nfft(n), win(n), acc(n, 0.0f), hop(hop_n) {
        hist = windowcf_create(n);
        t    = (cfloat *)calloc(n, sizeof(cfloat));
        f    = (cfloat *)calloc(n, sizeof(cfloat));
        plan = fft_create_plan(n, t, f, LIQUID_FFT_FORWARD, 0);
        dsp_window_bh4(win.data(), n);
    }

    void reset() {
        windowcf_reset(hist);
        filled = 0;
        since = 0;
        count = 0;
        std::fill(acc.begin(), acc.end(), 0.0f);
    }

    bool ready() const {
        return count > 0;
    }

    void push(cfloat *x, size_t n) {
        windowcf_write(hist, x, n);
        filled += n;
        since += n;
        if (filled < nfft || since < hop)
            return;
        since = 0;

        cfloat *r;

        windowcf_read(hist, &r);
        for (size_t i = 0; i < nfft; i++)
            t[i] = r[i] * win[i];
        fft_execute(plan);
        for (size_t i = 0; i < nfft; i++)
            acc[i] += std::norm(f[i]);
        count++;
    }

    /* Mean power per bin, DC in the middle; starts a new average */
    void take(float *out) {
        float k = 1.0f / count;

        for (size_t i = 0; i < nfft; i++)
            out[i] = std::max(acc[(i + nfft / 2) % nfft] * k, 1e-20f);
        std::fill(acc.begin(), acc.end(), 0.0f);
        count = 0;
    }
};

/* A spectrum the base computed (hw_pack_t.psd): the packets between two screen frames are
 * averaged in power, then laid onto the display's bins. Nothing to transform */
class PsdFrames {
    std::vector<float> acc;
    size_t             count = 0;

  public:
    explicit PsdFrames(size_t n) : acc(n, 0.0f) {}

    void reset() {
        std::fill(acc.begin(), acc.end(), 0.0f);
        count = 0;
    }

    bool ready() const {
        return count > 0;
    }

    void push(const float *db, size_t n) {
        if (acc.size() != n)
            acc.assign(n, 0.0f);
        for (size_t i = 0; i < n; i++)
            acc[i] += dsp_db_to_pow(db[i]);
        count++;
    }

    /* Mean level per bin in dB: the middle part (frac of the n bins, 1 for all) stretched over
     * out[m], linear between two bins; starts a new average */
    void take(float *out, size_t m, float frac) {
        size_t n     = acc.size();
        float  k     = 1.0f / count;
        float  width = (n - 1) * std::clamp(frac, 0.0f, 1.0f);
        float  start = (n - 1 - width) * 0.5f;

        for (size_t j = 0; j < m; j++) {
            float  x = start + width * j / (m - 1);
            size_t i = (size_t)x;
            float  f = x - i;
            float  p = i + 1 < n ? acc[i] * (1.0f - f) + acc[i + 1] * f : acc[i];

            out[j] = dsp_pow_to_db(std::max(p * k, 1e-20f));
        }
        reset();
    }
};

/* The 3D waterfall's close-up (closeup_view.h): the IQ moved so the passband's middle is at 0, decimated to about
 * 1.5 times the strip's span, by a factor of RADIO_SAMPLES (2 kHz: 3125 S/s, 12 Hz a bin; 5 kHz: 12.5 kS/s, 49 Hz;
 * 10 kHz: 25 kS/s, 98 Hz), its own FFT of
 * CLOSEUP_BINS; its rows go out with the waterfall's. Only on RX, while the strip is shown */
#define CLOSEUP_CAL_DB  (-7.5f)     /* measured: the noise 7.5 dB over the waterfall's at every span without it (the
                                     * decimator's and the floor tracker's own ways with noise) */
class Closeup {
    uint32_t      span = 0, fs_in = 0;
    int32_t       mid = 0;
    uint32_t      dec = 1;
    cfloat        phase = 1.0f, step = 1.0f;    /* the mixer: a phasor turned by step a sample (a sine at each was most
                                                 * of the work) */
    bool          on = false;
    firdecim_crcf decim = nullptr;
    Panorama      pan{CLOSEUP_BINS, CLOSEUP_BINS / 2};  /* an FFT at each half of it new: 24 a second at 2 kHz */
    cfloat        mixed[RADIO_SAMPLES * 2];
    float         lin[CLOSEUP_BINS];
    float         db[CLOSEUP_BINS];

  public:
    uint32_t rate() const {
        return fs_in / dec;
    }

    int32_t middle() const {
        return mid;
    }

    void reset() {
        pan.reset();
    }

    /* For this span, IQ rate and passband middle (Hz from the IQ's centre); again from the start when one moved */
    void set(uint32_t s, uint32_t in, int32_t m) {
        if (s == span && in == fs_in && m == mid)
            return;
        if (s != span || in != fs_in) {
            uint32_t d = std::max<uint32_t>(1, in / (s * 25 / 16));

            while (d > 1 && RADIO_SAMPLES % d)
                d--;
            if (decim)
                firdecim_crcf_destroy(decim);
            /* short (5 taps a side a sample out): only the middle two thirds of what comes out are shown */
            decim = d > 1 ? firdecim_crcf_create_kaiser(d, 5, 60.0f) : nullptr;
            if (decim)
                firdecim_crcf_set_scale(decim, 1.0f / d);
            dec = d;
        }
        float w = -2.0f * (float)M_PI * m / in;    /* down by m */

        step = cfloat(cosf(w), sinf(w));
        on = true;
        span = s;
        fs_in = in;
        mid = m;
        pan.reset();
    }

    void push(const cfloat *x, size_t n) {
        if (!on || n > RADIO_SAMPLES * 2 || n % dec)
            return;
        for (size_t i = 0; i < n; i++) {
            mixed[i] = x[i] * phase;
            phase *= step;
        }
        phase /= std::abs(phase);               /* its length kept at 1 */
        if (decim) {
            firdecim_crcf_execute_block(decim, mixed, n / dec, mixed);
            n /= dec;
        }
        pan.push(mixed, n);
    }

    bool ready() const {
        return pan.ready();
    }

    /* The row in dB on the waterfall's scale (lift: its zoom's), DC (the passband's middle) in the middle. A bin
     * here holds 4 * dec times less noise than one of the waterfall's (a quarter of the FFT, decimated by dec at
     * unity gain): lifted by that, the noise has the waterfall's colour and a narrow signal stands out of it by
     * the narrower bins */
    const float *take(float lift) {
        float k = 10.0f * log10f(4.0f * dec) + CLOSEUP_CAL_DB + LEVEL_DB + lift;

        pan.take(lin);
        for (size_t i = 0; i < CLOSEUP_BINS; i++)
            db[i] = 10.0f * log10f(lin[i]) + k;
        return db;
    }
};

static Closeup *closeup;

static pthread_mutex_t mux = PTHREAD_MUTEX_INITIALIZER;
static bool            ready;

static radio_base_ver_t base_ver;
static uint32_t         caps;           /* radio_caps(): what the base does itself */
static bool             base_decim;     /* the base decimates the IQ for the zoom */
static bool             base_dc_block;  /* the base removes DC from the IQ */
static iirfilt_cccf     dc_block;

static uint8_t       zoom = 1;
static float         zoom_db;           /* narrower bins hold less noise: lift them back */
static firdecim_crcf decim_rx, decim_tx; /* old bases: zoom decimation done here */
static cfloat        iq[RADIO_SAMPLES * 2];     /* bf16 packets carry twice as many */
static cfloat        iq_dec[RADIO_SAMPLES * 2];

static Panorama *sp_rx, *sp_tx, *wf_rx, *wf_tx;
static PsdFrames *psd_sp_rx, *psd_sp_tx, *psd_wf_rx, *psd_wf_tx;   /* HW_CAP_PSD bases */

static float    sp_psd[SPECTRUM_NFFT];
static float    sp_shown[SPECTRUM_NFFT];
static uint64_t sp_time;
static uint32_t sp_freq;

static float    wf_lin[WATERFALL_NFFT];
static float    wf_db[WATERFALL_NFFT];

/* dsp_spectrum_snapshot: the last RX spectrum, copied out under its own lock */
static float           snap_db[WATERFALL_NFFT];
static uint32_t        snap_center, snap_width, snap_seq;
static pthread_mutex_t snap_mux = PTHREAD_MUTEX_INITIALIZER;

/* dsp_raw_snapshot: the last RX data before the screen's processing, under snap_mux too */
static float     raw_db[WATERFALL_NFFT];
static dsp_raw_t raw_info;
static uint64_t wf_time;

static uint32_t cur_freq;
static uint8_t  settle;                 /* frames still to drop after a tune */
static std::atomic<bool> tune_break{false}; /* VFO moved: drop the PSD average in progress */
static bool              snap_spectrum;     /* next spectrum trace replaces, rather than eases */
static uint8_t  after_tx;               /* frames to skip for the colours after TX */

static DspFloorTrack     floor_track;
static uint64_t          floor_time;
static std::atomic<bool> floor_reset{true};

static int32_t      filter_from = 0;
static int32_t      filter_to   = 3000;
static int32_t      dial_at     = 0;     /* the dial from the IQ's centre: the IF shift (RTTY on the mark: the carrier) */
static radio_mode_t cur_mode;
#ifdef BOARD_X6200
static std::atomic<float> own_tone_gain{1.0f};  /* cw_own_tone_gain() at the KEY Volume, for the audio thread */
static std::atomic<float> own_gate_limit{0.0f}; /* ... and cw_own_gate_limit() */
static cw_own_gate_t      own_gate;             /* audio thread */
#endif

/* FT8 and other dialogs switch the panorama off to save CPU */
static std::atomic<bool> waterfall_enabled{true};
static std::atomic<bool> spectrum_enabled{true};
/* Spectrum off the screen: its FFT is not run (the walkie bandscope always needs it) */
static std::atomic<bool> spectrum_shown{true};

static firdecim_rrrf audio_decim;
static iirfilt_rrrf  audio_dc;
static float        *audio;

static void set_zoom(uint8_t z);

static uint8_t settle_frames() {
    return base_ver.rev < 8 ? OEM_SETTLE : 0;
}

/* Span of the waterfall FFT in Hz */
static int32_t wf_span() {
    return base_decim ? zoom_span_hz(zoom) : SPAN_HZ;
}

/* Amber Trey shows its spectrum strip whatever Settings say */
static bool spectrum_on() {
    return (spectrum_shown || theme_amber) && spectrum_enabled.load(std::memory_order_relaxed);
}

/* * Panorama * */

static void feed(cfloat *x, uint16_t n, firdecim_crcf decim, Panorama *sp, Panorama *wf) {
    for (size_t i = 0; i < n; i++)
        iq[i] = cfloat(x[i].imag(), x[i].real());   /* the base sends Q, I */

    if (!base_dc_block)
        iirfilt_cccf_execute_block(dc_block, iq, n, iq);

    if (spectrum_on()) {
        if (decim) {
            size_t m = n / zoom;

            firdecim_crcf_execute_block(decim, iq, m, iq_dec);
            sp->push(iq_dec, m);
        } else {
            sp->push(iq, n);
        }
    }
    if (wf)
        wf->push(iq, n);   /* also when hidden: the S-meter reads it */
}

/* The smoothed trace on the same frequencies, its centre moved up by hz */
static void spectrum_move(int64_t hz) {
    int32_t shift = hz * SPECTRUM_NFFT / zoom_span_hz(zoom);
    int32_t n     = SPECTRUM_NFFT;

    if (shift >= n || shift <= -n) {
        std::fill(sp_shown, sp_shown + n, (float)S_MIN);
    } else if (shift > 0) {
        std::copy(sp_shown + shift, sp_shown + n, sp_shown);
        std::fill(sp_shown + n - shift, sp_shown + n, (float)S_MIN);
    } else if (shift < 0) {
        std::copy_backward(sp_shown, sp_shown + n + shift, sp_shown + n);
        std::fill(sp_shown, sp_shown - shift, (float)S_MIN);
    }
}

/* Keep the smoothed trace on the same frequencies when the centre moves */
static void spectrum_follow(uint32_t freq) {
    if (freq == sp_freq)
        return;

    spectrum_move((int64_t)freq - sp_freq);
    sp_freq = freq;
}

/* The same when the base goes into TX or out of it: Xiegu's X6100 base from 1.1.9 on sends its TX frames as if
 * unzoomed, placed the key tone over the zoom from the dial in CW and CW-R, its receive frames a key tone from it, and
 * says nothing of it in the data (cfg_mode_tx_lo_offset). Not moved, the carrier fading out of the trace after a
 * transmission would be drawn off the line, and the stations fading out as TX begins off theirs (#191). With an IF shift such a
 * base is tuned that far from the dial, its receive spectrum centred there, its TX one on the dial: the trace moves by
 * that too. A base that sends its frequency (freq) is followed by it (spectrum_follow()) */
static void spectrum_follow_tx(bool tx, uint32_t freq) {
    static bool was_tx;

    if (tx == was_tx)
        return;

    int64_t hz = cfg_sm.cp_mode_tx_lo_offset.get() - cfg_sm.cp_mode_lo_offset.get();

    if (!freq)
        hz += cfg_sm.p_band_if_shift.get();

    if (hz)
        spectrum_move(tx ? hz : -hz);
    was_tx = tx;
}

static void spectrum_frame(Panorama *sp, uint64_t now, bool tx, uint32_t freq, uint8_t fft_dec) {
    if (now - sp_time <= FRAME_MS || !sp->ready())
        return;

    sp->take(sp_psd);
    spectrum_follow(freq);
    spectrum_follow_tx(tx, freq);

    /* Quick to rise, slow to fall: a carrier shows at once, the noise trace stays calm
     * and a weak steady carrier stands out of it */
    for (size_t i = 0; i < SPECTRUM_NFFT; i++) {
        float v = dsp_pow_to_db(sp_psd[i]) + LEVEL_DB + zoom_db;

        sp_shown[i] += (v - sp_shown[i]) * (v > sp_shown[i] ? 0.6f : 0.2f);
    }
    spectrum_data(sp_shown, SPECTRUM_NFFT, tx, freq, fft_dec);
    sp_time = now;
}

/* Waterfall speed 4 and 5 run at 20 and 30 frames/s, the slower ones at 15 and
 * waterfall_data() averages them */
static uint8_t wf_frame_ms() {
    static const uint8_t frame_ms[] = {FRAME_MS, FRAME_MS, FRAME_MS, 1000 / 20, 1000 / 30};

    return frame_ms[std::clamp(cfg_sm.p_waterfall_speed.get(), 1, 5) - 1];
}

static bool waterfall_frame(Panorama *wf, uint64_t now) {
    if (now - wf_time <= wf_frame_ms() || settle || !wf->ready())
        return false;

    wf->take(wf_lin);
    for (size_t i = 0; i < WATERFALL_NFFT; i++)
        wf_db[i] = dsp_pow_to_db(wf_lin[i]) + LEVEL_DB + zoom_db;
    wf_time = now;
    return true;
}

/* * S-meter and colours * */

static void s_meter(bool tx) {
    if (dialog_msg_voice_get_state() == MSG_VOICE_RECORD)
        return;

    float    bin_hz = (float)wf_span() / WATERFALL_NFFT;
    float    p      = dsp_band_power(wf_lin, WATERFALL_NFFT, bin_hz, filter_from, filter_to);
    uint32_t was    = meter_seq();

    meter_update(10.0f * log10f(p) + SMETER_DB, params.spectrum_beta.x * 0.01f);
    /* Not the first frames of a TX, nor the reading they left when the meter takes none yet after it: FM's squelch
     * opened on them at the end of every over */
    if (!tx && meter_seq() != was)
        radio_fm_squelch(meter_get_db());
}

static void auto_levels(uint64_t now) {
    if (after_tx) {
        after_tx--;
        return;
    }
    if (floor_reset.exchange(false))
        floor_track.reset();

    float dt  = std::min((now - floor_time) / 1000.0f, 0.5f);
    float bin = dsp_noise_floor(wf_lin, WATERFALL_NFFT, FLOOR_GROUP, FLOOR_PCT);
    float db  = floor_track.update(10.0f * log10f(std::max(bin, 1e-20f)), dt);

    floor_time = now;

    /* The S-meter greys out what is under the noise in the receive filter */
    float bin_hz = (float)wf_span() / WATERFALL_NFFT;

    meter_set_noise(db + 10.0f * log10f(dsp_band_bins(bin_hz, filter_from, filter_to) / WATERFALL_NFFT) + SMETER_DB);

    float min = std::clamp(db + LEVEL_DB + zoom_db - COLOUR_BELOW, (float)S_MIN, (float)S8);
    float max = min + COLOUR_RANGE;

    spectrum_update_min(min);
    waterfall_update_min(min);
    spectrum_update_max(max);
    waterfall_update_max(max);
}

/* A waterfall frame is in wf_db and wf_lin: the copy for the browser, the waterfall, the colours */
static void frame_out(uint64_t now, bool tx, uint32_t base_freq) {
    uint32_t span = wf_span();

    if (!tx) {
        pthread_mutex_lock(&snap_mux);
        memcpy(snap_db, wf_db, sizeof(snap_db));
        snap_center = base_freq ? base_freq : cur_freq;
        snap_width  = span;
        snap_seq++;
        pthread_mutex_unlock(&snap_mux);
    }

    if (waterfall_enabled.load(std::memory_order_relaxed))
        waterfall_data(wf_db, WATERFALL_NFFT, tx, base_freq, span);

    if (tx)
        after_tx = 2;
    else
        auto_levels(now);
}

/* * Entry points * */

void dsp_samples(cfloat *buf_samples, uint16_t size, bool tx, uint32_t base_freq, bool vary_freq, uint8_t fft_dec) {
    if (!ready)
        return;

    if (base_freq != 0 && base_freq != cur_freq) {
        if (llabs((int64_t)base_freq - cur_freq) > SPAN_HZ)
            floor_reset = true;   /* another band */
        cur_freq = base_freq;
        wf_rx->reset();
        sp_rx->reset();
        closeup->reset();
    }
    if (fft_dec && fft_dec != zoom)
        set_zoom(fft_dec);

    uint64_t now = get_time();

    if (settle)
        settle--;

    Panorama *sp = tx ? sp_tx : sp_rx;
    Panorama *wf = vary_freq ? NULL : (tx ? wf_tx : wf_rx);

    pthread_mutex_lock(&mux);
    feed(buf_samples, size, tx ? decim_tx : decim_rx, sp, wf);
    if (spectrum_on())
        spectrum_frame(sp, now, tx, base_freq, fft_dec);
    pthread_mutex_unlock(&mux);

    uint32_t cu_span = tx || !waterfall_enabled.load(std::memory_order_relaxed) ? 0 : closeup_span();

    static int64_t cu_center;       /* the rows' centre: on another, the close-up again from new samples */

    if (cu_span) {
        closeup->set(cu_span, wf_span(), (filter_from + filter_to) / 2);

        int64_t center = (int64_t)(base_freq ? base_freq : cur_freq) + closeup->middle();

        if (center != cu_center) {
            closeup->reset();       /* the OEM base (no frequency with the samples) included: its FFTs of before */
            cu_center = center;
        }
        if (!settle)                /* the frames after a retune may be of the frequency before */
            closeup->push(iq, size);
    }
    if (!wf || !waterfall_frame(wf, now))
        return;

    if (!tx) {
        /* The raw feed: the averaged power as dB, before LEVEL_DB, the zoom lift and any clip */
        pthread_mutex_lock(&snap_mux);
        for (size_t i = 0; i < WATERFALL_NFFT; i++)
            raw_db[i] = dsp_pow_to_db(wf_lin[i]);
        raw_info = dsp_raw_t{(uint16_t)WATERFALL_NFFT, base_freq ? base_freq : cur_freq, (uint32_t)wf_span(),
                               raw_info.seq + 1, RPSD_KIND_IQ_DB, 0, zoom};
        pthread_mutex_unlock(&snap_mux);
    }
    s_meter(tx);    /* on every frame, also with the waterfall hidden */
    frame_out(now, tx, base_freq);
    if (cu_span && closeup->ready()) {
        int sideband = cur_mode == radio_mode_usb ? 1 : cur_mode == radio_mode_lsb ? -1 : 0;

        closeup_data(closeup->take(zoom_db), CLOSEUP_BINS, closeup->rate(), cu_center, (filter_to - filter_from) / 2,
                     dial_at - closeup->middle(), sideband);
    }
}

/* The base's own spectrum (HW_CAP_PSD, the X6200): n bins in dB over span_hz around the tuned
 * frequency, the lowest first, one packet of the base. Show the whole packet at 192 and
 * 384 kHz and the middle part at narrower spans. The base's S-meter reading replaces the one summed
 * from the bins. Nothing says where the base is tuned: the GUI's frequency, as with an OEM
 * X6100 base */
void dsp_psd(const float *db, uint16_t n, uint32_t span_hz, bool tx, int16_t smeter_dbm) {
    if (!ready)
        return;

    /* Change the PSD averages on the packet thread. Never stretch an old, narrower
     * packet across a new span, or mix two decimations in one line. */
    uint8_t z = cfg_sm.p_mode_zoom.get();
    if (span_hz != (X6200_PSD_FULL_HZ >> zoom_fft_dec(z)))
        return;
    if (z != zoom) {
        bool changed = zoom_fft_dec(z) != zoom_fft_dec(zoom);
        set_zoom(z);
        /* 192 uses the same bins as zoom 1. At 384 they are twice as wide. */
        zoom_db = zoom_wide(z) ? 3.0f * (zoom_fft_dec(z) - 1) : 3.0f * log2f(z);
        snap_spectrum = true;
        if (changed) return;    /* the first packet may still be from before the command */
    }
    uint64_t now  = get_time();
    float    frac = (float)wf_span() / span_hz;
    bool     jumped = tune_break.exchange(false, std::memory_order_relaxed);

    if (settle)
        settle--;

    PsdFrames *sp = tx ? psd_sp_tx : psd_sp_rx;
    PsdFrames *wf = tx ? psd_wf_tx : psd_wf_rx;

    if (!tx && n > 0 && n <= WATERFALL_NFFT) {
        /* The raw feed: this packet as the base sent it, dBm per base bin over its own span. Settling while the
         * screen still skips frames after a tune: the base may still be on the old frequency */
        pthread_mutex_lock(&snap_mux);
        memcpy(raw_db, db, n * sizeof(float));
        raw_info = dsp_raw_t{n, cur_freq, span_hz, raw_info.seq + 1, RPSD_KIND_BASE_DBM,
                               (uint8_t)(settle || jumped ? RPSD_SETTLING : 0), zoom};
        pthread_mutex_unlock(&snap_mux);
    }

    pthread_mutex_lock(&mux);
    /* Packets since the last line were averaged as one frequency. A tune in between left the
     * carrier from the old centre in the new line, on the side the dial came from. */
    if (jumped) {
        sp->reset();
        wf->reset();
        snap_spectrum = true;
    }
    if (spectrum_on()) {
        sp->push(db, n);
        if (now - sp_time > FRAME_MS && sp->ready()) {
            sp->take(sp_psd, SPECTRUM_NFFT, frac);
            for (size_t i = 0; i < SPECTRUM_NFFT; i++) {
                float v = sp_psd[i] + zoom_db;

                if (snap_spectrum)
                    sp_shown[i] = v;
                else
                    sp_shown[i] += (v - sp_shown[i]) * (v > sp_shown[i] ? 0.6f : 0.2f);
            }
            snap_spectrum = false;
            spectrum_data(sp_shown, SPECTRUM_NFFT, tx, 0, zoom);
            sp_time = now;
        }
    }
    wf->push(db, n);
    pthread_mutex_unlock(&mux);

    if (now - wf_time <= wf_frame_ms() || settle || !wf->ready())
        return;

    wf->take(wf_db, WATERFALL_NFFT, frac);
    /* The lift for the zoom, and the linear powers auto_levels() reads on the scale of the IQ path */
    for (size_t i = 0; i < WATERFALL_NFFT; i++) {
        wf_lin[i] = dsp_db_to_pow(wf_db[i] - LEVEL_DB);
        wf_db[i] += zoom_db;
    }
    wf_time = now;

    if (dialog_msg_voice_get_state() != MSG_VOICE_RECORD)
        meter_update(smeter_dbm, params.spectrum_beta.x * 0.01f);
    frame_out(now, tx, 0);
}

static void set_zoom(uint8_t z) {
    if (z == zoom)
        return;

    pthread_mutex_lock(&mux);
    zoom = z;

    if (decim_rx) {
        firdecim_crcf_destroy(decim_rx);
        firdecim_crcf_destroy(decim_tx);
        decim_rx = decim_tx = NULL;
    }
    if (zoom > 1 && !base_decim) {
        /* 80 dB stopband: strong signals out of the zoomed span do not fold into it.
         * The scale keeps the noise of a bin where it was at zoom 1. */
        decim_rx = firdecim_crcf_create_kaiser(zoom, 12, 80.0f);
        decim_tx = firdecim_crcf_create_kaiser(zoom, 12, 80.0f);
        firdecim_crcf_set_scale(decim_rx, sqrtf(1.0f / zoom));
        firdecim_crcf_set_scale(decim_tx, sqrtf(1.0f / zoom));
    }
    std::fill(sp_shown, sp_shown + SPECTRUM_NFFT, (float)S_MIN);
    sp_rx->reset();
    wf_rx->reset();
    psd_sp_rx->reset();
    psd_sp_tx->reset();
    psd_wf_rx->reset();
    psd_wf_tx->reset();
    floor_reset = true;
    pthread_mutex_unlock(&mux);
}

static void on_zoom_change(Subject *subj, void *user_data) {
    int32_t z = cfg_sm.p_mode_zoom.get();

    if (caps & HW_CAP_PSD) return;   /* dsp_psd changes zoom with the matching packet */
    if (!(caps & HW_CAP_ZOOM)) {    /* an OEM X6100 base, the stub: the IQ is decimated here */
        set_zoom(z);
        return;
    }
    /* Narrower bins hold less noise: lifted back */
    zoom_db = 3.0f * log2f(z);
    floor_reset = true;
    /* The OEM X6100 base from 1.1.9 decimates but does not report the zoom back */
    if (base_ver.rev < 8)
        set_zoom(z);
}

static void on_filter_change(Subject *subj, void *user_data) {
    int32_t low   = cfg_sm.cp_cur_filter_low.get();
    int32_t high  = cfg_sm.cp_cur_filter_high.get();
    int32_t shift = cfg_sm.p_band_if_shift.get();

    dial_at = shift;

    switch (cfg_sm.cp_cur_mode.get()) {
        case radio_mode_lsb:
        case radio_mode_lsb_dig:
        case radio_mode_cwr:    /* below the carrier */
            filter_from = shift - high;
            filter_to   = shift - low;
            break;

        case radio_mode_am:
        case radio_mode_nfm:    /* both sides */
        case radio_mode_sam:
        case radio_mode_wfm:
            filter_from = shift - high;
            filter_to   = shift + high;
            break;

        default:
            filter_from = shift + low;
            filter_to   = shift + high;
            break;
    }
}

static void on_mode_change(Subject *subj, void *user_data) {
    cur_mode = (radio_mode_t)cfg_sm.cp_cur_mode.get();
}

/* Where a base that does not say so in its data is tuned: the LO, the dial less the IF shift (Cursor's #243, NFM's
 * #734, one set by hand), and the carrier's distance from it (#495) */
static void tuned_freq() {
    if (base_ver.rev < 8)
        cur_freq = cfg_sm.cursor_lo() + cfg_sm.cp_carrier_offset.get();
}

static void on_freq_change(Subject *subj, void *user_data) {
    static uint64_t last_ms;
    uint64_t        now = get_time();

    if (cfg_sm.cursor_on()) {
        int64_t was = cur_freq;

        tuned_freq();
        if (llabs(cur_freq - was) < CURSOR_TUNE_STEP)
            return;     /* the LO at its place: the base's next frames are of it as those before were */
    }

    /* From rest the base's next frames may still be of the frequency before: dropped. With the dial
     * turning, each step renewed the drop and the waterfall stood still until it rested (#51): the
     * frames come as they are then, at most a step behind (waterfall_view.c draws but does not keep
     * them). The average already in progress is of the frequency before, so it does not join this one. */
    tune_break.store(true, std::memory_order_relaxed);
    settle = now - last_ms > TURNING_MS ? settle_frames() : 0;
    last_ms = now;
    tuned_freq();
}

/* RTTY with its dial on the mark (#495), an IF shift set by hand, NFM's (#734): the carrier or the LO moved, the dial
 * did not. As a tune, but while a knob turns (Center, the MFK) what is left of the first step's drop stays, neither
 * renewed nor cut short */
static void on_carrier_change(Subject *subj, void *user_data) {
    static uint64_t last_ms;
    uint64_t        now = get_time();

    tune_break.store(true, std::memory_order_relaxed);
    if (now - last_ms > TURNING_MS)
        settle = settle_frames();
    last_ms = now;
    tuned_freq();
}

/* Cursor: the IF shift goes with the dial, or moves the LO with the dial still (the MFK, a zoom in) */
static void on_if_shift_change(Subject *subj, void *user_data) {
    if (cfg_sm.cursor_on())
        on_freq_change(subj, user_data);
    else
        on_carrier_change(subj, user_data);
}

#ifdef BOARD_X6200
static void on_key_vol_change(Subject *subj, void *user_data) {
    own_tone_gain  = cw_own_tone_gain(cfg_sm.p_key_vol.get());
    own_gate_limit = cw_own_gate_limit(cfg_sm.p_key_vol.get());
}
#endif

static void on_spectrum_show(Subject *subj, void *user_data) {
    spectrum_shown = cfg_sm.p_spectrum_show.get() || cfg_sm.p_walkie.get();
}

void dsp_init() {
    base_ver = radio_base_ver();
    caps = radio_caps();
    base_decim = (caps & HW_CAP_ZOOM) != 0;
    base_dc_block = base_ver.rev >= 8;

    sp_rx = new Panorama(SPECTRUM_NFFT);
    sp_tx = new Panorama(SPECTRUM_NFFT);
    wf_rx = new Panorama(WATERFALL_NFFT);
    wf_tx = new Panorama(WATERFALL_NFFT);
    closeup = new Closeup();
    psd_sp_rx = new PsdFrames(RADIO_SAMPLES);
    psd_sp_tx = new PsdFrames(RADIO_SAMPLES);
    psd_wf_rx = new PsdFrames(RADIO_SAMPLES);
    psd_wf_tx = new PsdFrames(RADIO_SAMPLES);
    std::fill(sp_shown, sp_shown + SPECTRUM_NFFT, (float)S_MIN);

    dc_block = iirfilt_cccf_create_dc_blocker(0.005f);
    settle = settle_frames();
    sp_time = wf_time = floor_time = get_time();

    /* Decoders: 1/4 of the capture rate, DC removed under 50 Hz */
    audio       = (float *)malloc(AUDIO_CAPTURE_RATE * sizeof(float));
    audio_decim = firdecim_rrrf_create_kaiser(AUDIO_DECIM, 7, 60.0f);
    firdecim_rrrf_set_scale(audio_decim, 1.0f / AUDIO_DECIM);
    audio_dc    = iirfilt_rrrf_create_dc_blocker(M_PI * 50.0f * AUDIO_DECIM / AUDIO_CAPTURE_RATE);

    cfg_sm.p_spectrum_show.subscribe_and_notify(on_spectrum_show);
    cfg_sm.p_walkie.subscribe(on_spectrum_show);
    cfg_sm.p_mode_zoom.subscribe_and_notify(on_zoom_change);

    cfg_sm.p_band_if_shift.subscribe(on_filter_change);
    cfg_sm.cp_cur_filter_low.subscribe(on_filter_change);
    cfg_sm.cp_cur_filter_high.subscribe_and_notify(on_filter_change);
    cfg_sm.cp_cur_mode.subscribe_and_notify(on_filter_change);
    cfg_sm.cp_cur_mode.subscribe_and_notify(on_mode_change);
    cfg_sm.cp_fg_freq.subscribe(on_freq_change);
    cfg_sm.p_band_if_shift.subscribe(on_if_shift_change);
    cfg_sm.p_wf_cursor.subscribe(on_freq_change);
    cfg_sm.cp_carrier_offset.subscribe(on_carrier_change);
#ifdef BOARD_X6200
    cfg_sm.p_key_vol.subscribe_and_notify(on_key_vol_change);
#endif

    ready = true;
}

void dsp_reset() {
    settle = settle_frames();
    iirfilt_cccf_reset(dc_block);
    sp_rx->reset();
    sp_tx->reset();
    wf_rx->reset();
    wf_tx->reset();
    psd_sp_rx->reset();
    psd_sp_tx->reset();
    psd_wf_rx->reset();
    psd_wf_tx->reset();
}

void dsp_set_waterfall_enabled(bool enabled) {
    waterfall_enabled.store(enabled, std::memory_order_relaxed);
    if (enabled) {
        settle = 4;
        wf_time = get_time();
    }
}

void dsp_set_spectrum_enabled(bool enabled) {
    spectrum_enabled.store(enabled, std::memory_order_relaxed);
    if (enabled) {
        settle = 4;
        sp_time = get_time();
    }
}

/* * Audio for the decoders * */

void dsp_put_audio_samples(size_t nsamples, int16_t *samples) {
    if (!ready)
        return;

    static float   block[AUDIO_DECIM];
    static uint8_t fill;

    if (mic_shy_capture(nsamples, samples)) return;    /* local only, ahead of recorders and voice links */
    screen_rec_put_audio_samples(nsamples, samples);

    if (dialog_msg_voice_get_state() == MSG_VOICE_RECORD) {
        dialog_msg_voice_put_audio_samples(nsamples, samples);
        return;
    }
    if (dialog_freedv_is_recording()) {     /* RADE: the hand mic goes to the encoder */
        freedv_tx_put_mic(nsamples, samples);
        return;
    }
    if (vnet_mic()) {                       /* Zello, SVXConnect: the hand mic goes to the network, never on the air */
        vnet_put_mic(nsamples, samples);
        return;
    }
    vnet_put_rx(nsamples, samples);         /* their Simplex repeater: the squelch, RF to the network */
    if (recorder_is_on())
        recorder_put_audio_samples(nsamples, samples);

    void (*sink)(unsigned int, float *) = NULL;

    /* In CW with the decoder, the tuning bars and the trainer all off nothing takes it: the 44.1 kHz are not
     * decimated for nobody */
    if (rtty_get_state() == RTTY_RX)
        sink = rtty_put_audio_samples;
    else if (cur_mode == radio_mode_cw || cur_mode == radio_mode_cwr)
        sink = cw_audio_wanted() ? cw_put_audio_samples : NULL;
    else if (dialog_need_audio())
        sink = dialog_audio_samples;

    if (!sink)
        return;

    size_t out = 0;

    for (size_t i = 0; i < nsamples; i++) {
        block[fill++] = samples[i] / 32768.0f;
        if (fill == AUDIO_DECIM) {
            float v;

            fill = 0;
            firdecim_rrrf_execute(audio_decim, block, &v);
            iirfilt_rrrf_execute(audio_dc, v, &audio[out++]);
        }
    }
#ifdef BOARD_X6200
    /* The X6200's base keying in CW: its sidetone, far under the band's level, raised for the decoder and the CW
     * Trainer (cw_own_tone.h, #198, #199). The trainer hears only the sidetone, found in the audio itself: the state
     * is not in step with it (#718) */
    if (sink == cw_put_audio_samples && cw_trainer_on()) {
        float g = own_tone_gain, limit = own_gate_limit, tone = cfg_sm.p_key_tone.get();

        if (own_gate.tone != tone)
            cw_own_gate_init(&own_gate, tone, (float)AUDIO_CAPTURE_RATE / AUDIO_DECIM);
        for (size_t i = 0; i < out; i++)
            audio[i] = cw_own_gate(&own_gate, audio[i], g, limit);
    } else if (sink == cw_put_audio_samples && radio_get_state() == RADIO_TX) {
        float g = own_tone_gain;

        for (size_t i = 0; i < out; i++)
            audio[i] = cw_own_tone_apply(audio[i], g);
    }
#endif
    if (out)
        sink(out, audio);
}

bool dsp_raw_snapshot(float *db, uint16_t max, dsp_raw_t *out) {
    pthread_mutex_lock(&snap_mux);
    bool ok = raw_info.seq > 0 && raw_info.n > 0 && raw_info.n <= max && db && out;
    if (ok) {
        memcpy(db, raw_db, raw_info.n * sizeof(float));
        *out = raw_info;
    }
    pthread_mutex_unlock(&snap_mux);
    return ok;
}

bool dsp_spectrum_snapshot(float *db, uint16_t n, uint32_t *center_hz, uint32_t *width_hz, uint32_t *seq) {
    pthread_mutex_lock(&snap_mux);
    bool ok = snap_seq > 0 && n <= WATERFALL_NFFT;
    if (ok) {
        memcpy(db, snap_db, n * sizeof(float));
        *center_hz = snap_center;
        *width_hz  = snap_width;
        *seq       = snap_seq;
    }
    pthread_mutex_unlock(&snap_mux);
    return ok;
}
