#pragma once

// C-compatible API for the SettingsManager-level operations (settings_manager.h):
// initialisation, deferred-write flushing, band/VFO switching, frequency-step
// cycling and hardware-frequency helpers. Parameter value accessors are in
// parameter_api.h.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "tx_ranges.h"

#ifdef __cplusplus
extern "C" {
#endif

// Initialise the manager (loads global/band/mode params) and fill the extern
// globals in cfg_api.h. The caller owns the sqlite3 connection/table init
// (cfg_api_init is not handed a db handle). on_db_error is kept for signature
// compatibility; it is currently inert.
void cfg_api_init(void (*on_db_error)(const char *));

/* What the radio can do on a band or at a frequency */
typedef enum {
    BAND_USE_NONE = 0,      /* nothing: it cannot tune there */
    BAND_USE_RX,            /* receive only: the X6200's FM broadcast and airband, the WR12's 54 MHz-1 GHz */
    BAND_USE_TX,            /* receive and transmit: HF, a transverter with a shift */
} band_use_t;

// Transverter shift for a frequency: the shift of the transverter whose
// [from, to] range contains freq, or 0 when none covers it (a shift of 0 is off).
int32_t cfg_transverter_shift_for(int32_t freq);

/* What the radio can do somewhere in [start, stop] (Hz; start == stop for one frequency) */
band_use_t cfg_band_use(int32_t start, int32_t stop);
// True when freq is usable by the hardware: HF 0.1-55 MHz, a transverter's
// range, the X6200's receive ranges.
bool cfg_is_valid_hw_freq(int32_t freq);
/* Received but never transmitted on: the X6200's FM broadcast and airband, the WR12's range */
bool cfg_is_rx_only_freq(int32_t freq);
/* The X6200's WR12 receives freq: WR12 on HOST on, 54 MHz-1 GHz that no transverter covers (#134) */
bool cfg_wr12_freq(int32_t freq);
/* The hardware transmits on freq: HF, a transverter with a shift. Whether the radio may: cfg_tx_refusal */
bool cfg_is_tx_freq(int32_t freq);
/* Why the radio may not transmit on freq (#121), NULL: it may. "receive only": the hardware does not transmit there,
 * whatever the setting; "outside the TX ranges (Settings > TX Cal)": outside South Korea's ranges or the own list
 * with either chosen in Settings > TX Cal > TX ranges, whatever the switch below (#247), on a transverter's range
 * its IF ("no TX ranges in the own list ...": that list is empty, nothing transmits); "outside the amateur bands
 * (Settings > TX Cal)": HF outside them (ham_bands.h) with Settings > TX Cal > TX outside ham bands off. A
 * transverter's range transmits as far as the TX ranges let its IF. Before those, what keeps the radio from
 * transmitting anywhere for now (cfg_tx_block). The words are tx_ranges_why's. Any thread */
const char *cfg_tx_refusal(int32_t freq);
/* The same as what it is (tx_ranges_check), the block aside: HAM_TX_OK where the bands and the ranges let the radio
 * transmit. For the screen's second line (radio_say_no_tx). Any thread */
ham_tx_t    cfg_tx_check(int32_t freq);
/* South Korea or the own list chosen (#247): nothing keys outside them, not even the CW Trainer's key at 0 W, which
 * goes through outside the amateur bands (radio.c, practice). Any thread */
bool        cfg_tx_ranges_narrow(void);
/* The own list's file on the DATA partition, BOARD_DATA "/tx_ranges.conf" */
const char *cfg_tx_ranges_path(void);
/* Read the own list's file again into the list in use (tx_ranges_own_load), with a line in the log: at the start, when
 * Own list is chosen, on Read again in Settings and from the web configurator. Any thread; the GUI thread then calls
 * cfg_tx_ranges_changed */
tx_ranges_own_t cfg_tx_ranges_load(void);
/* What follows the TX ranges looks again after a read of the own list (s_tx_ranges_read: the hold at 0 W, the
 * status bar's colour). GUI thread */
void        cfg_tx_ranges_changed(void);
/* What keeps the radio from transmitting on any frequency for now, its words or NULL: the X6200's WR12 out of its
 * bypass or asked out of it (wr12_tx_block, #134). Set once at the start (radio.c); the function is called on any
 * thread. The get: its words now, NULL nothing */
void        cfg_tx_block_set(const char *(*block)(void));
const char *cfg_tx_block(void);
/* freq as a refusal names it, "27.185 MHz", with the Hz when there are any, "7.3005 MHz": 500 Hz past 40 m read
 * "7.300", its edge. Into buf */
const char *cfg_tx_mhz(int32_t freq, char *buf, size_t size);
/* The same with the frequency, "27.185 MHz: outside the amateur bands (Settings > TX Cal)", into buf for a
 * "No TX on ..."; NULL: it may */
const char *cfg_tx_refusal_text(int32_t freq, char *buf, size_t size);
/* The frequencies transmitted on the same way as freq, [*lo, *hi] (Hz): the range of the transverter it is on (the
 * first, as cfg_transverter_shift_for), else HF 0.1-55 MHz, cut where a transverter before it in that order starts
 * or ends; on HF with TX outside the amateur bands off, the amateur band freq is in (#121); with South Korea or the
 * own list chosen no wider than their range that freq (on a transverter its IF) is in (#247). False when freq is
 * not transmitted on */
bool cfg_tx_range(int32_t freq, int32_t *lo, int32_t *hi);
/* What the SWR scan may sweep around freq: cfg_tx_range, and on an amateur band with TX outside the amateur bands off no
 * wider than the band list's active rows inside that band (ham_band_scan_range): in Region 1 40 m 7.000-7.200, where
 * cfg_tx_range has 7.300. The scan picks its own frequencies, so it keeps to the band list's band, which follows the
 * IARU region; a frequency tuned by hand keeps the wide table. False when freq is not transmitted on. LVGL thread (the
 * band list) */
bool cfg_tx_scan_range(int32_t freq, int32_t *lo, int32_t *hi);
/* The band the radio is on is one it can use (band_use over its edges); true between bands */
bool cfg_band_usable(void);

/* The base's HW_CAP_* bits (radio_caps()), from radio.c once hw_start() ran, and again when they changed: the LO
 * offsets (cfg_mode_lo_offset, cfg_mode_tx_lo_offset) and the Iambic mode in use (cp_iambic_mode) are computed again
 * from them. None until then */
void cfg_hw_caps_set(uint32_t caps);

/* The carrier's distance from the dial, Hz, in USB and USB-D and in LSB and LSB-D (#495): RTTY with its dial on the
 * mark. Not saved, 0 from the start; cfg_carrier_offset and the LO offsets are computed again from it. It moves no
 * oscillator by itself: radio_set_carrier_offset does both, and is what to call. GUI thread */
void cfg_carrier_offset_set(int32_t usb, int32_t lsb);
/* The same in a mode, 0 out of the sidebands: the carrier is at the dial plus this. Any thread */
int32_t cfg_carrier_offset_for(int32_t mode);

// Persist all pending deferred writes immediately.
void cfg_api_flush_all(void);

// Start/stop the background deferred-save thread; wakes every ~3 s and calls
// flush_all(). Inert/no-op when the thread is already running / already stopped.
void cfg_api_start_flush_thread(void);
void cfg_api_stop_flush_thread(void);

// --- Band switching ---
// Hardware recovery moves to a usable band even when the user's selection is empty.
void cfg_band_load_next(bool up);
// Physical and browser BAND keys. Use the built-in plan, excluding display-only rows.
// False if the selected group has no available rows or the list could not be read.
bool cfg_band_key(bool up, int (*plan_type)(int32_t));
// Closed Hz interval containing the probe or the nearest one in the direction of travel.
typedef bool (*cfg_dial_span_fn)(int32_t probe, int type, bool up, int32_t *lo, int32_t *hi, bool *covered);
// True consumes the detent, including a stop at the end of the plan. False uses ordinary tuning.
bool cfg_main_dial(int32_t here, int32_t proposed, int32_t step, bool allow_jump, cfg_dial_span_fn span);

/* Waterfall Cursor (cfg_wf_cursor, #243, cursor_tune.h). GUI thread, but cfg_cursor_on: any */
/* It is on, and the base can listen away from its LO: false on every other base, whatever was chosen */
bool cfg_cursor_on(void);
/* The dial's frequency as the main dial sets it, in receive: with Cursor the LO stays where it is as long as the line
 * keeps inside the span received (cfg_main_dial does the same). Without, as cparam_i_set(cfg_fg_freq) */
void cfg_dial_set(int32_t freq);
/* The LO less the frequency the picture is centred on, Hz: a step of the dial finer than the IF shift's moves the LO
 * by less than that, and the picture stays */
int32_t cfg_cursor_lo_off(void);
/* The zoom changed: with the line out of the narrower span the LO goes under it */
void cfg_cursor_fit(void);

/* TX power in W (p_pwr, 0.1..cfg_pwr_max_get()), saved and applied as Settings does it */
void cfg_pwr_set(float watts);

/* The supply limit in W (external, stock battery or modified battery).
 * Only later settings are clipped to it: the power already set is left as it is. The get is the top in force: a
 * transverter's TX power limit under it too (cfg_pwr_xvtr_set) */
void cfg_pwr_max_set(float watts);
float cfg_pwr_max_get(void);

/* Full scale of the PWR controls. Keep the usual drive percentages on a stock battery,
 * extending the scale only when the supply permits more than the external rating. */
float cfg_pwr_scale_max(void);

/* What cfg_pwr_xvtr_set did to PWR */
typedef enum {
    PWR_XVTR_SAME = 0,
    PWR_XVTR_HELD,          /* to the limit (down, or up after it with a new one), the PWR from before kept */
    PWR_XVTR_RESTORED,      /* off the transverter: the PWR from before back */
} pwr_xvtr_t;

/* The TX power limit of a transverter (#104), W, 0 none: of the one that covers freq (on, with a shift), and the one
 * the radio is held to tuned to rx and transmitting on tx, the lower where both have one */
float cfg_transverter_pwr_for(int32_t freq);
float cfg_transverter_pwr_cap(int32_t rx, int32_t tx);

/* The transverter limit in force (radio.c, LVGL thread), 0 none: PWR stays at or under it, and comes down to it; off
 * the transverters (on_xvtr false) the PWR from before comes back. The get: the limit in force, 0 none */
pwr_xvtr_t cfg_pwr_xvtr_set(float watts, bool on_xvtr);
float cfg_pwr_xvtr_get(void);

/* The transverter at freq for the screen: the name of the band list's band there ("2m"), else its number ("1") */
void cfg_transverter_name(int32_t freq, char *buf, size_t size);

/* The other VFO; with independent VFOs (p_indep_vfo) its own band comes with it */
void cfg_vfo_toggle(void);

/* A band's dial as the settings file has it: each VFO's frequency, mode, ATT, PRE and AGC, and the VFO in use. For an
 * app that tunes across the bands (band_keep.h): taken before it first tunes into a band, put back once the radio is
 * off that band. A tune into a band stores its frequency and mode there, and the band key then went to the app's */
#define CFG_BAND_DIAL_N 11
#define CFG_BAND_DIAL_MODE 3     /* the mode of VFO A in it, VFO B's the next */
typedef struct {
    int32_t band_id;
    int32_t val[CFG_BAND_DIAL_N];
    bool    stored[CFG_BAND_DIAL_N];    /* false: the band had none, its default at the next load: put back so */
} cfg_band_dial_t;

/* The band in use, -1 between the bands */
int32_t cfg_band_current(void);
/* The band freq is in, -1 none */
int32_t cfg_band_of(int32_t freq);
/* The dial of the band freq is in, the band in use too (its pending writes first); false when there is none there or a
   row could not be read (the band is then left alone). LVGL thread */
bool cfg_band_dial_get(int32_t freq, cfg_band_dial_t *d);
/* d back into the settings file, unless its band is the one in use (false then, nothing written). LVGL thread */
bool cfg_band_dial_put(const cfg_band_dial_t *d);

/* The mode a frequency opens in: its sideband (LSB under 10 MHz, USB above and on 60 m), WFM and AM on the X6200's FM
 * broadcast and airband, NFM where only the WR12 receives */
int32_t cfg_default_mode(int32_t freq);

/* First matching name on the web Bands page, including inactive bands. False if there is no name. */
bool cfg_band_name_at(int32_t freq, char *buf, size_t size);
/* The active bands, lowest first: start and stop in Hz and the name of each, up to max; returns how many */
int cfg_bands_active(int32_t *start, int32_t *stop, char (*names)[16], int max);
/* The same with the bands' ids (ids may be NULL) */
int cfg_bands_active_ids(int32_t *ids, int32_t *start, int32_t *stop, char (*names)[16], int max);
/* The band plan's IARU region (1, 2, 3; the US plans 2; 0 none known, nothing moves): the band list's 160m, 80m,
 * 40m SSB and 6m still on the edges of the region before take this one's (BandsTable::follow_region). The count of
 * rows changed. LVGL thread */
int cfg_bands_follow_region(int region);
/* The IARU region whose edges the band list's 160m, 80m, 40m SSB and 6m were last given (1, the defaults', until
 * another region came): the last region the band plan had, for Auto when nothing tells now */
int cfg_bands_region(void);

// Copy active VFO (freq, mode, agc, att, pre) to inactive VFO.
void cfg_band_vfo_copy(void);

// --- Step cycling ---
// Cycle freq_step through [10, 100, 500, 1000, 5000, 10000, 25000, 100000] Hz (#234), or the range of them Settings >
// Display > Tuning steps has (freq_steps.h). Returns new step.
int32_t cfg_mode_change_freq_step(bool up);
/* The step in use is at the top (up) or bottom end of Settings > Display > Tuning steps, or past it */
bool cfg_freq_step_at_end(bool up);

// The largest step the Panel's API takes (remote_server.c): it takes any step up to it, the list's or not. A knob
// stops at the ends of Tuning steps (cfg_freq_step_at_end)
#define CFG_FREQ_STEP_MAX 100000

// The tuning step as the radio writes it: in Hz up to 5000 Hz, as it always did, then in kHz ("25 kHz")
const char *cfg_freq_step_text(int32_t step, char *buf, size_t size);

#ifdef __cplusplus
} // extern "C"
#endif