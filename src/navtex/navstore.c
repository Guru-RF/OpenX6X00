/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - the NAVTEX messages kept, see navstore.h
 *
 *  The file: a record a copy, "\x1e<time> <freq Hz> <id>\n" then its text; "\x1f<freq Hz> <id>\n" marks a message
 *  opened. Written as they come; made again, only what is kept, when it has grown past twice that.
 */

#define _GNU_SOURCE
#include "navstore.h"

#include "navfu.h"
#include "navtr.h"
#include "rx.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct navstore {
    char      *path;
    navent_t **e;        /* newest heard first */
    int        n, cap;
    char     **w;        /* the words of the copies, sorted, and in how many copies each */
    int       *wc;
    int        nw, capw;
    long       bytes_kept;   /* what a rewrite would write, to know when the file has grown too much */
};

/* ------------------------------------------------------------------ words, for the merging */

static int wfind(const navstore_t *s, const char *w, bool *found)
{
    int lo = 0, hi = s->nw;

    while (lo < hi) {
        int mid = (lo + hi) / 2, c = strcmp(s->w[mid], w);

        if (!c) {
            *found = true;
            return mid;
        }
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    *found = false;
    return lo;
}

static void words_count(navstore_t *s, const char *text)
{
    char  *t = strdup(text), *save = NULL;
    char **seen = NULL;
    int    ns = 0;

    if (!t) return;
    for (char *w = strtok_r(t, " \t\n", &save); w; w = strtok_r(NULL, " \t\n", &save)) {
        bool dup = false, found;
        int  i;

        for (int k = 0; k < ns && !dup; k++) dup = !strcmp(seen[k], w);
        if (dup) continue;
        char **v = realloc(seen, sizeof(char *) * (size_t)(ns + 1));

        if (!v) break;
        seen = v;
        seen[ns++] = w;
        i = wfind(s, w, &found);
        if (found) {
            s->wc[i]++;
            continue;
        }
        if (s->nw == s->capw) {
            int    cap = s->capw ? s->capw * 2 : 1024;
            char **nw = realloc(s->w, sizeof(char *) * (size_t)cap);
            int   *nc;

            if (!nw) break;
            s->w = nw;
            nc = realloc(s->wc, sizeof(int) * (size_t)cap);
            if (!nc) break;
            s->wc = nc;
            s->capw = cap;
        }
        char *d = strdup(w);

        if (!d) break;
        memmove(s->w + i + 1, s->w + i, sizeof(char *) * (size_t)(s->nw - i));
        memmove(s->wc + i + 1, s->wc + i, sizeof(int) * (size_t)(s->nw - i));
        s->w[i] = d;
        s->wc[i] = 1;
        s->nw++;
    }
    free(seen);
    free(t);
}

static int word_freq(const char *w, void *u)
{
    const navstore_t *s = u;
    bool              found;
    int               i = wfind(s, w, &found);

    return found ? s->wc[i] : 0;
}

/* ------------------------------------------------------------------ entries */

navband_t navstore_band(int32_t f)
{
    if (f > 515000 && f < 521000) return NAVBAND_518;
    if (f > 487000 && f < 493000) return NAVBAND_490;
    return NAVBAND_HF;
}

static void underive(navent_t *e)
{
    for (int i = 0; i < e->norig; i++) free(e->orig[i]);
    free(e->orig);
    for (int i = 0; i < e->nfr; i++) free(e->fr[i]);
    free(e->fr);
    e->orig = e->fr = NULL;
    e->norig = e->nfr = 0;
    e->derived = false;
}

static void ent_free(navent_t *e)
{
    if (!e) return;
    underive(e);
    for (int i = 0; i < NAVSTORE_COPIES; i++) free(e->copy[i]);
    free(e);
}

static navent_t *find(navstore_t *s, navband_t band, const char *id, int *at)
{
    for (int i = 0; i < s->n; i++)
        if (s->e[i]->band == band && !strcmp(s->e[i]->id, id)) {
            *at = i;
            return s->e[i];
        }
    return NULL;
}

static long rec_bytes(const navent_t *e)
{
    long b = 48;

    for (int i = 0; i < NAVSTORE_COPIES; i++)
        if (e->copy[i]) b += 40 + (long)strlen(e->copy[i]);
    return b;
}

/* The copy into e, and the store's words; false out of memory */
static bool put_copy(navstore_t *s, navent_t *e, const char *text, time_t t)
{
    char *d = strdup(text);
    int   k;

    if (!d) return false;
    for (k = 0; k < NAVSTORE_COPIES && e->copy[k]; k++) {}
    if (k == NAVSTORE_COPIES) {   /* full: the oldest goes */
        free(e->copy[0]);
        memmove(e->copy, e->copy + 1, sizeof(char *) * (NAVSTORE_COPIES - 1));
        memmove(e->copy_t, e->copy_t + 1, sizeof(time_t) * (NAVSTORE_COPIES - 1));
        k = NAVSTORE_COPIES - 1;
    }
    e->copy[k] = d;
    e->copy_t[k] = t;
    e->ncopies++;
    if (!e->first || t < e->first) e->first = t;
    if (t > e->last) e->last = t;
    underive(e);
    words_count(s, text);
    return true;
}

/* The language of a message with no station (caught midway on 490 kHz or HF): the one whose rules leave the
 * fewest words of its first lines untranslated. With prefer (the station's), that one unless another leaves clearly
 * fewer: on 490 kHz a station is known by one letter only, and a British inshore forecast heard from far off takes
 * the letter of a Dutch station */
static const char *guess_lang_ex(const char *text, const char *prefer)
{
    static const char *const langs[] = {"en", "nl", "de", "es", "it", "hr", "pt", "el", "tr"};
    const char *best = NULL;
    int         best_unknown = 0, prefer_unknown = -1;
    char        line[512];

    for (size_t k = 0; k < sizeof(langs) / sizeof(langs[0]); k++) {
        int         unknown = 0, known = 0, nl = 0;
        const char *p = text;

        while (*p && nl < 8) {
            size_t n = strcspn(p, "\n");

            snprintf(line, sizeof(line), "%.*s", (int)(n < sizeof(line) - 1 ? n : sizeof(line) - 1), p);
            p += n + (p[n] == '\n');
            if (!line[0]) continue;
            nl++;
            navtr_count_t c = {0, 0};
            char         *t = strcmp(langs[k], "tr") ? navtr_line(langs[k], line, false, &c) : navtr_tr_line(line, &c);

            free(t);
            unknown += c.unknown;
            known += c.known;
        }
        if (prefer && !strcmp(prefer, langs[k])) prefer_unknown = unknown;
        if (known > unknown && (!best || unknown < best_unknown)) {
            best = langs[k];
            best_unknown = unknown;
        }
    }
    if (prefer && (!best || prefer_unknown < 0 || prefer_unknown < best_unknown * 2 + 4)) return prefer;
    return best;
}

static const char *guess_lang(const char *text) { return guess_lang_ex(text, NULL); }

/* A message caught midway is kept when it reads as one: 8 words or more, and a language whose rules know most of
 * them, or half of them NAVTEX's own (noise between two messages decodes to letters too) */
static bool partial_ok(const char *text)
{
    int  words = 0, known = 0, n = 0;
    char w[32];

    for (const char *p = text;; p++) {
        if (isalpha((unsigned char)*p)) {
            if (n < (int)sizeof(w) - 1) w[n++] = (char)toupper((unsigned char)*p);
            continue;
        }
        if (n >= 2) {
            w[n] = 0;
            words++;
            known += navfu_known(w);
        }
        n = 0;
        if (!*p) break;
    }
    if (words < 8) return false;
    const char *lang = guess_lang(text);

    if (!lang) return known * 2 >= words;
    /* in its language, 65 % of the words translated: a copy too damaged to read is not kept */
    int         k = 0, u = 0;
    char        line[512];

    for (const char *p = text; *p;) {
        size_t n = strcspn(p, "\n");

        snprintf(line, sizeof(line), "%.*s", (int)(n < sizeof(line) - 1 ? n : sizeof(line) - 1), p);
        p += n + (p[n] == '\n');
        navtr_count_t c = {0, 0};
        char         *t = strcmp(lang, "tr") ? navtr_line(lang, line, false, &c) : navtr_tr_line(line, &c);

        free(t);
        k += c.known;
        u += c.unknown;
    }
    return u * 100 <= (k + u) * 35;
}

/* A line of noise at either end of a copy caught midway: in its language (lang, NULL: not known) it has more words
 * left untranslated than translated, or it has under 3 words and none known */
static navstore_t *s_freq;   /* the store whose words count in noise_line (navstore_add) */
static int        word_freq(const char *w, void *u);

static bool noise_line(const char *l, size_t len, const char *lang)
{
    char line[512];
    int  words = 0, n = 0;

    snprintf(line, sizeof(line), "%.*s", (int)(len < sizeof(line) - 1 ? len : sizeof(line) - 1), l);
    int sym = 0;

    for (const char *p = line; *p; p++) sym += strchr("#$!&;\"'?%", *p) != NULL;
    if (sym >= 3) return true;   /* figures shift taken in noise: these signs are seldom in a message */
    for (const char *p = line;; p++) {
        if (isalnum((unsigned char)*p)) {
            n++;
            continue;
        }
        words += n > 0;
        n = 0;
        if (!*p) break;
    }
    if (words < 3) {   /* short: noise unless a word of it is NAVTEX's own */
        char w[32];

        n = 0;
        for (const char *p = line;; p++) {
            if (isalpha((unsigned char)*p)) {
                if (n < (int)sizeof(w) - 1) w[n++] = (char)toupper((unsigned char)*p);
                continue;
            }
            if (n >= 2) {
                w[n] = 0;
                if (navfu_known(w)) return false;
            }
            n = 0;
            if (!*p) break;
        }
        return true;
    }
    /* a word that cannot be one (no vowel, 5 consonants running, odd signs: navfu_score -2), and half of the
     * words not known, numbers or often heard */
    int bad = 0, weak = 0, tok = 0;

    (void)lang;
    for (char *p = line; *p;) {
        while (*p == ' ') p++;
        if (!*p) break;
        char  *q = p + strcspn(p, " ");
        char   c = *q;
        int    sc;

        *q = 0;
        sc = navfu_score(p, s_freq ? word_freq : NULL, s_freq);
        *q = c;
        tok++;
        bad += sc < 0;
        weak += sc <= 0;
        p = q;
    }
    return bad && weak * 2 >= tok;
}

/* The copy without its noise lines at the start and at the end, NULL when 3 lines are not left; malloc'd */
static char *trim_noise(const char *text, const char *lang)
{
    const char *b = text, *e = text + strlen(text);
    int         lines = 0;

    while (*b) {
        size_t n = strcspn(b, "\n");

        if (n && !noise_line(b, n, lang)) break;
        b += n + (b[n] == '\n');
    }
    while (e > b) {
        const char *l = e;

        while (l > b && l[-1] == '\n') l--;
        const char *st = l;

        while (st > b && st[-1] != '\n') st--;
        if (l > st && !noise_line(st, (size_t)(l - st), lang)) break;
        e = st;
    }
    for (const char *p = b; p < e; p++) lines += *p == '\n';
    if (lines + (e > b && e[-1] != '\n') < 3) return NULL;
    size_t n = (size_t)(e - b);
    char  *r = malloc(n + 2);

    if (r) {
        memcpy(r, b, n);
        r[n] = 0;
        if (n && r[n - 1] != '\n') strcat(r, "\n");
    }
    return r;
}

#define SAME_WINDOW (24 * 3600L)   /* a copy caught midway and a whole one: the same message within a day */

/* The entry of the same band whose newest copy is that text's message, partial ones or whole ones */
static navent_t *same_as(navstore_t *s, navband_t band, const char *text, time_t t, bool partial, int *at)
{
    for (int i = 0; i < s->n; i++) {
        navent_t *e = s->e[i];

        if (e->band != band || (e->id[0] == '~') != partial || labs((long)(e->last - t)) > SAME_WINDOW) continue;
        for (int k = NAVSTORE_COPIES - 1; k >= 0; k--)
            if (e->copy[k]) {
                const char *c = e->copy[k];
                bool        same = !partial ? navfu_within(text, c)                       /* text caught midway */
                                   : strlen(text) > strlen(c) ? navfu_within(c, text) : navfu_within(text, c);

                if (same) {
                    *at = i;
                    return e;
                }
                break;
            }
    }
    return NULL;
}

/* A copy in: the entry, made when new (at the top when its time is the newest). An id "~..." is a copy caught
 * midway (navstore_add): dropped when it does not read as a message or when its message is already whole, else
 * with the partial copies of its message; a whole copy takes the place of its message's partial ones */
static navent_t *add(navstore_t *s, int32_t freq, const char *id, const char *text, time_t t, bool *fresh)
{
    navband_t band = navstore_band(freq);
    int       at = -1;
    navent_t *e = NULL;

    if (id[0] == '~') {
        if (!partial_ok(text) || same_as(s, band, text, t, false, &at)) return NULL;
        e = same_as(s, band, text, t, true, &at);
    }
    if (!e) e = find(s, band, id, &at);
    if (!e && id[0] != '~' && (e = same_as(s, band, text, t, true, &at))) {   /* its partial copies go */
        s->bytes_kept -= rec_bytes(e);
        for (int k = 0; k < NAVSTORE_COPIES; k++) {
            free(e->copy[k]);
            e->copy[k] = NULL;
        }
        e->ncopies = 0;
        e->first = e->last = 0;
        memcpy(e->id, id, 4);
        e->id[4] = 0;
        e->st = navstation_find(band, id[0], text);
        s->bytes_kept += rec_bytes(e);
    }

    *fresh = !e;
    if (!e) {
        if (s->n == s->cap) {
            int        cap = s->cap ? s->cap * 2 : 256;
            navent_t **v = realloc(s->e, sizeof(navent_t *) * (size_t)cap);

            if (!v) return NULL;
            s->e = v;
            s->cap = cap;
        }
        if (!(e = calloc(1, sizeof(*e)))) return NULL;
        e->freq_hz = freq;
        e->band = band;
        memcpy(e->id, id, 4);
        e->id[4] = 0;
        e->st = navstation_find(band, id[0], text);
        s->e[s->n] = e;
        at = s->n++;
    } else
        s->bytes_kept -= rec_bytes(e);
    if (!put_copy(s, e, text, t)) {
        s->bytes_kept += rec_bytes(e);
        return e->ncopies ? e : NULL;
    }
    e->freq_hz = freq;
    if (!e->st) e->st = navstation_find(band, id[0], text);
    s->bytes_kept += rec_bytes(e);
    /* newest first: up while the one above is older */
    while (at > 0 && s->e[at - 1]->last <= e->last) {
        s->e[at] = s->e[at - 1];
        s->e[--at] = e;
    }
    return e;
}

/* Too many, or too old: the last ones go */
static void trim(navstore_t *s, time_t now)
{
    while (s->n > 0 && (s->n > NAVSTORE_MAX || (now && s->e[s->n - 1]->last < now - NAVSTORE_DAYS * 86400L))) {
        s->bytes_kept -= rec_bytes(s->e[s->n - 1]);
        ent_free(s->e[--s->n]);
    }
}

/* ------------------------------------------------------------------ the file */

static void rec_write(FILE *f, int32_t freq, const char *id, const char *text, time_t t)
{
    size_t n = strlen(text);

    fprintf(f, "\x1e%lld %d %.4s\n", (long long)t, (int)freq, id);
    fwrite(text, 1, n, f);
    if (n && text[n - 1] != '\n') fputc('\n', f);
}

static void rewrite(navstore_t *s)
{
    char  tmp[512];
    FILE *f;

    if (!s->path) return;
    snprintf(tmp, sizeof(tmp), "%s.new", s->path);
    if (!(f = fopen(tmp, "w"))) return;
    for (int i = s->n - 1; i >= 0; i--) {
        navent_t *e = s->e[i];

        for (int k = 0; k < NAVSTORE_COPIES; k++)
            if (e->copy[k]) rec_write(f, e->freq_hz, e->id, e->copy[k], e->copy_t[k]);
        if (e->seen) fprintf(f, "\x1f%d %s\n", (int)e->freq_hz, e->id);
    }
    if (fclose(f) == 0) rename(tmp, s->path);
    else remove(tmp);
}

static void load(navstore_t *s)
{
    FILE   *f = fopen(s->path, "r");
    char   *buf = NULL, *p;
    size_t  len = 0;
    struct stat st;

    if (!f) return;
    if (fstat(fileno(f), &st) == 0 && st.st_size > 0 && (buf = malloc((size_t)st.st_size + 1))) {
        len = fread(buf, 1, (size_t)st.st_size, f);
        buf[len] = 0;
    }
    fclose(f);
    if (!buf) return;
    p = buf;
    while ((p = strpbrk(p, "\x1e\x1f"))) {
        char      kind = *p++, id[5] = {0};
        long long t = 0;
        int       freq = 0, used = 0;
        char     *nl = strchr(p, '\n'), *end;

        if (!nl) break;
        *nl = 0;
        if (kind == '\x1f') {
            if (sscanf(p, "%d %4s", &freq, id) == 2) {
                int       at;
                navent_t *e = find(s, navstore_band(freq), id, &at);

                if (e) e->seen = true;
            }
            p = nl + 1;
            continue;
        }
        if (sscanf(p, "%lld %d %4s%n", &t, &freq, id, &used) < 3 || strlen(id) != 4) {
            p = nl + 1;
            continue;
        }
        end = strpbrk(nl + 1, "\x1e\x1f");
        char save = end ? *end : 0;

        if (end) *end = 0;
        bool fresh;

        add(s, freq, id, nl + 1, (time_t)t, &fresh);
        if (end) *end = save;
        p = end ? end : nl + 1 + strlen(nl + 1);
    }
    free(buf);
}

navstore_t *navstore_open(const char *path)
{
    navstore_t *s = calloc(1, sizeof(*s));
    struct stat st;

    if (!s) return NULL;
    if (path && !(s->path = strdup(path))) {
        free(s);
        return NULL;
    }
    if (path) {
        load(s);
        trim(s, time(NULL));
        if (stat(path, &st) == 0 && st.st_size > 2 * s->bytes_kept + 65536) rewrite(s);
    }
    return s;
}

void navstore_close(navstore_t *s)
{
    if (!s) return;
    for (int i = 0; i < s->n; i++) ent_free(s->e[i]);
    free(s->e);
    for (int i = 0; i < s->nw; i++) free(s->w[i]);
    free(s->w);
    free(s->wc);
    free(s->path);
    free(s);
}

navent_t *navstore_add(navstore_t *s, int32_t freq_hz, const navmsg_t *m, bool *fresh)
{
    navent_t *e;
    bool      f = false;
    const char *p = m->text;

    char        id[5];
    time_t      t = m->t ? m->t : time(NULL);

    while (p && (*p == ' ' || *p == '\n')) p++;
    if (!p || !*p) return NULL;
    if (m->partial) {   /* "~" and the minute in base 36, round in 32 days: longer than a message is kept */
        static const char b36[] = "0123456789abcdefghijklmnopqrstuvwxyz";
        long              k = (long)(t / 60) % 46656;
        int               at;

        for (int tries = 0; tries < 50; tries++, k = (k + 1) % 46656) {
            snprintf(id, sizeof(id), "~%c%c%c", b36[k / 1296], b36[k / 36 % 36], b36[k % 36]);
            if (!find(s, navstore_band(freq_hz), id, &at)) break;
        }
    } else {
        if (strlen(m->id) != 4) return NULL;
        memcpy(id, m->id, 5);
    }
    s_freq = s;
    char *trimmed = m->partial ? trim_noise(m->text, navstore_band(freq_hz) == NAVBAND_518 ? "en" : guess_lang(m->text)) : NULL;

    s_freq = NULL;
    const char *text = m->partial ? trimmed : m->text;

    if (!text) return NULL;
    e = add(s, freq_hz, id, text, t, &f);
    if (e && s->path) {
        FILE *fl = fopen(s->path, "a");

        if (fl) {
            rec_write(fl, freq_hz, id, text, t);
            fclose(fl);
        }
    }
    free(trimmed);
    if (!e) return NULL;
    trim(s, 0);
    if (fresh) *fresh = f;
    return navstore_index(s, e) >= 0 ? e : NULL;
}

int navstore_count(const navstore_t *s) { return s ? s->n : 0; }

navent_t *navstore_get(navstore_t *s, int i) { return s && i >= 0 && i < s->n ? s->e[i] : NULL; }

int navstore_index(const navstore_t *s, const navent_t *e)
{
    for (int i = 0; s && i < s->n; i++)
        if (s->e[i] == e) return i;
    return -1;
}

void navstore_seen(navstore_t *s, navent_t *e)
{
    if (e->seen) return;
    e->seen = true;
    if (s->path) {
        FILE *f = fopen(s->path, "a");

        if (f) {
            fprintf(f, "\x1f%d %s\n", (int)e->freq_hz, e->id);
            fclose(f);
        }
    }
}

int navstore_on_freq(const navstore_t *s, int32_t f, time_t *last)
{
    int n = 0;

    if (last) *last = 0;
    for (int i = 0; s && i < s->n; i++)
        if (abs(s->e[i]->freq_hz - f) < 300) {
            if (last && s->e[i]->last > *last) *last = s->e[i]->last;
            n++;
        }
    return n;
}

/* ------------------------------------------------------------------ positions */

#define POS_RX "\\b(\\d{1,2})[ -]?(\\d{2}(?:[.,]\\d{1,3})?) ?([NSKG])\\b[ ,/-]*(\\d{1,3})[ -]?(\\d{2}(?:[.,]\\d{1,3})?) ?([EWDB])\\b"

int navstore_positions(const char *text, navpos_t *out, int max)
{
    static rx_t *rx;
    int          n = 0, from = 0, len = (int)strlen(text), line = 0, lpos = 0;
    rx_caps_t    c;
    char        *t = strdup(text);

    if (!t) return 0;
    for (char *q = t; *q; q++)   /* positions run over the line ends */
        if (*q == '\n') *q = ' ';
    if (!rx) rx = rx_compile(POS_RX);
    while (rx && n < max && from <= len && rx_exec(rx, t, len, from, RX_SEARCH, &c)) {
        char   g[6][16];
        double la, lam, lo, lom;

        for (int k = 0; k < 6; k++) {
            int l = c.eo[k + 1] - c.so[k + 1];

            if (l > 15) l = 15;
            memcpy(g[k], t + c.so[k + 1], (size_t)l);
            g[k][l] = 0;
            for (char *q = g[k]; *q; q++)
                if (*q == ',') *q = '.';
        }
        la = atof(g[0]);
        lam = atof(g[1]);
        lo = atof(g[3]);
        lom = atof(g[4]);
        while (lpos < c.so[0]) line += text[lpos++] == '\n';
        if (la <= 90 && lam < 60 && lo <= 180 && lom < 60) {
            out[n].lat = (la + lam / 60) * (strchr("SG", g[2][0]) ? -1 : 1);
            out[n].lon = (lo + lom / 60) * (strchr("WB", g[5][0]) ? -1 : 1);
            out[n].line = line;
            n++;
        }
        from = c.eo[0] > c.so[0] ? c.eo[0] : c.eo[0] + 1;
    }
    free(t);
    return n;
}

/* ------------------------------------------------------------------ what a message says */

static navkind_t kind_of(char b2)
{
    switch (b2) {
        case 'A': case 'L': case 'J': case 'K': case 'G': case 'H': return NAVKIND_NAV;
        case 'B': return NAVKIND_WARN;
        case 'E': case 'F': return NAVKIND_MET;
        case 'D': return NAVKIND_SAR;
        case 'C': case 'I': return NAVKIND_ICE;
        case 'Z': return NAVKIND_NONE;
        default: return NAVKIND_OTHER;
    }
}

static bool rx_has(const char *pat, const char *s)
{
    static struct {
        const char *p;
        rx_t       *r;
    } c[16];
    rx_caps_t caps;

    for (int i = 0; i < 16; i++) {
        if (!c[i].p) {
            c[i].p = pat;
            c[i].r = rx_compile(pat);
        }
        if (c[i].p == pat) return c[i].r && rx_exec(c[i].r, s, (int)strlen(s), 0, RX_SEARCH, &caps);
    }
    return false;
}

static int nwords(const char *s)
{
    int  n = 0;
    bool in = false;

    for (; *s; s++) {
        bool w = !isspace((unsigned char)*s);

        n += w && !in;
        in = w;
    }
    return n;
}

/* 0 content, 1 to leave out (date-time group, the id, the station's name), 2 the reference */
int navstore_line_kind(const navent_t *e, int i);
static int header(const navent_t *e, const char *l)
{
    char up[96];
    int  k;

    for (k = 0; l[k] && k < 95; k++) up[k] = (char)toupper((unsigned char)l[k]);
    up[k] = 0;
    if (strlen(up) < 4 || (strlen(up) <= 5 && !strncmp(up, e->id, 2)))   /* "S", "UE5": the id again, as heard */
        return 1;
    if (rx_has("^\\d{6}\\S* ?UTC\\b", up) || rx_has("^ZCZC", up) ||
        rx_has("^[A-Z]{3,}\\.? \\d{1,2},? \\d{4}\\b|^\\d{1,2} [A-Z]{3,} \\d{4}$", up))
        return strlen(up) < 40 ? 1 : 0;
    if (nwords(up) <= 9 && rx_has("\\b(WARN|WARNING|AVURNAV|COSTAVURNAV|MSI|WX|BULLETIN|NAVTEX|NR\\.?|NO\\.?) ?\\d", up))
        return 2;
    if (nwords(up) <= 5 && rx_has("\\d{1,4}/\\d{2,4}$", up))   /* "NAVAREA I 267/26", "WZ 847/26" */
        return 2;
    if (rx_has("^ISSUED\\b", up))   /* "Issued by the Met Office at 0620 ..." */
        return 2;
    if (strstr(up, "(NCC)") || strstr(up, "NAVTEX-"))
        return 1;
    if (nwords(up) <= 4 && (strstr(up, "RADIO") || !strncmp(up, "NCC", 3) || !strncmp(up, "MRCC", 4)))
        return 1;
    return 0;
}

static void copy_line(char *dst, size_t size, const char *s)
{
    size_t n = strlen(s);

    while (n && strchr(" :.,;-", s[n - 1])) n--;   /* "Avis de coup de vent:" */
    if (n >= size) {   /* cut on a whole UTF-8 character */
        n = size - 1;
        while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    }
    memcpy(dst, s, n);
    dst[n] = 0;
}

static char **lines_of(const char *t, int *n)
{
    char **v = NULL;
    int    k = 0;

    for (const char *p = t; p && *p;) {
        const char *e = strchr(p, '\n'), *a = p, *z = e ? e : p + strlen(p);

        while (a < z && isspace((unsigned char)*a)) a++;
        while (z > a && isspace((unsigned char)z[-1])) z--;
        if (z > a) {
            char **nv = realloc(v, sizeof(char *) * (size_t)(k + 1));

            if (!nv) break;
            v = nv;
            if (!(v[k] = strndup(a, (size_t)(z - a)))) break;
            k++;
        }
        p = e ? e + 1 : NULL;
    }
    *n = k;
    return v;
}

void navstore_derive(navstore_t *s, navent_t *e)
{
    const char *cp[NAVSTORE_COPIES];
    int         nc = 0, content = 0;
    char       *merged;
    const char *lang = e->st ? e->st->lang : e->band == NAVBAND_518 ? "en" : NULL;

    if (e->derived) return;
    for (int k = 0; k < NAVSTORE_COPIES; k++)
        if (e->copy[k]) cp[nc++] = e->copy[k];
    if (!nc) return;
    merged = nc > 1 ? navfu_merge(cp, nc, word_freq, s, &e->used) : strdup(cp[0]);
    if (nc == 1) e->used = 1;
    if (!merged) return;
    if (!e->st && e->id[0] == '~' && e->band != NAVBAND_518) lang = guess_lang(merged);
    else if (lang && e->band != NAVBAND_518 && strcmp(lang, "fr")) lang = guess_lang_ex(merged, lang);
    e->lang = lang;
    e->kind = kind_of(e->id[1]);
    e->unknown = e->doubt = 0;
    for (const char *q = merged; (q = strstr(q, NAVFU_DOUBT)); q += 3) e->doubt++;
    e->npos = navstore_positions(merged, e->pos, NAVSTORE_POS);
    e->model = false;
    e->title[0] = e->sub[0] = e->ref[0] = 0;
    e->title_i = e->sub_i = -1;

    if (lang && !strcmp(lang, "tr")) {
        e->fr = navtr_tr_model(merged, &e->nfr);
        if (e->fr) {
            e->model = true;
            e->orig = lines_of(merged, &e->norig);
        } else {
            e->orig = navtr_tr_paragraphs(merged, &e->norig);
            e->fr = calloc((size_t)e->norig + 1, sizeof(char *));
            e->nfr = e->fr ? e->norig : 0;
            for (int i = 0; i < e->nfr; i++) {
                navtr_count_t c = {0, 0};

                e->fr[i] = navtr_tr_line(e->orig[i], &c);
                e->unknown += c.unknown;
            }
        }
    } else {
        e->orig = lines_of(merged, &e->norig);
        e->fr = calloc((size_t)e->norig + 1, sizeof(char *));
        e->nfr = e->fr ? e->norig : 0;
        for (int i = 0; i < e->nfr; i++) {
            navtr_count_t c = {0, 0};

            if (lang && !strcmp(lang, "fr")) e->fr[i] = strdup(e->orig[i]);
            else if (lang && navtr_has_lang(lang)) {
                e->fr[i] = navtr_line(lang, e->orig[i], !strcmp(lang, "en") && navtr_meteo_line(e->orig[i]), &c);
                e->unknown += c.unknown;
            }
        }
    }
    free(merged);
    if (e->id[0] == '~') {   /* no subject letter: a forecast by its words, in the languages heard */
        static const char *const met[] = {"FORECAST", "FCST", "WIND", "WINDS", "VISIBILITY", "SEA STATE", "GALE",
                                          "VORHERSAGE", "WINDE", "SICHT", "SEEGANG", "VERWACHTING", "ZICHT",
                                          "PREVISION", "VIENTO", "PREVISIONE", "VENTO", "PROGNOZA", "VJETAR", NULL};
        int m = 0;

        for (int i = 0; i < e->norig; i++)
            for (int k = 0; met[k]; k++) {
                const char *q = e->orig[i];
                size_t      n = strlen(met[k]);

                while ((q = strstr(q, met[k]))) {
                    bool b0 = q == e->orig[i] || !isalpha((unsigned char)q[-1]), b1 = !isalpha((unsigned char)q[n]);

                    m += b0 && b1;
                    q += n;
                }
            }
        if (m >= 3) e->kind = NAVKIND_MET;
    }
    /* the line of each position, counted in the lines kept (no blank ones), whether the rules wrote the whole
     * message or line by line */
    if (e->norig) {
        for (int i = 0; i < e->npos; i++) e->pos[i].line = -1;
        int np = 0;

        for (int l = 0; l < e->norig && np < e->npos; l++) {
            navpos_t p[NAVSTORE_POS];
            int      k = navstore_positions(e->orig[l], p, NAVSTORE_POS);

            for (int j = 0; j < k && np < e->npos; j++) e->pos[np++].line = l;
        }
    }
    /* title, then what follows it; the reference apart */
    if (e->model) {
        copy_line(e->title, sizeof(e->title), e->nfr > 0 ? e->fr[0] : "");
        if (e->nfr > 1) copy_line(e->sub, sizeof(e->sub), e->fr[1]);
    }
    for (int i = 0; i < e->norig && (!e->model || !e->ref[0]); i++) {
        int         h = header(e, e->orig[i]);
        const char *l = (!e->model && i < e->nfr && e->fr[i]) ? e->fr[i] : e->orig[i];

        if (h == 2 && !e->ref[0]) copy_line(e->ref, sizeof(e->ref), l);
        if (h) continue;
        if (e->model) {   /* the model's title is its own: the original's first lines for the original alone */
            if (content == 0) e->title_i = i;
            else if (content == 1) e->sub_i = i;
            content++;
            continue;
        }
        if (content == 0) copy_line(e->title, sizeof(e->title), l), e->title_i = i;
        else if (content == 1) copy_line(e->sub, sizeof(e->sub), l), e->sub_i = i;
        if (++content == 2 && e->ref[0]) break;
    }
    if (!e->title[0]) copy_line(e->title, sizeof(e->title), e->ref[0] ? e->ref : e->norig ? e->orig[0] : e->id);
    /* the first line only says where ("Mer du Nord", "Tamise"): what the next says is the title, the place under it */
    if (!e->model && nwords(e->title) <= 3 && nwords(e->sub) > nwords(e->title)) {
        char t[sizeof(e->title)];

        snprintf(t, sizeof(t), "%s", e->title);
        snprintf(e->title, sizeof(e->title), "%s", e->sub);
        snprintf(e->sub, sizeof(e->sub), "%s", t);
        int k = e->title_i;

        e->title_i = e->sub_i;
        e->sub_i = k;
    }
    e->derived = true;
}

int navstore_line_kind(const navent_t *e, int i)
{
    return i >= 0 && i < e->norig && !e->model ? header(e, e->orig[i]) : 0;
}
