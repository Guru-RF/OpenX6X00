/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of Settings > Display > WATERFALL Cursor (#243) on the real settings (src/cfg), with a database made in
 *  memory from sql/params.sql. `hear` stands in for radio.c: at each notification of the VFO in use or the IF shift it
 *  notes the LO the base would be sent, the dial less the shift (vfo_send). That radio.c sends it is
 *  tools/radio_wr12's cursor_test.c. Nothing is transmitted, there is no radio in it.
 *  - Off, the default: a step of the dial moves the LO by the step, the IF shift stays
 *  - On: a step inside the span moves the IF shift alone, the LO is not sent again; a step that would leave the span
 *    moves the LO once, the line is inside again and the next step leaves the LO alone. At every zoom, up and down
 *  - The base listens on the frequency shown after every step, at 10 Hz a step too
 *  - On, but a base without an IF shift: as off
 *  - The band's own IF shift is not written over, and comes back with Cursor off, a band key and a restart
 *  - A band's edge inside the span (7.040): the LO stays, each band keeps its own frequency and IF shift
 *  And of the IF shift NFM has on a base that leaves the receiver's 0 Hz in the channel (#727, #734, src/cfg/fm_shift.h):
 *  - The LO 12.5 kHz below the dial in NFM and on it in every other mode, on such a base alone, also when the radio
 *    starts in NFM and when the base says what it is only later. The LO goes with the dial
 *  - The band's own IF shift: kept in NFM where it is 12 kHz or more, else its side of the LO; back, and never written
 *    over, with the mode, a band key, the VFO key and a restart
 *  - One set by hand in NFM stays while the dial turns, until the mode or the band changes; not saved
 *  - In split, with a repeater's shift and on QO-100 with two IFs the LO is on the dial, before radio.c hears of it
 *  - With Cursor the line never comes nearer the LO than 12 kHz, whatever the step and the zoom
 *  See the Makefile.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "cfg/cfg_api.h"
#include "cfg/cursor_tune.h"
#include "cfg/db.h"
#include "cfg/fm_shift.h"
#include "cfg/settings_manager.h"
#include "cfg/settings_manager_api.h"
#include "radio_types.h"

#include <sqlite3.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#define NONE (-99999)

static sqlite3             *db;
static int                  fails, checks;
static std::vector<int32_t> sent;       /* the LO each time the base would be sent another one, the first as it was */

static void check(bool ok, const char *what, long a, long b) {
    checks++;
    if (!ok && fails++ < 20) {
        printf("FAIL %s: %ld, %ld\n", what, a, b);
    }
}

static int32_t dial() {
    return (cfg_sm.p_band_current_vfo.get() == RADIO_VFO_A ? cfg_sm.p_band_vfoa_freq : cfg_sm.p_band_vfob_freq).get();
}

static int32_t shift() {
    return cfg_sm.p_band_if_shift.get();
}

static int32_t lo() {
    return dial() - shift();
}

static void hear(Subject *, void *) {
    if (sent.back() != lo()) {
        sent.push_back(lo());
    }
}

/* A step of the dial, screen_main.c's freq_shift() in receive. How often the LO was sent */
static int step(int32_t hz) {
    sent = {lo()};
    cfg_dial_set(dial() + hz);
    return (int)sent.size() - 1;
}

static int row(int band, const char *name) {
    sqlite3_stmt *st;
    int           v = NONE;

    cfg_sm.flush_all();
    sqlite3_prepare_v2(db, "SELECT val FROM band_params WHERE bands_id = ? AND name = ?", -1, &st, nullptr);
    sqlite3_bind_int(st, 1, band);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_STATIC);
    if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return v;
}

/* A band key, then the frequency as CAT sets it. Cursor as asked, the band's own IF shift with it */
static void start(int band, int32_t freq, bool on, int32_t own = 0) {
    cfg_sm.p_wf_cursor.set(0);
    cfg_sm.p_band_id.set(band);
    cfg_sm.cp_fg_freq.set(freq);
    cfg_sm.if_shift_set(own);
    cfg_sm.p_mode_zoom.set(1);
    cfg_sm.p_wf_cursor.set(on);
    check(cfg_sm.current_band_id() == band && dial() == freq && shift() == own, "start", dial(), shift());
}

