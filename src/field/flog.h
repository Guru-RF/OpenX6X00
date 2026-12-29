/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - Field Ops: the activation log, one ADIF file per activation
 *  (MY_SOTA_REF, MY_SIG POTA / MY_POTA_REF, MY_SIG WWBOTA, HOTA, WWFF, TOTA, WCA, MOTA, ARLHS, TILES, LLOTA,
 *  XOTA or GMA / MY_SIG_INFO; a Tiles activation's tile in MY_GRIDSQUARE too)
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    time_t  t;
    char    call[16];
    int64_t freq_hz;    /* 64 bits: a satellite's uplink (#394) */
    int64_t freq_rx_hz; /* where the radio listened when that is another band, a satellite's downlink; 0: as freq_hz */
    char    sat[12];    /* ADIF SAT_NAME, "QO-100"; "" none */
    float   tx_pwr;     /* watts, 0 unknown */
    char    mode[16];   /* CW, SSB, AM, FM, FT8, FT4, JS8, PSK31, OLIVIA, CONTESTI, JTTY, RTTY...; "" not known. One that
                         * ADIF has as a SUBMODE (FT4, PSK31, JTTY) goes in under its MODE (field_adif_record) */
    char    rst_s[4], rst_r[4];
    char    name[48], qth[48], grid[8], country[32];   /* the other station, from a logbook lookup; "" unknown */
    char    their_ref[16];  /* the other station's reference: park to park, summit to summit...; "" none */
    char    their_prog;     /* their_ref's programme when its shape does not tell it: 'A', a GMA mountain, most of which
                             * look like SOTA summits (DA/NI-001); 0: by its shape (field_ref_prog) */
    char    comment[64];    /* ADIF COMMENT: typed after the last comma in a log box (field_log_extra, #195) */
} field_qso_t;

typedef struct {
    char call[16];
    char grid[8];
    char prog;          /* 'S' SOTA, 'P' POTA, 'B' WWBOTA, 'H' HOTA, 'F' WWFF, 'T' TOTA, 'C' WCA, 'M' MOTA, 'L' LH,
                         * 'G' Tiles, 'K' LLOTA, 'X' XOTA, 'A' GMA */
    char ref[16];
} field_station_t;

/* The programme of a reference by its shape: 'S' SOTA (I/LO-123), 'P' POTA (US-1234), 'F' WWFF (DLFF-0123),
 * 'B' WWBOTA (B/G-0070), 'H' HOTA (RO-H0390), 'T' TOTA (OKR-0150), 'C' WCA (DL-01156), 'M' MOTA (X42018),
 * 'L' a lighthouse's ARLHS number (BEL 002, also BEL-002, USA 1286, AUS 079H), 'G' a Tiles tile (a 6-character
 * locator, JO20ab, in either case), 'K' an LLOTA lake (LLPL-0001, LLIE-10001), 'X' one of your own places (XOTA-W13ZWYH,
 * XOTA- and 2 to 10 letters and digits); 0 when it is none of them. A GMA mountain has
 * no shape of its own (DA/NI-001 as a SOTA summit, CEM-001 as a lighthouse): only the list tells it */
char field_ref_prog(const char *ref);

/* A tile as Tiles on the Air writes it, "JO20ab" (the field in capitals, the subsquare in small letters), from a
 * 6-character locator in either case; false when in is not one */
bool field_ref_tile(const char *in, char *out, size_t size);

/* A lighthouse's ARLHS number as the list writes it, "BEL 002", from "BEL-002", "bel 2", "BEL002", "ARLHS BEL 002"
 * or "LH BEL-2"; false when in is not one */
bool field_ref_lh(const char *in, char *out, size_t size);

/* The ADIF SIG of a programme ("POTA", "WWBOTA"...), NULL for SOTA (its own SOTA_REF fields) and unknown letters */
const char *field_prog_sig(char prog);

/* The programme of their_ref: their_prog, or by its shape without one; 0 with no reference */
char field_qso_prog(const field_qso_t *q);

/* "S2S" (GMA's mountains too), "P2P", "F2F", "B2B", "H2H", "T2T", "C2C", "M2M", "L2L", "T3" (tile to tile), "LL2LL" (lake to lake) for a
 * QSO with their reference, "" without */
const char *field_qso_tag(const field_qso_t *q);

