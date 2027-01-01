/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "radio_types.h"

#include "lvgl/lvgl.h"
#include "audio.h"

#define RADIO_SAMPLES   (512)

typedef enum {
    RADIO_RX = 0,
    RADIO_TX,
    RADIO_ATU_START,
    RADIO_ATU_WAIT,
    RADIO_ATU_RUN,
    RADIO_SWRSCAN,

    RADIO_POWEROFF,
    RADIO_OFF
} radio_state_t;

typedef enum {
    RADIO_CHARGER_OFF = 0,
    RADIO_CHARGER_ON,
    RADIO_CHARGER_SHADOW
} radio_charger_t;

typedef void (*radio_rx_tx_change_t) (bool tx);

bool radio_init();     /* false: the base's pins or line could not be opened */
void radio_start();
void radio_set_rx_tx_notify_fn(radio_rx_tx_change_t cb);
void radio_set_low_power_cb(void(*cb)(bool));
void radio_set_low_power_warn_cb(void(*cb)(void));
void radio_bb_reset();
radio_state_t radio_get_state();

/**
 * Set freq for radio without updating corresponding subject: the active VFO, which receives
 * (Birdie Cal's scan). The apps' tones and the SWR scan go to radio_set_tx_freq
 */
void radio_set_freq(int32_t freq);
/* Both VFOs back on their own frequency as it is now, after radio_set_freq (Birdie Cal's end): the hold that
 * radio_set_freq put on lasts until this */
void radio_set_freq_dial(void);
bool radio_check_freq(int32_t freq);
/* The frequency the radio transmits on: the other VFO's in split; with a TX shift the active one's + the shift
 * (- on VFO B), also where the other VFO cannot follow (below 100 kHz), so that it is refused. With the dial on QO-100
 * (radio_sat) the TX converter's IF for it; 0 where that is off the transponder or the radio does not transmit there,
 * refused as well */
int32_t radio_tx_freq(void);
/* QO-100 (Settings > General > QO-100, #394, qo100.h). The dial, the VFOs, CAT, TCI and what the base gets stay on the
 * converters' IFs; the screen and the log have the satellite's frequencies. Any thread */
typedef struct {
    int64_t down;       /* where the radio listens */
    int64_t up;         /* where it transmits, also off the transponder */
    int32_t tx_if;      /* what it transmits on for that, 0: off the transponder (radio_tx_freq) */
    bool    tx_ok;      /* and it may */
    bool    tx_b;       /* VFO B transmits, else A */
} radio_sat_t;
/* The dial is on the satellite; s (may be NULL) filled. False: QO-100 off, or the dial elsewhere, all as without it */
bool radio_sat(radio_sat_t *s);
/* What the log says of a QSO: where the radio transmitted, on QO-100 the satellite's frequencies instead. tx_hz:
 * radio_tx_freq plus the tone's distance from it. Off the transponder, where that is 0, the dial's */
typedef struct {
    int64_t     tx_hz;      /* FREQ */
    int64_t     rx_hz;      /* FREQ_RX, 0: none, not on the satellite */
    const char *sat;        /* SAT_NAME, "" */
} radio_qso_t;
radio_qso_t radio_qso(int32_t tx_hz);
/* A frequency of the dial as the operator reads it: on QO-100 the downlink, else as it is */
int64_t radio_shown_hz(int32_t hz);
/* Where a satellite frequency typed in, up or down, is on the dial; 0: QO-100 off, or it is not one */
int32_t radio_sat_dial(int64_t sat_hz);
/* One typed in the frequency box with QO-100 off turns it on, on the IFs set, where the radio receives the dial that
 * gives: the radio tunes nothing else up there. True: it did. GUI thread */
bool radio_sat_start(int64_t sat_hz);
/* The dial for what is typed in an app: kHz, or MHz under 100 or where QO-100 is (10489.54, 2400.04). 0: no number for
 * a dial. The caller has the limits */