static void off_as_today() {
    for (int32_t own : {0, 1500}) {
        start(7, 14200000, false, own);
        for (int32_t hz : {10, 500, 100000, -100000, -500, -10}) {
            const int32_t was = lo();

            check(step(hz) == 1 && lo() == was + hz && shift() == own, "off: the LO moves by the step", lo() - was, hz);
        }
    }
    check(row(7, "if_shift") == 1500, "off: the band's IF shift saved", row(7, "if_shift"), 1500);
    cfg_sm.if_shift_set(0);
}

static void inside_and_out() {
    for (int32_t zoom : {1, 2, 4, 8}) {
        const int32_t room = cursor_tune_room(zoom);

        for (int32_t dir : {1, -1}) {
            start(7, 14200000, true);
            cfg_sm.p_mode_zoom.set(zoom);

            const int32_t at = lo();

            for (int32_t hz = 500; hz <= room; hz += 500) {
                check(step(dir * 500) == 0 && lo() == at, "on, inside: the LO stays", lo(), at);
                check(shift() == dir * hz, "on, inside: the IF shift takes the step", shift(), dir * hz);
            }
            check(room - abs(shift()) < 500, "on: up to the edge", shift(), room);
            check(step(dir * 500) == 1 && lo() == dial(), "on, out: the LO once, under the line", lo(), dial());
            check(abs(shift()) <= room, "on, out: the line inside", shift(), room);

            const int32_t now = lo();
            check(step(dir * 500) == 0 && lo() == now, "on, out: the next step inside again", lo(), now);
            check(step(-dir * 500) == 0 && lo() == now, "on, out: and back", lo(), now);
        }
    }
    check(row(7, "if_shift") == 0, "on: the cursor's shift is not saved", row(7, "if_shift"), 0);

    /* A step wider than the span */
    start(7, 14100000, true);
    check(step(100000) == 1 && lo() == dial() && shift() == 0, "on, a step past the span", lo(), dial());
}

/* CW's default step: the IF shift stays on its 100 Hz, so a base that knows no less than that listens where the dial is;
 * the LO makes up for it, within 50 Hz of its place, and the picture's centre stays */
static void fine_steps() {
    start(6, 14020000, true);

    const int32_t at = lo();

    for (int i = 0; i < 1000; i++) {
        step(10);
        check(shift() % 100 == 0, "10 Hz: the IF shift in whole steps", shift(), dial());
        check(lo() - at >= -50 && lo() - at < 50, "10 Hz: the LO at its place", lo(), at);
        check(lo() - cfg_cursor_lo_off() == at, "10 Hz: the picture's centre", lo() - cfg_cursor_lo_off(), at);
    }
    check(dial() == 14030000 && lo() == at, "10 Hz: 10 kHz on, the LO where it was", lo(), at);
}

/* The X6200, and an X6100 with a base before 1.1.9: the row is not shown, and a setting brought in with a backup from
 * another radio does nothing */
static void base_without() {
    start(7, 14200000, true);
    step(5000);
    check(cfg_cursor_on() && shift() == 5000, "with an IF shift", shift(), 5000);

    /* the base changed for one without: the IF shift goes back at once */
    cfg_hw_caps_set(HW_CAP_ZOOM);
    check(!cfg_cursor_on() && shift() == 0 && lo() == dial(), "without: the band's own back", shift(), lo() - dial());
    for (int32_t hz : {500, -500, 10}) {
        const int32_t was = lo();

        check(step(hz) == 1 && lo() == was + hz && shift() == 0, "without: as off", lo() - was, hz);
    }
    cfg_hw_caps_set(HW_CAP_ZOOM | HW_CAP_IF_SHIFT);
}

