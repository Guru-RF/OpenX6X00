/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * The waterfall's Cursor (#243) as radio.c gives it to the base, on the X6100: the settings move the IF shift with the
 * dial (tools/cursor_tune), and the base listens and transmits at its VFO's frequency plus that shift.
 * - Off: a step of the dial goes to the VFO in use alone, with an IF shift set by hand as without. The shift is the
 *   base's for both VFOs: the other one is on its own frequency too, and an app's TX frequency less the shift, from the
 *   moment it is set
 * - On, a step inside the span: the IF shift alone, the VFO in use not written again; a step out of it: the VFO once
 * - The other VFO, in split the one that transmits, on its own frequency at every step, and after the VFO key
 * - An app's TX frequency at any distance of the line from the LO, in split too, and the LO as it was after it
 * - Off again: both VFOs as if Cursor had never been on
 * Nothing is keyed: neither PTT, the modem nor the CW key go down in any of it.
 */

#include <stdarg.h>
#include <stdio.h>

#include "fakes.h"
#include "radio.h"

#define A       RADIO_VFO_A
#define B       RADIO_VFO_B
#define DIAL    14200000
#define OTHER   14250000

static int fails, checks;

static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    checks++;
    if (!ok) {
        fails++;
        printf("FAIL ");
        va_start(ap, fmt);
        vprintf(fmt, ap);
        va_end(ap);
        printf("\n");
    }
}

/* The base's VFO frequencies, the one in use its LO, and its IF shift; and nothing keyed */
static void sent(const char *what, int32_t a, int32_t b, int32_t shift) {
    check(base.vfo[A] == a && base.vfo[B] == b && base.if_shift == shift,
          "%s: the base on %d and %d Hz, shift %d; %d and %d, %d wanted", what, (int)base.vfo[A], (int)base.vfo[B],
          (int)base.if_shift, (int)a, (int)b, (int)shift);
    check(!base.ptt && !base.modem && !atomic_load(&base.key), "%s: keyed", what);
}

/* A setting's value first, its observers told by the settings manager's own, first in line, before the rest: the dial
 * and the shift as SettingsManager::dial_turn has them */
static void dial(int32_t freq, int32_t shift) {
    ParamInt *vfo = param_i_get(cfg_band_current_vfo) == A ? cfg_band_vfoa_freq : cfg_band_vfob_freq;

    set_quiet(vfo, freq);
    set_i(cfg_band_if_shift, shift);
    notify_now(vfo);
    gui_run();
}

/* The switch in Settings: turned off, the band's own IF shift is back before radio.c hears of it */
static void cursor(bool on, int32_t own) {
    set_quiet(cfg_wf_cursor, on);
    if (!on) {
        set_i(cfg_band_if_shift, own);
    }
    notify_now(cfg_wf_cursor);
    gui_run();
}

static void fresh(void) {
    cursor(false, 0);
    set_i(cfg_band_split, 0);
    set_i(cfg_band_current_vfo, A);
    set_i(cfg_band_vfoa_freq, DIAL);
    set_i(cfg_band_vfob_freq, OTHER);
    gui_run();
    sent("the start", DIAL, OTHER, 0);
}

static void off(void) {
    fresh();
    for (int32_t f = DIAL + 100; f <= DIAL + 1000; f += 100) {
        knob(f);
        gui_run();
        sent("off, the knob", f, OTHER, 0);
    }
    set_i(cfg_band_if_shift, 1500);
    gui_run();
    sent("off, an IF shift", DIAL + 1000 - 1500, OTHER - 1500, 1500);
    knob(DIAL);
    gui_run();
    sent("off, an IF shift and the knob", DIAL - 1500, OTHER - 1500, 1500);
    radio_set_tx_freq(DIAL + 300);
    sent("off, an IF shift and an app's TX frequency", DIAL + 300 - 1500, OTHER - 1500, 1500);
    radio_set_tx_freq(0);
    sent("off, and its end", DIAL - 1500, OTHER - 1500, 1500);
}

