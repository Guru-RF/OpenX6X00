/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - NAVTEX translation with rules, see navtr.h
 *
 *  Each step keeps the prototype's behaviour exactly (its regular expressions are
 *  written out by hand here: Python's \b, look-ahead and backtracking order).
 *  Text is UTF-8: a character is a code point, as in Python.
 */

#include "navtr.h"
#include "navtr_tables.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ strings */

typedef struct {
    char  *p;
    size_t n, cap;
    bool   oom;
} sb_t;

static void sb_add(sb_t *b, const char *s, size_t n)
{
    if (b->oom) return;
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 256;
        char  *p;

        while (b->n + n + 1 > cap) cap *= 2;
        p = realloc(b->p, cap);
        if (!p) {
            b->oom = true;
            return;
        }
        b->p = p;
        b->cap = cap;
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
}

static void sb_str(sb_t *b, const char *s) { sb_add(b, s, strlen(s)); }

/* The string, or NULL (out of memory), the builder emptied */
static char *sb_take(sb_t *b)
{
    char *p;

    if (b->oom) {
        free(b->p);
        memset(b, 0, sizeof(*b));
        return NULL;
    }
    p = b->p ? b->p : calloc(1, 1);
    memset(b, 0, sizeof(*b));
    return p;
}

/* ------------------------------------------------------------------ UTF-8 */

static int u8len(unsigned char c)
{
    return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
}

static unsigned cp_at(const char *s, int *len)
{
    const unsigned char *u = (const unsigned char *)s;
    int                  n = u8len(u[0]);
    unsigned             c = n == 1 ? u[0] : n == 2 ? u[0] & 0x1F : n == 3 ? u[0] & 0x0F : u[0] & 0x07;

    for (int i = 1; i < n; i++) {
        if ((u[i] & 0xC0) != 0x80) {
            n = i;
            break;
        }
        c = c << 6 | (u[i] & 0x3F);
    }
    if (len) *len = n;
    return c;
}

/* Python's str.isalnum / \w for the characters NAVTEX and the tables have */
static bool cp_alnum(unsigned c)
{
    if (c < 0x80) return isalnum((int)c);
    if (c == 0xAA || c == 0xB5 || c == 0xBA) return true;
    if (c >= 0xC0 && c <= 0x24F) return c != 0xD7 && c != 0xF7;
    if (c >= 0x370 && c <= 0x3FF) return c != 0x37E && c != 0x387;
    return false;
}

static bool cp_word(unsigned c) { return c == '_' || cp_alnum(c); }

static bool word_at(const char *s) { return *s && cp_word(cp_at(s, NULL)); }

/* Is the character before s (s > start) a word character */
static bool word_before(const char *start, const char *s)
{
    if (s <= start) return false;
    const char *p = s - 1;

    while (p > start && ((unsigned char)*p & 0xC0) == 0x80) p--;
    return cp_word(cp_at(p, NULL));
}

/* \b before s where s starts with a word character */
static bool bound_before(const char *start, const char *s) { return !word_before(start, s); }

static bool sp(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

static int u8chars(const char *s)
{
    int n = 0;

    for (; *s; s += u8len((unsigned char)*s)) n++;
    return n;
}

/* Python's upper() for what the text has: ASCII and Latin-1 */
static void upper_into(sb_t *b, const char *s)
{
    while (*s) {
        int      n;
        unsigned c = cp_at(s, &n);
        char     o[4];

        if (c < 0x80) {
            o[0] = (char)toupper((int)c);
            sb_add(b, o, 1);
        } else if (c >= 0xE0 && c <= 0xFE && c != 0xF7) {
            c -= 0x20;
            o[0] = (char)(0xC0 | c >> 6);
            o[1] = (char)(0x80 | (c & 0x3F));
            sb_add(b, o, 2);
        } else
            sb_add(b, s, (size_t)n);
        s += n;
    }
}

static bool starts(const char *s, const char *w) { return !strncmp(s, w, strlen(w)); }

/* ------------------------------------------------------------------ positions */

/* POS = \d{1,2}[- ]\d{1,2}(?:[.,]\d+)?\s?[NS]\s*\d{1,3}[- ]\d{1,2}(?:[.,]\d+)?\s?[EW],
 * tried in the order of Python's backtracking: the length, 0 none. whole: must end there. */
static int pos_rest(const char *s, int i, int step, bool whole, int len);

static int pos_digits(const char *s, int i, int lo, int hi, int step, bool whole, int len)
{
    int n = 0;

    while (n < hi && isdigit((unsigned char)s[i + n])) n++;
    for (; n >= lo; n--) {
        int r = pos_rest(s, i + n, step, whole, len);

        if (r) return r;
    }
    return 0;
}

static int pos_rest(const char *s, int i, int step, bool whole, int len)
{
    int r, n;

    switch (step) {
    case 0: return pos_digits(s, i, 1, 2, 1, whole, len);
    case 1: return (s[i] == '-' || s[i] == ' ') ? pos_rest(s, i + 1, 2, whole, len) : 0;
    case 2: return pos_digits(s, i, 1, 2, 3, whole, len);
    case 3: case 9:   /* (?:[.,]\d+)? */
        if (s[i] == '.' || s[i] == ',') {
            for (n = 0; isdigit((unsigned char)s[i + 1 + n]); n++) {}
            for (; n >= 1; n--)
                if ((r = pos_rest(s, i + 1 + n, step + 1, whole, len))) return r;
        }
        return pos_rest(s, i, step + 1, whole, len);
    case 4: case 10:  /* \s? */
        if (sp(s[i]) && (r = pos_rest(s, i + 1, step + 1, whole, len))) return r;
        return pos_rest(s, i, step + 1, whole, len);
    case 5: return (s[i] == 'N' || s[i] == 'S') ? pos_rest(s, i + 1, 6, whole, len) : 0;
    case 6:           /* \s* */
        for (n = 0; sp(s[i + n]); n++) {}
        for (; n >= 0; n--)
            if ((r = pos_rest(s, i + n, 7, whole, len))) return r;
        return 0;
    case 7: return pos_digits(s, i, 1, 3, 8, whole, len);
    case 8:
        if (s[i] != '-' && s[i] != ' ') return 0;
        return pos_digits(s, i + 1, 1, 2, 9, whole, len);
    case 11:
        if (s[i] != 'E' && s[i] != 'W') return 0;
        return (!whole || i + 1 == len) ? i + 1 : 0;
    }
    return 0;
}

static int pos_match(const char *s, bool whole)
{
    return pos_rest(s, 0, 0, whole, whole ? (int)strlen(s) : 0);
}

/* ------------------------------------------------------------------ tables */

static bool to_en;   /* into English (navtr_set_target), else French */

void navtr_set_target(const char *lang) { to_en = lang && !strcmp(lang, "en"); }
const char *navtr_target(void) { return to_en ? "en" : "fr"; }

#define TX(fr, en) (to_en ? (en) : (fr))   /* a text of the models in the language translated into */

static const navtr_lang_t *lang_find(const char *code)
{
    const navtr_lang_t *v = to_en ? navtr_langs_en : navtr_langs;
    int                 n = to_en ? navtr_nlangs_en : navtr_nlangs;

    for (int i = 0; i < n; i++)
        if (!strcmp(v[i].code, code)) return &v[i];
    return NULL;
}

bool navtr_has_lang(const char *lang) { return lang && lang_find(lang); }

static int kv_cmp(const void *k, const void *e) { return strcmp(k, ((const navtr_kv_t *)e)->k); }
static int str_cmp(const void *k, const void *e) { return strcmp(k, *(const char *const *)e); }

static const char *dir_find(const navtr_lang_t *L, const char *t)
{
    const navtr_kv_t *e = bsearch(t, L->dirs, (size_t)L->ndirs, sizeof(*e), kv_cmp);

    return e ? e->v : NULL;
}

static bool nom(const char *t)
{
    return bsearch(t, navtr_noms, (size_t)navtr_nnoms, sizeof(char *), str_cmp) != NULL;
}

/* Do the words of k ("A B C") start toks[i] */
static bool phrase_at(char **toks, int n, int i, const navtr_kv_t *e)
{
    const char *k = e->k;

    if (i + e->nw > n) return false;
    for (int w = 0; w < e->nw; w++) {
        size_t l = strcspn(k, " ");

        if (strlen(toks[i + w]) != l || strncmp(toks[i + w], k, l)) return false;
        k += l + (k[l] == ' ');
    }
    return true;
}

/* ------------------------------------------------------------------ words */

/* mots(): [A-Z]+\d[A-Z\d]* | \d+-HR | [A-Z](?:[A-Z\-]|'(?=[A-Z]))* | \d[\d.,/:\-]*(?:/?UTC|[A-Z](?![A-Z]))? | [^\sA-Z\d] */
static int token_len(const char *s)
{
    const char *p = s;

    if (isupper((unsigned char)*p)) {
        while (isupper((unsigned char)*p)) p++;
        if (isdigit((unsigned char)*p)) {
            while (isupper((unsigned char)*p) || isdigit((unsigned char)*p)) p++;
            return (int)(p - s);
        }
        p = s + 1;
        while (isupper((unsigned char)*p) || *p == '-' || (*p == '\'' && isupper((unsigned char)p[1]))) p++;
        return (int)(p - s);
    }
    if (isdigit((unsigned char)*p)) {
        while (isdigit((unsigned char)*p)) p++;
        if (starts(p, "-HR")) return (int)(p + 3 - s);
        p = s + 1;
        while (isdigit((unsigned char)*p) || strchr(".,/:-", *p)) {
            if (!*p) break;
            p++;
        }
        if (starts(p, "/UTC")) return (int)(p + 4 - s);
        if (starts(p, "UTC")) return (int)(p + 3 - s);
        if (isupper((unsigned char)p[0]) && !isupper((unsigned char)p[1])) return (int)(p + 1 - s);
        return (int)(p - s);
    }
    return u8len((unsigned char)*p);
}

typedef struct {
    char **t;
    int    n, cap;
} toks_t;

static bool toks_add(toks_t *T, const char *s, size_t n)
{
    if (T->n == T->cap) {
        int    cap = T->cap ? T->cap * 2 : 32;
        char **t = realloc(T->t, (size_t)cap * sizeof(char *));

        if (!t) return false;
        T->t = t;
        T->cap = cap;
    }
    char *c = malloc(n + 1);

    if (!c) return false;
    memcpy(c, s, n);
    c[n] = 0;
    T->t[T->n++] = c;
    return true;
}

static void toks_free(toks_t *T)
{
    for (int i = 0; i < T->n; i++) free(T->t[i]);
    free(T->t);
    memset(T, 0, sizeof(*T));
}

/* The words of a segment, "§" + number put back as what it stands for */
static bool tokens(const char *s, char **ps, int nps, toks_t *T)
{
    while (*s) {
        if (sp(*s)) {
            s++;
            continue;
        }
        int n = token_len(s);

        if (starts(s, "§")) {   /* ' '.join(toks).replace('§ ', '§') then ps[int(..)] */
            const char *q = s + n;

            while (sp(*q)) q++;
            if (isdigit((unsigned char)*q)) {
                int k = atoi(q);

                while (isdigit((unsigned char)*q)) q++;
                if (k < nps) {
                    if (!toks_add(T, ps[k], strlen(ps[k]))) return false;
                    s = q;
                    continue;
                }
            }
        }
        if (!toks_add(T, s, (size_t)n)) return false;
        s += n;
    }
    return true;
}

/* ------------------------------------------------------------------ one segment */

/* NUM: ^[\d.,/:\-]+[A-Z]?$ | ^\d+(ST|ND|RD|TH)$ */
static bool num_tok(const char *t)
{
    size_t n = strlen(t), i = 0;

    while (i < n && strchr("0123456789.,/:-", t[i])) i++;
    if (i && (i == n || (i + 1 == n && isupper((unsigned char)t[i])))) return true;
    for (i = 0; isdigit((unsigned char)t[i]); i++) {}
    return i && (!strcmp(t + i, "ST") || !strcmp(t + i, "ND") || !strcmp(t + i, "RD") || !strcmp(t + i, "TH"));
}

/* [A-Z]{1,3}\d+[A-Z\d]* | \d+[A-Z]{1,3}, the whole word */
static bool code_tok(const char *t)
{
    int i = 0, j;

    while (isupper((unsigned char)t[i])) i++;
    if (i >= 1 && i <= 3 && isdigit((unsigned char)t[i])) {
        for (j = i; isupper((unsigned char)t[j]) || isdigit((unsigned char)t[j]); j++) {}
        if (!t[j]) return true;
    }
    for (i = 0; isdigit((unsigned char)t[i]); i++) {}
    if (!i) return false;
    for (j = i; isupper((unsigned char)t[j]); j++) {}
    return j - i >= 1 && j - i <= 3 && !t[j];
}

static bool vowel(unsigned c) { return c == 'A' || c == 'E' || c == 'I' || c == 'O' || c == 'U' || c == 'Y'; }

/* Reception noise: up to 2 characters, no vowel, or 5 consonants in a row */
static bool noise(const char *t)
{
    int run = 0;
    bool v = false;

    if (u8chars(t) <= 2) return true;
    while (*t) {
        int      n;
        unsigned c = cp_at(t, &n);

        v |= vowel(c);
        run = (cp_word(c) && !vowel(c)) ? run + 1 : 0;
        if (run >= 5) return true;
        t += n;
    }
    return !v;
}

/* tr_tokens(): the French, with the counts */
static char *tr_tokens(toks_t *T, const navtr_ctx_t *ctx, const navtr_lang_t *L, navtr_count_t *c)
{
    sb_t   b = {0};
    int    i = 0;
    bool   first = true;
    const char *last = NULL;   /* last word out (for "M" after a number) */
    sb_t   lastb = {0};

#define OUT(s) do { if (!first) sb_add(&b, " ", 1); sb_str(&b, (s)); first = false; \
                    lastb.n = 0; sb_str(&lastb, (s)); last = lastb.p; } while (0)
    while (i < T->n) {
        const char *t = T->t[i];
        int         k;

        if (ctx) {
            for (k = 0; k < ctx->n && !phrase_at(T->t, T->n, i, &ctx->kv[k]); k++) {}
            if (k < ctx->n) {
                OUT(ctx->kv[k].v);
                c->known += ctx->kv[k].nw;
                i += ctx->kv[k].nw;
                continue;
            }
        }
        for (k = 0; k < L->nphr && !phrase_at(T->t, T->n, i, &L->phr[k]); k++) {}
        if (k < L->nphr) {
            if (*L->phr[k].v) OUT(L->phr[k].v);
            c->known += L->phr[k].nw;
            i += L->phr[k].nw;
            continue;
        }
        const char *d = dir_find(L, t);
        size_t      tl = strlen(t);
        size_t      ds = strspn(t, "0123456789/");

        if (d) {
            OUT(d);
            c->known++;
        } else if (pos_match(t, true) || (ds && (ds == tl || (ds + 3 == tl && !strcmp(t + ds, "UTC")))) ||
                   starts(t, "«")) {
            OUT(t);
            c->known++;
        } else if (num_tok(t) || !cp_alnum(cp_at(t, NULL)) || nom(t) || code_tok(t)) {
            OUT(t);
            c->known++;
        } else if (!strcmp(t, "M") && last && isdigit((unsigned char)last[0])) {
            OUT("m");
            c->known++;
        } else if (noise(t)) {
            OUT(t);
        } else {
            OUT(t);
            c->unknown++;
        }
        i++;
    }
#undef OUT
    free(lastb.p);
    char *s = sb_take(&b);

    if (!s) return NULL;
    /* \s+([,.;:)]) -> \1 ; \(\s+ -> ( ; \bà à\b -> à ; \bde ([aeiouéèAEIOU]|h(?![aou]|\b)) -> d'\1 ; strip */
    sb_t o = {0};

    for (const char *p = s; *p;) {
        if (sp(*p)) {
            const char *q = p;

            while (sp(*q)) q++;
            if (*q && strchr(",.;:)", *q)) {
                p = q;
                continue;
            }
            sb_add(&o, p, (size_t)(q - p));
            p = q;
            continue;
        }
        if (*p == '(') {
            sb_add(&o, p, 1);
            p++;
            while (sp(*p)) p++;
            continue;
        }
        sb_add(&o, p, 1);
        p++;
    }
    free(s);
    s = sb_take(&o);
    if (!s) return NULL;
    if (!to_en) {   /* the French elisions */
        for (const char *p = s; *p;) {
            if (starts(p, "à à") && bound_before(s, p) && !word_at(p + strlen("à à"))) {
                sb_str(&o, "à");
                p += strlen("à à");
            } else if (starts(p, "de ") && bound_before(s, p)) {
                const char *q = p + 3;
                int         n;
                unsigned    cc = *q ? cp_at(q, &n) : 0;

                bool mute_h = cc == 'h' && word_at(q + 1) && !strchr("aou", q[1]);   /* h(?![aou]|\b): not haut, houle, hors */

                if (cc && ((cc < 0x80 && cc != 'h' && strchr("aeiouAEIOU", (int)cc)) || mute_h || cc == 0xE9 || cc == 0xE8)) {
                    sb_str(&o, "d'");
                    sb_add(&o, q, (size_t)n);
                    p = q + n;
                } else {
                    sb_add(&o, p, 1);
                    p++;
                }
            } else {
                int n = u8len((unsigned char)*p);

                sb_add(&o, p, (size_t)n);
                p += n;
            }
        }
        free(s);
        s = sb_take(&o);
        if (!s) return NULL;
    }
    /* strip */
    char  *a = s;
    size_t n;

    while (sp(*a)) a++;
    n = strlen(a);
    while (n && sp(a[n - 1])) n--;
    memmove(s, a, n);
    s[n] = 0;
    return s;
}