static void own_shift() {
    /* the band's own, set by hand with Cursor off */
    start(7, 14200000, false, 1500);
    cfg_sm.p_wf_cursor.set(1);

    const int32_t at = lo();

    check(step(5000) == 0 && lo() == at && shift() == 6500, "own: from where it was", shift(), 6500);
    check(row(7, "if_shift") == 1500, "own: not written over", row(7, "if_shift"), 1500);
    check(step(100000) == 1 && shift() == 1500, "own: where the LO goes past the span", shift(), 1500);
    step(5000);
    sent = {lo()};
    cfg_sm.p_wf_cursor.set(0);
    check(shift() == 1500 && lo() == dial() - 1500 && sent.size() == 2, "off: back", shift(), 1500);

    /* the MFK with Cursor on: the LO under a dial that stays, nothing saved, the next step from there */
    cfg_sm.p_wf_cursor.set(1);

    const int32_t d = dial();

    cfg_sm.if_shift_set(-2000);
    check(dial() == d && lo() == d + 2000, "MFK: the LO moved, not the dial", lo(), d);
    check(row(7, "if_shift") == 1500, "MFK: not saved", row(7, "if_shift"), 1500);
    check(step(500) == 0 && lo() == d + 2000, "MFK: the next step from there", lo(), d + 2000);

    /* the next start of the radio */
    step(3000);
    cfg_sm.flush_all();

    auto sm = std::make_unique<SettingsManager>();

    sm->init_load(nullptr);
    check(sm->p_wf_cursor.get() == 1, "restart: Cursor still on", sm->p_wf_cursor.get(), 1);
    check(sm->p_band_if_shift.get() == 1500, "restart: the band's own IF shift", sm->p_band_if_shift.get(), 1500);
    check(sm->p_band_vfoa_freq.get() == dial(), "restart: the dial as left", sm->p_band_vfoa_freq.get(), dial());

    cfg_sm.p_wf_cursor.set(0);
    cfg_sm.if_shift_set(0);
    check(row(7, "if_shift") == 0, "off: the MFK saves", row(7, "if_shift"), 0);
}

static void band_edge() {
    /* 40m CW ends and 40m SSB begins at 7.040, each with its own IF shift */
    start(4, 7100000, false, 700);
    start(3, 7038000, false, -300);
    cfg_sm.p_wf_cursor.set(1);

    const int32_t at = lo();

    check(step(1000) == 0 && step(500) == 0 && dial() == 7039500, "edge: up to it", dial(), 7039500);
    check(step(1000) == 0 && lo() == at, "edge: over it, the LO stays", lo(), at);
    check(cfg_sm.current_band_id() == 4 && dial() == 7040500, "edge: the band switched", cfg_sm.current_band_id(), 4);
    check(step(500) == 0 && lo() == at, "edge: and on", lo(), at);
    check(row(3, "if_shift") == -300 && row(4, "if_shift") == 700, "edge: the bands' own", row(3, "if_shift"),
          row(4, "if_shift"));
    check(row(3, "vfoa_freq") == 7039500 && row(4, "vfoa_freq") == 7041000, "edge: the bands' frequencies",
          row(3, "vfoa_freq"), row(4, "vfoa_freq"));
    check(step(-2000) == 0 && lo() == at && cfg_sm.current_band_id() == 3, "edge: back over it", lo(), at);
    check(step(2000) == 0 && lo() == at, "edge: and up again", lo(), at);
    cfg_sm.p_wf_cursor.set(0);
    check(shift() == 700 && lo() == dial() - 700, "edge: off, this band's own", shift(), 700);
    cfg_sm.p_wf_cursor.set(1);

    /* over the edge and out of the span at once: this band's own */
    start(3, 7000000, false, -300);
    cfg_sm.p_wf_cursor.set(1);
    check(step(100000) == 1 && cfg_sm.current_band_id() == 4 && shift() == 700, "edge: out of the span", shift(), 700);

    /* a band with none saved: the last band's own, as without Cursor, not the cursor's */
    start(8, 18100000, false);
    sqlite3_exec(db, "DELETE FROM band_params WHERE bands_id = 9 AND name = 'if_shift'", nullptr, nullptr, nullptr);
    start(4, 7100000, false, 700);
    cfg_sm.p_wf_cursor.set(1);
    step(10000);
    cfg_sm.p_band_id.set(9);
    check(shift() == 700 && lo() == dial() - 700, "band key, none saved: the last band's own", shift(), 700);

    /* a band key: the band's own IF shift */
    cfg_sm.p_band_id.set(3);
    step(3000);
    cfg_sm.p_band_id.set(4);
    check(shift() == 700 && lo() == dial() - 700, "band key: the band's own", shift(), 700);
    check(row(3, "if_shift") == -300, "band key: the last band's own as it was", row(3, "if_shift"), -300);
}