static void on(void) {
    fresh();
    cursor(true, 0);
    sent("on", DIAL, OTHER, 0);

    for (int32_t s = 500; s <= 39500; s += 500) {
        int writes = base.vfo_writes;

        dial(DIAL + s, s);
        sent("on, inside", DIAL, OTHER - s, s);
        check(base.vfo_writes == writes + 1, "on, inside: %d VFO writes, the other one's alone wanted",
              base.vfo_writes - writes);
    }
    dial(DIAL + 40000, 0);
    sent("on, out of the span", DIAL + 40000, OTHER, 0);
    dial(DIAL + 39500, -500);
    sent("on, and back", DIAL + 40000, OTHER + 500, -500);

    /* 10 Hz: the shift on its 100 Hz, the VFO by the rest */
    dial(DIAL + 39460, -500);
    sent("on, 40 Hz", DIAL + 39960, OTHER + 500, -500);
    dial(DIAL + 39440, -600);
    sent("on, and 20 more", DIAL + 40040, OTHER + 600, -600);

    /* CAT, a spot: the shift as it was, the LO with the dial */
    knob(DIAL);
    gui_run();
    sent("on, not the dial", DIAL + 600, OTHER + 600, -600);

    /* the VFO key: the other VFO listens on its own frequency from the first moment */
    set_i(cfg_band_current_vfo, B);
    gui_run();
    check(base.cur == B, "on, the VFO key: the VFO in use");
    sent("on, the VFO key", DIAL + 600, OTHER + 600, -600);
    dial(OTHER + 5000, 4400);
    sent("on, its dial", DIAL - 4400, OTHER + 600, 4400);

    /* RTTY with its dial on the mark (#495): the carrier beside the shift */
    set_i(cfg_band_current_vfo, A);
    radio_set_carrier_offset(-575, 1025);
    gui_run();
    sent("on, RTTY's carrier", DIAL - 4400 - 575, OTHER + 5000 - 4400 - 575, 4400);
    radio_set_carrier_offset(0, 0);

    cursor(false, 0);
    sent("off again", DIAL, OTHER + 5000, 0);
}

/* What the base transmits on: its VFO's frequency and its IF shift, the other VFO's in split */
static int32_t tx_hz(void) {
    return base.vfo[base.split ? !base.cur : base.cur] + base.if_shift;
}

static void tx(bool split) {
    int32_t app = (split ? OTHER : DIAL) + 300;

    fresh();
    set_i(cfg_band_split, split);
    cursor(true, 0);
    for (int32_t s = -39900; s <= 39900; s += 5700) {
        dial(DIAL, s);
        check(base.vfo[A] + base.if_shift == DIAL, "split %d, %d Hz off: listens on %d", split, (int)s,
              (int)(base.vfo[A] + base.if_shift));
        check(base.split == split && tx_hz() == radio_tx_freq(), "split %d, %d Hz off: the hand mic on %d, %d wanted",
              split, (int)s, (int)tx_hz(), (int)radio_tx_freq());
        radio_set_tx_freq(app);
        check(tx_hz() == app, "split %d, %d Hz off: an app on %d, %d wanted", split, (int)s, (int)tx_hz(), (int)app);
        radio_set_tx_freq(0);
        gui_run();
        sent("its end", DIAL - s, OTHER - s, s);
        check(base.split == split, "split %d: the bit back", split);
    }
}

/* A base without an IF shift, the setting brought in with a backup: the dial as ever */
static void without(void) {
    fresh();
    caps.told = 0;
    cursor(true, 0);
    knob(DIAL + 500);
    gui_run();
    sent("no IF shift, the knob", DIAL + 500, OTHER, 0);
    radio_set_tx_freq(DIAL + 300);
    sent("no IF shift, an app's TX frequency", DIAL + 300, OTHER, 0);
    radio_set_tx_freq(0);
    gui_run();
}

int main(void) {
    fake_cfg_init();
    caps.more = HW_CAP_ZOOM | HW_CAP_IF_SHIFT;
    radio_init();
    radio_start();
    gui_run();
    check(caps.told & HW_CAP_IF_SHIFT, "the base's IF shift not told to the settings");

    off();
    on();
    tx(false);
    tx(true);
    without();

    check(base.n_keyed == 0 && base.vfo_writes_keyed == 0, "a VFO moved with PTT or the modem down");
    check(base.violations == 0, "%d times not held where it must be, the first: %s", base.violations, base.first);
    check(!fake_errors, "the stand-ins asked for what the real ones could not do");
    printf("The waterfall's Cursor: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