/* ------------------------------------------------------------------ one line */

typedef struct {
    char **p;
    int    n;
} ps_t;

static bool ps_add(ps_t *P, sb_t *b, const char *s, size_t n)
{
    char **p = realloc(P->p, (size_t)(P->n + 1) * sizeof(char *));
    char   num[16];

    if (!p) return false;
    P->p = p;
    p[P->n] = malloc(n + 1);
    if (!p[P->n]) return false;
    memcpy(p[P->n], s, n);
    p[P->n][n] = 0;
    snprintf(num, sizeof(num), " §%d ", P->n);
    P->n++;
    sb_str(b, num);
    return true;
}

static void ps_free(ps_t *P)
{
    for (int i = 0; i < P->n; i++) free(P->p[i]);
    free(P->p);
}

/* Positions, then quoted names ('\s?([A-Z0-9][A-Z0-9 .\-]*?)\s?'), put aside as " §n " */
static char *protect(const char *l, ps_t *P)
{
    sb_t b = {0};

    for (const char *p = l; *p;) {
        int n = pos_match(p, false);

        if (n) {
            if (!ps_add(P, &b, p, (size_t)n)) b.oom = true;
            p += n;
        } else {
            sb_add(&b, p, 1);
            p++;
        }
    }
    char *s = sb_take(&b);

    if (!s) return NULL;
    for (const char *p = s; *p;) {
        if (*p == '\'') {
            const char *c = p + 1, *e;
            int         got = 0;

            for (int lead = sp(*c) ? 1 : 0; lead >= 0 && !got; lead--) {
                const char *c0 = c + lead;

                if (!(isupper((unsigned char)*c0) || isdigit((unsigned char)*c0))) continue;
                for (e = c0 + 1; *e; e++) {   /* lazy: the first end that closes */
                    if (*e == '\'' || (sp(*e) && e[1] == '\'')) {
                        got = 1;
                        break;
                    }
                    if (!(isupper((unsigned char)*e) || isdigit((unsigned char)*e) || *e == ' ' || *e == '.' || *e == '-'))
                        break;
                }
                if (got) {
                    /* the name: .title() when longer than 3 with a vowel */
                    size_t      n = (size_t)(e - c0);
                    bool        v = false;
                    sb_t        q = {0};

                    for (size_t i = 0; i < n; i++) v |= vowel((unsigned char)c0[i]);
                    sb_str(&q, TX("« ", "\""));
                    if (n > 3 && v) {
                        bool prev = false;

                        for (size_t i = 0; i < n; i++) {
                            char ch = c0[i];
                            bool letter = isalpha((unsigned char)ch);

                            ch = (char)(letter ? (prev ? tolower((unsigned char)ch) : toupper((unsigned char)ch)) : ch);
                            prev = letter;
                            sb_add(&q, &ch, 1);
                        }
                    } else
                        sb_add(&q, c0, n);
                    sb_str(&q, TX(" »", "\""));
                    if (q.oom || !ps_add(P, &b, q.p, q.n)) b.oom = true;
                    free(q.p);
                    p = e + (*e == '\'' ? 1 : 2);
                }
            }
            if (got) continue;
        }
        sb_add(&b, p, 1);
        p++;
    }
    free(s);
    return sb_take(&b);
}

/* re.split(r'\.\s+(?=[A-Z§])|\.$', s), the blank pieces left out (all blank: s alone); malloc'd */
static int segments(const char *s, char ***out)
{
    char      **v = NULL;
    int         n = 0;
    const char *start = s, *p = s;
    bool        oom = false;

    for (;;) {
        const char *cut = NULL, *next = NULL;

        if (!*p) {
            cut = p;
        } else if (*p == '.') {
            const char *q = p + 1;

            if (!*q) {
                cut = p;
                next = q;
            } else if (sp(*q)) {
                while (sp(*q)) q++;
                if (isupper((unsigned char)*q) || starts(q, "§")) {
                    cut = p;
                    next = q;
                }
            }
        }
        if (!cut) {
            p++;
            continue;
        }
        bool keep = false;

        for (const char *z = start; z < cut; z++) keep |= !sp(*z);
        if (keep) {
            char **w = realloc(v, (size_t)(n + 1) * sizeof(char *));

            if (!w || !(w[n] = strndup(start, (size_t)(cut - start)))) {
                if (w) v = w;
                oom = true;
                break;
            }
            v = w;
            n++;
        }
        if (!*cut || !next) break;
        start = p = next;
        if (!*next) {   /* the "." at the end: an empty last piece */
            break;
        }
    }
    if (!oom && !n) {
        v = malloc(sizeof(char *));
        if (v && (v[0] = strdup(s))) n = 1;
    }
    if (oom) {
        for (int i = 0; i < n; i++) free(v[i]);
        free(v);
        v = NULL;
        n = 0;
    }
    *out = v;
    return n;
}