/* Every other way to tune, and the dial while the radio transmits (freq_shift()): the LO moves with the frequency, as
 * without Cursor, and the line stays where it is on the picture */
static void not_the_dial() {
    start(7, 14200000, true);
    step(5000);

    const int32_t was = lo();

    cfg_sm.cp_fg_freq.set(14230000);
    check(shift() == 5000 && lo() == was + 25000, "CAT, a spot, a memory: the LO with it", lo() - was, shift());
    check(step(500) == 0 && shift() == 5500, "and the dial from there", shift(), 5500);

    /* the other VFO's frequency: nothing of the one in use */
    const int32_t at = lo();

    sent = {at};
    cfg_sm.cp_bg_freq.set(14300000);
    check(lo() == at && sent.size() == 1, "the other VFO", lo(), at);
    cfg_sm.vfo_toggle();
    check(dial() == 14300000 && shift() == 5500, "the other VFO in use", dial(), shift());
    check(step(-500) == 0 && shift() == 5000, "its dial", shift(), 5000);
    cfg_sm.vfo_toggle();
}

/* A mode with a narrower span, or the zoom turned in: screen_main.c's on_if_shift_zoom() asks for the line inside */
static void zoom_in() {
    start(7, 14200000, true);
    step(9000);

    const int32_t at = lo();

    cfg_sm.p_mode_zoom.set(4);
    cfg_cursor_fit();
    check(shift() == 9000 && lo() == at, "zoom 4: 9 kHz is inside", shift(), 9000);
    sent = {lo()};
    cfg_sm.p_mode_zoom.set(8);
    cfg_cursor_fit();
    check(shift() == 0 && lo() == dial() && sent.size() == 2, "zoom 8: the LO under the line", shift(), lo());
    cfg_sm.p_mode_zoom.set(1);
    cfg_cursor_fit();
    check(shift() == 0 && lo() == dial(), "zoom out: nothing", shift(), lo());

    start(7, 14200000, false, 9000);
    cfg_sm.p_mode_zoom.set(8);
    cfg_cursor_fit();
    check(shift() == 9000, "off: left to on_if_shift_zoom()", shift(), 9000);
    cfg_sm.if_shift_set(0);
}

/* Main dial follows mode: 20 m and 17 m, nothing between */
static bool span(int32_t hz, int, bool up, int32_t *first, int32_t *last, bool *covered) {
    const bool on20 = up ? hz <= 14350000 : hz < 18068000;

    *first = on20 ? 14000000 : 18068000;
    *last  = on20 ? 14350000 : 18168000;
    if (covered) *covered = true;
    return up ? hz <= *last : hz >= *first;
}

static int main_dial(int32_t hz) {
    sent = {lo()};
    check(cfg_main_dial(dial(), dial() + hz, abs(hz), true, span), "main dial: taken", dial(), hz);
    return (int)sent.size() - 1;
}

static void main_dial_follows_mode() {
    cfg_sm.p_dial_follow_mode.set(1);
    start(7, 14300000, true);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);

    const int32_t at = lo();

    check(main_dial(1000) == 0 && lo() == at && shift() == 1000, "main dial: the LO stays", lo(), at);
    cfg_sm.cp_fg_freq.set(14346000);
    for (int i = 0; i < 6 && main_dial(1000) == 0; i++) {
    }
    check(cfg_sm.current_band_id() == 8 && lo() == dial(), "main dial: to 17 m, the LO there", dial(), lo());
    cfg_sm.p_wf_cursor.set(0);

    const int32_t was = lo();

    check(main_dial(1000) == 1 && lo() == was + 1000, "main dial, off: the LO by the step", lo() - was, 1000);
    cfg_sm.p_dial_follow_mode.set(0);
}

