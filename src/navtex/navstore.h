/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - the NAVTEX messages kept: each message (frequency band + B1B2B3B4) with its copies,
 *  merged (navfu.h), in French with rules (navtr.h), its title, reference and positions. One file on the card,
 *  one record a copy, read when the app opens and added to as copies come. No LVGL: tested on the host
 *  (tools/navtex_tr).
 */

#pragma once

#include "navmsg.h"

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NAVSTORE_COPIES 6      /* the newest ones of a message */
#define NAVSTORE_MAX    800    /* messages; the oldest go */
#define NAVSTORE_DAYS   30     /* a message not heard again for that long goes */
#define NAVSTORE_POS    48

typedef struct {
    double lat, lon;
    int    line;   /* its line in orig[] */
} navpos_t;

typedef enum { NAVKIND_NAV, NAVKIND_MET, NAVKIND_WARN, NAVKIND_SAR, NAVKIND_ICE, NAVKIND_OTHER, NAVKIND_NONE } navkind_t;

typedef struct {
    int32_t             freq_hz;   /* where it was heard (the frequency of the signal) */
    navband_t           band;
    char                id[5];
    const navstation_t *st;        /* NULL: letter unknown on that band */
    time_t              first, last;
    int                 ncopies;   /* heard so many times (the newest NAVSTORE_COPIES kept) */
    char               *copy[NAVSTORE_COPIES];   /* oldest first */
    time_t              copy_t[NAVSTORE_COPIES];
    bool                seen;      /* opened on the screen */

    /* made by navstore_derive(), again when a copy comes */
    bool      derived;
    int       used;        /* copies merged */
    char    **orig;        /* the lines of the merged text */
    int       norig;
    char    **fr;          /* French: a line each (NULL where no rules), or the Turkish model's sentences */
    int       nfr;
    bool      model;       /* fr are sentences of a model, not lines */
    int       unknown;     /* words left in the original */
    int       doubt;       /* words the copies disagree on (navfu.h NAVFU_DOUBT) */
    char      title[160], sub[160], ref[96];
    int       title_i, sub_i;   /* their line in orig, for the original alone (-1 none) */
    const char *lang;           /* the language it was read in: "en" "tr"...; NULL none known */
    navkind_t kind;
    navpos_t  pos[NAVSTORE_POS];
    int       npos;
} navent_t;

typedef struct navstore navstore_t;

/* path: the file (made when missing); NULL: nothing kept on the card (tests) */
navstore_t *navstore_open(const char *path);
void        navstore_close(navstore_t *s);

/* A message from navmsg heard on freq_hz: its entry (new, or a copy more) or NULL (empty, out of memory);
 * *fresh: it was not there before */
navent_t *navstore_add(navstore_t *s, int32_t freq_hz, const navmsg_t *m, bool *fresh);

/* The messages, newest heard first */
int       navstore_count(const navstore_t *s);
navent_t *navstore_get(navstore_t *s, int i);
int       navstore_index(const navstore_t *s, const navent_t *e);

/* Title, translation, positions: made once, and again after a new copy */
void navstore_derive(navstore_t *s, navent_t *e);
/* After navtr_set_target(): each message translated again when next derived */
void navstore_retranslate(navstore_t *s);
void navstore_seen(navstore_t *s, navent_t *e);

/* A line of orig: 0 what it says, 1 the date-time group, the id or the station's name, 2 the reference */
int navstore_line_kind(const navent_t *e, int i);

/* For the Pi's translation: the sentences of a Turkish notice its model leaves (free text: where, why, which ships),
 * joined over the line ends; up to max, each malloc'ed (free them); the same on the radio and in navauto */
int navstore_pi_sentences(const navent_t *e, char **out, int max);

/* The messages heard on that frequency: how many, and the newest one's time (0 none) */
int navstore_on_freq(const navstore_t *s, int32_t freq_hz, time_t *last);

/* The band of a frequency: 518, 490, else HF */
navband_t navstore_band(int32_t freq_hz);

/* The positions of a text (deg min [sec] N/S/K/G/B, the same E/W/D/B/A), up to max; their line by '\n' counted */
int navstore_positions(const char *text, navpos_t *out, int max);

#ifdef __cplusplus
}
#endif
