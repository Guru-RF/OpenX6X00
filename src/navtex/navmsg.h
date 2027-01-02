/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - NAVTEX messages out of the decoded text (sitorb.h): cut at
 *  ZCZC B1B2B3B4 ... NNNN, and the station that sent them.
 *
 *  A lost NNNN is common: a message also ends at the next ZCZC, or at a new date-time
 *  group line ("311200 UTC DEC 26") once it holds 3 lines. No LVGL here: tested on the
 *  host (tools/navtex_tr).
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NAVMSG_MAX_TEXT 32768   /* longer text is dropped, the message marked cut */

typedef struct {
    char   id[5];     /* B1 station, B2 subject, B3B4 number: "EA81" */
    time_t t;         /* when its ZCZC came (the time of that line) */
    bool   end;       /* NNNN seen */
    bool   cut;       /* longer than NAVMSG_MAX_TEXT */
    bool   partial;   /* caught midway: its ZCZC line was missed, id empty (navmsg_asm_keep_partial) */
    char  *text;      /* the body, lines ended by '\n' */
    size_t len;
} navmsg_t;

typedef void (*navmsg_cb_t)(const navmsg_t *msg, void *userdata);

typedef struct navmsg_asm navmsg_asm_t;

navmsg_asm_t *navmsg_asm_create(navmsg_cb_t cb, void *userdata);
void navmsg_asm_destroy(navmsg_asm_t *a);
/* One decoded character ('\n' ends the line); t = now, 0 keeps the last time */
void navmsg_char(navmsg_asm_t *a, int c, time_t t);
/* Text that comes with no ZCZC before it (a message caught midway, after a search) kept as a message of its own,
 * partial and without id, once it holds 3 lines; off (the default) it is dropped */
void navmsg_asm_keep_partial(navmsg_asm_t *a, bool on);
/* A whole line, without its '\n' */
void navmsg_line(navmsg_asm_t *a, const char *line, time_t t);
/* End of the stream (silence, new frequency): the line and the message in progress go out */
void navmsg_flush(navmsg_asm_t *a);

/* Who sent it: the B1 letter is reused from one NAVAREA to another, the text decides */
typedef enum { NAVBAND_518, NAVBAND_490, NAVBAND_HF } navband_t;

typedef struct {
    const char *name;      /* "Oostende" */
    const char *country;   /* ISO "BE" */
    const char *lang;      /* "en" "nl" "de" "es" "it" "hr" "pt" "el" "tr" "fr" */
} navstation_t;

/* NULL when the letter is not known on that band */
const navstation_t *navstation_find(navband_t band, char b1, const char *text);

#ifdef __cplusplus
}
#endif
