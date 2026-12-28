/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the Panel's raw spectrum frame (remote_server.c, "psd?"): the spectrum as the radio has it, before
 *  the screen's processing, one frame per question to the client that asked. A client that does not ask gets nothing
 *  new, so the Panel page, the Remote page and every other client see the radio exactly as before.
 *
 *  Frame, little endian, 20 bytes of header then n bins:
 *    u16 0xFFFC   marker (0xFFFF spectrum, 0xFFFE WeFax rows and 0xFFFD app waterfall are taken)
 *    u16 n        bins, lowest frequency first, 1..RPSD_MAX_BINS
 *    u32 centre   Hz, the frequency of the middle of the span
 *    u32 span     Hz, the whole span the n bins cover
 *    u32 seq      counts the frames the DSP made, so a client sees what it missed
 *    u8  kind     RPSD_KIND_*: what a bin's number means
 *    u8  flags    RPSD_SETTLING: the radio was tuned and this data may still hold the old frequency
 *    u8  zoom     the radio's zoom (1..8, X6200 also 9 = 192 kHz, 10 = 384 kHz) when the frame was made
 *    u8  0        reserved
 *    i16 bin[n]   tenths of a dB; RPSD_NO_DATA where the value was not a number
 *
 *  Kinds: RPSD_KIND_BASE_DBM is the X6200 base's own PSD packet as it came, dBm per base bin (the byte minus 126),
 *  512 bins over the base's span (192, 96 or 48 kHz by its decimation), no stretch to the screen, no averaging, no
 *  zoom lift, no preamp correction. RPSD_KIND_IQ_DB is the X6100's waterfall FFT, 1024 bins over the screen's span,
 *  10 log10 of the averaged power, without LEVEL_DB and the zoom lift and without the int8 clip.
 *
 *  Copyright (c) 2026 K5PTB
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#define RPSD_MARK       0xFFFC
#define RPSD_HEADER     20
#define RPSD_MAX_BINS   1024
#define RPSD_NO_DATA    INT16_MIN

enum {
    RPSD_KIND_BASE_DBM = 1,
    RPSD_KIND_IQ_DB    = 2,
};

enum {
    RPSD_SETTLING = 1 << 0,
};

typedef struct {
    uint16_t n;
    uint32_t center_hz;
    uint32_t span_hz;
    uint32_t seq;
    uint8_t  kind;
    uint8_t  flags;
    uint8_t  zoom;
} rpsd_info_t;

#ifdef __cplusplus
extern "C" {
#endif

/* The frame for info and its n bins (dB) into out: its length, or 0 when it does not fit in cap or n is not
 * 1..RPSD_MAX_BINS. Pure: no state, any thread */
size_t rpsd_frame(uint8_t *out, size_t cap, const rpsd_info_t *info, const float *db);

#ifdef __cplusplus
}
#endif