int32_t radio_typed_dial(double v);
/* Why this radio cannot do the IFs set, the radio by its name; NULL: it can */
const char *radio_sat_no(void);
/* Where the GUI's CW key and what the base keys by itself would go out and the radio may not transmit (#121,
 * cfg_tx_refusal): radio_tx_freq, and in split the dial too where the base keys it: always on the X6200, whose base keys it whatever split says; on
 * either radio while split is held off (an app, TCI's audio, a voice message, the SWR scan) and the VFO in use is back
 * on the dial. *freq (may be NULL): the one refused, for the words. Any thread */
bool radio_key_refused(int32_t *freq);
/* The same for PTT: on the X6200 it moves the VFO in use to the TX frequency (radio_set_ptt), so in split the dial does
 * not count unless split is held off already. Any thread */
bool radio_ptt_refused(int32_t *freq);
/* Independent receive-only holds. A new hold is refused during TX. */
typedef enum {
    RADIO_WEB_SDR = 1,
    RADIO_MIC_SHY = 2,
    RADIO_MIC_SHY_BUSY = 4,    /* keep TX inhibited, leave receiver audio with the voice link */
} radio_listener_t;
bool radio_listen_only(radio_listener_t who, bool on);
const char *radio_listen_reason(void);     /* NULL without a hold */
/* The capture device carries local practice audio, including its tail. Any thread. */
bool radio_rx_private(void);
/* The frequency the base keys now: the dial where it keys that (the X6200 in split, for what does not move the VFO in
 * use), else radio_tx_freq. For the words on the screen. Any thread */
int32_t radio_key_freq(void);
/* Why the radio does not transmit on freq, on the screen (#121): "<what> on 27.185 MHz", then "Out of band:
 * Settings > TX Cal" or "Receive only there", each a line the message box shows whole in every font (DejaVu, the
 * widest: 570 px at most of about 580), all but "Scan stopped on" 100 MHz and up with 1 Hz digits (592 px: it
 * scrolls a little); the frequency, the reason and the setting in one line scrolled out before the setting showed.
 * now: over what shows, else after the messages waiting. False: it may transmit there, nothing said. Any thread */
bool radio_say_no_tx(const char *what, int32_t freq, bool now);
/* The base sends no data (#152): none for NO_DATA_MS, or none since the start (base_no_data). PTT, the modem, the
 * GUI's CW key, the tuner and the SWR scan are refused meanwhile. Any thread */
bool radio_no_data(void);
/* Why then, on the screen: "<what>: no data from the base", then "Baseband: Settings > Info", each whole in every
 * font (DejaVu 38: 536 px at most for "No tune"). now: over what shows, else after the messages waiting. False: the
 * data flows, nothing said. Any thread */
bool radio_say_no_data(const char *what, bool now);
/* The radio transmits on `freq`, without updating a subject: a digital app's tone, the SWR scan. The active VFO
 * moves; in split the base's split bit is off until 0, which puts both VFOs back on their own frequency, IF shift
 * and all, and split back on */
void radio_set_tx_freq(int32_t freq);
/* The carrier this far from the dial, Hz, in USB and USB-D and in LSB and LSB-D: RTTY with its dial on the mark (#495);
 * 0, 0 on the dial again. The base's oscillator goes there, in receive and for what transmits (radio_set_tx_freq), and
 * so do the waterfall and the spectrum (cfg_carrier_offset_set); the dial, what CAT, TCI and the log get and where the
 * radio may transmit stay on the frequency tuned. A VFO on another mode has none, and one an app or a TUNE is
 * transmitting on goes when that ends. Not saved. GUI thread */
void radio_set_carrier_offset(int32_t usb, int32_t lsb);

radio_vfo_t radio_toggle_vfo();

uint16_t radio_change_vol(int16_t df);
bool radio_change_spmode(int16_t df);

