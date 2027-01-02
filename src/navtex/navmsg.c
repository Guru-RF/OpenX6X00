/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - NAVTEX messages and their station, see navmsg.h
 */

#include "navmsg.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define LINE_MAX_LEN 1024

struct navmsg_asm {
    navmsg_cb_t cb;
    void       *user;
    time_t      t;              /* time of the last line that had one */
    bool        open;
    bool        keep_partial;
    navmsg_t    m;
    size_t      lines;          /* '\n' in the body */
    char        line[LINE_MAX_LEN];
    size_t      line_len;
};

navmsg_asm_t *navmsg_asm_create(navmsg_cb_t cb, void *userdata)
{
    navmsg_asm_t *a = calloc(1, sizeof(*a));

    if (!a)
        return NULL;
    a->m.text = malloc(NAVMSG_MAX_TEXT + 1);
    if (!a->m.text) {
        free(a);
        return NULL;
    }
    a->cb = cb;
    a->user = userdata;
    return a;
}

void navmsg_asm_destroy(navmsg_asm_t *a)
{
    if (!a)
        return;
    free(a->m.text);
    free(a);
}

static void append(navmsg_asm_t *a, const char *s, size_t n)
{
    if (a->m.len >= NAVMSG_MAX_TEXT) {
        a->m.cut = true;
        return;
    }
    if (a->m.len + n > NAVMSG_MAX_TEXT) {
        n = NAVMSG_MAX_TEXT - a->m.len;
        a->m.cut = true;
    }
    memcpy(a->m.text + a->m.len, s, n);
    a->m.len += n;
    a->m.text[a->m.len] = 0;
    for (size_t i = 0; i < n; i++)
        a->lines += s[i] == '\n';
}

static void emit(navmsg_asm_t *a)
{
    if (a->open && a->cb && (!a->m.partial || a->lines >= 3))
        a->cb(&a->m, a->user);
    a->open = false;
}

/* "311200 UTC DEC" with an optional " 26" or " 2026", spaces around allowed */
static bool dtg_line(const char *l)
{
    const char *p = l;
    int         i;

    while (isspace((unsigned char)*p)) p++;
    for (i = 0; i < 6; i++, p++)
        if (!isdigit((unsigned char)*p)) return false;
    if (strncmp(p, " UTC ", 5)) return false;
    p += 5;
    for (i = 0; i < 3; i++, p++)
        if (!isupper((unsigned char)*p)) return false;
    if (p[0] == ' ' && isdigit((unsigned char)p[1]) && isdigit((unsigned char)p[2])) {
        p += 3;
        if (isdigit((unsigned char)p[0]) && isdigit((unsigned char)p[1])) p += 2;
    }
    while (isspace((unsigned char)*p)) p++;
    return !*p;
}

/* "ZCZC" at s, then an optional space, 2 letters, 2 digits: the length, else 0 */
static size_t zczc_header(const char *s, char id[5])
{
    const char *p = s + 4;

    if (*p == ' ') p++;
    if (!isupper((unsigned char)p[0]) || !isupper((unsigned char)p[1]) ||
        !isdigit((unsigned char)p[2]) || !isdigit((unsigned char)p[3]))
        return 0;
    memcpy(id, p, 4);
    id[4] = 0;
    return (size_t)(p + 4 - s);
}