/* A whole word from the list at p, with \b before and after: its length */
static int word_in(const char *start, const char *p, const char *const *ws)
{
    if (!bound_before(start, p)) return 0;
    for (; *ws; ws++) {
        size_t n = strlen(*ws);

        if (!strncmp(p, *ws, n) && !word_at(p + n)) return (int)n;
    }
    return 0;
}

static bool has_word(const char *s, const char *const *ws)
{
    for (const char *p = s; *p; p++)
        if (word_in(s, p, ws)) return true;
    return false;
}

static const char *const w_vis[] = {"VIS", "VISIBILITY", NULL};
static const char *const w_gp[] = {"GOOD", "POOR", NULL};
static const char *const w_sea[] = {"ROUGH", "SLT", "SLIGHT", "SMOOTH", "SLGT", "CROSS", NULL};
static const char *const w_visonly[] = {"GOOD", "POOR", "MOD", "MODERATE", "VERY", "FOG", "OCNL", "OCCASIONALLY", "BECMG",
                                        "BECOMING", "OR", "AND", "THEN", "AT", "TIMES", "IN", "LATER", "LTR", "FIRST", "PATCHES",
                                        "FOR", "A", "TIME", "SOMETIMES", NULL};

static bool sep_c(char c) { return sp(c) || c == ',' || c == ';' || c == ':'; }

/* [\s,;:]*((words|[NSEW]{1,2})[\s,;:]*)+ over the whole string */
static bool only_vis_words(const char *s)
{
    size_t n = strlen(s);
    char  *r = calloc(n + 1, 1);
    bool   ok = false;
    size_t i = 0;

    if (!r) return false;
    while (i < n && sep_c(s[i])) i++;
    r[i] = 1;
    for (size_t p = i; p < n; p++) {
        if (!r[p]) continue;
        size_t ends[32];
        int    ne = 0;

        for (const char *const *w = w_visonly; *w; w++)
            if (!strncmp(s + p, *w, strlen(*w))) ends[ne++] = p + strlen(*w);
        if (strchr("NSEW", s[p]) && s[p]) {
            ends[ne++] = p + 1;
            if (s[p + 1] && strchr("NSEW", s[p + 1])) ends[ne++] = p + 2;
        }
        for (int k = 0; k < ne; k++) {
            size_t q = ends[k];

            while (q < n && sep_c(s[q])) q++;
            r[q] = 1;
        }
    }
    ok = n > i && r[n];
    free(r);
    return ok;
}

/* \W*(MOD|HIGH|MODERATE|VERY HIGH)\b.* */
static bool sea_start(const char *s)
{
    static const char *const w[] = {"MOD", "HIGH", "MODERATE", "VERY HIGH", NULL};
    const char *p = s;

    while (*p && !word_at(p)) p += u8len((unsigned char)*p);
    for (int i = 0; w[i]; i++)
        if (starts(p, w[i]) && !word_at(p + strlen(w[i]))) return true;
    return false;
}

/* The segments in French, joined by ". " each one with a capital; nonempty: leave out the empty ones */
static char *join_caps(char **res, int n, bool nonempty)
{
    sb_t b = {0};
    bool first = true;

    for (int i = 0; i < n; i++) {
        if (nonempty && !*res[i]) continue;
        if (!first) sb_str(&b, ". ");
        first = false;
        if (*res[i]) {
            sb_t u = {0};
            int  l = u8len((unsigned char)res[i][0]);
            char one[5] = {0};

            memcpy(one, res[i], (size_t)l);
            upper_into(&u, one);
            sb_add(&b, u.p ? u.p : "", u.n);
            free(u.p);
            sb_str(&b, res[i] + l);
        }
    }
    return sb_take(&b);
}

/* ------------------------------------------------------------------ English */

static const char *const w_dirword[] = {"NORTH", "SOUTH", "EAST", "WEST", "NORTHEAST", "NORTHWEST", "SOUTHEAST", "SOUTHWEST", NULL};

/* (?:(?:NORTH|...|[NSEW]{1,3})(?: TO | OR |-|/)?)+ WINDS\b from p: the end of the
 * directions (the " WINDS" after), 0 none */
static size_t winds_at(const char *s, size_t p)
{
    size_t n = strlen(s), best = 0;
    char  *r;   /* 1: a direction may start here, 2: the directions may end here */

    if (!word_at(s + p) || !bound_before(s, s + p)) return 0;
    r = calloc(n + 6, 1);
    if (!r) return 0;
    r[p] = 1;
    for (size_t i = p; i < n; i++) {
        size_t ends[16];
        int    ne = 0;

        if (!(r[i] & 1)) continue;
        for (const char *const *w = w_dirword; *w; w++)
            if (!strncmp(s + i, *w, strlen(*w))) ends[ne++] = i + strlen(*w);
        for (int k = 1; k <= 3 && s[i + k - 1] && strchr("NSEW", s[i + k - 1]); k++) ends[ne++] = i + (size_t)k;
        for (int k = 0; k < ne; k++) {
            size_t q = ends[k];

            r[q] |= 3;
            if (starts(s + q, " TO ") || starts(s + q, " OR ")) r[q + 4] |= 3;
            else if (s[q] == '-' || s[q] == '/') r[q + 1] |= 3;
        }
    }
    for (size_t j = p + 1; j <= n; j++)
        if ((r[j] & 2) && starts(s + j, " WINDS") && !word_at(s + j + 6)) {
            best = j;
            break;
        }
    free(r);
    return best;
}

/* The PRE substitutions of the prototype, in its order */
static char *en_pre(const char *l)
{
    sb_t  b = {0};
    char *s = strdup(l), *t;

    if (!s) return NULL;
#define PASS(body) do { for (const char *p = s; *p;) { body } t = sb_take(&b); free(s); if (!t) return NULL; s = t; } while (0)
#define COPY1 do { sb_add(&b, p, 1); p++; } while (0)
    /* \bNAV\. ?WARN\. ? and \bNAUT\. ?WARN\. ? -> NAV WARN */
    for (int r = 0; r < 2; r++) {
        const char *head = r ? "NAUT." : "NAV.";

        PASS({
            const char *q = p + strlen(head);

            if (starts(p, head) && bound_before(s, p)) {
                if (*q == ' ') q++;
                if (starts(q, "WARN.")) {
                    q += 5;
                    if (*q == ' ') q++;
                    sb_str(&b, "NAV WARN ");
                    p = q;
                    continue;
                }
            }
            COPY1;
        });
    }
    /* \bNO\. ?(?=\d) -> NR ; \bNR\.? ?(?=\d) -> NR */
    PASS({
        if (starts(p, "NO.") && bound_before(s, p)) {
            const char *q = p + 3;

            if (*q == ' ' && isdigit((unsigned char)q[1])) q++;
            if (isdigit((unsigned char)*q)) {
                sb_str(&b, "NR ");
                p = q;
                continue;
            }
        }
        COPY1;
    });
    PASS({
        if (starts(p, "NR") && bound_before(s, p)) {
            const char *q = p + 2;
            const char *opts[4];
            int         no = 0;

            if (*q == '.') {
                if (q[1] == ' ') opts[no++] = q + 2;
                opts[no++] = q + 1;
            }
            if (*q == ' ') opts[no++] = q + 1;
            opts[no++] = q;
            int k;

            for (k = 0; k < no && !isdigit((unsigned char)*opts[k]); k++) {}
            if (k < no) {
                sb_str(&b, "NR ");
                p = opts[k];
                continue;
            }
        }
        COPY1;
    });
    /* \bA/P\b, \bL/V\b */
    PASS({
        if ((starts(p, "A/P") || starts(p, "L/V")) && bound_before(s, p) && !word_at(p + 3)) {
            sb_str(&b, *p == 'A' ? "AIRPORT" : "LIGHTVESSEL");
            p += 3;
            continue;
        }
        COPY1;
    });
    /* \bWITHIN (A )?RADIUS( OF)?\b -> WITHIN */
    PASS({
        if (starts(p, "WITHIN ") && bound_before(s, p)) {
            const char *q = p + 7;

            if (starts(q, "A RADIUS")) q += 2;
            if (starts(q, "RADIUS")) {
                q += 6;
                if (starts(q, " OF") && !word_at(q + 3)) q += 3;
                else if (word_at(q)) q = NULL;
                if (q) {
                    sb_str(&b, "WITHIN");
                    p = q;
                    continue;
                }
            }
        }
        COPY1;
    });
    /* directions WINDS -> WINDS FROMDIR directions */
    PASS({
        size_t j = winds_at(s, (size_t)(p - s));

        if (j) {
            sb_str(&b, "WINDS FROMDIR ");
            sb_add(&b, p, j - (size_t)(p - s));
            p = s + j + 6;
            continue;
        }
        COPY1;
    });
    PASS({
        if (starts(p, "IRISH COASTAL WATERS") && bound_before(s, p) && !word_at(p + 20)) {
            sb_str(&b, "IRISHCOASTALWATERS");
            p += 20;
            continue;
        }
        COPY1;
    });
    return s;
}

static const char *const mois[] = {"janv", "févr", "mars", "avr", "mai", "juin", "juil", "août", "sept", "oct", "nov", "déc", NULL};
static const char *const jours[] = {"lun", "mar", "mer", "jeu", "ven", "sam", "dim", NULL};

static char *en_post(char *s)
{
    sb_t  b = {0};
    char *t;

    /* \bà (\d\d)(\d\d)( UTC)?\b -> à \1:\2\3 */
    PASS({
        const char *q = p + strlen("à ");

        if (starts(p, "à ") && bound_before(s, p) && isdigit((unsigned char)q[0]) && isdigit((unsigned char)q[1]) &&
            isdigit((unsigned char)q[2]) && isdigit((unsigned char)q[3])) {
            const char *e = q + 4;
            bool        utc = starts(e, " UTC") && !word_at(e + 4);

            if (utc || !word_at(e)) {
                sb_str(&b, "à ");
                sb_add(&b, q, 2);
                sb_str(&b, ":");
                sb_add(&b, q + 2, 2);
                if (utc) sb_str(&b, " UTC");
                p = utc ? e + 4 : e;
                continue;
            }
        }
        COPY1;
    });
    /* \bsur (lun|...)\. -> le \1. */
    PASS({
        if (starts(p, "sur ") && bound_before(s, p)) {
            int k;

            for (k = 0; jours[k] && !(starts(p + 4, jours[k]) && p[4 + strlen(jours[k])] == '.'); k++) {}
            if (jours[k]) {
                sb_str(&b, "le ");
                sb_str(&b, jours[k]);
                sb_str(&b, ".");
                p += 4 + strlen(jours[k]) + 1;
                continue;
            }
        }
        COPY1;
    });
    /* \b0(\d) (janv|...) -> \1 \2 */
    PASS({
        if (p[0] == '0' && isdigit((unsigned char)p[1]) && p[2] == ' ' && bound_before(s, p)) {
            int k;

            for (k = 0; mois[k] && !starts(p + 3, mois[k]); k++) {}
            if (mois[k]) {
                sb_add(&b, p + 1, 2);
                sb_str(&b, mois[k]);
                p += 3 + strlen(mois[k]);
                continue;
            }
        }
        COPY1;
    });
    /* \ble long de côtes\b ; de_dir ([aeiouAEIOU]) -> d'\1 ; de_dir  -> de ; '  +' -> ' ' */
    PASS({
        if (starts(p, "le long de côtes") && bound_before(s, p) && !word_at(p + strlen("le long de côtes"))) {
            sb_str(&b, "le long des côtes");
            p += strlen("le long de côtes");
            continue;
        }
        COPY1;
    });
    PASS({
        if (starts(p, "de_dir ") && p[7] && strchr("aeiouAEIOU", p[7])) {
            sb_str(&b, "d'");
            sb_add(&b, p + 7, 1);
            p += 8;
            continue;
        }
        COPY1;
    });
    PASS({
        if (starts(p, "de_dir ")) {
            sb_str(&b, "de ");
            p += 7;
            continue;
        }
        COPY1;
    });
    PASS({
        if (p[0] == ' ' && p[1] == ' ') {
            while (*p == ' ') p++;
            sb_str(&b, " ");
            continue;
        }
        COPY1;
    });
    return s;
}