/* ---- NFM on a base that leaves the receiver's 0 Hz in what it demodulates ---------------------------------------- */

#define V119 (HW_CAP_ZOOM | HW_CAP_IF_SHIFT | HW_CAP_FM_ZERO_HZ)     /* Xiegu's X6100 base from 1.1.9 on */
#define CB   204                                                       /* 27.415-27.645 MHz, #734's */

/* The shift there is, the LO with it, and the band's own as saved: 0 is not until there was another one */
static void nfm(const char *what, int32_t want, int own) {
    const int saved = row(cfg_sm.current_band_id(), "if_shift");

    check(shift() == want && lo() == dial() - want, what, shift(), want);
    check(saved == own || (saved == NONE && own == 0), "the band's own as saved", saved, own);
}

/* A band key and the band's own IF shift, set by hand in USB; then NFM */
static void nfm_start(int band, int32_t freq, int32_t own) {
    cfg_sm.p_wf_cursor.set(0);
    cfg_sm.p_band_id.set(band);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    start(band, freq, false, own);
    cfg_sm.cp_cur_mode.set(radio_mode_nfm);
}

static void nfm_values() {
    for (int32_t s = -40000; s <= 40000; s += 100) {
        const int32_t to = fm_shift(s);

        check(abs(to) >= FM_SHIFT_MIN && (s < 0) == (to < 0), "the shift: far enough, on its side", s, to);
        check(to == s || (abs(s) < FM_SHIFT_MIN && abs(to) == FM_SHIFT), "the shift: that one if it will do", s, to);
    }
    /* #734's radio: the rattle went at 7600 Hz with the 4 kHz filter. As far off for the widest one, 6 kHz */
    check(FM_SHIFT_MIN >= 7600 * 6000 / 4000, "the shift: past the widest filter's rattle", FM_SHIFT_MIN, 11400);
    /* The line and that filter on the screen at zoom 2, 25 kHz either side */
    check(FM_SHIFT + 6000 < 25000 && FM_SHIFT <= cursor_tune_room(2), "the shift: on the screen at zoom 2", FM_SHIFT, 0);
}

static void nfm_modes() {
    static const radio_mode_t modes[] = {radio_mode_lsb, radio_mode_lsb_dig, radio_mode_usb, radio_mode_usb_dig,
                                         radio_mode_cw,  radio_mode_cwr,     radio_mode_am};

    for (int32_t own : {0, 1500, -300, 11900, -12000, 15000}) {
        const int32_t in_fm = fm_shift(own);

        nfm_start(CB, 27500000, own);
        for (radio_mode_t mode : modes) {
            cfg_sm.cp_cur_mode.set(mode);
            nfm("not NFM: the band's own", own, own);
            sent = {lo()};
            cfg_sm.cp_cur_mode.set(radio_mode_nfm);
            nfm("NFM: off the dial", in_fm, own);
            check(sent.size() == (in_fm == own ? 1u : 2u), "NFM: the LO moved once", (long)sent.size(), in_fm);
        }

        /* the LO goes with the dial, a channel of any raster at a time */
        for (int32_t hz : {10, 500, 5000, 12500, 25000, -25000, -12500, -5000, -500, -10}) {
            const int32_t was = lo();

            check(step(hz) == 1 && lo() == was + hz && shift() == in_fm, "NFM: the LO by the step", lo() - was, hz);
        }
        cfg_sm.cp_cur_mode.set(radio_mode_usb);
        nfm("out of NFM: back", own, own);
    }

    /* the patched base and the X6200: as it was */
    for (uint32_t caps : {(uint32_t)(HW_CAP_ZOOM | HW_CAP_IF_SHIFT), (uint32_t)HW_CAP_ZOOM}) {
        cfg_hw_caps_set(caps);
        nfm_start(CB, 27500000, 0);
        nfm("another base: on the dial", 0, 0);
        cfg_sm.if_shift_set(1500);
        nfm("another base: a shift by hand, saved", 1500, 1500);
        cfg_sm.if_shift_set(0);
        cfg_sm.cp_cur_mode.set(radio_mode_usb);
    }
    cfg_hw_caps_set(V119);
}

