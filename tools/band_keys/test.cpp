// SPDX-License-Identifier: LGPL-2.1-or-later
// Production settings, SQLite, band plan and button handlers. No radio, LVGL or network.
#include "src/cfg/settings_manager.h"
#include "src/band_plan.h"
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
static void voice_say_text_fmt(const char *, ...) {}
enum { EVENT_BAND_UP, EVENT_BAND_DOWN, P_BAND, P_VFO };
static void dialog_send(uint32_t, void *) {}
struct pcmd_t { int id; int32_t a, b; };
#include "band_keys.inc"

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
    cfg_band_load_next(false); // recovery is unfiltered
    assert(s.current_band_id() == 8);
    s.p_band_key_group.set("Home");
    sql("UPDATE band_params SET val='Renamed' WHERE bands_id=9 AND name='band_group'");
    panel(true);
    assert(s.current_band_id() == 8);
    s.p_band_key_group.set("Renamed");
    panel(true);
    expect(9, 21285000, radio_mode_usb);
    for (const char *bad : {"All", "None", "A\nB", "123", "12345678901234567", "<tag>", "A "})
        assert(SettingsManager::band_key_group_validate(bad).empty());
    assert(SettingsManager::band_key_group_validate("Home 2-X_y") == "Home 2-X_y");
}

// Exercise the real Settings dropdown construction and event callback. This
// small stand-in records LVGL's list and selected index without rendering it.
struct _lv_obj_t { std::string options; uint16_t selected; };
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
#include "group_picker.inc"

static void picker_test() {
    sql("INSERT INTO band_params VALUES (5,'band_group','Summits'), (7,'band_group','Field'),"
        "(8,'band_group','Field'),(9,'band_group','bad'||char(10)||'name')");
    auto &group = cfg_sm.p_band_key_group;
    group.set("Summits");
    assert(make_band_key_group(5) == 6);
    assert(picker.options == "All\nNone\nField\nSummits" && picker.selected == 3);
    picker.selected = 2;
    band_key_group_cb(&picker);
    assert(group.get() == "Field");
    sql("UPDATE band_params SET val='Home' WHERE name='band_group' AND val='Field'");
    make_band_key_group(5);
    assert(picker.options == "All\nNone\nField\nHome\nSummits" && picker.selected == 2);
    picker.selected = 1;
    band_key_group_cb(&picker);
    assert(group.get() == "-");
    picker.selected = 0;
    band_key_group_cb(&picker);
    assert(group.get().empty());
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
    s.init_load(nullptr);
    if (which == "walk") walk();
    else if (which == "groups") groups();
    else if (which == "picker") picker_test();
    else if (which == "vfo") vfo();
    else if (which == "plan") plans();
    else if (which == "region") changed_region();
    else if (which == "us_phone") us_phone();
    else if (which == "shift") shifted();
    else if (which == "save") {
        sql("INSERT INTO band_params VALUES (9,'band_group','Portable'), (7,'band_group','Portable')");
        s.p_band_key_group.set("Portable");
        s.p_band_key_mode.set(1);
        start(9, 21262000, radio_mode_usb);
        band_step(false);
        expect(7, 14285000, radio_mode_usb);
    } else if (which == "reload") {
        assert(s.p_band_key_group.get() == "Portable" && s.p_band_key_mode.get() == 1);
        expect(7, 14285000, radio_mode_usb);
        panel(true);
        expect(9, 21262000, radio_mode_usb);
        s.p_band_key_group.set("");
        s.p_band_key_mode.set(0);
    } else {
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
