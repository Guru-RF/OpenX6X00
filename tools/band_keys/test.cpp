// SPDX-License-Identifier: LGPL-2.1-or-later
// Production settings, SQLite, band plan and button handlers. No radio, LVGL or network.
#include "src/cfg/settings_manager.h"
#include "src/cfg/parameter_api.h"
#include "src/band_plan.h"
#include "src/cluster/spots.h"
#include "src/qo100.h"
#include "src/scheduler.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <sstream>
#include <tuple>
#include <vector>

SettingsManager cfg_sm;
extern "C" void set_plan(int);
extern "C" void reload_plan(int, bool pacific = false);
extern "C" lv_res_t lv_async_call(lv_async_cb_t, void *) { return LV_RES_OK; }
extern "C" lv_res_t lv_async_call_cancel(lv_async_cb_t, void *) { return LV_RES_OK; }
extern "C" bool scheduler_on_gui_thread() { return true; }
static std::atomic<bool> state_resend{false};
static bool band_lock;
static bool main_screen_band_locked() { return band_lock; }
static void say_band() {}
static int group_notices;
static void msg_update_text_fmt(const char *msg, ...) {
    assert(!strcmp(msg, "No bands available. Check Band group"));
    ++group_notices;
}
static void voice_say_text_fmt(const char *, ...) {}
enum { EVENT_BAND_UP, EVENT_BAND_DOWN, P_BAND, P_VFO };
static void dialog_send(uint32_t, void *) {}
struct pcmd_t { int id; int32_t a, b; };
#include "band_keys.inc"

extern "C" int32_t test_get(int field) {
    switch (field) {
        case 0: return cfg_sm.cp_fg_freq.get();
        case 1: return cfg_sm.cp_cur_mode.get();
        case 2: return cfg_sm.p_mode_freq_step.get();
        case 3: return cfg_sm.p_mode_from_plan.get();
        case 4: return 2;
        case 5: return 1;
        case 6: return 3;
        default: std::abort();
    }
}
extern "C" void test_set(int field, int32_t v) {
    assert(field == 0 || field == 1);
    if (field == 0) cfg_sm.cp_fg_freq.set(v);
    else cfg_sm.cp_cur_mode.set(v);
}
extern "C" void encoder(int16_t diff, uint16_t dt = 0, char flag = 0, int32_t spot = 0);