static void nfm_bands_and_vfos() {
    /* 10 m in NFM with a shift of its own, CB in NFM with none, 20 m in USB */
    nfm_start(7, 14200000, 700);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    nfm_start(11, 29600000, -300);
    nfm_start(CB, 27500000, 0);

    cfg_sm.p_band_id.set(11);
    nfm("band key: 10 m, its side of the LO", -FM_SHIFT, -300);
    cfg_sm.p_band_id.set(7);
    check(cfg_sm.cp_cur_mode.get() != radio_mode_nfm, "band key: 20 m not in NFM", cfg_sm.cp_cur_mode.get(), 0);
    nfm("band key: 20 m, its own", 700, 700);
    cfg_sm.p_band_id.set(CB);
    nfm("band key: CB", FM_SHIFT, 0);

    /* a band with none saved: the last band's own, not NFM's */
    sqlite3_exec(db, "DELETE FROM band_params WHERE bands_id = 9 AND name = 'if_shift'", nullptr, nullptr, nullptr);
    cfg_sm.p_band_id.set(11);
    cfg_sm.p_band_id.set(9);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    check(shift() == -300 && row(9, "if_shift") == NONE, "band key, none saved: the last band's own", shift(), -300);

    /* the dial over a band's edge in NFM, 29.700 */
    cfg_sm.p_band_id.set(11);
    cfg_sm.cp_fg_freq.set(29695000);
    nfm("the band's edge: before it", -FM_SHIFT, -300);
    step(12500);
    check(lo() == dial() - shift() && (cfg_sm.cp_cur_mode.get() == radio_mode_nfm ? abs(shift()) == FM_SHIFT
                                                                                  : shift() == -300),
          "the band's edge: over it", shift(), cfg_sm.cp_cur_mode.get());

    /* VFO A in NFM, B in USB: the shift with the VFO in use */
    cfg_sm.p_band_id.set(CB);
    cfg_sm.cp_fg_freq.set(27500000);
    cfg_sm.vfo_toggle();
    cfg_sm.cp_fg_freq.set(27600000);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    nfm("the VFO key: B in USB", 0, 0);
    cfg_sm.vfo_toggle();
    check(cfg_sm.cp_cur_mode.get() == radio_mode_nfm && dial() == 27500000, "the VFO key: A", dial(), 27500000);
    nfm("the VFO key: A in NFM", FM_SHIFT, 0);
    cfg_sm.vfo_toggle();
    nfm("the VFO key: B again", 0, 0);
    cfg_sm.vfo_toggle();

    /* one of 700 on 20 m and the restart in NFM: the base says what it is a while after the settings are read */
    cfg_sm.p_band_id.set(7);
    cfg_sm.cp_cur_mode.set(radio_mode_nfm);
    nfm("20 m in NFM", FM_SHIFT, 700);
    cfg_sm.flush_all();

    auto sm = std::make_unique<SettingsManager>();

    sm->init_load(nullptr);
    check(sm->cp_cur_mode.get() == radio_mode_nfm && sm->p_band_if_shift.get() == 700, "restart: the band's own first",
          sm->p_band_if_shift.get(), 700);
    cfg_hw_caps_set(HW_CAP_ZOOM);
    nfm("the base not known yet", 700, 700);
    cfg_hw_caps_set(V119);
    nfm("and known", FM_SHIFT, 700);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    nfm("20 m out of NFM", 700, 700);
    cfg_sm.if_shift_set(0);
}

