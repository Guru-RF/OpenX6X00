/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the radio's vocabulary as the GUI speaks it: modes, VFOs, AGC, the key.
 *  These are the GUI's own; radio.c maps them onto the control library of the radio
 *  it is built for (the X6100's uses the same numbers, checked there). The numbers are
 *  what the settings database, CAT, TCI and the browser panel carry: do not renumber.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include <stdint.h>

/* The base's (the baseband's) firmware version as it reports it */
typedef struct {
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
    uint8_t rev;
} radio_base_ver_t;

/* Whose firmware the base runs, radio_base_kind(). The X6200's only: told by reads alone at each start of the GUI
 * (hw/x6200/ext_page.h), and settled once it is ours or not ours */
typedef enum {
    RADIO_BASE_NA = 0,      /* not applicable: the X6100, the PC build */
    RADIO_BASE_LOOKING,     /* no read answered so far, more to come */
    RADIO_BASE_OURS,        /* gdyuldin's x6200_bb_fw: it has the extended page */
    RADIO_BASE_NOT_OURS,    /* a read answered with something else (Xiegu's), or none answered and none left */
} radio_base_kind_t;

/* What the radio's base can do, radio_caps() (hw_caps() of the backend): the GUI sends and
 * shows only what applies. The X6100's depend on its firmware; the X6200's are fixed, but for those of gdyuldin's base */
typedef enum {
    HW_CAP_ZOOM     = 1 << 0,   /* the base narrows its stream for the zoom (HW_FFT_DEC) */
    HW_CAP_IF_SHIFT = 1 << 1,   /* HW_IF_SHIFT_ON / HW_IF_SHIFT_HZ */
    HW_CAP_DNF_AUTO = 1 << 2,   /* the notch finds the carrier itself (HW_DNF_AUTO) */
    HW_CAP_PSD      = 1 << 3,   /* the base sends its own spectrum, no IQ samples (hw_pack_t.psd) */
    /* The transmitter's settings (Settings > TX CAL, Audio) */
    HW_CAP_TX_IQ_OFFSET = 1 << 4,   /* HW_TX_I_OFFSET / HW_TX_Q_OFFSET */
    HW_CAP_BAND_GAIN    = 1 << 5,   /* HW_DAC_GAIN_F per band */
    HW_CAP_CODEC_GAIN   = 1 << 6,   /* HW_ADC_DAC_GAIN_F */
    HW_CAP_CESSB        = 1 << 7,   /* HW_CESSB, HW_CESSB_POWER_UP_F */
    HW_CAP_COMP         = 1 << 8,   /* HW_COMP_ON, HW_COMP_LEVEL */
    HW_CAP_COMP_SHAPE   = 1 << 9,   /* HW_COMP_THRESHOLD_F, HW_COMP_MAKEUP_F */
    HW_CAP_TX_FILTER    = 1 << 10,  /* HW_TX_FILTER_LOW / HIGH */
    HW_CAP_FM_EMP       = 1 << 11,  /* HW_FM_EMP */
    HW_CAP_TX_LEVEL     = 1 << 12,  /* the base sets the TX power itself: digital audio goes at one level */
    HW_CAP_SAM_WFM      = 1 << 13,  /* the modes radio_mode_sam and radio_mode_wfm */
    HW_CAP_KEEPALIVE    = 1 << 14,  /* the register block every second in every state, TX included: the X6200's
                                     * base fades its RF out about a second into a TX the host is silent in */
    HW_CAP_TX_NO_ALC    = 1 << 15,  /* the ALC does not follow the drive (the X6200: about 0 from 0.03 to 5 W): digital
                                     * drive held once the power reaches the setting */
    /* CW as the base receives it. Without these the X6100's way: in CW and CW-R the spectrum is centred on the
     * oscillator the tone is heard from, the key tone below the dial in CW and above it in CW-R, and CW's tone
     * falls as the dial goes up. A station on the dial sounds at the key tone on both radios (#115) */
    HW_CAP_CW_SPECTRUM_ON_DIAL = 1 << 16,   /* the spectrum centred on the dial in CW and CW-R too (the X6200) */
    HW_CAP_CW_TONE_RISES       = 1 << 17,   /* CW's tone rises with the dial, as CW-R's does (X6200, Xiegu's base) */
    /* While it transmits, the frames as if unzoomed: drawn over the zoom's span, the carrier a key tone over the zoom
     * off the line in CW and CW-R, and nothing in the data to say so (cfg/lo_offset.h): Xiegu's X6100 base from 1.1.9
     * on. Its 1.1.8 centres them on the oscillator as in receive, and the GUI zooms them itself (#191) */
    HW_CAP_TX_SPECTRUM_ON_DIAL = 1 << 18,
    /* A TEST ONLY base, not validated on a radio: the X6100's "tx1a2-test" (hw/x6100/test_base.h), labelled so */
    HW_CAP_TEST_BASE           = 1 << 19,
    /* HW_CW_PEAK, HW_CW_PEAK_Q: the receiver's CW peak filter. The X6100's bases all have it; on the X6200 only
     * gdyuldin's, through its extended page */
    HW_CAP_CW_PEAK             = 1 << 20,
    /* Ultimatic keying: gdyuldin's base firmware has it from 1.1.0 on; Xiegu's bases know A and B */
    HW_CAP_ULTIMATIC           = 1 << 21,
    /* The receiver's own 0 Hz stays in what the base demodulates: with the LO on the dial it is in the middle of an FM
     * channel, a loud rattle (#734). NFM needs the LO off the dial, by an IF shift (cfg/fm_shift.h): Xiegu's X6100 base
     * from 1.1.9 on. The older ones have no IF shift to do it with; gdyuldin's takes that 0 Hz out itself */
    HW_CAP_FM_ZERO_HZ          = 1 << 22,
    /* HW_SQL mutes FM too: the X6200's, gdyuldin's on the X6100. Xiegu's X6100 bases have a squelch for the other modes
     * only (#727), so there radio.c does FM's (fm_squelch.h) */
    HW_CAP_FM_SQL              = 1 << 23,
} hw_cap_t;

/* The hand mic's keys as the base reports them (mic_keys.c): the X6100 mic's codes. The X6200's library has the
 * same ones; its H-22 mic sends them for 1, 2, F1, F2, the arrows, HOME (CE), # (F-INP), MODE and V/M, and the
 * RADIO_HKEY_H22_* below for its other keys (#56) */
#define RADIO_HKEY_SPCH     0xC1
#define RADIO_HKEY_TUNER    0xC2
#define RADIO_HKEY_XFC      0xC4
#define RADIO_HKEY_UP       0x84
#define RADIO_HKEY_DOWN     0x04
#define RADIO_HKEY_VM       0x81
#define RADIO_HKEY_NW       0x82
#define RADIO_HKEY_F1       0x48
#define RADIO_HKEY_F2       0x44
#define RADIO_HKEY_1        0xE1
#define RADIO_HKEY_2        0xE2
#define RADIO_HKEY_3        0xE4
#define RADIO_HKEY_4        0x61
#define RADIO_HKEY_5        0x62
#define RADIO_HKEY_6        0x64
#define RADIO_HKEY_7        0xA1
#define RADIO_HKEY_8        0xA2
#define RADIO_HKEY_9        0xA4
#define RADIO_HKEY_DOT      0x21
#define RADIO_HKEY_0        0x22
#define RADIO_HKEY_CE       0x24
#define RADIO_HKEY_MODE     0xE8
#define RADIO_HKEY_FIL      0x68
#define RADIO_HKEY_GENE     0xA8
#define RADIO_HKEY_FINP     0x28

/* The H-22's own codes, read off an X6200 with base 1.0.8, with what Xiegu's app (1.0.8) does with each (#56).
 * BAND UP and BAND DOWN are Xiegu's app's: the base was never seen sending them (the side keys send nothing) */
#define RADIO_HKEY_H22_0          0x17
#define RADIO_HKEY_H22_3          0x18
#define RADIO_HKEY_H22_4          0x19
#define RADIO_HKEY_H22_5          0x1A
#define RADIO_HKEY_H22_6          0x1B
#define RADIO_HKEY_H22_7          0x1C
#define RADIO_HKEY_H22_8          0x1D
#define RADIO_HKEY_H22_9          0x1E
#define RADIO_HKEY_H22_DOT        0x1F    /* the * key */
#define RADIO_HKEY_H22_F3         0x13
#define RADIO_HKEY_H22_VOL_UP     0x14    /* Xiegu's app: the RX volume +1 */
#define RADIO_HKEY_H22_VOL_DOWN   0x15
#define RADIO_HKEY_H22_AB         0x16    /* Xiegu's app: as XFC */
#define RADIO_HKEY_H22_BAND_UP    0x12
#define RADIO_HKEY_H22_BAND_DOWN  0x11

typedef enum {
    RADIO_VFO_A = 0,
    RADIO_VFO_B
} radio_vfo_t;

typedef enum {
    radio_mode_lsb     = 0,
    radio_mode_lsb_dig = 1,
    radio_mode_usb     = 2,
    radio_mode_usb_dig = 3,
    radio_mode_cw      = 4,
    radio_mode_cwr     = 5,
    radio_mode_am      = 6,
    radio_mode_nfm     = 7,
    radio_mode_sam     = 8,     /* synchronous AM and wide FM: the X6200 (HW_CAP_SAM_WFM); a base */
    radio_mode_wfm     = 9,     /* without them takes AM and NFM for them */
    radio_mode_last    = radio_mode_wfm
} radio_mode_t;

typedef enum {
    radio_agc_off  = 0,
    radio_agc_slow = 1,
    radio_agc_fast = 2,
    radio_agc_auto = 3
} radio_agc_t;

typedef enum {
    radio_att_off = 0,
    radio_att_on  = 1
} radio_att_t;

typedef enum {
    radio_pre_off = 0,
    radio_pre_on  = 1
} radio_pre_t;

/* The CW key: straight, or the paddle with the dot on the left or the right */
typedef enum {
    radio_key_manual     = 0,
    radio_key_auto_left  = 1,
    radio_key_auto_right = 2
} radio_key_mode_t;

typedef enum {
    radio_iambic_a = 0,
    radio_iambic_b = 1,
    /* Curtis Ultimatic: a squeeze repeats the paddle pressed last, the other one pressed during
     * an element keys once; only gdyuldin's base keyer knows it */
    radio_iambic_ultimatic = 2
} radio_iambic_mode_t;

typedef enum {
    radio_mic_builtin = 0,
    radio_mic_handle,
    radio_mic_auto
} radio_mic_sel_t;