/* est_meteo_ligne() */
bool navtr_meteo_line(const char *l)
{
    static const char *const w2[] = {"ROUGH", "SLT", "SLIGHT", "MOD", "SMOOTH", "HIGH", "GOOD", "POOR", "MODERATE", NULL};
    bool a = false;

    for (const char *p = l; *p && !a; p++) {
        if (!word_at(p) || !bound_before(l, p)) continue;
        const char *q = NULL;

        if (isdigit((unsigned char)*p)) {   /* \d ?TO ?\d */
            const char *x = p + 1;
            const char *o1[2], *o2[2];
            int         n1 = 0;

            if (*x == ' ') o1[n1++] = x + 1;
            o1[n1++] = x;
            for (int i = 0; i < n1 && !q; i++) {
                if (!starts(o1[i], "TO")) continue;
                const char *y = o1[i] + 2;
                int         n2 = 0;

                if (*y == ' ') o2[n2++] = y + 1;
                o2[n2++] = y;
                for (int j = 0; j < n2 && !q; j++)
                    if (isdigit((unsigned char)*o2[j]) && !word_at(o2[j] + 1)) q = o2[j] + 1;
            }
        }
        if (!q && (starts(p, "GALE ") || starts(p, "STORM ") || starts(p, "VRB "))) {
            const char *x = strchr(p, ' ') + 1;

            if (isdigit((unsigned char)*x) && !word_at(x + 1)) q = x + 1;
        }
        if (!q) {
            int k = 0;

            while (k < 3 && p[k] && strchr("NSEW", p[k])) k++;
            for (; k >= 1 && !q; k--)
                if (p[k] == ' ' && isdigit((unsigned char)p[k + 1]) && !word_at(p + k + 2)) q = p + k + 2;
        }
        if (!q && starts(p, "CYCLONIC") && !word_at(p + 8)) q = p + 8;
        a = q != NULL;
    }
    return a && has_word(l, w2);
}

/* ------------------------------------------------------------------ the languages */

/* PASS, but out of memory goes to out (var: the string the pass was working on, already freed) */
#define PASS_TO(var, ...) do { for (const char *p = s; *p;) { __VA_ARGS__ } t = sb_take(&b); free(s); if (!t) { var = NULL; goto out; } s = t; } while (0)
char *navtr_line(const char *lang, const char *line, bool meteo, navtr_count_t *count)
{
    const navtr_lang_t *L = lang_find(lang);
    bool                en = L && !strcmp(lang, "en"), nl = L && !strcmp(lang, "nl");
    ps_t                P = {0};
    char               *l, *l2, **segs = NULL, **res = NULL, *txt = NULL;
    int                 ns = 0;
    navtr_count_t       c = {0, 0};
    sb_t                b = {0};

    if (!L) return NULL;
    if (en) {
        l = en_pre(line);
    } else {
        upper_into(&b, line);
        l = sb_take(&b);
    }
    if (!l) return NULL;
    l2 = protect(l, &P);
    free(l);
    if (!l2) goto out;
    if (nl) {   /* (?<![§\d])(\d+) UIT (\w+) -> \2 \1 */
        char *s = l2, *t;

        PASS_TO(l2, {
            if (isdigit((unsigned char)*p)) {
                const char *d = p;
                bool        mark = p - s >= 2 && (unsigned char)p[-1] == 0xA7 && (unsigned char)p[-2] == 0xC2;   /* §0: a name */

                while (isdigit((unsigned char)*d)) d++;
                if (!mark && starts(d, " UIT ") && word_at(d + 5)) {
                    const char *w = d + 5;

                    while (word_at(w)) w += u8len((unsigned char)*w);
                    sb_add(&b, d + 5, (size_t)(w - d - 5));
                    sb_str(&b, " ");
                    sb_add(&b, p, (size_t)(d - p));
                    p = w;
                    continue;
                }
                sb_add(&b, p, (size_t)(d - p));   /* \d+ could not start later in the same run */
                p = d;
                continue;
            }
            COPY1;
        });
        l2 = s;
        s = l2;
        /* \bWORDT VERZOCHT ((?:(?!(?:TE|NIET|NOCH|OM) )[A-Z0-9]+ ){1,6})TE ([A-Z]+EN)\b -> WORDT VERZOCHT TE \2 \1 (rstrip):
         * the verb before what it governs */
        PASS_TO(l2, {
            if (starts(p, "WORDT VERZOCHT ") && bound_before(s, p)) {
                const char *m = p + 15;
                const char *q = m;
                const char *v = NULL;
                const char *ve = NULL;
                int         nw = 0;

                for (;;) {
                    const char *w = q;

                    while ((*w >= 'A' && *w <= 'Z') || (*w >= '0' && *w <= '9')) w++;
                    if (w == q || *w != ' ') break;
                    size_t len = (size_t)(w - q);

                    if (len == 2 && !strncmp(q, "TE", 2)) {   /* the verb: [A-Z]+EN\b */
                        const char *e = w + 1;

                        while (*e >= 'A' && *e <= 'Z') e++;
                        if (nw >= 1 && e - (w + 1) >= 3 && !strncmp(e - 2, "EN", 2) && !word_at(e)) {
                            v = w + 1;
                            ve = e;
                        }
                        break;
                    }
                    if ((len == 4 && (!strncmp(q, "NIET", 4) || !strncmp(q, "NOCH", 4))) || (len == 2 && !strncmp(q, "OM", 2)) || nw == 6)
                        break;
                    nw++;
                    q = w + 1;
                }
                if (v) {
                    sb_str(&b, "WORDT VERZOCHT TE ");
                    sb_add(&b, v, (size_t)(ve - v));
                    sb_str(&b, " ");
                    sb_add(&b, m, (size_t)(q - 1 - m));   /* the words, less the last space */
                    p = ve;
                    continue;
                }
            }
            COPY1;
        });
        l2 = s;
    } else if (!en) {   /* \bNAUT\. ?WARN\. ? -> NAUT WARN */
        char *s = l2, *t;

        PASS_TO(l2, {
            if (starts(p, "NAUT.") && bound_before(s, p)) {
                const char *q = p + 5;

                if (*q == ' ') q++;
                if (starts(q, "WARN.")) {
                    q += 5;
                    if (*q == ' ') q++;
                    sb_str(&b, "NAUT WARN ");
                    p = q;
                    continue;
                }
            }
            COPY1;
        });
        l2 = s;
    }
    ns = segments(l2, &segs);
    res = calloc((size_t)(ns ? ns : 1), sizeof(char *));
    if (!segs || !res) goto out;
    for (int j = 0; j < ns; j++) {
        toks_t             T = {0};
        const navtr_ctx_t *ctx = NULL;
        char              *up;

        upper_into(&b, segs[j]);
        up = sb_take(&b);
        if (!up) goto out;
        if (en) {
            if (has_word(up, w_vis) || (has_word(up, w_gp) && only_vis_words(up))) ctx = &navtr_vis;
            else if (has_word(up, w_sea) || sea_start(up)) ctx = &navtr_mer;
            if (meteo && ns >= 3 && !ctx) ctx = j == 1 ? &navtr_mer : (j == ns - 1 && j >= 3) ? &navtr_vis : NULL;
        }
        bool ok = tokens(en ? up : segs[j], P.p, P.n, &T);

        free(up);
        res[j] = ok ? tr_tokens(&T, ctx, L, &c) : NULL;
        toks_free(&T);
        if (!res[j]) goto out;
    }
    txt = join_caps(res, ns, !en);
    if (!txt) goto out;
    if (en) {
        txt = en_post(txt);
        if (txt && meteo && *txt && txt[strlen(txt) - 1] != '.') {
            sb_str(&b, txt);
            sb_str(&b, ".");
            free(txt);
            txt = sb_take(&b);
        }
    } else if (nl && !to_en) {   /* \bvers ([a-zé]) -> au \1 ; "au est" "au ouest" */
        char *s = txt, *t;

        PASS_TO(txt, {
            if (starts(p, "vers ") && bound_before(s, p) && ((p[5] >= 'a' && p[5] <= 'z') || starts(p + 5, "é"))) {
                int n = u8len((unsigned char)p[5]);

                sb_str(&b, "au ");
                sb_add(&b, p + 5, (size_t)n);
                p += 5 + n;
                continue;
            }
            COPY1;
        });
        PASS_TO(txt, {
            if (starts(p, "au est")) {
                sb_str(&b, "à l'est");
                p += 6;
                continue;
            }
            COPY1;
        });
        PASS_TO(txt, {
            if (starts(p, "au ouest")) {
                sb_str(&b, "à l'ouest");
                p += 8;
                continue;
            }
            COPY1;
        });
        txt = s;
    }
out:
    if (res)
        for (int j = 0; j < ns; j++) free(res[j]);
    free(res);
    if (segs)
        for (int j = 0; j < ns; j++) free(segs[j]);
    free(segs);
    free(l2);
    ps_free(&P);
    free(b.p);
    if (txt && count) *count = c;
    return txt;
}

/* ================================================================== Turkish
 *
 * Türk Radyo writes without accents, telegraphic, the verb at the end of the sentence
 * (often on the next line). navtr_tr_model() recognises the families of notices
 * (exercises, lights and buoys, objects reported, works, cancellations) and writes them
 * in French sentences; otherwise paragraphs word by word (navtr_tr_line). The patterns
 * are the prototype's, run by rx.c, which tries them in Python's order.
 */

#include "rx.h"

#include <stdarg.h>

/* Compiled once, kept: the patterns are string literals */
static rx_t *RX(const char *pat)
{
    static struct {
        const char *p;
        rx_t       *rx;
    } cache[96];
    static int n;

    for (int i = 0; i < n; i++)
        if (cache[i].p == pat) return cache[i].rx;
    rx_t *r = rx_compile(pat);

    if (r && n < (int)(sizeof(cache) / sizeof(cache[0]))) {
        cache[n].p = pat;
        cache[n++].rx = r;
    }
    return r;
}