static sqlite3 *db;
static void sql(const std::string &s) {
    if (sqlite3_exec(db, s.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK) {
        std::cerr << sqlite3_errmsg(db) << '\n';
        std::abort();
    }
}

static void start(int id, int hz, int mode) {
    cfg_sm.p_band_id.set(id);
    cfg_sm.cp_fg_freq.set(hz);
    cfg_sm.cp_cur_mode.set(mode);
    assert(cfg_sm.current_band_id() == id);
}

static void expect(int id, int hz, int mode) {
    auto &s = cfg_sm;
    if (s.current_band_id() != id || s.cp_fg_freq.get() != hz || s.cp_cur_mode.get() != mode) {
        std::cerr << "expected " << id << ' ' << hz << ' ' << mode << ", got "
                  << s.current_band_id() << ' ' << s.cp_fg_freq.get() << ' ' << s.cp_cur_mode.get() << '\n';
        std::abort();
    }
    assert(cfg_band_of(hz) == id);
}

static void panel(bool up) {
    pcmd_t cmd{P_BAND, up ? 1 : -1, 0};
    panel_band(&cmd);
}

namespace strip {
static auto *cfg_band_list_name = &cfg_sm.p_band_list_name;
static bool sat_shown;
static char listed_band[260];
#include "band_name.inc"

static void test() {
    sql("UPDATE bands SET name='Local 80m' WHERE id=2");
    assert(!param_i_get(cfg_band_list_name));
    assert(!strcmp(band_name(3600000), "80m"));
    param_i_set(cfg_band_list_name, 1);
    assert(!strcmp(band_name(3600000), "Local 80m"));
    // The earlier start wins even with a higher ID and the Active box unticked.
    sql("INSERT INTO bands VALUES (400,'Air',4200000,4400000,1), (401,'Maritime',4100000,4300000,0)");
    assert(!strcmp(band_name(4100000), "Maritime"));
    assert(!strcmp(band_name(4250000), "Maritime"));
    assert(!strcmp(band_name(4300000), "Maritime"));
    assert(!strcmp(band_name(4300001), "Air"));
    sql("UPDATE bands SET name='Aéronautique' WHERE id=400");
    assert(!strcmp(band_name(4300001), "Aéronautique"));
    char short_name[3];
    assert(cfg_band_name_at(4300001, short_name, sizeof(short_name)) && !strcmp(short_name, "A"));
    assert(!strcmp(band_name(4400001), ""));
    assert(!strcmp(band_name(7040000), "40m CW"));
    assert(cfg_band_of(7040000) == 4);   // tuning still picks 40m SSB
    param_i_set(cfg_band_list_name, 0);
    assert(!strcmp(band_name(3600000), "80m"));
    param_i_set(cfg_band_list_name, 1);
    sql("UPDATE bands SET start_freq=3700000 WHERE id=2");
    assert(!strcmp(band_name(3600000), "80m"));
    sat_shown = true;
    assert(!strcmp(band_name(4250000), QO100_NAME));
}
}

static void walk() {
    auto &s = cfg_sm;
    assert(!s.p_band_key_mode.get() && s.p_band_key_group.get().empty());
    s.p_band_key_mode.set(1);
    s.p_zoom_step_per_mode.set(0);
    s.p_mode_zoom.set(4);
    s.p_mode_freq_step.set(100);
    s.p_mic_updown.set(1);
    for (bool cw : {false, true}) {
        using Dial = std::tuple<int, int, int>;
        const int l = radio_mode_lsb, u = radio_mode_usb, c = radio_mode_cwr;
        const std::vector<Dial> phone = {
            {1,1910000,l}, {2,3690000,l}, {13,5360000,u}, {4,7090000,l}, {7,14285000,u},
            {8,18130000,u}, {9,21285000,u}, {10,24950000,u}, {11,28360000,u}, {12,50150000,u}};
        const std::vector<Dial> morse = {
            {1,1836000,c}, {2,3560000,c}, {13,5353000,c}, {3,7030000,c}, {5,10116000,c},
            {6,14060000,c}, {8,18086000,c}, {9,21060000,c}, {10,24906000,c}, {11,28060000,c},
            {12,50090000,c}};
        const auto &steps = cw ? morse : phone;
        std::apply(start, steps.front());
        for (size_t i = 1; i < steps.size(); ++i) {
            band_step(true);
            std::apply(expect, steps[i]);
            assert(s.p_mode_zoom.get() == 4 && s.p_mode_freq_step.get() == 100 && s.p_mic_updown.get());
        }
        panel(true);
        std::apply(expect, steps.back());
        for (int i = int(steps.size()) - 2; i >= 0; --i) {
            panel(false);
            std::apply(expect, steps[i]);
        }
        band_step(false);
        std::apply(expect, steps.front());
    }
    for (auto m : {radio_mode_usb_dig, radio_mode_lsb_dig, radio_mode_am, radio_mode_nfm}) {
        start(4, 7074000, m);
        panel(true);
        assert(s.current_band_id() == 5); // stock next row, including 30 m
    }
    band_lock = true;
    start(4, 7090000, radio_mode_lsb);
    panel(true);
    band_step(true);
    expect(4, 7090000, radio_mode_lsb);
    assert(state_resend.load());
}

static void groups() {
    auto &s = cfg_sm;
    sql("INSERT INTO band_params VALUES (5,'band_group','Field'),(7,'band_group','Field'),"
        "(8,'band_group','Field'),(9,'band_group','Home'),(300,'band_group','Field');"
        "UPDATE bands SET type=0 WHERE id=7");
    s.p_band_key_group.set("Field");
    start(4, 7090000, radio_mode_lsb);
    band_step(true);
    assert(s.current_band_id() == 5); // groups without mode following
    start(4, 7090000, radio_mode_lsb);
    s.p_band_key_mode.set(1);
    panel(true);
    expect(8, 18130000, radio_mode_usb);
    band_step(true);
    expect(8, 18130000, radio_mode_usb);
    s.p_band_key_group.set("-");
    band_step(true);
    expect(10, 24950000, radio_mode_usb);
    s.p_band_key_group.set("");
    panel(false);
    expect(9, 21285000, radio_mode_usb);
    s.p_band_key_group.set("Missing");
    panel(false);
    expect(9, 21285000, radio_mode_usb);
    assert(group_notices == 1 && state_resend.load());
    cfg_band_load_next(false); // recovery is unfiltered
    assert(s.current_band_id() == 8);
    s.p_band_key_group.set("Home");
    sql("UPDATE band_params SET val='Renamed' WHERE bands_id=9 AND name='band_group'");
    band_step(true);
    assert(s.current_band_id() == 8 && group_notices == 2);
    s.p_band_key_group.set("Renamed");
    panel(true);
    expect(9, 21285000, radio_mode_usb);
    band_step(true);
    assert(group_notices == 2); // a valid single-band group
    sql("UPDATE bands SET type=0 WHERE id=9");
    panel(false);
    assert(group_notices == 3 && s.p_band_key_group.get() == "Renamed");
    for (const char *bad : {"All", "None", "A\nB", "123", "12345678901234567", "<tag>", "A "})
        assert(SettingsManager::band_key_group_validate(bad).empty());
    assert(SettingsManager::band_key_group_validate("Home 2-X_y") == "Home 2-X_y");
}

// Exercise the real Settings dropdown construction and event callback. This
// small stand-in records LVGL's list and selected index without rendering it.
struct _lv_obj_t {
    std::string options;
    uint16_t selected;
    int32_t value;
    int state;
    void (*changed)(lv_obj_t *);
};
static lv_obj_t picker;
using lv_event_t = lv_obj_t;
static lv_obj_t *lv_event_get_target(lv_event_t *e) { return e; }
static uint16_t lv_dropdown_get_selected(lv_obj_t *o) { return o->selected; }
static void lv_dropdown_set_selected(lv_obj_t *o, uint16_t n) { o->selected = n; }
static void lv_dropdown_set_options(lv_obj_t *o, const char *s) { o->options = s; }
static void lv_dropdown_get_selected_str(lv_obj_t *o, char *buf, size_t size) {
    std::istringstream stream(o->options);
    std::string line;
    for (int i = 0; i <= o->selected; ++i) assert(std::getline(stream, line));
    assert(line.size() < size);
    std::memcpy(buf, line.c_str(), line.size() + 1);
}
#define SMALL_6 367
#define lv_dropdown_get_list(x) (x)
#define lv_obj_set_style_text_font(...) ((void)0)
static void wl_row_label(int, const char *) {}
static lv_obj_t *row_choice(int, int, int, int, const char *, int, void (*)(lv_event_t *), void *) {
    return &picker;
}
#define N_(s) (s)
#define _(s) (s)
#include "group_picker.inc"
#undef _
#undef N_

static void picker_test() {
    sql("INSERT INTO band_params VALUES (5,'band_group','Summits'), (7,'band_group','Field'),"
        "(8,'band_group','Field'),(100,'band_group','bad'||char(10)||'name');"
        "UPDATE bands SET type=0 WHERE id=7");
    auto &group = cfg_sm.p_band_key_group;
    assert(make_band_key_group(5) == 6);
    assert(picker.options == "Default (no filter)\nNone\nAll\nField\nSummits" && picker.selected == 0);
    start(4, 7090000, radio_mode_lsb);
    band_step(true);
    assert(cfg_sm.current_band_id() == 5); // named
    band_step(true);
    assert(cfg_sm.current_band_id() == 6); // blank

    picker.selected = 1;
    band_key_group_cb(&picker);
    assert(group.get() == "-");
    band_step(false);
    assert(cfg_sm.current_band_id() == 4); // None skips Summits

    picker.selected = 2;
    band_key_group_cb(&picker);
    make_band_key_group(5);
    assert(picker.selected == 2);
    band_step(true);
    assert(cfg_sm.current_band_id() == 5);
    band_step(true);
    assert(cfg_sm.current_band_id() == 8); // All skips blank 6 and unticked 7
    panel(false);
    assert(cfg_sm.current_band_id() == 5);

    picker.selected = 3;
    band_key_group_cb(&picker);
    assert(group.get() == "Field");
    start(4, 7090000, radio_mode_lsb);
    band_step(true);
    assert(cfg_sm.current_band_id() == 8);
    sql("UPDATE band_params SET val='Home' WHERE name='band_group' AND val='Field'");
    make_band_key_group(5);
    assert(picker.options == "Default (no filter)\nNone\nAll\nField\nHome\nSummits" && picker.selected == 3);
    picker.selected = 0;
    band_key_group_cb(&picker);
    assert(group.get().empty());
    band_step(false);
    assert(cfg_sm.current_band_id() == 6);

    sql("DELETE FROM band_params WHERE name='band_group'");
    make_band_key_group(5);
    picker.selected = 2;
    band_key_group_cb(&picker);
    band_step(true);
    assert(cfg_sm.current_band_id() == 6 && group_notices == 1); // All has no stops
}

static void vfo() {
    auto &s = cfg_sm;
    s.p_indep_vfo.set(1);
    s.p_band_key_mode.set(1);
    start(9, 21255000, radio_mode_usb);
    panel(false);
    start(9, 21035000, radio_mode_cw);
    panel(false);
    expect(8, 18086000, radio_mode_cw);
    s.vfo_toggle();
    assert(s.p_band_current_vfo.get() == RADIO_VFO_B);
    start(8, 18132000, radio_mode_usb);
    band_step(true);
    expect(9, 21285000, radio_mode_usb); // B has no memory yet
    assert(s.p_band_vfoa_freq.get() == 18086000);
    s.cp_fg_freq.set(21267000);
    band_step(false);
    expect(8, 18132000, radio_mode_usb);
    panel(true);
    expect(9, 21267000, radio_mode_usb);
    s.vfo_toggle();
    expect(8, 18086000, radio_mode_cw);
    panel(true);
    expect(9, 21035000, radio_mode_cw);
    band_step(false);
    start(8, 18130000, radio_mode_usb);
    panel(true);
    expect(9, 21255000, radio_mode_usb);
    assert(s.p_band_vfob_freq.get() == 21267000);
}

static void plain_split() {
    auto &s = cfg_sm;
    s.p_indep_vfo.set(1);
    s.p_band_key_mode.set(1);
    // Both 20 m rows have a plain split. Even a valid foreground memory
    // must not be paired with the old transmit frequency or mode.
    sql("INSERT OR REPLACE INTO band_params VALUES "
        "(6,'split',1),(6,'tx_shift',0),(6,'vfob_freq',14025000),"
        "(7,'split',1),(7,'vfob_freq',14221000),"
        "(6,'key_a_cw',14052000),(6,'key_b_cw',14053000),"
        "(7,'key_a_ssb',14253000),(7,'key_b_ssb',14255000)");
    for (auto vfo : {RADIO_VFO_A, RADIO_VFO_B}) {
        if (s.p_band_current_vfo.get() != vfo) s.vfo_toggle();
        for (auto m : {radio_mode_cw, radio_mode_cwr, radio_mode_lsb}) {
            const bool cw = m != radio_mode_lsb;
            const int id = cw ? 5 : 4;
            const int hz = cw ? 10116000 : 7090000;
            start(id, hz, m);
            band_step(true);
            expect(8, cw ? 18086000 : 18130000, cw ? m : radio_mode_usb);
            assert(!s.p_band_split.get() && s.p_band_current_vfo.get() == vfo);
            panel(false);
            expect(id, hz, m);
            assert(!s.p_band_split.get() && s.p_band_current_vfo.get() == vfo);
        }
    }
    // With mode following off, the stock key still loads the whole pair.
    s.p_band_key_mode.set(0);
    start(5, 10116000, radio_mode_cw);
    panel(true);
    assert(s.current_band_id() == 6 && s.p_band_split.get() && s.p_band_vfob_freq.get() == 14025000);
}

static void shifted() {
    auto &s = cfg_sm;
    // 10 m with a saved +500 kHz split. With B active, a first stop at
    // 28.360 would put A on 27.860 and disagree with the selected band.
    start(11, 29500000, radio_mode_usb);
    s.tx_shift_set(500000);
    s.vfo_toggle();
    assert(s.current_band_id() == 11 && s.cp_fg_freq.get() == 30000000);
    s.p_band_id.set(12);
    s.p_band_key_mode.set(1);
    start(12, 50150000, radio_mode_usb);
    panel(false);
    expect(10, 24950000, radio_mode_usb);
    // A valid B memory keeps the programmed pair. The TX settings do not change.
    sql("INSERT INTO band_params VALUES (11,'key_b_ssb',28900000)");
    band_step(true);
    expect(11, 28900000, radio_mode_usb);
    assert(s.p_band_vfoa_freq.get() == 28400000 && s.p_band_tx_shift.get() == 500000);
    assert(s.p_band_split.get() && !s.p_tx_outside_bands.get());
}

// The carrier off the dial, RTTY's with its dial on the mark (#495): what the spectrum and the waterfall place the
// base's frames by, on receive and TX, in every mode; the dial where it was, and nothing left after.
static void carrier() {
    auto &s = cfg_sm;
    constexpr int dial = 14087330, tone = 700, usb = -575, lsb = 1025;
    static const struct { uint32_t caps; int cw; } bases[] = {
        {HW_CAP_TX_IQ_OFFSET, -tone},           // Xiegu's X6100 base up to 1.1.8: in CW centred on the oscillator
        {HW_CAP_TX_SPECTRUM_ON_DIAL, -tone},    // from 1.1.9 on: on TX that offset over the zoom
        {HW_CAP_CW_SPECTRUM_ON_DIAL, 0},        // the X6200's: on the dial
    };
    int told = 0;
    auto sub = s.cp_carrier_offset.subscribe([](Subject *, void *n) { ++*static_cast<int *>(n); }, &told);

    s.p_key_tone.set(tone);
    start(7, dial, radio_mode_usb);
    for (const auto &base : bases) {
        cfg_hw_caps_set(base.caps);
        for (bool on : {true, false}) {
            cfg_carrier_offset_set(on ? usb : 0, on ? lsb : 0);
            for (int zoom : {1, 4}) {
                for (auto m : {radio_mode_usb, radio_mode_lsb, radio_mode_cw, radio_mode_usb_dig, radio_mode_cwr,
                               radio_mode_lsb_dig, radio_mode_am, radio_mode_nfm}) {
                    const bool up = m == radio_mode_usb || m == radio_mode_usb_dig;
                    const bool down = m == radio_mode_lsb || m == radio_mode_lsb_dig;
                    const int off = !on ? 0 : up ? usb : down ? lsb : 0;
                    const int lo = m == radio_mode_cw ? base.cw : m == radio_mode_cwr ? -base.cw : off;
                    s.cp_cur_mode.set(m);
                    s.p_mode_zoom.set(zoom);
                    assert(s.cp_carrier_offset.get() == off && cfg_carrier_offset_for(m) == off);
                    assert(s.cp_mode_lo_offset.get() == lo);
                    assert(s.cp_mode_tx_lo_offset.get() == (base.caps & HW_CAP_TX_SPECTRUM_ON_DIAL ? lo / zoom : lo));
                    assert(s.cp_fg_freq.get() == dial);
                }
            }
        }
    }
    // Told when it changes only, and by the mode of the VFO in use.
    s.cp_cur_mode.set(radio_mode_usb);
    told = 0;
    cfg_carrier_offset_set(usb, lsb);
    cfg_carrier_offset_set(usb, lsb);
    assert(told == 1);
    s.p_band_vfob_mode.set(radio_mode_lsb);
    assert(told == 1);
    s.vfo_toggle();
    assert(told == 2 && s.cp_carrier_offset.get() == lsb && s.cp_mode_lo_offset.get() == lsb);
    s.vfo_toggle();
    cfg_carrier_offset_set(0, 0);
    assert(told == 4 && s.cp_carrier_offset.get() == 0 && s.cp_mode_lo_offset.get() == 0);
}

namespace tx_shift {
// The two controls on the Settings row and the MFK AGC button.
static lv_obj_t spin, sw;
static std::vector<Subscription> observers;
enum { SMALL_3 = 180, LV_EVENT_VALUE_CHANGED, LV_STATE_DISABLED = 1, LV_STATE_CHECKED = 2 };
static lv_obj_t *row_spin(int, int, int, int, int v, int, int, int) {
    spin.value = v;
    return &spin;
}
static void lv_obj_add_event_cb(lv_obj_t *o, void (*cb)(lv_event_t *), int, void *) { o->changed = cb; }
static lv_obj_t *row_switch(int, int, int, int, bool on, void (*cb)(lv_event_t *), void *) {
    sw.state = on ? LV_STATE_CHECKED : 0;
    sw.changed = cb;
    return &sw;
}
static int lv_spinbox_get_value(lv_obj_t *o) { return o->value; }
static bool lv_obj_has_state(lv_obj_t *o, int state) { return o->state & state; }
static void lv_obj_add_state(lv_obj_t *o, int state) { o->state |= state; }
static void lv_obj_clear_state(lv_obj_t *o, int state) { o->state &= ~state; }
struct button_data_t {};
static int binds;
static void knob_bind_hold(button_data_t *) { ++binds; }
static void spectrum_clear() {}
static void tiny_vfo() {}
static auto *cfg_band_split = &cfg_sm.p_band_split;
static auto *cfg_band_tx_shift = &cfg_sm.p_band_tx_shift;
static auto *cfg_band_current_vfo = &cfg_sm.p_band_current_vfo;
static auto *cfg_band_vfoa_freq = &cfg_sm.p_band_vfoa_freq;
static auto *cfg_band_vfob_freq = &cfg_sm.p_band_vfob_freq;
static auto *cfg_qo100 = &cfg_sm.p_qo100;
static auto *cfg_qo100_rx_if = &cfg_sm.p_qo100_rx_if;
static auto *cfg_qo100_tx_if = &cfg_sm.p_qo100_tx_if;
#include "tx_shift.inc"

static void test() {
    auto &s = cfg_sm;
    start(11, 29500000, radio_mode_nfm);
    s.p_band_vfob_freq.set(29450000);
    s.p_band_split.set(1);
    assert(make_tx_shift(0) == 1);
    assert(sw.state == LV_STATE_DISABLED && radio_tx_freq() == 29450000);
    agc_hold(nullptr);
    assert(binds == 1 && radio_tx_freq() == 29450000);

    int cases = 0;
    for (int khz : {-100, 100}) {
        spin.value = khz;
        spin.changed(&spin);
        const int a = 29500000, b = a + khz * 1000;
        for (bool reverse : {false, true}) {
            if (reverse) s.vfo_toggle();
            auto check = [&](bool on) {
                assert(sw.state == (on ? LV_STATE_CHECKED : 0));
                assert(s.p_band_tx_shift.get() == khz * 1000);
                assert(s.p_band_vfoa_freq.get() == a && s.p_band_vfob_freq.get() == b);
                assert(s.cp_fg_freq.get() == (reverse ? b : a));
                assert(radio_tx_freq() == (on ? (reverse ? a : b) : s.cp_fg_freq.get()));
            };
            check(true);
            sw.state = 0;
            sw.changed(&sw);
            spin.changed(&spin); // cursor movement with no edit
            check(false);
            sw.state = LV_STATE_CHECKED;
            sw.changed(&sw);
            check(true);
            binds = 0;
            agc_hold(nullptr);
#ifdef BOARD_X6200
            assert(!binds);
            check(false);
            agc_hold(nullptr);
            assert(!binds);
#else
            assert(binds == 1);
            check(true);
            main_screen_toggle_split(); // X6100 physical AGC
            check(false);
            main_screen_toggle_split();
#endif
            check(true);
            ++cases;
            if (reverse) s.vfo_toggle();
        }
    }
    // A paused offset must survive saving the band and coming back to it.
    sw.state = 0;
    sw.changed(&sw);
    observers.clear();
    s.flush_all();
    s.p_band_id.set(7);
    assert(!s.p_band_tx_shift.get());
    s.p_band_id.set(11);
    assert(make_tx_shift(0) == 1);
    assert(spin.value == 100 && !sw.state && radio_tx_freq() == 29500000);
    spin.value = 0;
    spin.changed(&spin);
    assert(!s.p_band_tx_shift.get() && !s.p_band_split.get() && sw.state == LV_STATE_DISABLED);
    observers.clear();
    std::cout << cases << " TX shift cases passed (switch off/on, AGC pause/resume, both VFOs and signs)\n";
}
} // namespace tx_shift

static void plans() {
    auto &s = cfg_sm;
    s.p_band_key_mode.set(1);
    // Memories in FT8, beacon and outside-band ranges must lose to the proper dial.
    sql("INSERT INTO band_params VALUES (7,'key_a_ssb',14074000), (8,'key_a_ssb',18110000),"
        "(9,'key_a_ssb',28310000), (10,'key_a_ssb',4319917296)");
    start(4, 7090000, radio_mode_lsb);
    int notices = 0;
    {
        Subscription watch(s.cp_fg_freq.subscribe([](Subject *, void *p) {
            ++*static_cast<int *>(p);
            expect(7, 14285000, radio_mode_usb);
        }, &notices));
        band_step(true);
    }
    assert(notices == 1);
    panel(true);
    expect(8, 18130000, radio_mode_usb);
    panel(true);
    expect(9, 21285000, radio_mode_usb);
    panel(true);
    expect(10, 24950000, radio_mode_usb);
    // Recheck saved dials against edited edges. No suitable stop on 15 m.
    sql("UPDATE bands SET stop_freq=21200000 WHERE id=9");
    panel(false);
    expect(8, 18130000, radio_mode_usb);
    sql("UPDATE bands SET stop_freq=21450000 WHERE id=9");
    set_plan(BP_PLAN_US_GENERAL);
    sql("UPDATE bands SET stop_freq=7300000 WHERE id=4");
    start(7, 14285000, radio_mode_usb);
    panel(false);
    expect(4, 7285000, radio_mode_lsb);
    set_plan(BP_PLAN_US_TECH);
    panel(true);
    expect(11, 28360000, radio_mode_usb);
    set_plan(BP_PLAN_R3);
    start(5, 10116000, radio_mode_cw);
    panel(false);
    expect(3, 7025000, radio_mode_cw);
    band_step(false);
    expect(13, 5353000, radio_mode_cw);
    panel(false);
    expect(2, 3530000, radio_mode_cw);
    band_step(false);
    expect(1, 1825000, radio_mode_cw);
    for (int plan = BP_PLAN_R1; plan < BP_PLAN_COUNT; ++plan) {
        set_plan(plan);
        for (bool cw : {false, true}) {
            start(1, cw ? 1836000 : 1910000, cw ? radio_mode_cw : radio_mode_lsb);
            for (int i = 0; i < 32; ++i) {
                int32_t before = s.cp_fg_freq.get();
                panel(true);
                int32_t now = s.cp_fg_freq.get();
                if (now == before) break;
                assert(now > before && band_plan_type(now) == (cw ? BP_CW : BP_ALL));
                assert(s.cp_cur_mode.get() == (cw ? radio_mode_cw : s.default_mode(now)));
                assert(cfg_band_of(now) == s.current_band_id());
                assert(i < 31);
            }
        }
    }
}

// Load real band rows and the same display fillers as the radio. A row that
// extends beyond the selected plan can be drawn but must not validate a stop.
static void changed_region() {
    auto &s = cfg_sm;
    s.p_band_key_mode.set(1);
    reload_plan(BP_PLAN_R2);
    start(12, 52525000, radio_mode_usb);
    band_step(false);
    expect(11, 28360000, radio_mode_usb);
    reload_plan(BP_PLAN_R1);
    assert(band_plan_type(52525000) == BP_ALL && band_plan_builtin_type(52525000) == -1);
    band_step(true);
    expect(12, 50150000, radio_mode_usb);

    // Edited 40 m rows keep their edges across a region change.
    reload_plan(BP_PLAN_R2);
    start(4, 7285000, radio_mode_lsb);
    panel(true);
    expect(7, 14285000, radio_mode_usb);
    sql("UPDATE bands SET name='40 m Phone' WHERE id=4");
    reload_plan(BP_PLAN_R1);
    assert(band_plan_type(7285000) == BP_ALL && band_plan_builtin_type(7285000) == -1);
    panel(false);
    expect(4, 7090000, radio_mode_lsb);

    // A manual stop in the display-only strip cannot replace a valid memory.
    s.cp_fg_freq.set(7286000);
    band_step(true);
    reload_plan(BP_PLAN_R2);
    band_step(false);
    expect(4, 7285000, radio_mode_lsb);
}

static void us_phone() {
    cfg_sm.p_band_key_mode.set(1);
    for (int p : {BP_PLAN_US_GENERAL, BP_PLAN_US_ADVANCED, BP_PLAN_US_EXTRA}) {
        // Test a first visit for each class with no 80 m memory.
        reload_plan(p);
        start(13, 5360000, radio_mode_usb);
        band_step(false);
        expect(2, p == BP_PLAN_US_EXTRA ? 3690000 : 3860000, radio_mode_lsb);
    }
    reload_plan(BP_PLAN_US_TECH);
    start(11, 28360000, radio_mode_usb);
    panel(false);
    expect(11, 28360000, radio_mode_usb);
    reload_plan(BP_PLAN_US_GENERAL);
    assert(band_plan_builtin_type(7090000) == BP_DIG);
    reload_plan(BP_PLAN_US_GENERAL, true);
    assert(band_plan_builtin_type(7090000) == BP_ALL);
    reload_plan(BP_PLAN_US_GENERAL);
    assert(band_plan_builtin_type(7090000) == BP_DIG);
}

static void dial_setup() {
    auto &s = cfg_sm;
    assert(!s.p_dial_follow_mode.get() && !s.p_band_key_mode.get());
    s.p_zoom_step_per_mode.set(0);
    s.p_mode_freq_step.set(1000);
    s.p_mode_from_plan.set(1);
    s.p_dial_follow_mode.set(1);
}

static void dial_route() {
    dial_setup();
    auto &s = cfg_sm;
    const int l = radio_mode_lsb, u = radio_mode_usb;
    start(4, 7198000, l);
    encoder(+1);
    expect(4, 7199000, l);
    const auto bg = s.cp_bg_freq.get();
    int notices = 0;
    {
        Subscription watch(s.cp_fg_freq.subscribe([](Subject *, void *p) {
            ++*static_cast<int *>(p);
            expect(7, 14112000, radio_mode_usb);
        }, &notices));
        encoder(+1);
    }
    assert(notices == 1 && s.cp_bg_freq.get() == bg);
    encoder(-1);
    expect(4, 7199000, l);
    encoder(+1);
    encoder(+1);
    expect(7, 14113000, u);
    start(7, 14349000, u);
    encoder(+1);
    expect(8, 18120000, u);
    encoder(-1);
    expect(7, 14346000, u);
    start(8, 18167000, u);
    encoder(+1);
    expect(9, 21151000, u);
    encoder(-1);
    expect(8, 18164000, u);
    // Tuned via a keyboard or CAT into a gap, first turn rejoins the nearest span.
    start(7, 14074000, u);
    encoder(+1);
    expect(7, 14112000, u);
    start(7, 14074000, u);
    encoder(-1);
    expect(4, 7199000, l);
    // Within a span keep the operator's sideband and ordinary acceleration.
    start(7, 14250000, l);
    encoder(+1, 1, 'x');
    expect(7, 14265000, l);
    start(4, 7199000, l);
    encoder(+1000, 1, 'x');
    expect(7, 14112000, u); // one event cannot overshoot the first gap
    s.p_mode_freq_step.set(10);
    encoder(-1);
    expect(4, 7199990, l);
    encoder(+1);
    expect(7, 14112000, u);
    s.p_mode_freq_step.set(1000);
    // 60 m uses USB. 6 m has a second eligible interval after digital and beacons.
    start(4, 7050000, l);
    encoder(-1);
    expect(13, 5362000, u);
    encoder(+1);
    expect(4, 7053000, l);
    start(12, 50299000, u);
    encoder(+1);
    expect(12, 50500000, u);
    encoder(-1);
    expect(12, 50296000, u);
    start(12, 51999000, u);
    encoder(+1);
    expect(12, 51999000, u);
    start(1, 1843000, l);
    encoder(-1);
    expect(1, 1843000, l);
    // CW includes 30 m and keeps CW-R, including the two separated 15 m windows.
    for (auto m : {radio_mode_cw, radio_mode_cwr}) {
        start(3, 7039000, m);
        encoder(+1);
        expect(5, 10101000, m);
        encoder(-1);
        expect(3, 7039000, m);
        start(9, 21069000, m);
        encoder(+1);
        expect(9, 21121000, m);
        encoder(-1);
        expect(9, 21069000, m);
    }
    // In Region 3 phone spans both 40 m rows. Exactly 7.040 belongs to row 4.
    set_plan(BP_PLAN_R3);
    start(4, 7040000, l);
    encoder(-1);
    expect(3, 7039000, l);
    encoder(+1);
    expect(4, 7040000, l);
    assert(!s.p_band_key_mode.get() && s.p_mode_from_plan.get());
}

static void dial_regions() {
    dial_setup();
    reload_plan(BP_PLAN_R2);
    start(4, 7299000, radio_mode_lsb);
    encoder(+1);
    expect(7, 14112000, radio_mode_usb);
    sql("UPDATE bands SET name='40 m Phone' WHERE id=4");
    reload_plan(BP_PLAN_R1);
    encoder(-1);
    expect(4, 7199000, radio_mode_lsb);
    start(12, 51999000, radio_mode_usb);
    encoder(+1);
    expect(12, 51999000, radio_mode_usb);
    reload_plan(BP_PLAN_R2);
    encoder(+1);
    expect(12, 52000000, radio_mode_usb);
}

static void dial_controls() {
    dial_setup();
    auto &s = cfg_sm;
    const auto l = radio_mode_lsb, u = radio_mode_usb;
    s.p_dial_follow_mode.set(0);
    s.p_band_key_mode.set(1);
    start(7, 14112000, u);
    encoder(-1);
    expect(7, 14111000, u); // BAND alone leaves tuning stock
    s.p_dial_follow_mode.set(1);
    // The marker keypad takes the raw detents even at a segment boundary.
    start(7, 14112000, u);
    encoder(-3, 1, 'e');
    encoder(+2, 1, 'e');
    expect(7, 14112000, u);
    encoder(-1);
    expect(4, 7199000, l);
    for (char flag : std::string("fbmvc")) {
        start(7, 14112000, u);
        encoder(-1, 0, flag);
        expect(7, 14112000, u);
    }
    for (char flag : std::string("hkawrtopl")) {
        start(7, 14112000, u);
        encoder(-1, 0, flag);
        expect(7, 14111000, u); // no dial jumps for mic, keyboard, apps or TX
    }
    for (auto mode : {radio_mode_lsb_dig, radio_mode_usb_dig, radio_mode_am, radio_mode_nfm}) {
        start(7, 14112000, mode);
        encoder(-1);
        expect(7, 14111000, mode);
    }
    start(9, 21070000, u);
    encoder(-1, 0, 'h');
    expect(9, 21069000, radio_mode_cw); // ordinary plan_mode still operates on mic
    start(9, 21070000, u);
    encoder(-1);
    expect(8, 18164000, u);
    s.p_mode_from_plan.set(0);
    start(4, 7199000, l);
    encoder(+1);
    expect(7, 14112000, u);
    // Preserve ordinary in-segment DX snapping. Never hold on a skipped DX spot.
    start(7, 14150000, u);
    encoder(+1, 40, 0, 14150500);
    expect(7, 14150500, u);
    encoder(+1, 40, 0, 14150500);
    expect(7, 14150500, u);
    start(7, 14112000, u);
    encoder(-1, 40, 0, 14111500);
    expect(4, 7199000, l);
    encoder(-1, 40, 0, 14111500);
    expect(4, 7198000, l);
    encoder(0);
    expect(4, 7198000, l);
    encoder(INT16_MIN, 1, 'x');
    expect(13, 5362000, u);
    // Oversize packets must not overflow, reverse direction or wrap the plan.
    s.p_mode_freq_step.set(100000);
    start(7, 14112000, u);
    encoder(INT16_MAX);
    encoder(INT16_MIN);
    expect(7, 14112000, u);
}

static void dial_rows() {
    dial_setup();
    auto &s = cfg_sm;
    const auto l = radio_mode_lsb, u = radio_mode_usb;
    sql("INSERT INTO band_params VALUES (7,'key_a_ssb',14255000),(4,'key_a_ssb',7133000),"
        "(4,'band_group','Field'),(8,'band_group','Field'),(9,'band_group','Field');");
    start(4, 7199000, l);
    encoder(+1);
    expect(7, 14112000, u); // edge, never a memory
    encoder(-1);
    expect(4, 7199000, l);
    s.flush_all();
    BandParamsTable::KeyRows rows;
    assert(BandParamsTable::key_rows(rows, "key_a_ssb"));
    assert(rows.at(7).hz == 14255000 && rows.at(4).hz == 7133000);
    s.p_band_key_mode.set(1);
    band_step(true);
    expect(7, 14255000, u);
    s.p_band_key_group.set("Field");
    start(4, 7199000, l);
    encoder(+1);
    expect(8, 18120000, u);
    s.p_band_key_group.set("Missing");
    encoder(-1);
    expect(8, 18120000, u);
    s.p_band_key_group.set("-");
    encoder(-1);
    expect(7, 14346000, u);
    s.p_band_key_group.set("");
    start(4, 7199000, l);
    sql("UPDATE bands SET type=0 WHERE id=7");
    encoder(+1);
    expect(8, 18120000, u);
    sql("UPDATE bands SET type=1,start_freq=14157000,stop_freq=14202000 WHERE id=7");
    encoder(-1);
    expect(7, 14202000, u);
    start(4, 7199000, l);
    encoder(+1);
    expect(7, 14157000, u);
    start(4, 7199000, l);
    sql("INSERT OR REPLACE INTO band_params VALUES(7,'split',1)");
    encoder(+1);
    expect(8, 18120000, u);
    assert(!s.p_band_split.get());
    s.p_band_split.set(1);
    encoder(-1);
    expect(8, 18119000, u);
    assert(s.p_band_split.get());
    s.p_band_split.set(0);
    s.p_indep_vfo.set(1);
    s.vfo_toggle();
    assert(s.p_band_current_vfo.get() == RADIO_VFO_B);
    start(8, 18167000, u);
    const auto a = s.p_band_vfoa_freq.get();
    encoder(+1);
    expect(9, 21151000, u);
    assert(s.p_band_vfoa_freq.get() == a && s.p_band_current_vfo.get() == RADIO_VFO_B);
}

static void outside_plan() {
    dial_setup();
    auto &s = cfg_sm;
    s.p_transverter_0_shift.set(116000000);
    auto ordinary = [&](int id, int hz) {
        assert(band_plan_builtin_type(hz) == -1);
        for (int dir : {-1, 1}) {
            start(id, hz, radio_mode_usb);
            encoder(dir);
            expect(id, hz + dir * 1000, radio_mode_usb);
        }
    };
    ordinary(301, 144300000); // 2 m through a transverter
    ordinary(203, 27185000);  // CB remains tunable despite its active band row
    sql("INSERT INTO bands VALUES (303,'8m',40000000,41000000,1)");
    ordinary(303, 40680000);  // in the amateur table, absent from the built-in plan
#ifdef BOARD_X6200
    s.p_wr12.set(1);
    assert(s.wr12_freq(435000000));
    ordinary(302, 435000000);
#endif
}

static void occupied_edges() {
    dial_setup();
    auto &s = cfg_sm;
    s.hw_caps_ |= HW_CAP_TX_FILTER;
    for (int width : {2000, 2900, 3000, 4000}) {
        s.p_tx_filter_high.set(width);
        reload_plan(BP_PLAN_R1);
        start(8, 18120000, radio_mode_usb);
        encoder(-1);
        expect(7, (14349999 - width) / 1000 * 1000, radio_mode_usb);
        assert(s.cp_fg_freq.get() + width < 14350000);
        encoder(+1);
        expect(8, 18120000, radio_mode_usb);
        // A direct entry in the upper guard must rejoin the tuning grid.
        start(7, 14349000, radio_mode_usb);
        encoder(-1);
        expect(7, (14349999 - width) / 1000 * 1000, radio_mode_usb);
        reload_plan(BP_PLAN_US_GENERAL);
        start(13, 5365000, radio_mode_usb);
        encoder(+1);
        expect(4, (7175000 + width + 999) / 1000 * 1000, radio_mode_lsb);
        assert(s.cp_fg_freq.get() - width >= 7175000);
        encoder(-1);
        assert(s.cp_fg_freq.get() + width < 5366000);
        start(4, 7175000, radio_mode_lsb);
        encoder(+1);
        expect(4, (7175000 + width + 999) / 1000 * 1000, radio_mode_lsb);
    }
    reload_plan(BP_PLAN_R1);
    s.p_mode_freq_step.set(10);
    for (int tone : {400, 700, 1200}) {
        s.p_key_tone.set(tone);
        start(3, 7039990, radio_mode_cwr);
        encoder(+1);
        expect(5, 10100000 + tone, radio_mode_cwr);
        encoder(-1);
        expect(3, 7040000 - tone - 10, radio_mode_cwr);
    }
    // A BAND memory from an earlier, narrower filter needs the same check.
    s.p_band_key_mode.set(1);
    sql("INSERT INTO band_params VALUES (7,'key_a_ssb',14349000)");
    start(8, 18130000, radio_mode_usb);
    panel(false);
    expect(7, 14285000, radio_mode_usb);
}

// Independent oracle: intersect the plan's display segments with the stock
// active rows, then test both edges of every resulting interval. Propose a
// very large turn to ensure even narrow windows get a stop.
static void dial_plans() {
    dial_setup();
    auto &s = cfg_sm;
    const auto bands = BandsTable::all_bands();
    int turns = 0;
    for (int p = BP_PLAN_R1; p < BP_PLAN_COUNT; ++p) {
        set_plan(p);
        for (bool cw : {false, true}) {
            struct Range { int id, lo, hi, start, end, below, above; };
            std::vector<Range> stops;
            int32_t a, b;
            int kind;
            for (int i = 0; band_plan_segment(i, &a, &b, &kind); ++i) {
                if (kind != (cw ? BP_CW : BP_ALL)) continue;
                for (const auto &row : bands) {
                    if (row.type != BAND_ACTIVE) continue;
                    int lo = std::max(a, int32_t(row.start_freq));
                    int hi = std::min(b - 1, int32_t(row.stop_freq));
                    if (lo > hi) continue;
                    if (cfg_band_of(lo) != row.id) ++lo;
                    if (cfg_band_of(hi) != row.id) --hi;
                    if (lo > hi) continue;
                    const bool usb = s.default_mode(lo) == radio_mode_usb;
                    stops.push_back({row.id, lo, hi, a, b,
                                     cw ? 700 : usb ? 0 : 3000,
                                     cw ? 700 : usb ? 3000 : 0});
                }
            }
            assert(!stops.empty());
            for (int step : {10, 100, 500, 1000, 2500, 5000, 10000, 25000, 100000}) {
                for (int i = 0; i < int(stops.size()); ++i) {
                    auto r = stops[i];
                    for (int dir : {-1,1}) {
                        int hz = dir > 0 ? r.hi : r.lo;
                        int mode = cw ? int(radio_mode_cwr) : s.default_mode(hz);
                        start(r.id, hz, mode);
                        assert(cfg_main_dial(hz, hz + dir * 60000000, step, true, band_plan_dial_span));
                        ++turns;
                        int next = i + dir;
                        // Keep testing departures even from a row too narrow
                        // to receive a landing (e.g. only 3.800 MHz in common).
                        while (next >= 0 && next < int(stops.size())) {
                            const auto &d = stops[next];
                            if (std::max(d.lo, d.start + d.below) < std::min(d.hi + 1, d.end - d.above)) break;
                            next += dir;
                        }
                        if (next < 0 || next >= int(stops.size())) {
                            expect(r.id, hz, mode);
                            continue;
                        }
                        auto dest = stops[next];
                        const int side = cw ? mode : s.default_mode(dest.lo);
                        const int low = std::max(dest.lo, dest.start + dest.below);
                        const int high = std::min(dest.hi, dest.end - 1 - dest.above);
                        assert(low <= high);
                        const int first = low + (step - low % step) % step;
                        int edge = dir < 0 ? std::max(low, (high / step) * step) :
                                   low > dest.lo && first <= high ? first : low;
                        expect(dest.id, edge, side);
                        const int dial = s.cp_fg_freq.get();
                        assert(dial - dest.below >= dest.start && dial + dest.above < dest.end);
                        assert(band_plan_type(edge) == (cw ? BP_CW : BP_ALL));
                    }
                }
            }
        }
    }
    std::cout << "Checked " << turns << " dial edges across 7 plans, two mode families and 9 steps\n";
}

int main(int argc, char **argv) {
    assert(argc == 3);
    std::string which(argv[1]);
    bool fresh = which != "reload" && which != "restore";
    bool disk = !fresh || which == "save";
    assert(sqlite3_open(disk ? argv[2] : ":memory:", &db) == SQLITE_OK);
    if (fresh) {
        std::ifstream file("sql/params.sql");
        assert(file.good());
        sql(std::string(std::istreambuf_iterator<char>(file), {}));
    }
    set_plan(BP_PLAN_R1);
    assert(cfg_db_init(db));
    auto &s = cfg_sm;
    if (which == "save") sql("INSERT OR REPLACE INTO params VALUES ('dial_lock',1)");
    s.init_load(nullptr);
    if (which == "name") strip::test();
    else if (which == "walk") walk();
    else if (which == "groups") groups();
    else if (which == "picker") picker_test();
    else if (which == "vfo") vfo();
    else if (which == "plan") plans();
    else if (which == "region") changed_region();
    else if (which == "us_phone") us_phone();
    else if (which == "shift") shifted();
    else if (which == "tx_shift") tx_shift::test();
    else if (which == "carrier") carrier();
    else if (which == "split") plain_split();
    else if (which == "outside") outside_plan();
    else if (which == "occupied") occupied_edges();
    else if (which == "dial") dial_route();
    else if (which == "dial_regions") dial_regions();
    else if (which == "controls") dial_controls();
    else if (which == "rows") dial_rows();
    else if (which == "dial_plans") dial_plans();
    else if (which == "save") {
        assert(s.cp_dial_lock.get() && !s.p_dial_lock.get()); // migrate the old global lock once
        s.cp_dial_lock.set(0);
        start(7, 14285000, radio_mode_usb);
        assert(!s.cp_dial_lock.get());
        s.cp_dial_lock.set(1);
        s.p_band_vfob_mode.set(radio_mode_cw);
        s.p_band_current_vfo.set(RADIO_VFO_B);
        assert(!s.cp_dial_lock.get());
        s.cp_cur_mode.set(radio_mode_usb);
        assert(s.cp_dial_lock.get());
        s.p_band_current_vfo.set(RADIO_VFO_A);
        for (auto mode : {radio_mode_cw, radio_mode_cwr, radio_mode_usb_dig, radio_mode_lsb}) {
            s.cp_cur_mode.set(mode);
            assert(!s.cp_dial_lock.get());
        }
        s.cp_cur_mode.set(radio_mode_cwr);
        s.cp_dial_lock.set(1);
        s.cp_cur_mode.set(radio_mode_cw);
        assert(!s.cp_dial_lock.get());
        s.cp_cur_mode.set(radio_mode_usb);
        assert(s.cp_dial_lock.get());
        start(9, 21262000, radio_mode_usb);
        assert(!s.cp_dial_lock.get());
        assert(!s.p_dial_follow_mode.get());
        s.p_dial_follow_mode.set(1);
        sql("INSERT INTO band_params VALUES (9,'band_group','Portable'), (7,'band_group','Portable')");
        s.p_band_key_group.set("Portable");
        s.p_band_key_mode.set(1);
        start(9, 21262000, radio_mode_usb);
        band_step(false);
        expect(7, 14285000, radio_mode_usb);
    } else if (which == "reload") {
        assert(s.p_dial_follow_mode.get() == 1);
        s.p_dial_follow_mode.set(0);
        assert(s.p_band_key_group.get() == "Portable" && s.p_band_key_mode.get() == 1);
        expect(7, 14285000, radio_mode_usb);
        assert(s.cp_dial_lock.get());
        s.cp_cur_mode.set(radio_mode_cw);
        assert(!s.cp_dial_lock.get());
        s.cp_cur_mode.set(radio_mode_cwr);
        assert(s.cp_dial_lock.get());
        s.cp_cur_mode.set(radio_mode_usb);
        s.cp_dial_lock.set(0);
        panel(true);
        expect(9, 21262000, radio_mode_usb);
        assert(!s.cp_dial_lock.get());
        s.p_band_key_group.set("");
        s.p_band_key_mode.set(0);
    } else {
        assert(!s.p_dial_follow_mode.get());
        assert(which == "restore" && !s.p_band_key_mode.get() && s.p_band_key_group.get().empty());
        expect(9, 21262000, radio_mode_usb);
        panel(false);
        assert(s.current_band_id() == 8);
        start(4, 7090000, radio_mode_lsb);
        band_step(true);
        assert(s.current_band_id() == 5);
    }
    s.flush_all();
    cfg_db_shutdown();
    assert(sqlite3_close(db) == SQLITE_OK);
}
