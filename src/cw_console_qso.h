/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the CW Console's text: what was heard and what was sent, one line for each turn, and what the heard
 *  text holds for the QSO: the calls, the report. Plain C, no LVGL, one thread (tools/cw_console tests it).
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CWQ_TEXT    1600    /* characters kept: the oldest lines go */
#define CWQ_CALLS   6       /* calls heard, the newest first */
#define CWQ_CALL    16

typedef enum {
    CWQ_RX = 0,     /* heard */
    CWQ_TX,         /* sent by the console */
    CWQ_KEY,        /* keyed by hand, as the decoder read our sidetone */
} cwq_side_t;

/* The text, the calls and the report forgotten. my_call (or NULL): our own, never listed as heard */
void cwq_clear(const char *my_call);

/* Text of one side appended, as decoded (characters, ' ' between words) or as sent. Another side than the last
 * text's starts a new line. A finished word of CWQ_RX is split where it ran together (cw_parse.c: "DEON6UREK" as
 * "DE ON6URE K") and read: a call goes on the list, a report is kept */
void cwq_add(cwq_side_t side, const char *text);

/* The station stopped for a while: what comes next starts a new line, whose side it is */
void cwq_break(void);

/* The lines, '\n' between them, and whose the character at an offset is */
const char *cwq_text(void);
cwq_side_t  cwq_side(size_t at);

/* The calls heard, the newest first: i from 0, NULL past the last. sure: sent as a station sends its own or the one
 * it calls (next to DE, or twice), not once in passing, where noise makes calls too */
const char *cwq_call(int i);
bool        cwq_call_sure(int i);
/* The newest sure call that came after a DE: the station on the key, "" when none yet */
const char *cwq_sender(void);
/* Leave the text and call list intact, but wait for a fresh DE before filling DX. */
void cwq_forget_sender(void);

/* The last report heard, as figures ("5NN" is "599"); "" none yet */
const char *cwq_report(void);

/* A message with the console's own words filled in: {DX} (or {HIS}) the station's call, {RST} the report to send as sent in CW
 * (9 as N: "5NN"). {CALL}, our own call, is left for the keyer (cw_macro_expand). False, and nothing in out: the
 * message asks for {DX} and there is none, or it does not fit. In upper case */
bool cwq_expand(const char *msg, const char *dx, const char *rst, char *out, size_t size);

/* text is a call and nothing else (blanks around it allowed): the DX button takes it. In upper case into call */
bool cwq_is_call(const char *text, char call[CWQ_CALL]);

#ifdef __cplusplus
}
#endif