void navmsg_line(navmsg_asm_t *a, const char *line, time_t t)
{
    const char *l = line;

    if (t) a->t = t;
    if (a->open && a->lines >= 3 && dtg_line(l))
        emit(a);
    for (;;) {
        const char *z = strstr(l, "ZCZC");

        if (!a->open && a->keep_partial && z != l) {   /* text before any ZCZC: a message caught midway */
            const char *p = l;

            while (isspace((unsigned char)*p)) p++;
            if (p != z && *p) {
                a->open = true;
                a->m.id[0] = 0;
                a->m.t = a->t;
                a->m.end = a->m.cut = false;
                a->m.partial = true;
                a->m.len = 0;
                a->m.text[0] = 0;
                a->lines = 0;
            }
        }
        if (a->open) {
            const char *e = z ? NULL : strstr(l, "NNNN");

            if (z) {
                append(a, l, (size_t)(z - l));
                emit(a);
            } else if (e) {
                append(a, l, (size_t)(e - l));
                a->m.end = true;
                emit(a);
                l = e + 4;
                continue;
            } else {
                append(a, l, strlen(l));
                append(a, "\n", 1);
                break;
            }
        }
        if (!z) break;

        char   id[5];
        size_t n = zczc_header(z, id);

        if (!n) {
            l = z + 4;
            continue;
        }
        a->open = true;
        memcpy(a->m.id, id, 5);
        a->m.t = a->t;
        a->m.end = a->m.cut = a->m.partial = false;
        a->m.len = 0;
        a->m.text[0] = 0;
        a->lines = 0;
        l = z + n;
        while (isspace((unsigned char)*l)) l++;
        if (!*l) break;
    }
}

void navmsg_asm_keep_partial(navmsg_asm_t *a, bool on) { a->keep_partial = on; }

void navmsg_char(navmsg_asm_t *a, int c, time_t t)
{
    if (t) a->t = t;
    if (c == '\n' || a->line_len == LINE_MAX_LEN - 1) {
        a->line[a->line_len] = 0;
        a->line_len = 0;
        navmsg_line(a, a->line, 0);
        if (c == '\n') return;
    }
    if (c == '\r' || c == 0) return;
    a->line[a->line_len++] = (char)c;
}

void navmsg_flush(navmsg_asm_t *a)
{
    if (a->line_len) {
        a->line[a->line_len] = 0;
        a->line_len = 0;
        navmsg_line(a, a->line, 0);
    }
    emit(a);
}

/* ------------------------------------------------------------------ stations */

/* Candidates for a band and letter, first whose words appear in the text ("|" between
 * them, NULL for any). After the dxinfocentre list of 26/09/2026 and what was heard. */
typedef struct {
    navband_t    band;
    char         b1;
    const char  *words;
    navstation_t st;
} cand_t;

