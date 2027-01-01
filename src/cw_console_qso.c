/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the CW Console's text (cw_console_qso.h)
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "cw_console_qso.h"

#include "cw_parse.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define WORD_MAX 65     /* a word for cw_parse.c, with its NUL */

static char    text[CWQ_TEXT + 1];
static uint8_t side[CWQ_TEXT + 1];
static size_t  len;
static char    mine[CWQ_CALL];
static char    calls[CWQ_CALLS][CWQ_CALL];
static bool    sure[CWQ_CALLS];
static int     n_calls;
static char    sender[CWQ_CALL];
static char    report[4];

void cwq_clear(const char *my_call) {
    len = 0;
    text[0] = 0;
    n_calls = 0;
    sender[0] = report[0] = 0;
    snprintf(mine, sizeof(mine), "%s", my_call ? my_call : "");
}

const char *cwq_text(void) {
    return text;
}

cwq_side_t cwq_side(size_t at) {
    return at < len ? (cwq_side_t)side[at] : CWQ_RX;
}

const char *cwq_call(int i) {
    return i >= 0 && i < n_calls ? calls[i] : NULL;
}

bool cwq_call_sure(int i) {
    return i >= 0 && i < n_calls && sure[i];
}

const char *cwq_sender(void) {
    return sender;
}

void cwq_forget_sender(void) {
    sender[0] = 0;
}

const char *cwq_report(void) {
    return report;
}

/* Room for n more: the oldest line goes, or of one endless line its first words */
static void make_room(size_t n) {
    while (len + n > CWQ_TEXT && len) {
        const char *nl   = memchr(text, '\n', len);
        size_t      drop = nl ? (size_t)(nl - text) + 1 : len / 4 + 1;

        if (!nl) {
            while (drop < len && text[drop - 1] != ' ') {
                drop++;
            }
        }
        memmove(text, text + drop, len - drop + 1);
        memmove(side, side + drop, len - drop);
        len -= drop;
    }
}

static void put(cwq_side_t who, char c) {
    make_room(1);
    if (len < CWQ_TEXT) {
        side[len]   = who;
        text[len++] = c;
        text[len]   = 0;
    }
}

static void heard_call(const char *w, size_t n, bool is_sure, bool after_de) {
    char call[CWQ_CALL];
    int  at = n_calls < CWQ_CALLS ? n_calls : CWQ_CALLS - 1;

    if (n >= sizeof(call) || (strlen(mine) == n && !strncasecmp(w, mine, n))) {
        return;
    }
    snprintf(call, sizeof(call), "%.*s", (int)n, w);
    for (int i = 0; i < n_calls; i++) {
        if (!strcmp(calls[i], call)) {
            is_sure = is_sure || sure[i];
            at      = i;
            break;
        }
    }
    if (at == n_calls) {
        n_calls++;
    }
    for (int i = at; i > 0; i--) {      /* to the front */
        memcpy(calls[i], calls[i - 1], CWQ_CALL);
        sure[i] = sure[i - 1];
    }
    memcpy(calls[0], call, CWQ_CALL);
    sure[0] = is_sure;
    if (is_sure && after_de) {
        memcpy(sender, call, CWQ_CALL);
    }
}

/* A report as its figures: 5NN, 57N, 5T9 (N is 9, T is 0, A is 1, E is 5 as they are cut in CW) */
static bool as_report(const char *w, size_t n, char out[4]) {
    if (n != 3) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        char c = w[i] == 'N' ? '9' : w[i] == 'A' ? '1' : w[i] == 'E' ? '5' : w[i];

        if (c < '1' || c > '9') {
            return false;
        }
        out[i] = c;
    }
    out[3] = 0;
    return out[0] <= '5';
}