/* The mode a QSO logged by hand goes into the log with (field_qso_t.mode). The digital app open names it: app as
 * main_screen_digital_app() gives it ("PSK31", "Olivia", "Contestia", "JTTY", "RTTY", "FT4"...), NULL for none; in CW and CW-R it
 * is CW all the same. Without one, the radio's mode (radio_mode_t) does: CW, AM, FM, SSB, and FT8 or FT4 on their
 * dial frequencies (hz) in USB, LSB and the data modes. "" when it is not known: a data mode with no app open, away
 * from FT8 and FT4. ADIF has no mode for "some data mode", and the program sending through TCI or the USB audio is
 * not known */
const char *field_qso_mode(const char *app, int mode, int32_t hz);

/* ADIF band ("20m"; "13cm" and "3cm" for a satellite's), "" outside the amateur bands */
const char *field_band(int64_t hz);

/* One ADIF record (with <eor>) into buf; returns its length */
size_t field_adif_record(char *buf, size_t size, const field_qso_t *q, const field_station_t *st);

/* What a log box takes after the call and the reports, from the first comma on (#195): ", name, QTH LOCATOR,
 * comment", "F4ABC 59 57, Jean, Paris JN18du, Nice signal". Each part may be empty or left out; the QTH's last word
 * shaped as a locator (JN18 or JN18du) is the locator, and a locator alone is no QTH; the comment is the rest, its
 * commas kept. Spaces around a part go, a '|' (the phone's separator) becomes a space. Only the parts given are
 * written into q's name, qth, grid and comment */
void field_log_extra(const char *text, field_qso_t *q);

/* The header of an ADIF log the radio writes (field_log_add's, ft_log.adi's): title as its first line (a file that
 * starts with a tag has no header in ADIF), the ADIF version, the program and its version, from X6100_FW (set by
 * the GUI at its start; left out when not set). fprintf's result */
int field_adif_header(FILE *f, const char *title);

/* Appends the QSO (a header first when the file is new) */
bool field_log_add(const char *path, const field_qso_t *q, const field_station_t *st);

/* As field_log_add, a new file's header with title as its first line: ft_log.adi's (adif.c). Under the lock on the
 * file's folder the web configurator takes while it rewrites a log (apps.py edit_qso, #284) */
bool field_log_append(const char *path, const char *title, const field_qso_t *q, const field_station_t *st);

/* As field_log_add, for a QSO that goes to the QRZ logbook too (#64): before the QSO, and under the same lock on the
 * log's folder, a note for rootfs/usr/sbin/x6100-qrz is appended to outbox, a JSON line with a new id, gen (the token
 * of qrz_auto.conf, the switch on this QSO was logged under), the log's file name and the record. The note is on
 * the card before the QSO: a power cut leaves both, or a note with no QSO, which the helper drops, never a QSO
 * that was to be uploaded and has no note. outbox or gen NULL (or gen ""): field_log_add. A note the card refuses
 * is told on stderr and the QSO is logged all the same */
bool field_log_add_upload(const char *path, const field_qso_t *q, const field_station_t *st, const char *outbox,
                          const char *gen);

/* Log with WRL opted in. Write an independent, generation-bound intent first, and a receipt
 * only after the QSO reaches disk. A WRL worker may only post a receipted note. Both writes use
 * the same log-folder lock. The optional QRZ outbox and generation follow field_log_add_upload.
 * Returns whether the QSO was saved, and sets receipted (if provided) if its WRL receipt reached disk. */
bool field_log_add_wrl(const char *path, const field_qso_t *q, const field_station_t *st, const char *qrz_outbox,
                       const char *qrz_gen, const char *wrl_outbox, const char *wrl_gen, bool *receipted);

/* The switch of the QRZ automatic upload, conf (qrz_auto.conf, written by the web page): true with enabled=1 and a
 * gen of letters and digits, which goes into gen (may be NULL). Anything else is off: no file, enabled=0, no gen */
bool field_upload_gen(const char *conf, char *gen, size_t size);

/* What went wrong with field_log_add, from its errno, in words for the operator */
const char *field_log_error(int err);

/* The QSOs of the file, oldest first, the newest max of them when there are more; returns the
 * count in the file (0 when missing), which may be more than max */
int field_log_read(const char *path, field_qso_t *out, int max);

#ifdef __cplusplus
}
#endif