/* Everything of one call lives in an arena, freed at once */
typedef struct ablk {
    struct ablk *next;
    char         d[];
} ablk_t;

typedef struct {
    ablk_t *b;
    bool    oom;
} arena_t;

static char *a_alloc(arena_t *A, size_t n)
{
    ablk_t *b = malloc(sizeof(*b) + n);

    if (!b) {
        A->oom = true;
        return NULL;
    }
    b->next = A->b;
    A->b = b;
    return b->d;
}

static void a_free(arena_t *A)
{
    while (A->b) {
        ablk_t *n = A->b->next;

        free(A->b);
        A->b = n;
    }
}

static char *a_strn(arena_t *A, const char *s, size_t n)
{
    char *d = a_alloc(A, n + 1);

    if (!d) return (char *)"";
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static char *a_str(arena_t *A, const char *s) { return a_strn(A, s, strlen(s)); }

static char *a_fmt(arena_t *A, const char *fmt, ...)
{
    va_list ap;
    int     n;
    char   *d;

    va_start(ap, fmt);
    n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0 || !(d = a_alloc(A, (size_t)n + 1))) return (char *)"";
    va_start(ap, fmt);
    vsnprintf(d, (size_t)n + 1, fmt, ap);
    va_end(ap);
    return d;
}

static char *a_sb(arena_t *A, sb_t *b)
{
    char *s = b->oom ? NULL : a_strn(A, b->p ? b->p : "", b->n);

    if (b->oom) A->oom = true;
    free(b->p);
    memset(b, 0, sizeof(*b));
    return s ? s : (char *)"";
}

/* A match: its groups as strings ("" when not set, as Python's findall) */
typedef struct {
    const char *s;
    rx_caps_t   c;
    bool        ok;
} m_t;

static m_t r_search(const char *pat, const char *s, rx_mode_t mode)
{
    m_t    m = {s, {{0}, {0}}, false};
    rx_t  *r = RX(pat);

    if (r) m.ok = rx_exec(r, s, (int)strlen(s), 0, mode, &m.c);
    return m;
}

static bool r_has(const char *pat, const char *s) { return r_search(pat, s, RX_SEARCH).ok; }

static char *G_(arena_t *A, const m_t *m, int g)
{
    if (!m->ok || m->c.so[g] < 0) return (char *)"";
    return a_strn(A, m->s + m->c.so[g], (size_t)(m->c.eo[g] - m->c.so[g]));
}

static bool set_(const m_t *m, int g) { return m->ok && m->c.so[g] >= 0; }

/* re.sub with a template (\1..\9) or a function */
typedef char *(*subfn_t)(arena_t *A, const m_t *m, void *u);

static char *r_sub(arena_t *A, const char *pat, const char *s, const char *tpl, subfn_t fn, void *u)
{
    rx_t *r = RX(pat);
    sb_t  b = {0};
    int   len = (int)strlen(s), from = 0, copied = 0;
    m_t   m = {s, {{0}, {0}}, true};

    if (!r) {
        A->oom = true;
        return a_str(A, s);
    }
    while (from <= len && rx_exec(r, s, len, from, RX_SEARCH, &m.c)) {
        sb_add(&b, s + copied, (size_t)(m.c.so[0] - copied));
        if (fn)
            sb_str(&b, fn(A, &m, u));
        else
            for (const char *t = tpl; *t; t++) {
                if (t[0] == '\\' && t[1] >= '1' && t[1] <= '9') {
                    int g = t[1] - '0';

                    if (m.c.so[g] >= 0) sb_add(&b, s + m.c.so[g], (size_t)(m.c.eo[g] - m.c.so[g]));
                    t++;
                } else
                    sb_add(&b, t, 1);
            }
        copied = m.c.eo[0];
        if (m.c.eo[0] > m.c.so[0]) {
            from = m.c.eo[0];
        } else {   /* empty: the character after it is copied, the search goes on after it */
            if (m.c.eo[0] >= len) break;
            int n = u8len((unsigned char)s[m.c.eo[0]]);

            sb_add(&b, s + m.c.eo[0], (size_t)n);
            copied = from = m.c.eo[0] + n;
        }
    }
    if (copied < len) sb_add(&b, s + copied, (size_t)(len - copied));
    return a_sb(A, &b);
}

/* re.finditer: the matches one after the other; false at the end */
static bool r_next(const char *pat, const char *s, int *from, m_t *m)
{
    rx_t *r = RX(pat);
    int   len = (int)strlen(s);

    m->s = s;
    m->ok = false;
    if (!r || *from > len || !rx_exec(r, s, len, *from, RX_SEARCH, &m->c)) return false;
    m->ok = true;
    *from = m->c.eo[0] > m->c.so[0] ? m->c.eo[0] : m->c.eo[0] + (m->c.eo[0] < len ? u8len((unsigned char)s[m->c.eo[0]]) : 1);
    return true;
}

static char *a_upper(arena_t *A, const char *s)
{
    sb_t b = {0};

    upper_into(&b, s);
    return a_sb(A, &b);
}

/* str.title(): a letter after a letter in small, else a capital (ASCII, Latin-1, Turkish) */
static bool cased(unsigned c) { return (c < 0x80 && isalpha((int)c)) || (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7); }

static unsigned cp_lower(unsigned c)
{
    if (c < 0x80) return (unsigned)tolower((int)c);
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 0x20;
    if (c == 0x130) return 'i';   /* İ */
    if (c >= 0x100 && c <= 0x17F && !(c & 1) && c != 0x138) return c + 1;
    return c;
}

static unsigned cp_upper(unsigned c)
{
    if (c < 0x80) return (unsigned)toupper((int)c);
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 0x20;
    if (c == 0x131) return 'I';   /* ı */
    if (c >= 0x100 && c <= 0x17F && (c & 1) && c != 0x131) return c - 1;
    return c;
}