void radio_change_mute();
/* A TCI client transmits: the speaker and the monitor quiet until it unkeys */
void radio_set_tci_mute(bool on);
/* The scanner looking from one frequency to the next: the speaker quiet until it stops */
void radio_set_scan_mute(bool on);
void radio_vol_refresh();
/* An S-meter reading, dBm, for FM's squelch where the base has none (fm_squelch.h): the radio thread, at each one */
void radio_fm_squelch(float dbm);

void radio_set_pwr(float d);
/* While a digital app is open the radio never goes above tx_digital_cap() */
void radio_set_digi_cap(bool on);
/* A digital app is open (radio_set_digi_cap) */
bool radio_digi_cap(void);
/* TX audio filter of the baseband, Hz. Not saved: cfg_tx_filter_low/high stay as they are */
void radio_set_tx_filter(uint16_t from_hz, uint16_t to_hz);
/* true: NR, NB, DNF and auto DNF off in the baseband (it uses them in DIGI modes too);
 * false: back to what the settings say. Not saved */
void radio_set_rx_dsp_off(bool all_off);

void radio_set_charger(bool on);

void radio_start_atu();

/* A TUNE for an external tuner (tune_tx.c) is on the air at w W for up to limit_ms: the TX power never above w
 * meanwhile, whatever sets it, and the SWR protection off for the readings of the tune's own power within its time
 * (tune_swr_limit). 0: over, the power back to the setting. Any thread */
void radio_set_tune(float w, uint32_t limit_ms);
/* The base's mode for a transmission on the VFO that transmits (tx_player's), without the setting; -1: both VFOs
 * back to their own. Any thread */
void radio_set_tx_mode(int mode);
/* What radio_set_tx_mode set for the transmission under way, -1 none. Any thread */
int  radio_tx_mode(void);

/* From RX only, where the radio may transmit and with data from the base (else false, "No TX on ..." or "No TX: no
 * data from the base" said): the VFO that transmits to `from`, then the scan carrier at up to 5 W */
bool radio_start_swrscan(int32_t from);
/* The SWR scan's power cap, 1 W unless the operator asks for more (at most 5 W); PWR lower still wins */
void radio_swrscan_power(float w);
void radio_stop_swrscan();

void radio_poweroff();
/* PTT from the GUI. False: a key down refused where the radio may not transmit (the screen says why, #121), or while
 * the base sends no data (#152) */
bool radio_set_ptt(bool tx);
/* The GUI's PTT is on (radio_set_ptt), whoever set it: the PTT key, the browser's, CAT, TCI, the keyboard's. Any
 * thread */
bool radio_get_ptt(void);
/* The mic of the baseband without saving it (radio_mic_sel_t), -1: back to cfg_mic */
void radio_set_mic_override(int mic);
/* The mic in use: the override, else cfg_mic */
int radio_get_mic(void);
/* Return the decision at key time. A temporary listen-only hold can be gone
 * by the time the caller checks the modem bit. */
typedef enum { RADIO_TX_ALLOWED, RADIO_TX_HELD, RADIO_TX_REFUSED } radio_tx_result_t;
radio_tx_result_t radio_set_modem(bool tx);
bool radio_get_modem(void);   /* the TX audio from the GUI (apps, recordings), not the mic */
/* fn runs before each key down from the GUI (radio_set_ptt, radio_set_modem), on the thread that keys, with no lock
 * held: what plays on the speaker and is not TX audio stops first (the internet voice apps, voice_net.c). One; NULL:
 * none */
void radio_set_tx_prepare_fn(void (*fn)(void));
/* How many times the SWR protection stopped a transmission since the start. Any thread */
unsigned radio_swr_trips(void);
/* How many times the radio stopped the GUI's own TX where it may not transmit (#121: moved outside the amateur bands
 * while keyed, or the switch turned off), held at 0 W before. Any thread */
