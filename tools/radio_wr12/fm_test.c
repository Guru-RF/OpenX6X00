/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * FM as radio.c gives it to the base (#727, #734), on both boards.
 *
 * NFM's IF shift, on Xiegu's X6100 base from 1.1.9 on: the settings lend it and take it away (tools/cursor_tune has which
 * and when; `lends` does it here, on the mode's change and before radio.c hears of that, as the settings manager), and
 * the base listens and transmits at its VFO's frequency plus that shift.
 * - In NFM the LO is 12.5 kHz below the dial and what the base listens on is the dial, at every step of it; the other VFO
 *   is on its own frequency too. Out of NFM both VFOs are as if it had never been there
 * - What it transmits on: the dial, and an app's TX frequency to the Hz
 * - An SWR scan started in NFM sweeps where it is asked to, the mode it changes to having taken the shift away
 *
 * The squelch, on a base with none for FM (no HW_CAP_FM_SQL: Xiegu's X6100 bases): src/fm_squelch.h alone, and the
 * receiver's volume at the base with it.
 * - SQL 12 is S3, 24 S5, 48 S9; closed after 200 ms below, 2 dB under it, open at one reading. SQL 0, any other mode:
 *   never. A mobile's flutter does not close it
 * - The receiver's volume alone: not the TX monitor, no write but where it opens or closes; VOL turned meanwhile is there
 *   when it opens, muted stays muted, and what the GUI plays through the base is heard
 * - SQL still goes to the base, for the other modes. A base that mutes FM itself is left to do it
 * Nothing is keyed but the SWR scan's carrier.
 */

#include <stdarg.h>
#include <stdio.h>

#include "cfg/fm_shift.h"
#include "fakes.h"
#include "fm_squelch.h"
#include "radio.h"

#define A       RADIO_VFO_A
#define B       RADIO_VFO_B
#define OTHER   28500000
#define S1      (-121.0f)

#ifdef BOARD_X6200
#define BOARD   "X6200"
#else
#define BOARD   "X6100"
#define DIAL    27415000
#endif

static int fails, checks;

static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    checks++;
    if (!ok && fails++ < 30) {
        printf("FAIL ");
        va_start(ap, fmt);
        vprintf(fmt, ap);
        va_end(ap);
        printf("\n");
    }
}

static void mode(radio_mode_t m) {
    cparam_i_set(cfg_cur_mode, m);
    gui_run();
}

#ifndef BOARD_X6200
/* ---- NFM's IF shift ---------------------------------------------------------------------------------------------- */

static bool lending;

static void lends(Subject *subj, void *ud) {
    (void)subj;
    (void)ud;
    if (lending) {
        set_i(cfg_band_if_shift, cparam_i_get(cfg_cur_mode) == radio_mode_nfm ? fm_shift(0) : 0);
    }
}

static void sent(const char *what, int32_t a, int32_t b, int32_t shift) {
    check(base.vfo[A] == a && base.vfo[B] == b && base.if_shift == shift,
          "%s: the base on %d and %d Hz, shift %d; %d and %d, %d wanted", what, (int)base.vfo[A], (int)base.vfo[B],
          (int)base.if_shift, (int)a, (int)b, (int)shift);
}

/* What the base listens on, and transmits on */
static int32_t on_hz(void) {
    return base.vfo[base.cur] + base.if_shift;
}

static void shift(void) {
    set_i(cfg_band_vfoa_freq, DIAL);
    set_i(cfg_band_vfob_freq, OTHER);
    gui_run();
    sent("USB", DIAL, OTHER, 0);

    mode(radio_mode_nfm);
    sent("NFM", DIAL - 12500, OTHER - 12500, 12500);
    for (int32_t f = DIAL; f <= DIAL + 200000; f += 5000) {
        int writes = base.vfo_writes;

        knob(f);
        gui_run();
        check(on_hz() == f && base.vfo[A] == f - 12500, "NFM, the knob: listens on %d, the LO on %d, %d the dial",
              (int)on_hz(), (int)base.vfo[A], (int)f);
        check(on_hz() == radio_tx_freq(), "NFM: transmits on %d, %d wanted", (int)on_hz(), (int)radio_tx_freq());
        check(base.vfo_writes == writes + (f != DIAL), "NFM, the knob: %d VFO writes", base.vfo_writes - writes);
    }
    knob(DIAL);
    gui_run();

    for (int32_t f = DIAL - 20000; f <= DIAL + 20000; f += 1250) {
        radio_set_tx_freq(f);
        check(on_hz() == f, "NFM, an app's TX frequency: on %d, %d wanted", (int)on_hz(), (int)f);
        radio_set_tx_freq(0);
        gui_run();
        sent("NFM, and its end", DIAL - 12500, OTHER - 12500, 12500);
    }

    set_i(cfg_band_current_vfo, B);
    gui_run();
    check(base.cur == B && on_hz() == OTHER, "NFM, the VFO key: listens on %d", (int)on_hz());
    set_i(cfg_band_current_vfo, A);
    gui_run();

    mode(radio_mode_usb);
    sent("USB again", DIAL, OTHER, 0);
    radio_set_tx_freq(DIAL + 1500);
    check(on_hz() == DIAL + 1500, "USB, an app's TX frequency: on %d", (int)on_hz());
    radio_set_tx_freq(0);
    gui_run();

    /* one saved with another base, on a base without an IF shift: nothing of it in what an app transmits on */
    caps.more = HW_CAP_ZOOM;
    set_i(cfg_band_if_shift, 1500);
    radio_set_tx_freq(DIAL + 1500);
    check(base.vfo[A] == DIAL + 1500, "no IF shift, an app's TX frequency: on %d", (int)base.vfo[A]);
    radio_set_tx_freq(0);
    set_i(cfg_band_if_shift, 0);
    gui_run();
}

static void swr_scan(void) {
    set_i(cfg_band_vfoa_freq, 28400000);
    set_i(cfg_band_vfob_freq, OTHER);
    mode(radio_mode_nfm);
    sent("the SWR scan: before it", 28400000 - 12500, OTHER - 12500, 12500);
    check(radio_start_swrscan(28000000) && base.swrscan, "the SWR scan: not started");
    check(cparam_i_get(cfg_cur_mode) == radio_mode_am && base.if_shift == 0 && on_hz() == 28000000,
          "the SWR scan: starts on %d, shift %d, 28000000 wanted", (int)on_hz(), (int)base.if_shift);
    radio_set_tx_freq(28010000);
    check(on_hz() == 28010000, "the SWR scan: its next step on %d", (int)on_hz());
    radio_stop_swrscan();
    radio_set_tx_freq(0);
    mode(radio_mode_nfm);
    sent("the SWR scan: after it", 28400000 - 12500, OTHER - 12500, 12500);
    mode(radio_mode_usb);
}
#endif

/* ---- The squelch ------------------------------------------------------------------------------------------------- */

static void squelch_alone(void) {
    for (int32_t sql = 0; sql <= 100; sql++) {
        float level = sql < 88 ? S1 + sql : -33.0f;     /* 1 dB a step from S1; S9+40 is the S-meter's end */

        check(fm_squelch_opens(sql) == level, "SQL %d opens at %.0f dBm", (int)sql, fm_squelch_opens(sql));
        for (int from = 0; from < 2; from++) {
            fm_squelch_t s = {0};
            uint64_t     t = 1000;

            for (int i = 0; from && i < 10; i++, t += 50) {
                fm_squelch_step(&s, sql, S1, t);
            }
            check(s.closed == (from && sql > 0), "SQL %d: closed %d on no signal", (int)sql, s.closed);
            for (int i = 0; i < 10; i++, t += 50) {
                fm_squelch_step(&s, sql, level - 1, t);
            }
            /* a dB under it: as it was, but at SQL 1, where that is the lowest reading there is */
            check(s.closed == ((from && sql > 0) || sql == 1), "SQL %d: closed %d a dB under", (int)sql, s.closed);
            check(!fm_squelch_step(&s, sql, level, t), "SQL %d: closed at its level", (int)sql);
        }
    }
    check(fm_squelch_opens(12) == -109 && fm_squelch_opens(24) == -97 && fm_squelch_opens(48) == -73, "S3, S5 and S9");

    /* 30 readings a second: closed at the first one 200 ms after the signal went, open at the first with one */
    fm_squelch_t s = {0};
    uint64_t     t = 5000, gone = 5000;

    for (; !fm_squelch_step(&s, 24, -115, t) && t < 6000; t += 33) {
    }
    check(t - gone >= 200 && t - gone < 233, "closed after %d ms", (int)(t - gone));
    check(!fm_squelch_step(&s, 24, -80, t += 33), "not open at the first reading");

    /* flutter: 150 ms under, one reading over it, for 10 s */
    for (int i = 0; i < 300; i++) {
        t += 33;
        check(!fm_squelch_step(&s, 24, i % 5 == 4 ? -90 : -115, t), "flutter: closed at reading %d", i);
    }
}

/* n readings of the S-meter, 33 ms apart */
static void readings(int n, float dbm) {
    while (n--) {
        clock_add(33);
        radio_fm_squelch(dbm);
    }
    gui_run();
}

/* The volumes at the base */
static void vol(const char *what, int32_t rx, int32_t moni) {
    check(base.rxvol == rx && base.moni == moni, "%s: the receiver at %d, the monitor at %d; %d and %d wanted", what,
          (int)base.rxvol, (int)base.moni, (int)rx, (int)moni);
}

/* A base that does not mute FM */
static void squelch(void) {
    set_i(cfg_volume, 20);
    set_i(cfg_moni, 30);
    set_i(cfg_squelch, 24);
    gui_run();
    check(base.sql == 24, "SQL at the base: %d", (int)base.sql);
    vol("USB", 20, 30);
    readings(30, S1);
    vol("USB, no signal: the base's own", 20, 30);

    mode(radio_mode_nfm);
    vol("NFM: open first", 20, 30);
    readings(30, S1);
    vol("NFM, no signal", 0, 30);
    readings(30, -98);
    vol("NFM, a dB under", 0, 30);
    readings(1, -97);
    vol("NFM, S5", 20, 30);
    readings(30, -98);
    vol("NFM, S5 less a dB", 20, 30);

    int writes = base.vol_writes;

    readings(1000, -80);
    check(base.vol_writes == writes, "NFM, open: %d writes at 1000 readings", base.vol_writes - writes);
    readings(30, S1);
    check(base.vol_writes == writes + 1, "NFM, closing: %d writes", base.vol_writes - writes);
    readings(1000, S1);
    check(base.vol_writes == writes + 1, "NFM, closed: %d writes at 1000 readings", base.vol_writes - writes - 1);

    /* turned while it is closed */
    set_i(cfg_volume, 25);
    set_i(cfg_moni, 40);
    vol("closed, VOL turned", 0, 40);
    readings(1, -80);
    vol("open, the VOL turned to", 25, 40);

    /* muted */
    readings(30, S1);
    radio_change_mute();
    vol("closed and muted", 0, 0);
    readings(1, -80);
    vol("open and muted", 0, 0);
    radio_change_mute();
    vol("open, no longer muted", 25, 40);
    radio_change_mute();
    readings(30, S1);
    radio_change_mute();
    vol("closed, no longer muted", 0, 40);

    /* a spoken line, a voice message: the base plays the GUI's audio, at the receiver's volume */
    radio_set_play_mode(AUDIO_PLAY_ON);
    vol("closed, the GUI plays", 25, 40);
    readings(30, S1);
    vol("closed, the GUI still plays", 25, 40);
    radio_set_play_mode(AUDIO_PLAY_OFF);
    vol("closed, played", 0, 40);

    /* SQL down to 0 and out of NFM: at once, not at the next reading */
    set_i(cfg_squelch, 0);
    vol("SQL 0", 25, 40);
    check(base.sql == 0, "SQL 0 at the base: %d", (int)base.sql);
    readings(30, S1);
    vol("SQL 0, no signal", 25, 40);
    set_i(cfg_squelch, 24);
    readings(30, S1);
    vol("SQL 24 again", 0, 40);
    mode(radio_mode_usb);
    vol("out of NFM", 25, 40);
    readings(30, S1);
    vol("out of NFM, no signal", 25, 40);
    mode(radio_mode_nfm);
    vol("NFM again: open first", 25, 40);
    set_i(cfg_squelch, 100);
    readings(30, -35);
    vol("SQL 100, all but the strongest", 0, 40);
    readings(1, -33);
    vol("SQL 100, the strongest", 25, 40);
    mode(radio_mode_usb);
}

/* A base that does: SQL to it, the volume left alone */
static void base_squelch(void) {
    caps.more |= HW_CAP_FM_SQL;
    set_i(cfg_volume, 20);
    set_i(cfg_moni, 30);
    set_i(cfg_squelch, 24);
    mode(radio_mode_nfm);

    int writes = base.vol_writes;

    readings(100, S1);
    readings(1, -80);
    readings(100, S1);
    check(base.sql == 24 && base.vol_writes == writes, "a base with FM's squelch: SQL %d, %d volume writes",
          (int)base.sql, base.vol_writes - writes);
    vol("a base with FM's squelch", 20, 30);
    caps.more &= ~HW_CAP_FM_SQL;
    mode(radio_mode_usb);
}

int main(void) {
    fake_cfg_init();
#ifndef BOARD_X6200
    caps.more = HW_CAP_ZOOM | HW_CAP_IF_SHIFT | HW_CAP_FM_ZERO_HZ;
    subject_subscribe((Subject *)cfg_cur_mode, lends, NULL);    /* before radio.c's */
#endif
    radio_init();
    radio_start();
    gui_run();

    squelch_alone();
    squelch();
    base_squelch();
#ifndef BOARD_X6200
    lending = true;
    shift();
    caps.more = HW_CAP_ZOOM | HW_CAP_IF_SHIFT | HW_CAP_FM_ZERO_HZ;
    swr_scan();
#endif

    check(base.violations == 0, "%d times not held where it must be, the first: %s", base.violations, base.first);
    check(!fake_errors, "the stand-ins asked for what the real ones could not do");
    printf("FM on the " BOARD ": %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
