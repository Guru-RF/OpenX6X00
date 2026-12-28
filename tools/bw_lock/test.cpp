// SPDX-License-Identifier: LGPL-2.1-or-later
// DFL knob turns on both boards, using the shipped database and the production filter settings.
#include "cfg/settings_manager.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

static void edges(SettingsManager &s, int low, int high) {
    if (s.cp_cur_filter_low.get() != low || s.cp_cur_filter_high.get() != high)
        std::cerr << "mode " << s.cp_cur_mode.get() << ": expected " << low << "-" << high
                  << ", got " << s.cp_cur_filter_low.get() << "-" << s.cp_cur_filter_high.get() << "\n";
    assert(s.cp_cur_filter_low.get() == low);
    assert(s.cp_cur_filter_high.get() == high);
    assert(s.cp_cur_filter_bw.get() == high - low);
}

static void sideband(SettingsManager &s, radio_mode_t mode) {
    s.cp_cur_mode.set(mode);
    assert(s.filter_bw_lock_available());
    auto &low = s.cp_cur_filter_low;
    auto &high = s.cp_cur_filter_high;
    auto &bw = s.cp_cur_filter_bw;

    s.p_filter_bw_lock.set(0);
    low.set(100);
    high.set(900);
    s.filter_turn(low, 1, BOARD_FILTER_LOW_STEP);
    edges(s, 110, 900);
    s.filter_turn(high, -1, 50);
    edges(s, 110, 850);

    s.p_filter_bw_lock.set(1);
    // Absolute writes (e.g. a Panel preset) still take both requested edges.
    low.set(100);
    high.set(900);
    edges(s, 100, 900);
    int changes = 0;
    Subscription watch(bw.subscribe([](Subject *, void *count) { ++*static_cast<int *>(count); }, &changes));
    s.filter_turn(low, 1, BOARD_FILTER_LOW_STEP);
    edges(s, 110, 910);
    s.filter_turn(high, 1, 50);
    edges(s, 160, 960);
    s.filter_turn(low, -1, BOARD_FILTER_LOW_STEP);
    edges(s, 150, 950);
    s.filter_turn(high, -1, 50);
    edges(s, 100, 900);

    // Turns larger than the passband, past each end and further into the stop.
    s.filter_turn(low, 600, BOARD_FILTER_LOW_STEP);
    edges(s, 5200, 6000);
    s.filter_turn(high, 1, 50);
    edges(s, 5200, 6000);
    s.filter_turn(high, -120, 50);
    edges(s, 0, 800);
    s.filter_turn(low, -1, BOARD_FILTER_LOW_STEP);
    edges(s, 0, 800);
    s.filter_turn(low, 10, BOARD_FILTER_LOW_STEP);
    assert(changes == 0);

    s.filter_turn(bw, 1, BOARD_FILTER_BW_STEP);
    edges(s, 90, 910);
    s.filter_turn(bw, -1, BOARD_FILTER_BW_STEP);
    edges(s, 100, 900);
    assert(changes == 2);
    s.filter_reset();
    edges(s, 50, 2950);
    assert(s.p_filter_bw_lock.get());
}

int main(int argc, char **argv) {
    assert(argc == 2);
    std::ifstream file(argv[1]);
    assert(file.good());
    std::string sql(std::istreambuf_iterator<char>(file), {});
    sqlite3 *db;
    assert(sqlite3_open(":memory:", &db) == SQLITE_OK);
    assert(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(cfg_db_init(db));
    {
        SettingsManager s;
        s.init_load(nullptr);
        assert(!s.p_filter_bw_lock.get());
        for (auto mode : {radio_mode_usb, radio_mode_lsb, radio_mode_usb_dig, radio_mode_lsb_dig})
            sideband(s, mode);

        s.p_key_tone.set(500);
        for (auto mode : {radio_mode_cw, radio_mode_cwr}) {
            s.cp_cur_mode.set(mode);
            assert(!s.filter_bw_lock_available());
            s.cp_cur_filter_bw.set(800);
            s.filter_turn(s.cp_cur_filter_low, 1, BOARD_FILTER_LOW_STEP);
            edges(s, 110, 890);
            s.filter_turn(s.cp_cur_filter_high, 1, 10);
            edges(s, 100, 900);
        }
        for (auto mode : {radio_mode_am, radio_mode_nfm, radio_mode_sam, radio_mode_wfm}) {
            s.cp_cur_mode.set(mode);
            assert(!s.filter_bw_lock_available());
            s.cp_cur_filter_high.set(4000);
            s.filter_turn(s.cp_cur_filter_low, 1, BOARD_FILTER_LOW_STEP);
            s.filter_turn(s.cp_cur_filter_high, -1, 50);
            assert(s.cp_cur_filter_low.get() == 0 && s.cp_cur_filter_high.get() == 3950);
        }
        s.cp_cur_mode.set(radio_mode_usb);
        s.filter_turn(s.cp_cur_filter_high, 100, 50);
        edges(s, 3100, 6000);
        s.cp_cur_mode.set(radio_mode_cw);
        s.cp_cur_mode.set(radio_mode_usb);
        edges(s, 3100, 6000);
        s.flush_all();
    }
    {
        SettingsManager s;
        s.init_load(nullptr);
        assert(s.p_filter_bw_lock.get());
        s.cp_cur_mode.set(radio_mode_usb);
        edges(s, 3100, 6000);
    }
    cfg_db_shutdown();
    assert(sqlite3_close(db) == SQLITE_OK);
    std::cout << "BW lock tests passed\n";
}