unsigned radio_band_stops(void);
/* When it last did, get_time() (CLOCK_MONOTONIC ms), 0 never; set before the count goes up. Any thread */
uint64_t radio_swr_trip_at(void);
/* true: the baseband sends our audio to the speaker, the path of voice prompts and the
 * recorder (meanwhile its audio to us is not the receiver); false: the mics again */
void radio_speaker_play(bool speaker);
/* What the base streams: the receiver, our audio to the speaker, or the hand mic and our audio */
void radio_set_play_mode(audio_play_mode_t mode);

/* The base's firmware version, and as the base prints it */
radio_base_ver_t radio_base_ver(void);
const char *radio_base_ver_str(void);
/* Whose firmware it is: on the X6200 settled about ten seconds after the start at the latest (the base's keepalive
 * runs the reads), RADIO_BASE_NA on the X6100. Any thread, no lock */
radio_base_kind_t radio_base_kind(void);

#ifdef BOARD_X6200
struct rds_report;
bool radio_rds_report(struct rds_report *report);

/* The base lent to base_flash (dialog_base_update.c), or given back: while lent, the radio thread reads no packet
 * and sends nothing, not even the X6200's keepalive, and no write from any thread reaches the base (hw_base_hold).
 * False: not lent (transmitting, or the radio thread did not let go of the base within 2 s). The X6200's only */
bool radio_base_hold(bool on);
#endif
#ifdef BOARD_X6200
/* The PA bias sent and where it came from, for Settings > Info (pa_bias.h) */
void radio_pa_bias_info(char *buf, size_t size);
#endif
/* HW_CAP_* bits (radio_types.h): what the base does itself */
uint32_t radio_caps(void);
/* CW and CW-R as the base receives them: 1 when the tone rises as the dial goes up (CW-R; CW too with
 * HW_CAP_CW_TONE_RISES, the X6200 with Xiegu's base), -1 when it falls (CW on the others), 0 in the other modes. The
 * tone is heard from an oscillator the key tone off the dial on that side: a station on the dial sounds at the key
 * tone */
int radio_cw_tone_dir(radio_mode_t mode);

/* The board's switches on the base's pins */
void radio_wifi_power(bool on);
void radio_backlight_power(bool on);
void radio_usb_to_cat(void);

void radio_set_line_in(uint8_t d);
void radio_set_line_out(uint8_t d);

/* The GUI's CW key. False: a key down refused where the radio may not transmit (the screen says why, #121), or while
 * the base sends no data (#152) */
bool radio_set_morse_key(bool on);
/* Observe accepted changes of the GUI's key at the pin, before the base's QSK delay.
 * Called on the keying thread with monotonic milliseconds. NULL removes the observer. */
typedef void (*radio_morse_sink_t)(bool down, uint32_t ms);
void radio_set_morse_sink(radio_morse_sink_t sink);
/* The GUI's CW key down for at most ms at a time, 0: no limit (QRSS's TX time limit): past it the radio thread lets
 * go of the key and counts it. Any thread */
void radio_set_morse_key_limit(uint32_t ms);
/* The CW key down as radio_set_morse_key(true), with a TX time limit of its own in place of that one: QRSS6's dash,
 * which is longer. For this key-down alone: once the key is up, or down again by radio_set_morse_key, the limit set
 * counts. False: refused, nothing raised. Any thread */
bool radio_set_morse_key_for(uint32_t ms);
unsigned radio_morse_key_cuts(void);
/* Break-in delay of the base, ms (cfg_qsk_time is the setting; the CW encoder holds TX longer) */
void radio_set_qsk_time(uint16_t ms);
/* The TX voice reaches the screen recording only through the monitor: at least 30 while recording */
void radio_set_rec_moni(bool on);

int8_t radio_get_audio_in_lvl();

/* True only with settled readings from the base showing external power. Any thread. */
bool radio_external_power(void);

/* The battery % as on the screen, -1 on external power or before the base measured it. Any thread. */
int radio_get_battery();