static const cand_t cands[] = {
    {NAVBAND_518, 'A', "BREST|METEO-FRANCE|BISCAY|CORSEN", {"Brest (Corsen)", "FR", "en"}},
    {NAVBAND_518, 'B', NULL, {"Bodø", "NO", "en"}},
    {NAVBAND_518, 'D', "FAROE", {"Faroe Islands", "FO", "en"}},
    {NAVBAND_518, 'D', NULL, {"La Coruña", "ES", "en"}},
    {NAVBAND_518, 'E', NULL, {"Niton", "GB", "en"}},
    {NAVBAND_518, 'F', NULL, {"Tallinn", "EE", "en"}},
    {NAVBAND_518, 'G', NULL, {"Cullercoats", "GB", "en"}},
    {NAVBAND_518, 'I', NULL, {"Grimeton", "SE", "en"}},
    {NAVBAND_518, 'J', NULL, {"Gislövshammar", "SE", "en"}},
    {NAVBAND_518, 'K', NULL, {"Niton (K)", "GB", "en"}},
    {NAVBAND_518, 'L', NULL, {"Rogaland", "NO", "en"}},
    {NAVBAND_518, 'M', NULL, {"Tjøme", "NO", "en"}},
    {NAVBAND_518, 'N', NULL, {"Ørlandet", "NO", "en"}},
    {NAVBAND_518, 'O', "SICILY|MALTA|LAMPEDUSA|LIBYA|TUNISIA", {"Malta", "MT", "en"}},
    {NAVBAND_518, 'O', NULL, {"Portpatrick", "GB", "en"}},
    {NAVBAND_518, 'P', NULL, {"Netherlands (Den Helder)", "NL", "en"}},
    {NAVBAND_518, 'Q', "SPLIT|ADRIATIC|CROATIA", {"Split", "HR", "en"}},
    {NAVBAND_518, 'Q', NULL, {"Malin Head", "IE", "en"}},
    {NAVBAND_518, 'R', "MADDALENA|SARDINIA|TYRRHEN", {"La Maddalena", "IT", "en"}},
    {NAVBAND_518, 'R', "ICELAND", {"Saudanes", "IS", "en"}},
    {NAVBAND_518, 'R', NULL, {"Cencomar (Lisbon)", "PT", "en"}},
    {NAVBAND_518, 'S', NULL, {"Hamburg", "DE", "en"}},
    {NAVBAND_518, 'T', NULL, {"Oostende", "BE", "en"}},
    {NAVBAND_518, 'U', NULL, {"Mondolfo", "IT", "en"}},
    {NAVBAND_518, 'V', "SELLIA|IONIAN|CALABRIA", {"Sellia Marina", "IT", "en"}},
    {NAVBAND_518, 'V', NULL, {"Oostende (V)", "BE", "en"}},
    {NAVBAND_518, 'W', "TOULON|LION|CORSE|CORSICA", {"Toulon", "FR", "en"}},
    {NAVBAND_518, 'W', NULL, {"Valentia", "IE", "en"}},
    {NAVBAND_518, 'X', "BALEARES|AMPOSTA|VALENCIA", {"Cabo la Nao", "ES", "en"}},
    {NAVBAND_518, 'X', NULL, {"Reykjavik", "IS", "en"}},
    {NAVBAND_490, 'A', NULL, {"Canarias", "ES", "es"}},
    {NAVBAND_490, 'B', NULL, {"Oostende", "BE", "nl"}},
    {NAVBAND_490, 'C', NULL, {"Portpatrick", "GB", "en"}},
    {NAVBAND_490, 'E', "MONDOLFO", {"Mondolfo", "IT", "it"}},
    {NAVBAND_490, 'E', NULL, {"Brest (Corsen)", "FR", "fr"}},
    {NAVBAND_490, 'F', NULL, {"Split", "HR", "hr"}},
    {NAVBAND_490, 'G', NULL, {"Cencomar (Lisbon)", "PT", "pt"}},
    {NAVBAND_490, 'I', NULL, {"Niton", "GB", "en"}},
    {NAVBAND_490, 'L', NULL, {"Hamburg", "DE", "de"}},
    {NAVBAND_490, 'M', NULL, {"Cabo la Nao", "ES", "es"}},
    {NAVBAND_490, 'N', NULL, {"Piombino", "IT", "it"}},
    {NAVBAND_490, 'P', NULL, {"Kerkyra (Corfu)", "GR", "el"}},
    {NAVBAND_490, 'S', NULL, {"Toulon", "FR", "fr"}},
    {NAVBAND_490, 'T', "TARIFA|CADIZ|GIBRALTAR|ESTRECHO|ALGECIRAS|HUELVA", {"Tarifa", "ES", "es"}},   /* same letter, Spanish */
    {NAVBAND_490, 'T', NULL, {"Niton (French)", "GB", "fr"}},
    {NAVBAND_490, 'U', NULL, {"Cullercoats", "GB", "en"}},
    {NAVBAND_490, 'W', "SELLIA", {"Sellia Marina", "IT", "it"}},
    {NAVBAND_490, 'W', NULL, {"La Coruña", "ES", "es"}},
    {NAVBAND_HF, 'M', NULL, {"Türk Radyo (HF)", "TR", "tr"}},
    {NAVBAND_HF, 'S', NULL, {"Iráklio (HF)", "GR", "en"}},
};

static bool any_word(const char *words, const char *text)
{
    char w[32];

    while (*words) {
        size_t n = strcspn(words, "|");

        if (n < sizeof(w)) {
            memcpy(w, words, n);
            w[n] = 0;
            if (strstr(text, w)) return true;
        }
        words += n + (words[n] == '|');
    }
    return false;
}

const navstation_t *navstation_find(navband_t band, char b1, const char *text)
{
    for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
        const cand_t *c = &cands[i];

        if (c->band == band && c->b1 == b1 && (!c->words || any_word(c->words, text)))
            return &c->st;
    }
    return NULL;
}
