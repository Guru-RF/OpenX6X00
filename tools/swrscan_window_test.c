/* SPDX-License-Identifier: LGPL-2.1-or-later
 * tools/swrscan_test.sh. Drive the real window with synthetic X6200 packets.
 * No radio backend, threads, wall-clock waits or LVGL display.
 */
#include "../src/swrscan_window.c"
#include "../src/swrscan_reading.h"
#include <assert.h>

static int32_t edge80, tuned;
static const char *header;
static int starts;
static bool keyed;
static lv_timer_t timer;

ParamInt *cfg_swrscan_quick;
int32_t param_i_get(const ParamInt *p) { return 0; }
int32_t radio_tx_freq(void) { return 14074000; }
radio_state_t radio_get_state(void) { return RADIO_RX; }
const char *cfg_tx_refusal(int32_t f) { return ham_band_of(f, NULL, NULL) ? NULL : "off band"; }

bool cfg_tx_scan_range(int32_t f, int32_t *lo, int32_t *hi) {
    const int32_t start[] = {3500000, 7000000, 7040000};
    const int32_t stop[] = {edge80, 7040000, 7200000};
    if (!ham_band_of(f, lo, hi)) return false;
    ham_band_scan_range(f, start, stop, 3, lo, hi);
    return true;
}

void radio_swrscan_power(float w) { assert(w == 1.0f); }
void radio_set_tx_freq(int32_t f) { tuned = f; }
bool radio_start_swrscan(int32_t f) {
    assert(!keyed && !cfg_tx_refusal(f));
    starts++;
    tuned = f;
    keyed = true;
    return true;
}
void radio_stop_swrscan(void) { keyed = false; }

lv_timer_t *lv_timer_create(lv_timer_cb_t cb, uint32_t ms, void *data) {
    assert(!keyed && cb == rekey_cb && ms == 400);
    return &timer;
}
void lv_timer_set_repeat_count(lv_timer_t *t, int32_t count) { assert(count == 1); }
void lv_timer_del(lv_timer_t *t) {}
void freq_strip_set_app_band(const char *band) { header = band; }
void lv_obj_invalidate(const lv_obj_t *obj) {}
void buttons_refresh(button_data_t *button) {}
void event_send(lv_obj_t *obj, lv_event_code_t code, void *data) {}
void mem_save(uint16_t id) {}
void mem_load(uint16_t id) {}
void remote_server_swr(const char *json) {}
void msg_update_text_fmt(const char *fmt, ...) {}

static void calibrate(int32_t high, bool no_rf) {
    edge80 = high;
    range = R_CAL;
    starts = 0;
    bands_check();
    reset_scan();
    assert(!starts && !keyed && !strcmp(header, "20m"));
    assert(bands[1].hi == high && bands[3].hi == 7200000);
    run_cb(NULL);
    assert(scanning && !strcmp(header, "160m"));
    bool reached = false;
    for (int b = 0; b < NB; b++) {
        if (b) {
            assert(rekey && !keyed);
            rekey_cb(rekey);
        }
        assert(keyed && cur_band == b && points == 32);
        for (int i = 0; i < 32; i++) {
            int32_t f = swr_frequency(bands[b].lo, bands[b].hi, 32, i);
            if (is_quiet(f)) continue;
            assert(pos == i && tuned == f && !strcmp(header, bands[b].name));
            if (f == 3806451) {
                reached = true;
                assert(!strcmp(header, "80m"));
            }

            swr_reading_t r = {0};
            swr_sample_t sample;
            bool gap = no_rf && f == 3806451;
            for (int ms = 0; ; ms += 35) {
                assert(ms <= 3045);
                if (swr_reading(&r, ms, true, true, 10, gap ? 0 : 10, &sample)) {
                    assert(gap ? ms >= 3000 && isnan(sample.vswr) && isnan(sample.watts)
                               : ms == 945 && sample.vswr == 1.0f && sample.watts == 1.0f);
                    scan_step(sample.vswr, sample.watts);
                    break;
                }
            }
        }
        assert(ov_done[b]);
    }
    assert(reached == (high == 4000000));
    assert(!keyed && !scanning && !tuned && starts == NB);
    assert(missing == (int)no_rf && isnan(ov[1][19]) == no_rf);
    assert(ov[1][20] == 1.0f && ov[NB - 1][31] == 1.0f);
    memset(cal_ok, 0, sizeof(cal_ok));
    cal_load();
    for (int b = 0; b < NB; b++) assert(cal_ok[b][0]);
}

static void check_band(void) {
    range = R_BAND;
    sel_band = 1;
    reset_scan();
    assert(!keyed && !strcmp(header, "80m"));
    run_cb(NULL);
    assert(keyed && points == 160 && !strcmp(header, "80m"));
    scan_step(NAN, NAN);
    assert(!scanning && !keyed && !tuned);
}

int main(void) {
    calibrate(3800000, false);
    calibrate(4000000, true);
    calibrate(4000000, false);
    check_band();
    puts("SWR calibration and band header passed");
    return 0;
}