static void put_cp(sb_t *b, unsigned c)
{
    char o[4];

    if (c < 0x80) {
        o[0] = (char)c;
        sb_add(b, o, 1);
    } else if (c < 0x800) {
        o[0] = (char)(0xC0 | c >> 6);
        o[1] = (char)(0x80 | (c & 0x3F));
        sb_add(b, o, 2);
    } else {
        o[0] = (char)(0xE0 | c >> 12);
        o[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        o[2] = (char)(0x80 | (c & 0x3F));
        sb_add(b, o, 3);
    }
}

static char *a_title(arena_t *A, const char *s)
{
    sb_t b = {0};
    bool prev = false;

    while (*s) {
        int      n;
        unsigned c = cp_at(s, &n);
        bool     l = cased(c);

        if (c >= 0x80 && !l) sb_add(&b, s, (size_t)n);
        else put_cp(&b, l ? (prev ? cp_lower(c) : cp_upper(c)) : c);
        prev = l;
        s += n;
    }
    return a_sb(A, &b);
}

/* The first character in capitals */
static char *a_cap1(arena_t *A, const char *s)
{
    sb_t     b = {0};
    int      n;
    unsigned c;

    if (!*s) return (char *)s;
    c = cp_at(s, &n);
    put_cp(&b, cp_upper(c));
    sb_str(&b, s + n);
    return a_sb(A, &b);
}

/* str.replace, every one */
static char *a_repl(arena_t *A, const char *s, const char *from, const char *to)
{
    sb_t        b = {0};
    size_t      fl = strlen(from);
    const char *p = s, *q;

    if (!fl) return a_str(A, s);
    while ((q = strstr(p, from))) {
        sb_add(&b, p, (size_t)(q - p));
        sb_str(&b, to);
        p = q + fl;
    }
    sb_str(&b, p);
    return a_sb(A, &b);
}

/* A Turkish month in the language translated into ("janv." "Jan"), NULL when it is none */
static const char *mois_fr(const char *k)
{
    const navtr_kv_t *m = to_en ? navtr_tr_mois_en : navtr_tr_mois;

    for (int i = 0; i < navtr_tr_nmois; i++)
        if (!strcmp(m[i].k, k)) return m[i].v;
    return NULL;
}

#define TR_LANG (to_en ? &navtr_tr_lang_en : &navtr_tr_lang)   /* the Turkish glossary, same keys in each */

static const char *tr_g(const char *k)
{
    const navtr_lang_t *L = TR_LANG;

    for (int i = 0; i < L->nphr; i++)
        if (!strcmp(L->phr[i].k, k)) return L->phr[i].v;
    return NULL;
}

static bool tr_nom(const char *t)
{
    return bsearch(t, navtr_tr_noms, (size_t)navtr_tr_nnoms, sizeof(char *), str_cmp) != NULL;
}

/* Python's upper() then İ -> I */
static char *tr_upper(arena_t *A, const char *s) { return a_repl(A, a_upper(A, s), "İ", "I"); }

#define TR_POS "\\d{1,2}[ -]\\d{1,2}(?:[.,]\\d+)?\\s?[KG]\\s*-?\\s*\\d{1,3}[ -]\\d{1,2}(?:[.,]\\d+)?\\s?[DB]"
#define TR_MON "(OCA|SUB|MAR|NIS|MAY|HAZ|TEM|AGU|EYL|EKI|KAS|ARA)"
#define TR_DATE "(\\d{1,2}) ?" TR_MON "[A-Z]? ?(\\d\\d)?"   /* one stray letter before the year: "08 OCAU27" */

typedef struct {
    ps_t *P;
} tr_pos_ctx_t;

/* A Turkish position (K G D B) as N S E W, put aside as " §n " */
static char *tr_pos_fn(arena_t *A, const m_t *m, void *u)
{
    ps_t *P = ((tr_pos_ctx_t *)u)->P;
    char *s = G_(A, m, 0);
    sb_t  b = {0};

    s = r_sub(A, "\\s?K\\s*-?\\s*", s, "N ", NULL, NULL);
    s = r_sub(A, "\\s?D$", s, "E", NULL, NULL);
    s = r_sub(A, "\\s?G\\s*-?\\s*", s, "S ", NULL, NULL);
    s = r_sub(A, "\\s?B$", s, "W", NULL, NULL);
    if (!ps_add(P, &b, s, strlen(s))) A->oom = true;
    return a_sb(A, &b);
}

/* (.)\1+ -> \1 */
static char *collapse(arena_t *A, const char *t) { return r_sub(A, "(.)\\1+", t, "\\1", NULL, NULL); }

char *navtr_tr_line(const char *line, navtr_count_t *count)
{
    arena_t      A = {0};
    ps_t         P = {0};
    tr_pos_ctx_t pc = {&P};
    toks_t       T = {0};
    sb_t         o = {0};
    navtr_count_t c = {0, 0};
    char        *l, *s, *res = NULL;
    bool         first = true;
    int          i = 0;

    l = tr_upper(&A, line);
    l = r_sub(&A, TR_POS, l, NULL, tr_pos_fn, &pc);
    l = r_sub(&A, "(\\d\\d)(\\d\\d)Z'DAN (\\d\\d)(\\d\\d)Z'(?:YA|E) KADAR", l, "HZ\\1\\2A\\3\\4", NULL, NULL);
    l = r_sub(&A, "(\\d\\d)(\\d\\d)Z'(?:DA|DE|TE|TA)\\b", l, "HZ\\1\\2", NULL, NULL);
    l = r_sub(&A, "\\b(\\d{1,2})[- ](\\d{1,2})[- ]?" TR_MON "\\b", l, "\\1–\\2 \\3", NULL, NULL);
    if (A.oom || !tokens(l, P.p, P.n, &T)) goto out;
#define OUT(x) do { if (!first) sb_add(&o, " ", 1); sb_str(&o, (x)); first = false; } while (0)
    while (i < T.n) {
        const char *t = T.t[i];
        int         k;

        const navtr_lang_t *TL = TR_LANG;

        for (k = 0; k < TL->nphr && !phrase_at(T.t, T.n, i, &TL->phr[k]); k++) {}
        if (k < TL->nphr) {
            if (*TL->phr[k].v) OUT(TL->phr[k].v);
            c.known += TL->phr[k].nw;
            i += TL->phr[k].nw;
            continue;
        }
        m_t hz = r_search("HZ(\\d\\d)(\\d\\d)(?:A(\\d\\d)(\\d\\d))?", t, RX_FULL);

        if (hz.ok) {
            OUT(set_(&hz, 3) ? a_fmt(&A, TX("de %s:%s à %s:%s UTC", "from %s:%s to %s:%s UTC"), G_(&A, &hz, 1), G_(&A, &hz, 2), G_(&A, &hz, 3), G_(&A, &hz, 4))
                             : a_fmt(&A, TX("à %s:%s UTC", "at %s:%s UTC"), G_(&A, &hz, 1), G_(&A, &hz, 2)));
            c.known++;
            i++;
            continue;
        }
        if (!tr_g(t) && !mois_fr(t)) {
            char *cl = collapse(&A, t);

            if (tr_g(cl) || mois_fr(cl)) {   /* letters doubled by HF reception: GGECICI -> GECICI */
                char *d = strdup(cl);

                if (!d) goto out;
                free(T.t[i]);
                T.t[i] = d;
                continue;
            }
        }
        if (mois_fr(t)) {
            OUT(mois_fr(t));
            c.known++;
        } else if (pos_match(t, true) || num_tok(t) || !cp_alnum(cp_at(t, NULL)) || code_tok(t)) {
            OUT(t);
            c.known++;
        } else if (tr_nom(t)) {
            OUT(a_title(&A, t));
            c.known++;
        } else if (noise(t)) {
            OUT(t);
        } else {
            OUT(a_title(&A, t));
            c.unknown++;
        }
        i++;
    }
#undef OUT
    s = a_sb(&A, &o);
    s = r_sub(&A, "\\s+([,.;:)])", s, "\\1", NULL, NULL);
    if (to_en)   /* the name before the light stays there: "Umuryeri breakwater light" */
        s = r_sub(&A, "\\blocated at (§?[\\d°\\-. NSEW]+[EW]) (.+?) "
                      "(temporarily unlit|unlit|is off station|destroyed|damaged|established)",
                  s, "\\2 located at \\1: \\3", NULL, NULL);
    else {
    s = r_sub(&A, "\\b([A-ZÇĞİÖŞÜ][a-zçğıöşü]+(?: [A-ZÇĞİÖŞÜ][a-zçğıöşü]+)*) "
                  "(feu de jetée|feu|bouée lumineuse|bouée de balisage|bouée|bouées coniques|phare|rocher|haut-fond|banc|quai|cap)\\b",
              s, "\\2 « \\1 »", NULL, NULL);
    s = r_sub(&A, "\\bsitué en (§?[\\d°\\-. NSEW]+[EW]) (.+?) "
                  "(temporairement éteint|éteint|a quitté sa position|détruit|endommagé|mis en place)",
              s, "\\2 situé en \\1 : \\3", NULL, NULL);
    }
    s = a_cap1(&A, s);
    if (!A.oom) res = strdup(s);
out:
    toks_free(&T);
    free(o.p);
    ps_free(&P);
    a_free(&A);
    if (res && count) *count = c;
    return res;
}

/* ------------------------------------------------------------------ lists out */

typedef struct {
    char **v;
    int    n;
    bool   oom;
} list_t;

static void l_add(list_t *L, const char *s)
{
    char **v;
    char  *d;

    if (L->oom) return;
    v = realloc(L->v, (size_t)(L->n + 1) * sizeof(char *));
    d = strdup(s);
    if (!v || !d) {
        if (v) L->v = v;
        free(d);
        L->oom = true;
        return;
    }
    L->v = v;
    L->v[L->n++] = d;
}

void navtr_free_list(char **v, int n)
{
    for (int i = 0; i < n; i++) free(v[i]);
    free(v);
}

static char **l_take(list_t *L, int *n)
{
    if (L->oom) {
        navtr_free_list(L->v, L->n);
        *n = 0;
        return NULL;
    }
    *n = L->n;
    return L->v;
}

/* paragraphes(): the lines of one sentence put back together */
char **navtr_tr_paragraphs(const char *tx, int *n)
{
    arena_t     A = {0};
    list_t      L = {0};
    sb_t        cur = {0};
    const char *p = tx;

    for (;;) {
        const char *e = strchr(p, '\n');
        size_t      len = e ? (size_t)(e - p) : strlen(p);
        char       *l = a_strn(&A, p, len);
        char       *a = l;
        size_t      k;

        while (sp(*a)) a++;   /* strip */
        k = strlen(a);
        while (k && sp(a[k - 1])) a[--k] = 0;
        if (!*a) {
            if (cur.n) l_add(&L, cur.p);
            cur.n = 0;
        } else if (r_search("[\\d .\\-KDGB]+", a, RX_FULL).ok || r_search("\\d+\\.\\s|[A-Z]\\)", a, RX_MATCH).ok) {
            if (cur.n) l_add(&L, cur.p);
            cur.n = 0;
            sb_str(&cur, a);
        } else if (cur.n && !r_has("[.:]$", cur.p)) {
            sb_str(&cur, " ");
            sb_str(&cur, a);
        } else {
            if (cur.n) l_add(&L, cur.p);
            cur.n = 0;
            sb_str(&cur, a);
        }
        if (cur.p) cur.p[cur.n] = 0;
        if (!e) break;
        p = e + 1;
    }
    if (cur.n) l_add(&L, cur.p);
    if (cur.oom || A.oom) L.oom = true;
    free(cur.p);
    a_free(&A);
    return l_take(&L, n);
}

/* ------------------------------------------------------------------ the families */

static char *h_(arena_t *A, const char *s) { return a_fmt(A, "%.2s:%s", s, s + 2); }

/* "4 janv. 2027" from the groups g, g+1, g+2 of a DATE */
static char *d_(arena_t *A, const m_t *m, int g)
{
    const char *mo = mois_fr(G_(A, m, g + 1));
    char       *yy = G_(A, m, g + 2);

    return a_fmt(A, "%d %s%s%s", atoi(G_(A, m, g)), mo ? mo : "", *yy ? " 20" : "", yy);
}

/* One wrong letter in the month (04-08 ODA 27 -> OCA), never a month already */
static char *mois_fn(arena_t *A, const m_t *m, void *u)
{
    (void)u;
    char       *w = G_(A, m, 2);
    const char *only = NULL;
    int         nc = 0;

    if (mois_fr(w)) return G_(A, m, 0);
    for (int i = 0; i < navtr_tr_nmois; i++) {
        const char *k = navtr_tr_mois[i].k;
        int         d = 0;

        for (int j = 0; j < 3; j++) d += k[j] != w[j];
        if (d == 1) {
            only = k;
            nc++;
        }
    }
    return a_fmt(A, "%s%s%s", G_(A, m, 1), nc == 1 ? only : w, G_(A, m, 3));
}

/* p(): a position in degrees and minutes */
static char *p_(arena_t *A, const char *s)
{
    m_t m = r_search("(\\d+)[ -](\\d+)[.,](\\d+)\\s?K\\s*-?\\s*(\\d+)[ -](\\d+)[.,](\\d+)\\s?D", s, RX_MATCH);

    if (!m.ok) return (char *)s;
    return a_fmt(A, TX("%s°%s,%s′ N %s°%s,%s′ E", "%s°%s.%s′ N %s°%s.%s′ E"), G_(A, &m, 1), G_(A, &m, 2), G_(A, &m, 3), G_(A, &m, 4), G_(A, &m, 5),
                 G_(A, &m, 6));
}

static char *before(arena_t *A, const char *s, const char *sep)
{
    const char *q = strstr(s, sep);

    return q ? a_strn(A, s, (size_t)(q - s)) : (char *)s;
}

/* The works (tr_tr.py TRAV, NAV_STOP, navires, periode) */
static const char *trav_fr(const char *k)
{
    static const char *const kv[][3] = {{"ARASTIRMA", "de recherche", "Research"}, {"SONDAJ", "de forage", "Drilling"},
                                        {"SUALTI", "sous-marins", "Underwater"}, {"KABLO", "de câble", "Cable"},
                                        {"BILIMSEL", "scientifiques", "Scientific"}, {"HIDROGRAFIK", "hydrographiques", "Hydrographic"},
                                        {"MARKALAMA", "de balisage", "Marking"}, {"TARAMA", "de dragage", "Dredging"}};

    for (size_t i = 0; i < sizeof(kv) / sizeof(kv[0]); i++)
        if (!strcmp(k, kv[i][0])) return kv[i][to_en ? 2 : 1];
    return k;
}

static bool nav_stop(const char *w)
{
    static const char *const st[] = {"CALISMA", "CALISMALARI", "ARASTIRMA", "SONDAJ", "FALIYETI", "FAALIYETI", "YONELIK", "KONUSU", "SOZ",
                                     "KABLO", "DOSEME", "SUALTI", "BILIMSEL", "GEMI", "GEMILER", "GEMISI", "ILE", "TARAFINDAN"};

    for (size_t i = 0; i < sizeof(st) / sizeof(st[0]); i++)
        if (!strcmp(w, st[i])) return true;
    return false;
}

static bool name_word(const char *w)
{
    if (*w < 'A' || *w > 'Z') return false;
    for (w++; *w; w++)
        if (!((*w >= 'A' && *w <= 'Z') || (*w >= '0' && *w <= '9') || *w == '\'' || *w == '-')) return false;
    return true;
}

/* the ships named before ISIMLI GEMI, up to max */
static int navires(arena_t *A, const char *t, char **out, int max)
{
    char *u = r_sub(A, "\\([^()]*\\)", t, " ", NULL, NULL);
    m_t   m = r_search("CALISMA[A-Z]*,? ?([^.:]{3,}?) ?ISIMLI (?:ARASTIRMA |SONDAJ )?G?EMI", u, RX_SEARCH);
    int   n = 0;

    if (!m.ok) return 0;
    char *s = r_sub(A, "\\b(?:R/V|PSV)\\b", G_(A, &m, 1), " ", NULL, NULL);

    for (char *p = s;;) {   /* re.split(r',| VE ') */
        char *e = p;

        while (*e && *e != ',' && strncmp(e, " VE ", 4)) e++;
        char *x = a_strn(A, p, (size_t)(e - p)), *w[64];
        int   nw = 0;

        for (char *tok = strtok(x, " "); tok && nw < 64; tok = strtok(NULL, " "))
            if (name_word(tok)) w[nw++] = tok;
        int k0 = 0;

        if (nw > 4) {   /* a phrase before the name: its last words not of it */
            int k = nw;

            while (k > 0 && !nav_stop(w[k - 1]) && nw - k < 3) k--;
            k0 = k;
        }
        sb_t b = {0};

        for (int j = k0; j < nw; j++)
            if (!nav_stop(w[j])) {
                if (b.n) sb_str(&b, " ");
                sb_str(&b, w[j]);
            }
        if (b.n >= 3 && n < max) out[n++] = a_title(A, a_sb(A, &b));
        else free(b.p);
        if (!*e) break;
        p = e + (*e == ',' ? 1 : 4);
    }
    return n;
}

/* "du 1 janv. au 14 juin 2027 et ...", "du 4 au 8 janv. 2027"; "" none */
static char *periode(arena_t *A, const char *t)
{
    sb_t  q = {0};
    char *t0 = before(A, t, "HARIC");
    int   f2 = 0;
    m_t   m;

    while (r_next(TR_DATE " ?- ?" TR_DATE, t0, &f2, &m)) {
        if (q.n) sb_str(&q, TX(" et ", " and "));
        sb_str(&q, a_fmt(A, TX("du %s au %s", "from %s to %s"), d_(A, &m, 1), d_(A, &m, 4)));
    }
    if (!q.n) {
        m_t r2 = r_search("\\b(\\d{1,2}) ?- ?(\\d{1,2}) ?" TR_MON " ?(\\d\\d)", t, RX_SEARCH);

        if (r2.ok) sb_str(&q, a_fmt(A, TX("du %d au %d %s 20%s", "from %d to %d %s 20%s"), atoi(G_(A, &r2, 1)), atoi(G_(A, &r2, 2)), mois_fr(G_(A, &r2, 3)), G_(A, &r2, 4)));
    }
    return q.n ? a_sb(A, &q) : (free(q.p), "");
}

char **navtr_tr_model(const char *tx, int *n)
{
    arena_t A = {0};
    list_t  L = {0};
    char   *t, *pos[64];
    int     npos = 0, from = 0;
    m_t     m, ex, st, ob = {0}, rp, wk, an, ca;

    t = r_sub(&A, "\\s+", tr_upper(&A, tx), " ", NULL, NULL);
    t = r_sub(&A, "(\\b[A-Z])\\1+", t, "\\1", NULL, NULL);
    t = r_sub(&A, "(\\d[ -])([A-Z]{3})( \\d\\d\\b)", t, NULL, mois_fn, NULL);
    while (npos < 64 && r_next(TR_POS, t, &from, &m)) pos[npos++] = G_(&A, &m, 0);

    ex = r_search("ATIS EGITIMI|ASKE?RI EGITIMLER|TATBIKAT|ATIS", t, RX_SEARCH);   /* ASKRI: ASKERI as heard */
    if (ex.ok) {
        char       *e = G_(&A, &ex, 0);
        const char *quoi = !strncmp(e, "ASK", 3) ? TX("Exercices militaires", "Military exercises")
                         : !strcmp(e, "TATBIKAT") ? TX("Manœuvres", "Manoeuvres") : TX("Exercice de tir", "Firing exercise");
        sb_t        q = {0};
        m_t         hrs = r_search("(\\d{4})Z ?'? ?-? ?(?:DAN )?(?:.*? )?(\\d{4})Z", t, RX_SEARCH);

        l_add(&L, npos >= 3 ? a_fmt(&A, TX("%s dans la zone délimitée par %d points.", "%s in the area bounded by %d points."), quoi, npos)
                            : a_fmt(&A, "%s.", quoi));
        sb_str(&q, periode(&A, t));
        if (!q.n) {
            m_t q1 = r_search(TR_DATE " SAAT (\\d{4})Z ?'? ?DAN " TR_DATE " SAAT (\\d{4})Z", t, RX_SEARCH);

            if (q1.ok) sb_str(&q, a_fmt(&A, TX("du %s %s UTC au %s %s UTC", "from %s %s UTC to %s %s UTC"), d_(&A, &q1, 1), h_(&A, G_(&A, &q1, 4)), d_(&A, &q1, 5), h_(&A, G_(&A, &q1, 8))));
        } else if (hrs.ok)
            sb_str(&q, a_fmt(&A, TX(", de %s à %s UTC", ", from %s to %s UTC"), h_(&A, G_(&A, &hrs, 1)), h_(&A, G_(&A, &hrs, 2))));
        if (q.n) l_add(&L, a_fmt(&A, TX("Quand : %s.", "When: %s."), a_sb(&A, &q)));
        else free(q.p);
        if (strstr(t, "HARIC")) {
            sb_t  s = {0};
            bool  any2 = false;
            char *last = t;   /* the list after the last HARIC */

            for (char *h; (h = strstr(last, "HARIC"));) last = h + 5;
            char *rest = before(&A, last, "ASAGIDAKI");
            sb_t  ds = {0};
            int   f3 = 0;

            if (strstr(t, "HAFTA SONLARI")) {
                sb_str(&s, TX("week-ends", "weekends"));
                any2 = true;
            }
            if (strstr(t, "TATIL")) {
                if (any2) sb_str(&s, TX(" ; ", "; "));
                sb_str(&s, TX("jours fériés", "public holidays"));
                any2 = true;
            }
            bool  anyd = false, one = true;
            char *dd[64], *dm[64], *dy[64];
            int   nd = 0;

            while (nd < 64 && r_next(TR_DATE, rest, &f3, &m)) {
                if (!*G_(&A, &m, 3)) continue;
                dd[nd] = G_(&A, &m, 1);
                dm[nd] = G_(&A, &m, 2);
                dy[nd] = G_(&A, &m, 3);
                one = one && !strcmp(dy[nd], dy[0]);
                nd++;
            }
            for (int i = 0; i < nd; i++) {   /* one year: said once, at the end */
                if (anyd) sb_str(&ds, ", ");
                sb_str(&ds, one ? a_fmt(&A, "%d %s", atoi(dd[i]), mois_fr(dm[i])) : a_fmt(&A, "%d %s 20%s", atoi(dd[i]), mois_fr(dm[i]), dy[i]));
                anyd = true;
            }
            if (anyd && one) sb_str(&ds, a_fmt(&A, " 20%s", dy[0]));
            if (anyd) {
                if (any2) sb_str(&s, TX(" ; ", "; "));
                sb_str(&s, a_sb(&A, &ds));
            } else
                free(ds.p);
            l_add(&L, a_fmt(&A, TX("Sauf : %s.", "Except: %s."), s.n ? a_sb(&A, &s) : (free(s.p), "")));
        }
    }
    st = r_search("(S[O0]N[MY]USTUR|YERINDEN KOPMUSTUR|KOPMUSTUR|TAHRIP OLMUSTUR|CALISMAMAKTADIR|TESIS EDILMISTIR|HASAR GORMUSTUR|KALDIRILMISTIR|YANMAMAKTADIR)",
                  t, RX_SEARCH);
    if (st.ok)
        ob = r_search("MEVKI+(?:LER)?(?:I?N)?(?:DEKI|DE|LERDE|LERINDEKI|AEKI|E) ((?:[A-Z0-9().:\\-]+ ){0,7}?)"
                      "(MENDIREK FENERI|FENERI|SAMAND[I]?RAS[I]|SAMAND[I]?RALAR[I]?|SAMANDIRA)\\b",
                      t, RX_SEARCH);
    if (st.ok && ob.ok && !ex.ok &&
        !(st.c.so[0] > ob.c.so[0] && strstr(a_strn(&A, t + ob.c.so[0], (size_t)(st.c.so[0] - ob.c.so[0])), "BILDIRI"))) {
        char       *k = G_(&A, &st, 1), *etat, *o2 = G_(&A, &ob, 2), *nom, *lib;
        bool        gec = strstr(t, "GECICI") != NULL;
        static const char *const qw[][3] = {{"ISIKLI", "lumineuse", "light"}, {"KONIK", "conique", "conical"}, {"OZEL", "spéciale", "special"},
                                            {"SIGLIK", "de haut-fond", "shoal"}, {"MARKALAMA", "de marquage", "marking"},
                                            {"ISARET", "de balisage", "marker"}};
        static const int en_order[] = {2, 1, 3, 4, 5, 0};   /* "special light buoy" */
        bool        has[6] = {false};
        static const char *const xs[] = {"MIDYE CIFLIGI", "DESARJ BORU HATTI", "YAKLASIM ISKELE", "YAPAY RESIF"};
        char       *w[64];
        int         nw = 0;
        sb_t        q = {0}, b = {0};

        if (to_en)
            etat = r_search("S[O0]N|YANMA", k, RX_MATCH).ok ? (gec ? "temporarily unlit" : "unlit")
                 : !strcmp(k, "YERINDEN KOPMUSTUR") || !strcmp(k, "KOPMUSTUR") ? "off station"
                 : !strcmp(k, "TAHRIP OLMUSTUR") ? "destroyed" : !strcmp(k, "CALISMAMAKTADIR") ? "not working"
                 : !strcmp(k, "TESIS EDILMISTIR") ? "established" : !strcmp(k, "HASAR GORMUSTUR") ? "damaged"
                 : gec ? "temporarily removed" : "removed";
        else if (r_search("S[O0]N|YANMA", k, RX_MATCH).ok)
            etat = a_fmt(&A, "éteint%s", gec ? " temporairement" : "");
        else
            etat = !strcmp(k, "YERINDEN KOPMUSTUR") || !strcmp(k, "KOPMUSTUR") ? "a quitté sa position"
                 : !strcmp(k, "TAHRIP OLMUSTUR") ? "détruit" : !strcmp(k, "CALISMAMAKTADIR") ? "ne fonctionne pas"
                 : !strcmp(k, "TESIS EDILMISTIR") ? "mis en place" : !strcmp(k, "HASAR GORMUSTUR") ? "endommagé"
                 : a_fmt(&A, "retiré%s", gec ? " temporairement" : "");
        /* the words before the object: qualities out, the rest is its name */
        for (char *g1 = a_str(&A, G_(&A, &ob, 1)), *tok = strtok(g1, " \t"); tok && nw < 64; tok = strtok(NULL, " \t"))
            if (strcmp(tok, "BULUNAN") && strcmp(tok, "ASAGIDAKI")) w[nw++] = tok;   /* "located", "below" */
        for (size_t i = 0; i < sizeof(qw) / sizeof(qw[0]); i++) {
            int j;

            for (j = 0; j < nw && strcmp(w[j], qw[i][0]); j++) {}
            if (j < nw) {
                memmove(w + j, w + j + 1, (size_t)(nw - j - 1) * sizeof(char *));
                nw--;
                has[i] = true;
                if (to_en) continue;
                if (q.n) sb_str(&q, " ");
                sb_str(&q, qw[i][1]);
            }
        }
        if (to_en) {   /* the qualities before the buoy */
            if (has[2]) has[5] = false;
            for (int i = 0; i < 6; i++)
                if (has[en_order[i]]) {
                    if (q.n) sb_str(&q, " ");
                    sb_str(&q, qw[en_order[i]][2]);
                }
        }
        for (int j = 0; j < nw; j++) {
            if (j) sb_str(&b, " ");
            sb_str(&b, w[j]);
        }
        nom = a_sb(&A, &b);
        char *joined = a_str(&A, nom), *qual = a_sb(&A, &q);
        bool  ex_in[4];

        for (int i = 0; i < 4; i++) ex_in[i] = strstr(joined, xs[i]) != NULL;
        for (int i = 0; i < 4; i++)
            if (ex_in[i]) nom = a_repl(&A, nom, xs[i], "");
        /* \bNO:? ?\d+ out, ( ) kept */
        nom = r_sub(&A, "\\bNO:? ?\\d+", nom, "", NULL, NULL);
        {
            char  *a = nom;
            size_t z;

            while (sp(*a)) a++;
            z = strlen(a);
            while (z && sp(a[z - 1])) z--;
            nom = a_strn(&A, a, z);
        }
        nom = a_repl(&A, a_repl(&A, a_title(&A, nom), "( ", "("), " )", ")");
        const char *base = strstr(o2, "MENDIREK") ? TX("feu de jetée", "breakwater light") : strstr(o2, "FENER") ? TX("feu", "light")
                         : strstr(o2, "LAR") ? TX("bouées", "buoys") : TX("bouée", "buoy");
        bool        bou = !strncmp(base, TX("bou", "buoy"), 3), plur = !strcmp(base, "bouées");

        if (to_en && *qual && bou) {
            sb_str(&b, qual);
            sb_str(&b, " ");
        }
        sb_str(&b, base);
        if (!to_en && *qual && bou) {
            sb_str(&b, " ");
            sb_str(&b, qual);
        }
        for (int i = 0; i < 4; i++)
            if (ex_in[i]) {
                sb_str(&b, " (");
                sb_str(&b, tr_g(xs[i]) ? tr_g(xs[i]) : "");
                sb_str(&b, ")");
            }
        lib = a_cap1(&A, a_sb(&A, &b));
        if (!to_en && strstr(lib, "spéciale") && strstr(lib, "de balisage")) lib = a_repl(&A, lib, " de balisage", "");
        if (to_en) {
        } else if (plur) {
            lib = r_sub(&A, "\\b(lumineuse|conique|spéciale)\\b", lib, "\\1s", NULL, NULL);
            etat = a_repl(&A, etat, "éteint", "éteintes");
            etat = a_repl(&A, etat, "retiré", "retirées");
            etat = a_repl(&A, etat, "mis en place", "mises en place");
            etat = a_repl(&A, etat, "a quitté sa position", "ont quitté leur position");
        } else if (bou) {
            etat = a_repl(&A, etat, "éteint", "éteinte");
            etat = a_repl(&A, etat, "retiré", "retirée");
            etat = a_repl(&A, etat, "détruit", "détruite");
            etat = a_repl(&A, etat, "endommagé", "endommagée");
            etat = a_repl(&A, etat, "mis en place", "mise en place");
        }
        if (to_en) l_add(&L, a_fmt(&A, "%s%s%s%s: %s.", lib, *nom ? " \"" : "", nom, *nom ? "\"" : "", etat));
        else l_add(&L, a_fmt(&A, "%s%s%s%s : %s.", lib, *nom ? " « " : "", nom, *nom ? " »" : "", etat));
        if (npos) {
            sb_str(&b, npos > 1 ? TX("Positions : ", "Positions: ") : TX("Position : ", "Position: "));
            for (int i = 0; i < npos && i < 4; i++) {
                if (i) sb_str(&b, TX(" ; ", "; "));
                sb_str(&b, p_(&A, pos[i]));
            }
            sb_str(&b, npos > 4 ? "….": ".");
            l_add(&L, a_sb(&A, &b));
        }
    }
    rp = r_search("(SABIT USTURMACA|SURUKLENEN MAYIN|MAYIN|SURUKLENEN (?:[A-Z]+ )?CISIM|KONTEYNER(?:LER)?|BATIK)\\b.*?(RAPOR EDILMISTIR|TESPIT EDILMIS)",
                  t, RX_SEARCH);
    if (rp.ok && !L.n) {
        char       *g = G_(&A, &rp, 1);
        const char *o = !strcmp(g, "SABIT USTURMACA") ? TX("Défense (pare-battage) fixe", "Fixed fender") : !strcmp(g, "MAYIN") ? "Mine"
                      : !strcmp(g, "SURUKLENEN MAYIN") ? TX("Mine à la dérive", "Drifting mine") : !strcmp(g, "KONTEYNER") ? TX("Conteneur", "Container")
                      : !strcmp(g, "KONTEYNERLER") ? TX("Conteneurs à la dérive", "Drifting containers") : !strcmp(g, "BATIK") ? TX("Épave", "Wreck")
                      : TX("Objet à la dérive", "Drifting object");
        size_t      gl = strlen(g);
        m_t         w;

        if (to_en) l_add(&L, a_fmt(&A, "%s%s%s.", o, strstr(g, "MAYIN") ? " sighted" : " reported", strstr(t, "ETKISIZ") ? ", then neutralised" : ""));
        else l_add(&L, a_fmt(&A, "%s%s%s.", o, strstr(g, "MAYIN") ? " repérée" : (gl >= 3 && !strcmp(g + gl - 3, "LER")) ? " signalés" : " signalé",
                             strstr(t, "ETKISIZ") ? ", puis neutralisée" : ""));
        w = r_search(TR_DATE " SAAT (\\d{4})Z", t, RX_SEARCH);
        if (w.ok) l_add(&L, a_fmt(&A, TX("Le %s à %s UTC.", "On %s at %s UTC."), d_(&A, &w, 1), h_(&A, G_(&A, &w, 4))));
        if (npos) l_add(&L, a_fmt(&A, TX("Position : %s.", "Position: %s."), p_(&A, pos[0])));
    }
    wk = r_search("(ARASTIRMA|SONDAJ|SUALTI|KABLO|BILIMSEL|HIDROGRAFIK|MARKALAMA|TARAMA)\\b.*?CALISMA", t, RX_SEARCH);
    if (wk.ok && !L.n) {
        int   f4 = 0;
        char *nv[64], *zone = "", *q;
        int   nn = navires(&A, t, nv, 64);
        m_t   mi, zn;

        if (!nn && r_next("([A-Z]{3,}(?: [A-Z]{3,}){0,2}) (?:ISIMLI )?(?:ARASTIRMA |SONDAJ )?GEMI(?:SI|LERI)(?:NDEN)? ", t, &f4, &m)) {
            char *sh = G_(&A, &m, 1), *c = a_str(&A, sh);
            bool  stop = false;   /* "CALISMA GEMILERINDEN": no name */

            for (char *tok = strtok(c, " "); tok; tok = strtok(NULL, " ")) stop |= nav_stop(tok);
            if (!stop) nv[nn++] = a_title(&A, sh);
        }
        zn = r_search("ASAGIDAKI ([A-Z0-9][A-Z0-9 \\-]{1,30}?) SAHASI(?:NDA)?\\b", t, RX_SEARCH);
        if (zn.ok && to_en) zone = a_fmt(&A, " \"%s\"", a_repl(&A, a_title(&A, a_repl(&A, G_(&A, &zn, 1), " VE ", " and ")), " And ", " and "));
        else if (zn.ok) zone = a_fmt(&A, " « %s »", a_repl(&A, a_title(&A, a_repl(&A, G_(&A, &zn, 1), " VE ", " et ")), " Et ", " et "));
        if (to_en)
            l_add(&L, a_fmt(&A, "%s works%s%s%s%s", trav_fr(G_(&A, &wk, 1)), nn == 1 ? " by the ship \"" : "", nn == 1 ? nv[0] : "",
                            nn == 1 ? "\"" : "",
                            npos >= 3 ? a_fmt(&A, " in the area%s bounded by %d points.", zone, npos)
                            : *zone   ? a_fmt(&A, " in the area%s.", zone)
                                      : "."));
        else
            l_add(&L, a_fmt(&A, "Travaux %s%s%s%s%s", trav_fr(G_(&A, &wk, 1)), nn == 1 ? " par le navire « " : "", nn == 1 ? nv[0] : "",
                            nn == 1 ? " »" : "",
                            npos >= 3 ? a_fmt(&A, " dans la zone%s délimitée par %d points.", zone, npos)
                            : *zone   ? a_fmt(&A, " dans la zone%s.", zone)
                                      : "."));
        if (nn > 1) {
            sb_t b = {0};
            int  k = nn > 5 ? 4 : nn - 1;

            for (int i = 0; i < k; i++) {
                if (i) sb_str(&b, ", ");
                sb_str(&b, nv[i]);
            }
            sb_str(&b, nn > 5 ? a_fmt(&A, TX(" et %d autres", " and %d others"), nn - 4) : a_fmt(&A, TX(" et %s", " and %s"), nv[nn - 1]));
            l_add(&L, a_fmt(&A, TX("Navires : %s.", "Ships: %s."), a_sb(&A, &b)));
        }
        q = periode(&A, t);
        if (*q) l_add(&L, a_fmt(&A, TX("Quand : %s.", "When: %s."), q));
        mi = r_search("(\\d+(?:[.,]\\d+)?) MIL", t, RX_SEARCH);
        if (mi.ok && strstr(t, "GECILMESI")) l_add(&L, a_fmt(&A, TX("Passer à au moins %s milles.", "Keep at least %s miles off."), G_(&A, &mi, 1)));
    }
    an = r_search("BU (?:BILDIRI|MESAJ) " TR_DATE "(?: SAAT (\\d{4})Z)?.*?(YURURLUKTEN KALDIRILACAKTIR|KALDIRILACAKTIR)", t, RX_SEARCH);
    if (an.ok)
        l_add(&L, a_fmt(&A, TX("Cet avis sera annulé le %s%s%s.", "This notice will be cancelled on %s%s%s."), d_(&A, &an, 1),
                        set_(&an, 4) && *G_(&A, &an, 4) ? TX(" à ", " at ") : "",
                        set_(&an, 4) && *G_(&A, &an, 4) ? a_fmt(&A, "%s UTC", h_(&A, G_(&A, &an, 4))) : ""));
    ca = r_search("(\\d{4}/\\d\\d)(?: VE (\\d{4}/\\d\\d))? (?:SAYILI |NR\\.? ?)?(?:NAVTEX )?(?:BILDIRI|MESAJ)\\w* (?:YURURLUKTEN )?KALDIRILMISTIR",
                  t, RX_SEARCH);
    if (ca.ok)
        l_add(&L, set_(&ca, 2) && *G_(&A, &ca, 2) ? a_fmt(&A, TX("Annule l’avis %s et %s.", "Cancels notice %s and %s."), G_(&A, &ca, 1), G_(&A, &ca, 2))
                                                   : a_fmt(&A, TX("Annule l’avis %s.", "Cancels notice %s."), G_(&A, &ca, 1)));
    for (int i = 0; i < L.n; i++) {   /* "le 8 janv." + "." */
        size_t l = strlen(L.v[i]);

        if (l >= 2 && L.v[i][l - 1] == '.' && L.v[i][l - 2] == '.') L.v[i][l - 1] = 0;
    }
    if (A.oom) L.oom = true;
    a_free(&A);
    if (!L.n && !L.oom) {
        *n = 0;
        return NULL;
    }
    return l_take(&L, n);
}
