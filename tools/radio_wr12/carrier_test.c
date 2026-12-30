/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * The carrier off the dial, for RTTY with its dial on the mark (#495), as radio.c gives it to the base, on both boards:
 * in USB and USB-D below the dial, in LSB and LSB-D above it, on the dial in the other modes, each VFO by its own mode;
 * the dial, the TX frequency and the power as they were. With the knob, the VFOs swapped, an IF shift, a transverter
 * and on the X6200 the WR12. An app's TX frequency has it too, and PTT in split: the VFO in use stays there until their
 * end. The tuner, whose carrier goes out there: refused where that is out of the bands, and stopped when it comes there.
 * Back on the dial nothing is left.
 */

#include <stdarg.h>
#include <stdio.h>

#include "fakes.h"
#include "radio.h"
#include "wr12.h"

#define A   RADIO_VFO_A
#define B   RADIO_VFO_B

/* RTTY's defaults, 800/450 with Reverse on: the mark's tone 575 Hz in USB, 1025 in LSB; and 2210/170 without it */
#define USB     (-575)
#define LSB     1025
#define USB_OLD (-2295)
#define LSB_OLD 2125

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

/* Where the base has its VFOs */
static void tuned(const char *what, int32_t a, int32_t b) {
    check(base.vfo[A] == a && base.vfo[B] == b, "%s: the base on %d and %d Hz, %d and %d wanted", what, (int)base.vfo[A],
          (int)base.vfo[B], (int)a, (int)b);
}

/* The setting on or off again, the VFOs on 7.080 and 14.080 MHz in USB, A in use */
static void fresh(int32_t usb, int32_t lsb) {
    set_i(cfg_band_vfoa_mode, radio_mode_usb);
    set_i(cfg_band_vfob_mode, radio_mode_usb);
    set_i(cfg_band_vfoa_freq, 7080000);
    set_i(cfg_band_vfob_freq, 14080000);
    radio_set_carrier_offset(usb, lsb);
    gui_run();
    clock_add(6000);    /* "No TX" is said again after 5 s */
    said_clear();
}

static void by_mode(void) {
    static const struct {
        radio_mode_t mode;
        int32_t      off;
    } modes[] = {
        {radio_mode_lsb, LSB}, {radio_mode_usb, USB},     {radio_mode_lsb_dig, LSB}, {radio_mode_cw, 0},
        {radio_mode_cwr, 0},   {radio_mode_usb_dig, USB}, {radio_mode_am, 0},        {radio_mode_nfm, 0},
    };
    int writes;

    fresh(0, 0);
    tuned("the setting off", 7080000, 14080000);
    fresh(USB, LSB);
    tuned("USB", 7080000 + USB, 14080000 + USB);
    check(cparam_i_get(cfg_fg_freq) == 7080000 && radio_tx_freq() == 7080000 && radio_key_freq() == 7080000,
          "the dial moved: %d, TX %d", (int)cparam_i_get(cfg_fg_freq), (int)radio_tx_freq());
    check(base.pwr == 5.0f && !base.ptt && !base.modem, "keyed, or the power at %.1f W", base.pwr);
    for (unsigned i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        set_i(cfg_band_vfoa_mode, modes[i].mode);
        tuned("A's mode changed", 7080000 + modes[i].off, 14080000 + USB);
        set_i(cfg_band_vfob_mode, modes[i].mode);
        tuned("and B's", 7080000 + modes[i].off, 14080000 + modes[i].off);
        set_i(cfg_band_vfob_mode, radio_mode_usb);
    }

    fresh(USB, LSB);
    knob(7081000);
    tuned("the knob", 7081000 + USB, 14080000 + USB);
    cfg_vfo_toggle();
    gui_run();
    check(base.cur == B, "the VFOs not swapped");
    knob(14081000);
    tuned("the VFOs swapped, the knob", 7081000 + USB, 14081000 + USB);
    radio_set_carrier_offset(USB_OLD, LSB_OLD);
    tuned("Center turned", 7081000 + USB_OLD, 14081000 + USB_OLD);
    cfg_vfo_toggle();
    gui_run();

    fresh(USB, LSB);
    writes = base.vfo_writes;
    radio_set_carrier_offset(USB, LSB);
    check(base.vfo_writes == writes, "the same again: written");
    set_i(cfg_band_if_shift, 1500);
    gui_run();
    tuned("an IF shift, the base's for both VFOs", 7080000 - 1500 + USB, 14080000 - 1500 + USB);
    set_i(cfg_band_if_shift, 0);
    gui_run();
    tuned("and none", 7080000 + USB, 14080000 + USB);

    set_i(cfg_transverter_0_from, 144000000);
    set_i(cfg_transverter_0_to, 146000000);
    set_i(cfg_transverter_0_shift, 116000000);
    knob(145500000);
    gui_run();
    tuned("a transverter", 29500000 + USB, 14080000 + USB);
    knob(7080000);
    set_i(cfg_transverter_0_shift, 0);
    gui_run();
}

/* An app's slot (radio_set_tx_freq): its own frequency, on the carrier as it was at its start until its end */
static void app_tx(bool split) {
    int32_t tx = split ? 14080300 : 7080300;

    fresh(USB, LSB);
    set_i(cfg_band_split, split);
    gui_run();
    radio_set_tx_freq(tx);
    tuned("an app's TX frequency", tx + USB, 14080000 + USB);
    radio_set_carrier_offset(USB_OLD, LSB_OLD);
    tuned("Center turned meanwhile", tx + USB, 14080000 + USB_OLD);
    set_i(cfg_band_vfoa_mode, radio_mode_lsb);
    tuned("the mode changed meanwhile", tx + USB, 14080000 + USB_OLD);
    radio_set_tx_freq(0);
    tuned("the slot over", 7080000 + LSB_OLD, 14080000 + USB_OLD);

    radio_set_tx_freq(tx);
    radio_set_carrier_offset(0, 0);
    tuned("the setting off meanwhile", tx + LSB_OLD, 14080000);
    radio_set_tx_freq(0);
    tuned("and the slot over", 7080000, 14080000);
    set_i(cfg_band_split, 0);
    gui_run();
}

/* The X6200's PTT in split has the VFO in use on the TX frequency; the X6100's base keys the other VFO itself */
static void ptt_split(void) {
#ifdef BOARD_X6200
    int32_t tx = 14080000 + USB;
#else
    int32_t tx = 7080000 + USB;
#endif

    fresh(USB, LSB);
    set_i(cfg_band_split, 1);
    gui_run();
    check(radio_set_ptt(true) && base.ptt, "split: PTT refused");
    tuned("split, PTT", tx, 14080000 + USB);
#ifdef BOARD_X6200
    set_i(cfg_band_vfob_freq, 14081000);
    tuned("split, B tuned under PTT", 14081000 + USB, 14081000 + USB);
    set_i(cfg_band_vfob_freq, 14080000);
    radio_set_carrier_offset(USB_OLD, LSB_OLD);
    tuned("split, Center turned under PTT", tx, 14080000 + USB_OLD);
    radio_set_ptt(false);
    tuned("split, PTT off", 7080000 + USB_OLD, 14080000 + USB_OLD);
#else
    radio_set_ptt(false);
    tuned("split, PTT off", 7080000 + USB, 14080000 + USB);
#endif
    set_i(cfg_band_split, 0);
    gui_run();
}

static bool tuner_on(void) {
    radio_state_t s = radio_get_state();

    return s == RADIO_ATU_START || s == RADIO_ATU_WAIT || s == RADIO_ATU_RUN;
}

/* The tuner's press, and the base's packets until its carrier is on */
static void tuner_runs(const char *what) {
    supply = (supply_t){.vbat = 83, .batcap = 80};
    radio_start_atu();
    base_packet();
    supply.tx = true;
    base_packet();
    check(radio_get_state() == RADIO_ATU_RUN, "%s: the tuner does not run (state %d)", what, (int)radio_get_state());
}

/* Its next packets after the stop */
static void tuner_stopped(const char *what, const char *why) {
    gui_run();
    check(said(why), "%s: \"%s\" not said", what, why);
    base_packet();
    supply.tx = false;
    base_packet();
    check(!tuner_on(), "%s: the tuner still on (state %d)", what, (int)radio_get_state());
    base_keys_itself(false);
    gui_run();
}

static void tuner(void) {
    fresh(USB, LSB);
    knob(7000500);
    gui_run();
    radio_start_atu();
    gui_run();
    check(!tuner_on() && said("No TX on 6.999 MHz"), "the dial on 7.0005 MHz, the carrier below 7: the tuner starts");
    radio_set_carrier_offset(0, 0);
    radio_start_atu();
    check(tuner_on(), "the same dial with the setting off: the tuner refused");
    base_keys_itself(false);

    fresh(USB, LSB);
    set_i(cfg_band_split, 1);
    set_i(cfg_band_vfob_freq, 14000500);
    gui_run();
    radio_start_atu();
    gui_run();
    check(!tuner_on() && said("No TX on 13.999 MHz"), "split, the other VFO's carrier below 14 MHz: the tuner starts");
    set_i(cfg_band_split, 0);
    gui_run();

    fresh(USB, LSB);
    knob(7001000);
    gui_run();
    tuner_runs("the carrier on 7.000425 MHz");
    radio_set_carrier_offset(USB - 10, LSB);
    gui_run();
    base_packet();
    check(radio_get_state() == RADIO_ATU_RUN, "Center turned, the carrier still in the band: the tuner stopped");
    radio_set_carrier_offset(USB_OLD, LSB_OLD);
    tuner_stopped("Center turned, the carrier below 7 MHz", "TX stopped on 6.998 MHz");

    fresh(USB, LSB);
    knob(7002000);
    gui_run();
    tuner_runs("the carrier on 7.001425 MHz");
    knob(7000500);
    tuner_stopped("the dial down to 7.0005 MHz", "TX stopped on 6.999 MHz");

    fresh(USB, LSB);
    set_i(cfg_band_vfoa_mode, radio_mode_lsb);
    knob(7000500);
    gui_run();
    tuner_runs("LSB, the carrier on 7.001525 MHz");
    set_i(cfg_band_vfoa_mode, radio_mode_usb);
    tuner_stopped("the mode to USB", "TX stopped on 6.999 MHz");
}

#ifdef BOARD_X6200
/* The base on the WR12's IF, the WR12 where the carrier is */
static void wr12(void) {
    fresh(USB, LSB);
    set_i(cfg_wr12, 1);
    wr12_found();
    gui_run();
    knob(145500000);
    gui_run();
    check(base.vfo[A] == WR12_IF_HZ && want.rx && want.hz == 145500000 + USB, "the WR12 on %d Hz, the base on %d",
          (int)want.hz, (int)base.vfo[A]);
    radio_set_carrier_offset(0, 0);
    check(base.vfo[A] == WR12_IF_HZ && want.rx && want.hz == 145500000, "the setting off: the WR12 on %d Hz", (int)want.hz);
    knob(7080000);
    gui_run();
    set_i(cfg_wr12, 0);
    gui_run();
    wr12_back_in();
    gui_run();
}
#endif

/* Off, in each mode: both VFOs on their own frequency again */
static void none_left(void) {
    for (int m = 0; m <= radio_mode_last; m++) {
        fresh(USB, LSB);
        set_i(cfg_band_vfoa_mode, m);
        set_i(cfg_band_vfob_mode, m);
        radio_set_carrier_offset(0, 0);
        tuned("off again", 7080000, 14080000);
        set_i(cfg_band_vfoa_mode, radio_mode_usb);
        set_i(cfg_band_vfob_mode, radio_mode_lsb);
        tuned("off, the modes changed", 7080000, 14080000);
    }
    check(base.pwr == 5.0f && !base.ptt && !base.modem, "keyed, or the power at %.1f W", base.pwr);
}

int main(void) {
    fake_cfg_init();
    radio_init();
    radio_start();
    gui_run();
    tuned("the start", 7074000, 14074000);

    by_mode();
    app_tx(false);
    app_tx(true);
    ptt_split();
    tuner();
#ifdef BOARD_X6200
    wr12();
#endif
    none_left();

    check(base.violations == 0, "%d times not held where it must be, the first: %s", base.violations, base.first);
    check(!fake_errors, "the stand-ins asked for what the real ones could not do");
    printf("The carrier off the dial: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