static void nfm_by_hand() {
    nfm_start(CB, 27500000, 1500);
    for (int32_t hand : {20000, 0, -13000, 5000}) {
        cfg_sm.if_shift_set(hand);
        nfm("NFM, by hand", hand, 1500);
        step(12500);
        step(-12500);
        nfm("NFM, by hand: the dial turned", hand, 1500);
        cfg_sm.cp_cur_mode.set(radio_mode_am);
        nfm("NFM, by hand: another mode", 1500, 1500);
        cfg_sm.cp_cur_mode.set(radio_mode_nfm);
        nfm("NFM, by hand: and back", FM_SHIFT, 1500);
    }
    cfg_sm.if_shift_set(20000);
    cfg_sm.p_band_id.set(11);
    cfg_sm.p_band_id.set(CB);
    nfm("NFM, by hand: a band key and back", FM_SHIFT, 1500);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    cfg_sm.if_shift_set(0);
}

/* As radio.c hears of split: the shift has to be gone by then, or the base would transmit on the other VFO with it */
static int32_t shift_at_split;

static void hear_split(Subject *, void *) {
    shift_at_split = shift();
}

static void nfm_split() {
    const Subscription split(cfg_sm.p_band_split.subscribe(hear_split, nullptr));

    nfm_start(CB, 27500000, 0);
    nfm("before split", FM_SHIFT, 0);
    shift_at_split = NONE;
    cfg_sm.p_band_split.set(1);
    nfm("split", 0, 0);
    check(shift_at_split == 0, "split: the shift gone when radio.c hears of it", shift_at_split, 0);
    step(12500);
    nfm("split: the dial turned", 0, 0);
    cfg_sm.if_shift_set(1500);
    nfm("split: a shift by hand, the band's", 1500, 1500);
    cfg_sm.if_shift_set(0);
    cfg_sm.p_band_split.set(0);
    nfm("split off", FM_SHIFT, 0);

    /* a repeater, 100 kHz down on 10 m */
    nfm_start(11, 29660000, 0);
    nfm("before a repeater's shift", FM_SHIFT, 0);
    shift_at_split = NONE;
    cfg_sm.tx_shift_set(-100000);
    nfm("a repeater's shift", 0, 0);
    check(shift_at_split == 0 && cfg_sm.p_band_vfob_freq.get() == 29560000, "a repeater's shift: radio.c",
          shift_at_split, cfg_sm.p_band_vfob_freq.get());
    step(-10000);
    nfm("a repeater's shift: the next one", 0, 0);
    cfg_sm.tx_shift_set(0);
    nfm("no repeater's shift", FM_SHIFT, 0);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
}

/* QO-100, NFM on its dial (the beacons are not, but a net may try): the RX converter on 28.5 MHz, the TX one on 6 m */
static void nfm_qo100() {
    nfm_start(11, 28700000, 0);
    cfg_sm.p_qo100_rx_if.set(28500000);
    cfg_sm.p_qo100_tx_if.set(28500000);
    cfg_sm.p_qo100.set(1);
    nfm("QO-100, one IF: transmits on the dial", FM_SHIFT, 0);
    cfg_sm.p_qo100_tx_if.set(50500000);
    nfm("QO-100, two IFs", 0, 0);
    step(500);
    nfm("QO-100, two IFs: the dial turned", 0, 0);
    cfg_sm.p_qo100.set(0);
    nfm("QO-100 off", FM_SHIFT, 0);
    cfg_sm.p_qo100.set(1);
    nfm("QO-100 on", 0, 0);
    cfg_sm.p_band_id.set(CB);
    cfg_sm.cp_fg_freq.set(27420000);
    cfg_sm.cp_cur_mode.set(radio_mode_nfm);
    nfm("QO-100, a dial off the satellite", FM_SHIFT, 0);
    step(150000);       /* 27.570 MHz: within 1 MHz of the transponder */
    nfm("QO-100, onto it", 0, 0);
    step(-150000);
    nfm("QO-100, off it again", FM_SHIFT, 0);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    cfg_sm.p_qo100.set(0);
}