/* The heard word at start is finished: split, then each of its words read */
static void word_done(size_t start) {
    char   raw[WORD_MAX], out[WORD_MAX * 2 + 1];
    size_t n = len - start, m;

    if (n == 0) {
        return;
    }
    if (n < WORD_MAX) {
        memcpy(raw, text + start, n);
        m = cw_parse_split(raw, n, text, out, sizeof(out));
        if (m > n) {
            make_room(m - n);
            /* the oldest line may have gone: the word is still the last thing of the text */
            if (len >= n && len - n + m <= CWQ_TEXT) {
                start = len - n;
                memcpy(text + start, out, m);
                memset(side + start, CWQ_RX, m);
                len       = start + m;
                text[len] = 0;
            }
        }
    }
    for (size_t p = start; p < len;) {
        size_t k = strcspn(text + p, " ");

        if (k && cw_parse_is_call(text + p, k)) {
            /* after DE: the word before it in this line */
            bool de = p >= 3 && !strncmp(text + p - 3, "DE ", 3) && (p == 3 || strchr(" \n", text[p - 4]));

            heard_call(text + p, k, cw_parse_confirmed(text, text + p, k), de);
        } else if (k && cw_parse_class(text + p, k) == CWP_RST) {
            char r[4];

            if (as_report(text + p, k, r)) {
                memcpy(report, r, sizeof(report));
            }
        }
        p += k + 1;
    }
}

void cwq_add(cwq_side_t who, const char *add) {
    for (; *add; add++) {
        char c = (unsigned char)*add < ' ' ? ' ' : *add;
        bool other = len && text[len - 1] != '\n' && side[len - 1] != who;
        bool heard = who == CWQ_RX;

        if (other) {
            if (text[len - 1] == ' ') {     /* the line before ends with its last word */
                text[--len] = 0;
            } else if (side[len - 1] == CWQ_RX) {
                size_t start = len;

                while (start && !strchr(" \n", text[start - 1])) {
                    start--;
                }
                word_done(start);
            }
            if (c == ' ') {
                continue;       /* a turn does not start with a blank: the line comes with its first character */
            }
            put(who, '\n');
            side[len - 1] = who;
        }
        if (c == ' ') {
            if (!len || strchr(" \n", text[len - 1])) {
                continue;
            }
            if (heard) {
                size_t start = len;

                while (start && !strchr(" \n", text[start - 1])) {
                    start--;
                }
                word_done(start);
            }
        }
        put(who, c);
    }
}

void cwq_break(void) {
    if (!len || text[len - 1] == '\n') {
        return;
    }
    if (text[len - 1] == ' ') {
        text[--len] = 0;
    } else if (side[len - 1] == CWQ_RX) {
        size_t start = len;

        while (start && !strchr(" \n", text[start - 1])) {
            start--;
        }
        word_done(start);
    }
    put((cwq_side_t)side[len - 1], '\n');
}

bool cwq_expand(const char *msg, const char *dx, const char *rst, char *out, size_t size) {
    size_t o = 0;

    if (!size) {
        return false;
    }
    out[0] = 0;
    while (*msg) {
        const char *fill = NULL;
        char        cut[4];

        /* {HIS} is the keyer's word for the last call on the main screen's panel: here the console's station */
        if (!strncasecmp(msg, "{DX}", 4) || !strncasecmp(msg, "{HIS}", 5)) {
            if (!dx || !dx[0]) {
                out[0] = 0;
                return false;
            }
            fill = dx;
            msg += msg[1] == 'D' || msg[1] == 'd' ? 4 : 5;
        } else if (!strncasecmp(msg, "{RST}", 5)) {
            snprintf(cut, sizeof(cut), "%.3s", rst && rst[0] ? rst : "599");
            for (char *p = cut; *p; p++) {
                *p = *p == '9' ? 'N' : *p;
            }
            fill = cut;
            msg += 5;
        }
        if (fill) {
            size_t k = strlen(fill);

            if (o + k + 1 > size) {
                out[0] = 0;
                return false;
            }
            for (size_t i = 0; i < k; i++) {
                out[o++] = toupper((unsigned char)fill[i]);
            }
            continue;
        }
        if (o + 2 > size) {
            out[0] = 0;
            return false;
        }
        /* {CALL} stays as it is written for the keyer; the rest in upper case */
        out[o++] = toupper((unsigned char)*msg++);
    }
    out[o] = 0;
    return true;
}

bool cwq_is_call(const char *t, char call[CWQ_CALL]) {
    size_t n;

    while (*t == ' ') {
        t++;
    }
    n = strcspn(t, " ");
    if (!n || n >= CWQ_CALL || t[n + strspn(t + n, " ")]) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        call[i] = toupper((unsigned char)t[i]);
    }
    call[n] = 0;
    return cw_parse_is_call(call, n);
}
