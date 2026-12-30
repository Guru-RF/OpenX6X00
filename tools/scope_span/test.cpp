/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The span buttons on real settings, the X6200's 512 bins through dsp_psd(),
 * and the labels and reference lines of the main screen's frequency scale.
 * The receiver's IQ through dsp_samples(), the same code on the X6100: which
 * S-meter readings FM's squelch gets there (#727).
 */
#include "cfg/settings_manager.h"
#include "dsp.h"
#include "freq_scale.h"
#include "radio_controls.h"
#include "voice_messages.h"
#include "util.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sqlite3.h>

extern "C" {
#include "radio.h"
#include "closeup_view.h"
#include "scheduler.h"
#include "spectrum_view.h"
#include "waterfall_view.h"

void _lv_log_add(lv_log_level_t, const char *, int, const char *, const char *, ...) {}
uint32_t lv_tick_mono_now;
lv_style_t freq_style;
theme_shape_t theme_shape;
bool theme_amber;
params_t params;

uint64_t get_time() { return lv_tick_mono_now; }
bool scheduler_on_gui_thread() { return true; }
uint32_t radio_caps() { return HW_CAP_PSD | HW_CAP_ZOOM; }
radio_base_ver_t radio_base_ver() { return {}; }
msg_voice_state_t dialog_msg_voice_get_state() { return MSG_VOICE_OFF; }
/* smeter.c's: no reading while it knows of a TX, the last one kept */
static float    meter_db = -121.0f;
static uint32_t meter_n;
static bool     meter_in_tx;
void meter_update(float db, float) {
    if (meter_in_tx)
        return;
    meter_db = db;
    meter_n++;
}
void meter_set_noise(float) {}
float meter_get_db(void) { return meter_db; }
uint32_t meter_seq(void) { return meter_n; }
uint32_t closeup_span(void) { return 0; }
void closeup_data(const float *, uint16_t, uint32_t, int64_t, int32_t, int32_t, int) {}
static float fm_db;
static int   fm_n;
void radio_fm_squelch(float db) {
    fm_db = db;
    fm_n++;
}
void spectrum_update_min(float) {}
void spectrum_update_max(float) {}
void waterfall_update_min(float) {}
void waterfall_update_max(float) {}
void split_freq(int32_t f, uint16_t *mhz, uint16_t *khz, uint16_t *hz) {
    *mhz = f / 1000000;
    *khz = f / 1000 % 1000;
    *hz = f % 1000;
}

static int trace_peak, row_peak;
static uint32_t row_width;
void spectrum_data(float *db, uint16_t n, bool, uint32_t, uint8_t) {
    trace_peak = std::max_element(db, db + n) - db;
}
void waterfall_data(float *db, uint16_t n, bool, uint32_t, uint32_t width) {
    row_peak = std::max_element(db, db + n) - db;
    row_width = width;
}
}

static void check_span(int hz, int dec, const char *left, const char *right) {
    int z = cfg_sm.p_mode_zoom.get();
    assert(zoom_fft_dec(z) == dec);
    assert(zoom_for_half_span(hz / 2) == z);
    int span = zoom_span_hz(waterfall_zoom(z, true));
    assert(span == hz);
    assert(zoom_span_hz(waterfall_zoom(z, false)) == std::max(hz, 100000));

    int center = cfg_sm.cp_fg_freq.get();
    freq_scale_update(center, span / 2, 0xffffff);
    assert(!strcmp(lv_label_get_text(lv_obj_get_child(lv_scr_act(), 0)), left));
    assert(!strcmp(lv_label_get_text(lv_obj_get_child(lv_scr_act(), 1)), right));
    int32_t x[8], f[8];
    int count = freq_scale_refs(x, f, 8);
    assert(count >= 3);
    for (int i = 0; i < count; i++)
        assert(x[i] == 400 + (int)floor((f[i] - center) * 800.0 / hz));

    /* Use an exact input bin. At 384 kHz the station is 96 kHz above the dial. */
    float bins[512], snap[WATERFALL_NFFT];
    std::fill_n(bins, 512, -110.0f);
    int packet_hz = 384000 >> dec;
    int offset = hz >= 192000 ? hz / 4 : hz == 100000 ? 24000 : 12000;
    bins[256 + offset * 512 / packet_hz] = -40;
    trace_peak = row_peak = -1;
    for (int i = 0; i < 8; i++) {
        lv_tick_mono_now += 80;
        dsp_psd(bins, 512, packet_hz, false, -80);
    }
    assert(abs(trace_peak - (400 + 800 * offset / hz)) <= 2);
    assert(abs(row_peak - (512 + 1024 * offset / hz)) <= 2);
    assert(row_width == (uint32_t)hz);
    uint32_t at, width, seq;
    assert(dsp_spectrum_snapshot(snap, WATERFALL_NFFT, &at, &width, &seq));
    assert(at == (uint32_t)center);
    assert(width == row_width && std::max_element(snap, snap + WATERFALL_NFFT) - snap == row_peak);
    printf("%d Hz, %s to %s MHz, %d Hz packet, trace %d, waterfall %d\n",
           hz, left, right, packet_hz, trace_peak, row_peak);
}

