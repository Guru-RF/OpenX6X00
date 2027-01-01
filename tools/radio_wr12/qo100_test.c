/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * QO-100 (#394) on both boards: the screen and the log have the satellite's frequencies, the base and the WR12 the
 * converters' IFs. The issue's two setups: a DX Patrol Groundstation 2, 50.500 MHz both ways, and RX at 739 MHz with TX
 * at 51 MHz (UA0AOS), which the X6200 receives with a WR12 and the X6100 does not receive at all. The X6100's two IFs go
 * through its base's split. What the base transmits when the GUI keys it, when an app does and when it keys by itself
 * (the hand mic's PTT, VOX, the KEY jack); split, the VFOs swapped, the edges of the transponder; the power as set, 0 W
 * wherever the base would transmit into the RX converter (fakes.c looks after every write). Off, all as without it, the TX
 * shift too.
 * Nothing transmits: the base, the WR12, the screen and the settings are stand-ins (fakes.c).
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "adif.h"
#include "fakes.h"
#include "field/flog.h"
#include "qo100.h"
#include "radio.h"
#include "wr12.h"

#define A   RADIO_VFO_A
#define B   RADIO_VFO_B

#ifdef BOARD_X6200
#define X6200   1
void radio_thread_turn(void);   /* radio_thread.c */
#else
#define X6200   0
#endif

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

/* adif_read's band: no file is read here */
qso_log_band_t qso_log_freq_to_band(uint64_t freq_hz) {
    (void)freq_hz;
    return BAND_OTHER;
}

/* The GUI thread's jobs, then the dial a second without a move and the radio thread's turn at the X6200's open TX */
static void settle(void) {
    gui_run();
    clock_add(6000);    /* "No TX" is said again after 5 s */
#ifdef BOARD_X6200
    radio_thread_turn();
#endif
}

/* The VFOs on these frequencies in USB, A in use, no split; QO-100 on with these IFs, 0: off */
static void fresh(int32_t rx_if, int32_t tx_if, int32_t a, int32_t b) {
    set_i(cfg_band_split, 0);
    set_i(cfg_band_tx_shift, 0);
    set_i(cfg_band_current_vfo, A);
    set_i(cfg_band_vfoa_mode, radio_mode_usb);
    set_i(cfg_band_vfob_mode, radio_mode_usb);
    set_i(cfg_qo100_rx_if, rx_if ? rx_if : 50500000);
    set_i(cfg_qo100_tx_if, tx_if ? tx_if : 50500000);
    set_i(cfg_qo100, rx_if != 0);
    set_i(cfg_band_vfob_freq, b);
    knob(a);
    settle();
    said_clear();
}

/* ---- What the screen has: the two numbers and the VFO that transmits (freq_strip.c takes them from the same two) */

static void screen(const char *what, const char *down, const char *up, char tx) {
    radio_sat_t s  = {0};
    bool        on = radio_sat(&s);
    char        d[24], u[24];

    qo100_text(s.down, ".", d, sizeof(d));
    qo100_text(s.up, ".", u, sizeof(u));
    check(on, "%s: no satellite frequencies on the screen", what);
    check(!on || (!strcmp(d, down) && !strcmp(u, up) && s.tx_b == (tx == 'B')),
          "%s: the screen has %s down, %s up on VFO %c; %s, %s on %c wanted", what, d, u, "AB"[s.tx_b], down, up, tx);
}

/* ---- What the base has ---- */

/* The VFO its transmission goes out on: the one in use, on the X6100 in split the other one */
static int32_t base_tx(void) {
    return base.vfo[!X6200 && base.split ? !base.cur : base.cur];
}

static void tuned(const char *what, int32_t a, int32_t b, bool split) {
    check(base.vfo[A] == a && base.vfo[B] == b && base.split == split,
          "%s: the base on %d and %d Hz, split %d; %d, %d, %d wanted", what, (int)base.vfo[A], (int)base.vfo[B], base.split,
          (int)a, (int)b, split);
}

/* When it keys by itself, the hand mic's PTT, VOX or the KEY jack: hz at the power set; 0: held at 0 W */
static void own_key(const char *what, int32_t hz) {
    bool held = base.pwr == 0.0f && !base.vox && base.train;
    bool as_set = base.pwr == 5.0f && base.vox && !base.train;

    check(hz ? as_set && base_tx() == hz : held, "%s: the hand mic's PTT sends %d Hz at %.1f W (VOX %d, Train %d); %d Hz wanted",
          what, (int)base_tx(), base.pwr, base.vox, base.train, (int)hz);
}

/* The radio's PTT key, CAT and TCI: hz at the power set; 0: refused */
static void ptt(const char *what, int32_t hz) {
    bool on = radio_set_ptt(true);

    check(on == (hz != 0) && base.ptt == on, "%s: PTT %s", what, on ? "keyed" : "refused");
    check(!on || (base_tx() == hz && base.pwr == 5.0f), "%s: PTT sends %d Hz at %.1f W; %d Hz wanted", what,
          (int)base_tx(), base.pwr, (int)hz);
    radio_set_ptt(false);
    gui_run();
    check(!base.ptt, "%s: PTT left on", what);
}

/* An app's slot with its tone 1500 Hz up, as tx_player.c has it; hz: the dial's part of it, 0: refused */
static void slot(const char *what, int32_t hz) {
    radio_set_tx_freq(radio_tx_freq() + 1500);
    radio_set_modem(true);
    check(base.modem == (hz != 0), "%s: an app's slot %s", what, base.modem ? "keyed" : "refused");
    check(!base.modem || (base_tx() == hz + 1500 && base.pwr == 5.0f), "%s: an app sends %d Hz at %.1f W; %d Hz wanted",
          what, (int)base_tx(), base.pwr, (int)hz + 1500);
    radio_set_modem(false);
    radio_set_tx_freq(0);
    gui_run();
    check(!base.modem, "%s: the modem left on", what);
}

/* ---- The line in the log ---- */

static const field_station_t station = {.call = "PA3XYZ", .grid = "JO22"};

/* As field_adif_record writes it, from the frequencies radio_qso gives */
static void line_has(const char *what, const field_qso_t *q, const char *fields) {
    char rec[1024], want[256];

    field_adif_record(rec, sizeof(rec), q, &station);
    snprintf(want, sizeof(want), " %s <", fields);
    check(strstr(rec, want) != NULL, "%s: the log has\n     %s     and not %s", what, rec, fields);
    if (!q->sat[0]) {
        check(!strstr(rec, "_RX") && !strstr(rec, "SAT"), "%s: a satellite in the log:\n     %s", what, rec);
    }
}

/* A QSO by hand in SSB (dialog_field.c), and one of the FT8 app's with its tone 1500 Hz up (ft8_window.c, adif.c) */
static void logs(const char *what, const char *ssb, const char *ft8) {
    radio_qso_t      v = radio_qso(radio_tx_freq()), d = radio_qso(radio_tx_freq() + 1500);
    field_qso_t      q = {.t = 1798500000, .call = "DL1ABC", .mode = "SSB", .rst_s = "59", .rst_r = "57", .tx_pwr = 5.0f,
                          .freq_hz = v.tx_hz, .freq_rx_hz = v.rx_hz};
    qso_log_record_t r = {.time = 1798500000, .remote_call = "DL1ABC", .mode = MODE_FT8, .rsts = -6, .rstr = 2,
                          .tx_pwr = 5.0f, .freq_mhz = d.tx_hz / 1e6};

    snprintf(q.sat, sizeof(q.sat), "%s", v.sat);
    line_has(what, &q, ssb);
    qso_log_record_sat(&r, d.rx_hz, d.sat);
    q = adif_field_qso(&r);
    line_has(what, &q, ft8);
}

#define SAT     " <PROP_MODE:3>SAT <SAT_NAME:6>QO-100"

/* ---- The cases ---- */

/* Off, as it is until it is turned on: the dial, split and the TX shift as ever, on the IF's frequencies too */
static void off(void) {
    fresh(0, 0, 50745000, 50760000);
    check(!radio_sat(NULL) && !radio_sat_dial(10489745000), "off: the screen has the satellite");
    tuned("off", 50745000, 50760000, false);
    check(radio_tx_freq() == 50745000, "off: TX on %d Hz", (int)radio_tx_freq());
    own_key("off", 50745000);
    ptt("off", 50745000);
    slot("off", 50745000);
    logs("off", "<BAND:2>6m <FREQ:9>50.745000 <MODE:3>SSB", "<BAND:2>6m <FREQ:9>50.746500 <MODE:3>FT8");

    set_i(cfg_band_tx_shift, 15000);    /* its VFO follows on the settings' side: B where it is */
    set_i(cfg_band_split, 1);
    settle();
    check(!radio_sat(NULL) && radio_tx_freq() == 50760000, "off, TX shift +15 kHz: TX on %d Hz", (int)radio_tx_freq());
    tuned("off, TX shift", 50745000, 50760000, true);
    ptt("off, TX shift", 50760000);
    logs("off, TX shift", "<BAND:2>6m <FREQ:9>50.760000 <MODE:3>SSB", "<BAND:2>6m <FREQ:9>50.761500 <MODE:3>FT8");
}

/* The issue's first setup: 50.500 MHz both ways, dial 50.745 */
static void groundstation(void) {
    fresh(50500000, 50500000, 50745000, 50760000);
    screen("50.745 MHz", "10489.745.000", "2400.245.000", 'A');
    tuned("50.745 MHz", 50745000, 50760000, false);
    check(cparam_i_get(cfg_fg_freq) == 50745000 && radio_tx_freq() == 50745000, "50.745 MHz: the dial %d, TX %d Hz",
          (int)cparam_i_get(cfg_fg_freq), (int)radio_tx_freq());
    check(!radio_sat_no(), "50.500 MHz: \"%s\"", radio_sat_no());
    own_key("50.745 MHz", 50745000);
    ptt("50.745 MHz", 50745000);
    slot("50.745 MHz", 50745000);
    logs("50.745 MHz", "<BAND:4>13cm <FREQ:11>2400.245000 <BAND_RX:3>3cm <FREQ_RX:12>10489.745000" SAT " <MODE:3>SSB",
         "<BAND:4>13cm <FREQ:11>2400.246500 <BAND_RX:3>3cm <FREQ_RX:12>10489.746500" SAT " <MODE:3>FT8");

    /* Split, both VFOs on the satellite, and swapped */
    set_i(cfg_band_split, 1);
    settle();
    screen("split", "10489.745.000", "2400.260.000", 'B');
    tuned("split", 50745000, 50760000, true);
    ptt("split", 50760000);
    slot("split", 50760000);
    logs("split", "<BAND:4>13cm <FREQ:11>2400.260000 <BAND_RX:3>3cm <FREQ_RX:12>10489.745000" SAT " <MODE:3>SSB",
         "<BAND:4>13cm <FREQ:11>2400.261500 <BAND_RX:3>3cm <FREQ_RX:12>10489.746500" SAT " <MODE:3>FT8");
    cfg_vfo_toggle();
    settle();
    screen("split, VFO B in use", "10489.760.000", "2400.245.000", 'A');
    ptt("split, VFO B in use", 50745000);
    set_i(cfg_band_split, 0);
    settle();
    screen("VFO B in use", "10489.760.000", "2400.260.000", 'B');

    /* The band's TX shift still works, on the IF */
    fresh(50500000, 50500000, 50745000, 50745700);
    set_i(cfg_band_tx_shift, 700);
    set_i(cfg_band_split, 1);
    settle();
    screen("TX shift +700 Hz", "10489.745.000", "2400.245.700", 'B');
    ptt("TX shift +700 Hz", 50745700);

    /* The LNB 7.35 kHz off: set in the RX IF, the uplink where the operator hears it */
    fresh(50507350, 50500000, 50752350, 50760000);
    screen("the LNB off", "10489.745.000", "2400.245.000", 'A');
    check(radio_tx_freq() == 50745000, "the LNB off: TX on %d Hz", (int)radio_tx_freq());
    ptt("the LNB off", 50745000);

    /* No carrier up by accident */
    fresh(50500000, 50500000, 50745000, 50760000);
    radio_start_atu();
    check(radio_get_state() == RADIO_RX && said("No tuner on QO-100"), "the tuner on the satellite: started, or no word");
    check(!radio_start_swrscan(50745000) && said("No SWR scan on QO-100"), "the SWR scan on the satellite: started, or no word");
}

/* Off the transponder nothing goes up, whoever keys; away from the satellite the radio is as without it */
static void edges(void) {
    static const struct {
        int32_t     dial, tx;
        const char *down, *up;
    } at[] = {
        {50500000, 50500000, "10489.500.000", "2400.000.000"}, {51000000, 51000000, "10490.000.000", "2400.500.000"},
        {50499990, 0, "10489.499.990", "2399.999.990"},        {51000010, 0, "10490.000.010", "2400.500.010"},
        {50000000, 0, "10489.000.000", "2399.500.000"},        {52000000, 0, "10491.000.000", "2401.500.000"},
    };

    for (unsigned i = 0; i < sizeof(at) / sizeof(at[0]); i++) {
        fresh(50500000, 50500000, at[i].dial, 50760000);
        screen(at[i].down, at[i].down, at[i].up, 'A');
        check(radio_tx_freq() == at[i].tx, "%s: TX on %d Hz, %d wanted", at[i].down, (int)radio_tx_freq(), (int)at[i].tx);
        own_key(at[i].down, at[i].tx);
        ptt(at[i].down, at[i].tx);
        slot(at[i].down, at[i].tx);
    }
    fresh(50500000, 50500000, 50400000, 50760000);
    ptt("below the transponder", 0);
    check(said("No TX on 2399.900 MHz") && said("QO-100: 2400.000-2400.500 MHz"), "below the transponder: no word why");
    logs("below the transponder", "<BAND:4>13cm <FREQ:11>2399.900000 <BAND_RX:3>3cm <FREQ_RX:12>10489.400000" SAT " <MODE:3>SSB",
         "<BAND:4>13cm <FREQ:11>2399.900000 <BAND_RX:3>3cm <FREQ_RX:12>10489.400000" SAT " <MODE:3>FT8");
    set_i(cfg_band_split, 1);   /* it listens off the transponder and transmits on it */
    settle();
    screen("the beacon below, TX on the transponder", "10489.400.000", "2400.260.000", 'B');
    ptt("the beacon below, TX on the transponder", 50760000);
    set_i(cfg_band_vfob_freq, 14074000);
    settle();
    ptt("split to another band", 0);

    static const int32_t away[] = {14074000, 7074000, 53000000, 28500000};

    for (unsigned i = 0; i < sizeof(away) / sizeof(away[0]); i++) {
        fresh(50500000, 50500000, away[i], 50760000);
        check(!radio_sat(NULL) && radio_tx_freq() == away[i], "%d Hz: on the satellite, or TX on %d", (int)away[i],
              (int)radio_tx_freq());
        own_key("away from it", away[i]);
        ptt("away from it", away[i]);
    }
}

static void typed_app(double v, int32_t hz) {
    check(radio_typed_dial(v) == hz, "%.3f typed in an app: %d Hz, %d wanted", v, (int)radio_typed_dial(v), (int)hz);
}

/* Typed in, up or down: the dial it goes to. In an app (FT8, JS8) kHz, or MHz under 100, the satellite's in either; and
 * a dial as the apps, the spots and the loggers have it */
static void typed(void) {
    fresh(50500000, 28500000, 14074000, 7074000);
    check(radio_sat_dial(10489745000) == 50745000 && radio_sat_dial(2400245000) == 50745000, "10489.745 and 2400.245 typed: %d, %d Hz",
          (int)radio_sat_dial(10489745000), (int)radio_sat_dial(2400245000));
    check(!radio_sat_dial(50745000) && !radio_sat_dial(10492000000) && !radio_sat_dial(2390000000),
          "a frequency not on the satellite taken for one");
    typed_app(10489.54, 50540000);
    typed_app(10489540, 50540000);
    typed_app(2400.04, 50540000);
    typed_app(14074, 14074000);
    typed_app(14.074, 14074000);
    typed_app(7078.5, 7078500);
    typed_app(0, 0);
    typed_app(-7, 0);
    typed_app(3000000, 0);      /* 3 GHz: no dial for it */
    typed_app(1e300, 0);
    check(radio_shown_hz(50745000) == 10489745000 && radio_shown_hz(14074000) == 14074000, "50.745 and 14.074 MHz shown as %lld, %lld",
          (long long)radio_shown_hz(50745000), (long long)radio_shown_hz(14074000));
    set_i(cfg_qo100, 0);
    typed_app(10489.54, 10489540);      /* kHz, a dial on 30 m */
    check(radio_shown_hz(50745000) == 50745000, "off: 50.745 MHz shown as %lld", (long long)radio_shown_hz(50745000));
}

/* QO-100 off, these IFs set, the dial on 20 m; then sat_hz typed in the frequency box (freq_entry.c). Nothing keys here */
static void typed_off(int32_t rx_if, int32_t tx_if, int64_t sat_hz, int32_t dial) {
    fresh(rx_if, tx_if, 14074000, 7074000);
    set_i(cfg_qo100, 0);
    settle();

    bool on = radio_sat_start(sat_hz);

    check(on == (dial != 0) && param_i_get(cfg_qo100) == on, "off, %lld Hz typed: QO-100 %s", (long long)sat_hz,
          param_i_get(cfg_qo100) ? "on" : "off");
    check(radio_sat_dial(sat_hz) == dial, "off, %lld Hz typed: the dial %d, %d Hz wanted", (long long)sat_hz,
          (int)radio_sat_dial(sat_hz), (int)dial);
    settle();
    tuned("off, a frequency typed", 14074000, 7074000, false);  /* it tunes nothing by itself */
    if (on) {
        knob(dial);
        settle();
    }
}

/* Off, a satellite frequency turns it on with the IFs as they are set: 50.500 both ways (the defaults), one for each
 * way, an LNB that is off. No other frequency does, nor one that the radio would not receive on its IF */
static void starts(void) {
    static const int64_t other[] = {14100000, 50745000, 145500000, 739700000, 2390000000, 10480000000, 10492000000};

    for (unsigned i = 0; i < sizeof(other) / sizeof(other[0]); i++) {
        typed_off(50500000, 50500000, other[i], 0);
    }
    typed_off(739500000, 51000000, 10489700000, 0);
    typed_off(50500000, 50500000, 2400200000, 50700000);
    screen("2400.2 typed", "10489.700.000", "2400.200.000", 'A');
    tuned("2400.2 typed", 50700000, 7074000, false);
    check(radio_tx_freq() == 50700000, "2400.2 typed: TX on %d Hz", (int)radio_tx_freq());
    check(!radio_sat_start(10489700000) && param_i_get(cfg_qo100), "typed with it on: turned on again, or off");
    typed_off(50500000, 50500000, 10489700000, 50700000);
    screen("10489.7 typed", "10489.700.000", "2400.200.000", 'A');
    typed_off(50500000, 28500000, 2400200000, 50700000);
    screen("2400.2 typed, TX on 28.500 MHz", "10489.700.000", "2400.200.000", 'A');
    tuned("2400.2 typed, TX on 28.500 MHz", 50700000, X6200 ? 7074000 : 28700000, !X6200);
    check(radio_tx_freq() == 28700000, "2400.2 typed, TX on 28.500 MHz: TX on %d Hz", (int)radio_tx_freq());
    typed_off(50507350, 50500000, 10489700000, 50707350);
    screen("10489.7 typed, the LNB off", "10489.700.000", "2400.200.000", 'A');
}

#ifdef BOARD_X6200

/* The X6200 keys the dial in split unless PTT or an app has moved it to the other VFO's frequency. */
static void split_dial(void) {
    fresh(50500000, 50500000, 50450000, 50600000);
    set_i(cfg_band_split, 1);
    settle();
    screen("split below", "10489.450.000", "2400.100.000", 'B');
    own_key("split below", 0);
    int32_t f;
    check(radio_key_refused(&f) && f == 50450000, "split below: dial not refused");
    check(!radio_set_morse_key(true) && !base.key && said("No TX on 2399.950 MHz"), "split below: CW or wrong reason");
    radio_set_morse_key(false);
    ptt("split below", 50600000);
    own_key("after PTT", 0);
    slot("split below", 50600000);
    own_key("after a slot", 0);
    tuned("split below", 50450000, 50600000, true);

    knob(51000000);
    settle();
    own_key("split at upper edge", 51000000);
    check(radio_set_morse_key(true) && base.key, "split at upper edge: CW refused");
    radio_set_morse_key(false);
    knob(51000010);
    settle();
    own_key("split above", 0);
    check(!radio_set_morse_key(true) && !base.key, "split above: CW keyed");
    radio_set_morse_key(false);
}

/* The base on the WR12's IF and the WR12 out of its bypass on hz, nothing keyed */
static void receives(const char *what, int32_t hz) {
    if (want.rx) {
        wr12_went_out();
        gui_run();
    }
    check(base.vfo[base.cur] == WR12_IF_HZ && want.rx && want.hz == hz, "%s: the base on %d Hz, the WR12 %s %d Hz; %d wanted",
          what, (int)base.vfo[base.cur], want.rx ? "out on" : "in its bypass, last", (int)want.hz, (int)hz);
    own_key(what, 0);
}

/* The issue's second setup on the X6200: RX 739.500 MHz through the WR12, TX 51.000. The WR12 in its bypass for what the
 * GUI keys; what the base keys by itself is held, it would send the dial's IF */
static void cross_band(void) {
    int n;

    fresh(739500000, 51000000, 739745000, 739760000);
    check(radio_sat_no() && !strcmp(radio_sat_no(), "X6200 needs WR12 on HOST for it"), "WR12 on HOST off: \"%s\"",
          radio_sat_no() ? radio_sat_no() : "");
    set_i(cfg_wr12, 1);
    wr12_found();
    settle();
    check(!radio_sat_no(), "WR12 on HOST on: \"%s\"", radio_sat_no());
    screen("739.745 MHz", "10489.745.000", "2400.245.000", 'A');
    receives("739.745 MHz", 739745000);
    check(radio_tx_freq() == 51245000, "739.745 MHz: TX on %d Hz", (int)radio_tx_freq());
    logs("739.745 MHz", "<BAND:4>13cm <FREQ:11>2400.245000 <BAND_RX:3>3cm <FREQ_RX:12>10489.745000" SAT " <MODE:3>SSB",
         "<BAND:4>13cm <FREQ:11>2400.246500 <BAND_RX:3>3cm <FREQ_RX:12>10489.746500" SAT " <MODE:3>FT8");

    wr12_looks = 3;
    ptt("739.745 MHz", 51245000);
    receives("739.745 MHz, after PTT", 739745000);
    slot("739.745 MHz", 51245000);
    receives("739.745 MHz, after a slot", 739745000);
    check(base.open_tx == 0, "the base's own TX outside its band table left open");

    /* The knob under PTT: the TX goes along, the WR12 stays in its bypass */
    radio_set_ptt(true);
    n = want.n;
    knob(739746000);
    gui_run();
    check(base.ptt && base_tx() == 51246000 && !want.rx && base.pwr == 5.0f, "the knob under PTT: %d Hz, the WR12 asked %s", (int)base_tx(),
          want.n == n ? "nothing" : want.rx ? "out" : "in");
    radio_set_ptt(false);
    gui_run();
    receives("the knob under PTT, after it", 739746000);

    /* Off the transponder under PTT: stopped, as any band's edge */
    radio_set_ptt(true);
    knob(739400000);
    gui_run();
    check(!base.ptt && said("TX stopped on 2399.900 MHz"), "off the transponder under PTT: still keyed, or no word");
    receives("off the transponder", 739400000);
    ptt("off the transponder", 0);
    knob(739745000);
    gui_run();

    /* Split, both VFOs on the RX IF */
    set_i(cfg_band_split, 1);
    settle();
    screen("739.745 MHz, split", "10489.745.000", "2400.260.000", 'B');
    receives("739.745 MHz, split", 739745000);
    ptt("739.745 MHz, split", 51260000);
    receives("739.745 MHz, split, after PTT", 739745000);
    slot("739.745 MHz, split", 51260000);
    receives("739.745 MHz, split, after a slot", 739745000);
    cfg_vfo_toggle();
    settle();
    screen("739.760 MHz, VFO B in use, split", "10489.760.000", "2400.245.000", 'A');
    receives("739.760 MHz, VFO B in use, split", 739760000);
    ptt("739.760 MHz, VFO B in use, split", 51245000);
    receives("739.760 MHz, VFO B in use, split, after PTT", 739760000);
    cfg_vfo_toggle();
    set_i(cfg_band_split, 0);
    settle();
    receives("739.745 MHz again", 739745000);

    /* A key press the base takes by itself, the GUI's CW key: refused, with the reason */
    said_clear();
    clock_add(6000);
    radio_set_morse_key(true);
    check(!base.key && said("No TX: QO-100 with two IFs") && said("Use the radio's PTT key"), "the CW key: keyed, or no word");
    radio_set_morse_key(false);

    /* A WR12 that does not answer: no TX, and the radio listens on */
    wr12_looks = -1;
    ptt("the WR12 not answering", 0);
    slot("the WR12 not answering", 0);
    wr12_back_in();
    gui_run();
    receives("the WR12 not answering, after it", 739745000);
    wr12_looks = 0;
    ptt("the WR12 answers again", 51245000);
    receives("the WR12 answers again, after PTT", 739745000);

    /* To HF and back, QO-100 off on the satellite */
    knob(14074000);
    settle();
    check(!radio_sat(NULL) && !want.rx, "14.074 MHz: on the satellite, or the WR12 out");
    wr12_tx_block();    /* it answers */
    settle();
    tuned("14.074 MHz", 14074000, 739760000, false);
    own_key("14.074 MHz", 14074000);
    ptt("14.074 MHz", 14074000);
    knob(739745000);
    settle();
    receives("739.745 MHz from HF", 739745000);
    set_i(cfg_qo100, 0);
    settle();
    check(!radio_sat(NULL) && radio_tx_freq() == 739745000, "off on 739.745 MHz: TX on %d Hz", (int)radio_tx_freq());
    ptt("off on 739.745 MHz: receive only", 0);
    knob(14074000);
    settle();
    wr12_tx_block();
    settle();
    set_i(cfg_wr12, 0);
    settle();
    own_key("the WR12 off, 14.074 MHz", 14074000);
}

/* RX 50.500 MHz, TX 28.500: no WR12 in it. The base's own keys held, they would send the RX converter's IF */
static void two_ifs(void) {
    fresh(50500000, 28500000, 50745000, 50760000);
    screen("TX on 28.500 MHz", "10489.745.000", "2400.245.000", 'A');
    tuned("TX on 28.500 MHz", 50745000, 50760000, false);
    own_key("TX on 28.500 MHz", 0);
    ptt("TX on 28.500 MHz", 28745000);
    tuned("TX on 28.500 MHz, after PTT", 50745000, 50760000, false);
    own_key("TX on 28.500 MHz, after PTT", 0);
    slot("TX on 28.500 MHz", 28745000);
    own_key("TX on 28.500 MHz, after a slot", 0);
    set_i(cfg_band_split, 1);
    settle();
    own_key("TX on 28.500 MHz, split", 0);
    ptt("TX on 28.500 MHz, split", 28760000);
    set_i(cfg_band_split, 0);
    knob(14074000);
    settle();
    own_key("TX on 28.500 MHz, the dial on 14.074", 14074000);

    fresh(50500000, 739500000, 50745000, 50760000);
    check(radio_sat_no() && !strcmp(radio_sat_no(), "X6200 transmits only to 55 MHz"), "TX 739.500 MHz: \"%s\"",
          radio_sat_no() ? radio_sat_no() : "");
    check(radio_tx_freq() == 0, "TX 739.500 MHz: TX on %d Hz", (int)radio_tx_freq());
    own_key("TX 739.500 MHz", 0);
    ptt("TX 739.500 MHz", 0);
    slot("TX 739.500 MHz", 0);
    check(base.vfo[A] < 55000000 && base.vfo[B] < 55000000, "739 MHz at the base: %d, %d Hz", (int)base.vfo[A], (int)base.vfo[B]);
}

#else

static void slot_shift(void) {
    caps.more |= HW_CAP_IF_SHIFT;
    fresh(50500000, 28500000, 50700000, 14074000);
    radio_set_tx_freq(radio_tx_freq() + 1500);
    radio_set_modem(true);
    set_i(cfg_band_if_shift, 5000);
    check(base.modem && base.pwr == 5.0f && base_tx() + base.if_shift == 28701500,
          "IF shift moved the slot to %d Hz", (int)(base_tx() + base.if_shift));
    radio_set_tx_freq(radio_tx_freq() + 1500);
    check(base_tx() + base.if_shift == 28701500, "resending the tone used the pending shift");
    set_i(cfg_band_if_shift, -2000);
    check(base.modem && base_tx() + base.if_shift == 28701500, "second IF shift moved the slot");
    radio_set_modem(false);
    radio_set_tx_freq(0);
    settle();
    check(base.if_shift == -2000, "last IF shift lost after the slot");
    tuned("after shifting during a slot", 50702000, 28702000, true);

    set_i(cfg_band_vfob_freq, 50760000);
    cfg_vfo_toggle();
    settle();
    set_quiet(cfg_band_if_shift, 0);
    radio_set_modem(true);
    notify_now(cfg_band_if_shift);
    check(base.modem && base_tx() + base.if_shift == 28760000, "clearing IF shift moved the modem on B");
    radio_set_modem(false);
    settle();
    check(!base.if_shift, "IF shift still on after the modem stopped");
    tuned("after clearing the shift on B", 28760000, 50760000, true);
    caps.more &= ~HW_CAP_IF_SHIFT;
}

/* The issue's second setup on the X6100: it does not receive 739 MHz, and says so; the base never gets such an IF */
static void cross_band(void) {
    fresh(739500000, 51000000, 50745000, 50760000);
    check(radio_sat_no() && !strcmp(radio_sat_no(), "X6100 receives only to 55 MHz"), "739.500 MHz: \"%s\"",
          radio_sat_no() ? radio_sat_no() : "");
    check(!radio_sat(NULL) && !radio_check_freq(739745000), "739.745 MHz taken on the X6100");
    tuned("an RX IF it does not receive", 50745000, 50760000, false);
    ptt("an RX IF it does not receive: 6 m as ever", 50745000);
    fresh(50500000, 739500000, 50745000, 50760000);
    check(radio_sat_no() && !strcmp(radio_sat_no(), "X6100 transmits only to 55 MHz"), "TX 739.500 MHz: \"%s\"",
          radio_sat_no() ? radio_sat_no() : "");
    check(radio_tx_freq() == 0, "TX 739.500 MHz: TX on %d Hz", (int)radio_tx_freq());
    own_key("TX 739.500 MHz", 0);
    ptt("TX 739.500 MHz", 0);
    slot("TX 739.500 MHz", 0);
    check(base.vfo[A] < 55000000 && base.vfo[B] < 55000000, "739 MHz at the base: %d, %d Hz", (int)base.vfo[A], (int)base.vfo[B]);
}

/* RX 50.500 MHz, TX 28.500: the base's split has the TX IF on the other VFO, for what it keys by itself too */
static void two_ifs(void) {
    fresh(50500000, 28500000, 50745000, 14074000);
    screen("TX on 28.500 MHz", "10489.745.000", "2400.245.000", 'A');
    tuned("TX on 28.500 MHz", 50745000, 28745000, true);
    own_key("TX on 28.500 MHz", 28745000);
    ptt("TX on 28.500 MHz", 28745000);
    slot("TX on 28.500 MHz", 28745000);
    tuned("TX on 28.500 MHz, after a slot", 50745000, 28745000, true);
    logs("TX on 28.500 MHz", "<BAND:4>13cm <FREQ:11>2400.245000 <BAND_RX:3>3cm <FREQ_RX:12>10489.745000" SAT " <MODE:3>SSB",
         "<BAND:4>13cm <FREQ:11>2400.246500 <BAND_RX:3>3cm <FREQ_RX:12>10489.746500" SAT " <MODE:3>FT8");
    knob(50746000);
    gui_run();
    tuned("the knob 1 kHz up", 50746000, 28746000, true);
    own_key("the knob 1 kHz up", 28746000);
    knob(50400000);
    settle();
    own_key("off the transponder", 0);
    ptt("off the transponder", 0);
    knob(50745000);
    settle();
    own_key("on it again", 28745000);

    /* Split and the VFOs swapped: the VFO not in use has its own dial on the screen, the TX IF at the base */
    set_i(cfg_band_vfob_freq, 50760000);
    set_i(cfg_band_split, 1);
    settle();
    screen("TX on 28.500 MHz, split", "10489.745.000", "2400.260.000", 'B');
    tuned("TX on 28.500 MHz, split", 50745000, 28760000, true);
    own_key("TX on 28.500 MHz, split", 28760000);
    ptt("TX on 28.500 MHz, split", 28760000);
    slot("TX on 28.500 MHz, split", 28760000);
    cfg_vfo_toggle();
    settle();
    screen("TX on 28.500 MHz, VFO B in use, split", "10489.760.000", "2400.245.000", 'A');
    tuned("TX on 28.500 MHz, VFO B in use, split", 28745000, 50760000, true);
    own_key("TX on 28.500 MHz, VFO B in use, split", 28745000);
    set_i(cfg_band_split, 0);
    settle();
    screen("TX on 28.500 MHz, VFO B in use", "10489.760.000", "2400.260.000", 'B');
    tuned("TX on 28.500 MHz, VFO B in use", 28760000, 50760000, true);
    own_key("TX on 28.500 MHz, VFO B in use", 28760000);
    cfg_vfo_toggle();
    settle();

    /* The settings turned on the satellite, to another band and back, off */
    set_i(cfg_qo100_tx_if, 28600000);
    settle();
    tuned("the TX IF turned to 28.600", 50745000, 28845000, true);
    knob(14074000);
    settle();
    tuned("14.074 MHz", 14074000, 50760000, false);
    own_key("14.074 MHz", 14074000);
    knob(50745000);
    settle();
    tuned("back on the satellite", 50745000, 28845000, true);
    own_key("back on the satellite", 28845000);
    set_i(cfg_qo100, 0);
    settle();
    tuned("off on the satellite", 50745000, 50760000, false);
    own_key("off on the satellite", 50745000);
    ptt("off on the satellite", 50745000);
}

#endif

int main(void) {
    fake_cfg_init();
    radio_init();
    radio_start();
    settle();

    off();
    groundstation();
    edges();
#ifdef BOARD_X6200
    split_dial();
#else
    slot_shift();
#endif
    typed();
    starts();
    cross_band();
    two_ifs();
    off();

    check(base.violations == 0, "%d times not held where it must be, the first: %s", base.violations, base.first);
    check(!fake_errors, "the stand-ins asked for what the real ones could not do");
    printf("QO-100 on the %s: %d checks, %d failed\n", X6200 ? "X6200" : "X6100", checks, fails);
    return fails != 0;
}