static void nfm_cursor() {
    for (int32_t own : {0, -2000}) {
        for (int32_t zoom : {1, 2, 4, 8}) {
            nfm_start(CB, 27500000, own);
            cfg_sm.p_mode_zoom.set(zoom);
            cfg_sm.p_wf_cursor.set(1);
            nfm("Cursor on in NFM", fm_shift(own), own);
            for (int32_t hz : {100, -100, 500, -500, 2500, -2500, 12500, -12500, 30000, -30000, 10, -10}) {
                cfg_sm.cp_fg_freq.set(27530000);
                cfg_cursor_fit();
                for (int i = 0; i < 80 && dial() + hz > 27415000 && dial() + hz < 27645000; i++) {
                    const int32_t was = lo();
                    const int     n   = step(hz);

                    check(fm_shift_clear(shift()), "Cursor in NFM: never near the LO", shift(), hz);
                    check(abs(shift()) <= std::max(cursor_tune_room(zoom), (int32_t)FM_SHIFT), "Cursor in NFM: inside",
                          shift(), zoom);
                    check(n <= 1, "Cursor in NFM: the LO moved once at most", n, lo() - was);
                }
            }
            check(row(CB, "if_shift") == own, "Cursor in NFM: not saved", row(CB, "if_shift"), own);
            cfg_sm.p_wf_cursor.set(0);
            nfm("Cursor off in NFM: NFM's", fm_shift(own), own);
            cfg_sm.cp_cur_mode.set(radio_mode_usb);
            nfm("and out of it: the band's own", own, own);
        }
    }

    /* Into NFM with Cursor on: off the LO at once, and stays when it is far enough. Out of it: the cursor's */
    start(CB, 27500000, true);
    cfg_sm.p_mode_zoom.set(1);
    step(5000);
    cfg_sm.cp_cur_mode.set(radio_mode_nfm);
    nfm("Cursor, into NFM: 5 kHz off", FM_SHIFT, 0);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    step(20000 - shift());

    const int32_t at = lo();

    cfg_sm.cp_cur_mode.set(radio_mode_nfm);
    check(shift() == 20000 && lo() == at, "Cursor, into NFM: 20 kHz off, as it is", shift(), 20000);
    cfg_sm.p_wf_cursor.set(0);
    nfm("Cursor off", FM_SHIFT, 0);
    cfg_sm.cp_cur_mode.set(radio_mode_usb);
    nfm("the band's own", 0, 0);
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: cursor_dial_test <params.sql>\n");
        return 2;
    }
    std::ifstream     f(argv[1]);
    std::stringstream sql;

    sql << f.rdbuf();
    if (!f.good() || sqlite3_open(":memory:", &db) != SQLITE_OK ||
        sqlite3_exec(db, sql.str().c_str(), nullptr, nullptr, nullptr) != SQLITE_OK || !cfg_db_init(db)) {
        fprintf(stderr, "the database from %s: %s\n", argv[1], db ? sqlite3_errmsg(db) : "?");
        return 2;
    }
    cfg_api_init(nullptr);
    check(cfg_sm.p_wf_cursor.get() == 0, "a new radio: off", cfg_sm.p_wf_cursor.get(), 0);

    /* as radio.c hears of them */
    sent = {lo()};
    cfg_sm.p_band_vfoa_freq.subscribe(hear);
    cfg_sm.p_band_vfob_freq.subscribe(hear);
    cfg_sm.p_band_current_vfo.subscribe(hear);
    cfg_sm.p_band_if_shift.subscribe(hear);

    cfg_hw_caps_set(HW_CAP_ZOOM | HW_CAP_IF_SHIFT);
    off_as_today();
    inside_and_out();
    fine_steps();
    base_without();
    own_shift();
    band_edge();
    not_the_dial();
    zoom_in();
    main_dial_follows_mode();
    printf("cursor_dial: %d checks, %d failed\n", checks, fails);

    const int cursor = checks, cursor_fails = fails;

    cfg_hw_caps_set(V119);
    nfm_values();
    nfm_modes();
    nfm_bands_and_vfos();
    nfm_by_hand();
    nfm_split();
    nfm_qo100();
    nfm_cursor();
    printf("NFM's IF shift: %d checks, %d failed\n", checks - cursor, fails - cursor_fails);
    return fails ? EXIT_FAILURE : EXIT_SUCCESS;
}