/* FM's squelch hears of what the receiver gives, never of a transmission: the first frames of one come before the
 * S-meter knows of it, the first after it while the meter takes none yet and still has the reading those left. It
 * opened on them, a burst of noise after every over */
static void check_fm_squelch() {
    static cfloat weak[RADIO_SAMPLES], strong[RADIO_SAMPLES];
    uint32_t      noise = 1;
    for (int i = 0; i < RADIO_SAMPLES; i++) {
        float iq[2];
        for (float &v : iq) {
            noise = noise * 1664525 + 1013904223;
            v = (noise >> 16) / 65536.0f - 0.5f;
        }
        weak[i] = cfloat(iq[0], iq[1]) * 1e-4f;
        strong[i] = cfloat(iq[0], iq[1]) * 1e-1f;
    }
    auto frames = [](cfloat *iq, bool tx, int ms) {
        for (int at = 0; at < ms; at += 5) {
            lv_tick_mono_now += 5;
            dsp_samples(iq, RADIO_SAMPLES, tx, 0, false, 0);
        }
    };

    assert(fm_n == 0);      /* the base's own spectrum: that base mutes FM itself */

    frames(weak, false, 1000);
    float received = fm_db;
    assert(fm_n >= 10 && fm_db == meter_db);

    int      heard = fm_n;
    uint32_t readings = meter_n;
    frames(strong, true, 300);
    assert(meter_n > readings && meter_db > received + 40);     /* the meter took the transmission for a station */
    assert(fm_n == heard);
    meter_in_tx = true;
    frames(strong, true, 1000);
    frames(weak, false, 300);
    assert(fm_n == heard);
    meter_in_tx = false;
    while (fm_n == heard)
        frames(weak, false, 5);
    assert(fabsf(fm_db - received) < 6);
    printf("FM's squelch: %d readings of %.0f dB received, none of a TX at %d dB more\n", heard, received, 60);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    lv_init();
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t drv;
    static lv_color_t pixels[800];
    lv_disp_draw_buf_init(&draw, pixels, nullptr, 800);
    lv_disp_drv_init(&drv);
    drv.hor_res = 800;
    drv.ver_res = 480;
    drv.draw_buf = &draw;
    lv_disp_drv_register(&drv);
    lv_style_init(&freq_style);
    freq_scale_init(lv_scr_act(), 0);

    sqlite3 *db;
    std::ifstream file(argv[1]);
    std::stringstream sql;
    sql << file.rdbuf();
    assert(sqlite3_open(":memory:", &db) == SQLITE_OK);
    assert(sqlite3_exec(db, sql.str().c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(cfg_db_init(db));
    cfg_sm.init_load(nullptr);
    cfg_sm.p_mode_zoom.set(1);
    cfg_sm.p_step_per_zoom.set(1);
    cfg_sm.p_spectrum_show.set(1);
    dsp_init();
    cfg_sm.cp_fg_freq.set(14200000);

    check_span(100000, 1, "14.150", "14.250");
    controls_span_wider(nullptr);
    check_span(192000, 1, "14.104", "14.296");
    cfg_sm.p_mode_freq_step.set(5000);
    controls_span_wider(nullptr);
    controls_span_wider(nullptr);
    /* A packet from the previous span must not become a 384 kHz row. */
    float stale[512] = {};
    lv_tick_mono_now += 80;
    trace_peak = row_peak = -1;
    dsp_psd(stale, 512, 192000, false, -80);
    assert(trace_peak == -1 && row_peak == -1);
    check_span(384000, 0, "14.008", "14.392");
    cfg_sm.p_mode_freq_step.set(10000);
    cfg_sm.flush_all();
    {
        SettingsManager restored;
        restored.init_load(nullptr);
        assert(restored.p_mode_zoom.get() == ZOOM_384_KHZ);
        assert(restored.p_mode_freq_step.get() == 10000);
        restored.p_mode_zoom.set(ZOOM_192_KHZ);
        assert(restored.p_mode_freq_step.get() == 5000);
    }
    controls_span_narrower(nullptr);
    assert(cfg_sm.p_mode_freq_step.get() == 5000);
    check_span(192000, 1, "14.104", "14.296");
    controls_span_narrower(nullptr);
    check_span(100000, 1, "14.150", "14.250");
    controls_span_narrower(nullptr);
    check_span(50000, 2, "14.175", "14.225");
    assert(zoom_step(8, -5) == ZOOM_384_KHZ && zoom_step(ZOOM_384_KHZ, 5) == 8);
    check_fm_squelch();
}
