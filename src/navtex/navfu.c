/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - NAVTEX copies merged, see navfu.h
 */

#include "navfu.h"
#include "navtr_tables.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ text */

static int u8len(unsigned char c) { return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; }

static unsigned cp_at(const char *s, int *n)
{
    const unsigned char *u = (const unsigned char *)s;
    int                  k = u8len(u[0]);
    unsigned             c = k == 1 ? u[0] : k == 2 ? u[0] & 0x1F : k == 3 ? u[0] & 0x0F : u[0] & 0x07;

    for (int j = 1; j < k; j++) {
        if ((u[j] & 0xC0) != 0x80) {
            k = j;
            break;
        }
        c = c << 6 | (u[j] & 0x3F);
    }
    *n = k;
    return c;
}

static bool is_word(unsigned c)
{
    if (c < 0x80) return c == '_' || isalnum((int)c);
    if (c == 0xAA || c == 0xB5 || c == 0xBA) return true;
    if (c >= 0xC0 && c <= 0x24F) return c != 0xD7 && c != 0xF7;
    if (c >= 0x370 && c <= 0x3FF) return c != 0x37E && c != 0x387;
    return false;
}

static bool is_space(unsigned c) { return c == ' ' || (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x1F) || c == 0x85 || c == 0xA0; }

/* Code points of s into v (at most max), the count */
static int cps(const char *s, unsigned *v, int max)
{
    int n = 0, k;

    while (*s && n < max) {
        v[n++] = cp_at(s, &k);
        s += k;
    }
    return n;
}

typedef struct {
    char **w;
    int    n;
} words_t;

/* str.split() */
static bool split_ws(const char *s, words_t *W)
{
    W->w = NULL;
    W->n = 0;
    while (*s) {
        int      k;
        unsigned c = cp_at(s, &k);

        if (is_space(c)) {
            s += k;
            continue;
        }
        const char *a = s;

        while (*s && !is_space(cp_at(s, &k))) s += k;
        char **v = realloc(W->w, (size_t)(W->n + 1) * sizeof(char *));

        if (!v) return false;
        W->w = v;
        if (!(W->w[W->n] = strndup(a, (size_t)(s - a)))) return false;
        W->n++;
    }
    return true;
}

static void words_free(words_t *W)
{
    for (int i = 0; i < W->n; i++) free(W->w[i]);
    free(W->w);
    W->w = NULL;
    W->n = 0;
}

static char *join(char *const *w, int n)
{
    size_t len = 1;
    char  *s, *p;

    for (int i = 0; i < n; i++) len += strlen(w[i]) + 1;
    if (!(s = malloc(len))) return NULL;
    p = s;
    for (int i = 0; i < n; i++) {
        size_t l = strlen(w[i]);

        if (i) *p++ = ' ';
        memcpy(p, w[i], l);
        p += l;
    }
    *p = 0;
    return s;
}

/* ------------------------------------------------------------------ difflib.SequenceMatcher (no junk, no autojunk) */

typedef struct {
    int i, j, k;
} blk_t;

typedef struct {
    const int *a, *b;
    int        la, lb;
    int       *bidx;          /* indices of b sorted by (value, index): b2j */
    int       *j2, *j2s, *n2, *n2s;   /* j2len / newj2len as arrays with the row that set them */
} sm_t;

static const int *g_b;
static int bidx_cmp(const void *x, const void *y)
{
    int i = *(const int *)x, j = *(const int *)y;

    if (g_b[i] != g_b[j]) return g_b[i] < g_b[j] ? -1 : 1;
    return i - j;
}

static bool sm_init(sm_t *m, const int *a, int la, const int *b, int lb)
{
    m->a = a;
    m->b = b;
    m->la = la;
    m->lb = lb;
    m->bidx = malloc(sizeof(int) * (size_t)(lb + 1));
    m->j2 = calloc((size_t)lb + 1, sizeof(int));
    m->j2s = malloc(sizeof(int) * ((size_t)lb + 1));
    m->n2 = calloc((size_t)lb + 1, sizeof(int));
    m->n2s = malloc(sizeof(int) * ((size_t)lb + 1));
    if (!m->bidx || !m->j2 || !m->j2s || !m->n2 || !m->n2s) return false;
    for (int j = 0; j < lb; j++) m->bidx[j] = j;
    g_b = b;
    qsort(m->bidx, (size_t)lb, sizeof(int), bidx_cmp);
    return true;
}

static void sm_free(sm_t *m)
{
    free(m->bidx);
    free(m->j2);
    free(m->j2s);
    free(m->n2);
    free(m->n2s);
}

/* First of the b indices whose value is v, and how many */
static int b2j(const sm_t *m, int v, int *cnt)
{
    int lo = 0, hi = m->lb;

    while (lo < hi) {
        int mid = (lo + hi) / 2;

        if (m->b[m->bidx[mid]] < v) lo = mid + 1;
        else hi = mid;
    }
    int e = lo;

    while (e < m->lb && m->b[m->bidx[e]] == v) e++;
    *cnt = e - lo;
    return lo;
}

static blk_t longest(sm_t *m, int alo, int ahi, int blo, int bhi)
{
    int besti = alo, bestj = blo, bestsize = 0;
    int row = 0;

    for (int j = 0; j <= m->lb; j++) m->j2s[j] = m->n2s[j] = -100;   /* no row: never row - 1 */
    for (int i = alo; i < ahi; i++, row++) {
        int cnt, first = b2j(m, m->a[i], &cnt);

        for (int q = first; q < first + cnt; q++) {
            int j = m->bidx[q], k;

            if (j < blo) continue;
            if (j >= bhi) break;
            k = (j > 0 && m->j2s[j - 1] == row - 1) ? m->j2[j - 1] + 1 : 1;
            m->n2[j] = k;
            m->n2s[j] = row;
            if (k > bestsize) {
                besti = i - k + 1;
                bestj = j - k + 1;
                bestsize = k;
            }
        }
        int *t = m->j2;

        m->j2 = m->n2;
        m->n2 = t;
        t = m->j2s;
        m->j2s = m->n2s;
        m->n2s = t;
    }
    while (besti > alo && bestj > blo && m->a[besti - 1] == m->b[bestj - 1]) {
        besti--;
        bestj--;
        bestsize++;
    }
    while (besti + bestsize < ahi && bestj + bestsize < bhi && m->a[besti + bestsize] == m->b[bestj + bestsize]) bestsize++;
    return (blk_t){besti, bestj, bestsize};
}

static int blk_cmp(const void *x, const void *y)
{
    const blk_t *p = x, *q = y;

    if (p->i != q->i) return p->i < q->i ? -1 : 1;
    if (p->j != q->j) return p->j < q->j ? -1 : 1;
    return p->k < q->k ? -1 : p->k > q->k;
}

/* get_matching_blocks(): malloc'd, the last one (la, lb, 0); NULL out of memory */
static blk_t *blocks(sm_t *m, int *nb)
{
    int    cap = 16, nq = 1, n = 0;
    int  (*q)[4] = malloc(sizeof(*q) * (size_t)cap);
    blk_t *mb = malloc(sizeof(blk_t) * (size_t)cap), *out;
    int    mcap = cap;

    if (!q || !mb) goto oom;
    q[0][0] = 0;
    q[0][1] = m->la;
    q[0][2] = 0;
    q[0][3] = m->lb;
    while (nq) {
        int   alo = q[nq - 1][0], ahi = q[nq - 1][1], blo = q[nq - 1][2], bhi = q[nq - 1][3];
        blk_t x;

        nq--;
        x = longest(m, alo, ahi, blo, bhi);
        if (!x.k) continue;
        if (n == mcap) {
            blk_t *v = realloc(mb, sizeof(blk_t) * (size_t)(mcap *= 2));

            if (!v) goto oom;
            mb = v;
        }
        mb[n++] = x;
        if (nq + 2 > cap) {
            int(*v)[4] = realloc(q, sizeof(*q) * (size_t)(cap *= 2));

            if (!v) goto oom;
            q = v;
        }
        if (alo < x.i && blo < x.j) {
            q[nq][0] = alo;
            q[nq][1] = x.i;
            q[nq][2] = blo;
            q[nq][3] = x.j;
            nq++;
        }
        if (x.i + x.k < ahi && x.j + x.k < bhi) {
            q[nq][0] = x.i + x.k;
            q[nq][1] = ahi;
            q[nq][2] = x.j + x.k;
            q[nq][3] = bhi;
            nq++;
        }
    }
    free(q);
    q = NULL;
    qsort(mb, (size_t)n, sizeof(blk_t), blk_cmp);
    out = malloc(sizeof(blk_t) * (size_t)(n + 1));
    if (!out) goto oom;
    int no = 0, i1 = 0, j1 = 0, k1 = 0;

    for (int t = 0; t < n; t++) {
        if (i1 + k1 == mb[t].i && j1 + k1 == mb[t].j) {
            k1 += mb[t].k;
        } else {
            if (k1) out[no++] = (blk_t){i1, j1, k1};
            i1 = mb[t].i;
            j1 = mb[t].j;
            k1 = mb[t].k;
        }
    }
    if (k1) out[no++] = (blk_t){i1, j1, k1};
    out[no++] = (blk_t){m->la, m->lb, 0};
    free(mb);
    *nb = no;
    return out;
oom:
    free(q);
    free(mb);
    return NULL;
}

/* ratio(), -1 out of memory */
static double ratio_ints(const int *a, int la, const int *b, int lb)
{
    sm_t   m = {0};
    int    nb, M = 0;
    blk_t *bl;

    if (!sm_init(&m, a, la, b, lb)) {
        sm_free(&m);
        return -1;
    }
    bl = blocks(&m, &nb);
    sm_free(&m);
    if (!bl) return -1;
    for (int i = 0; i < nb; i++) M += bl[i].k;
    free(bl);
    return la + lb ? 2.0 * M / (la + lb) : 1.0;
}

static double ratio_str(const char *a, const char *b)
{
    size_t    na = strlen(a) + 1, nb = strlen(b) + 1;
    unsigned *x = malloc(na * sizeof(unsigned)), *y = malloc(nb * sizeof(unsigned));
    double    r = -1;

    if (x && y) {
        int la = cps(a, x, (int)na), lb = cps(b, y, (int)nb);

        r = ratio_ints((const int *)x, la, (const int *)y, lb);
    }
    free(x);
    free(y);
    return r;
}

/* re.sub(r'\W', '', s)[:400] against the other one, > 0.55 */
static bool same_message(const char *a, const char *b)
{
    unsigned *x = malloc(401 * sizeof(unsigned)), *y = malloc(401 * sizeof(unsigned));
    int       la = 0, lb = 0, k;
    bool      same = false;

    if (x && y) {
        for (const char *p = a; *p && la < 400; p += k) {
            unsigned c = cp_at(p, &k);

            if (is_word(c)) x[la++] = c;
        }
        for (const char *p = b; *p && lb < 400; p += k) {
            unsigned c = cp_at(p, &k);

            if (is_word(c)) y[lb++] = c;
        }
        same = ratio_ints((const int *)x, la, (const int *)y, lb) > 0.55;
    }
    free(x);
    free(y);
    return same;
}

/* ------------------------------------------------------------------ scores */

static int str_cmp(const void *k, const void *e) { return strcmp(k, *(const char *const *)e); }

static bool vowel(unsigned c) { return c == 'A' || c == 'E' || c == 'I' || c == 'O' || c == 'U' || c == 'Y'; }

int navfu_score(const char *w, navfu_freq_t freq, void *u)
{
    size_t bl = strlen(w);
    int    k, n = 0;
    bool   upper_word, num1 = false, num2, alnum = false, v = false, run5 = false, odd = false;

    if (bl >= 3 && !strcmp(w + bl - 3, NAVFU_DOUBT)) return 0;
    if (bsearch(w, navfu_connus, (size_t)navfu_nconnus, sizeof(char *), str_cmp)) return 4;
    /* [A-Z][A-Z'\-]{2,} */
    upper_word = isupper((unsigned char)w[0]) && bl >= 3;
    for (size_t i = 1; upper_word && i < bl; i++) upper_word = isupper((unsigned char)w[i]) || w[i] == '\'' || w[i] == '-';
    if (upper_word && freq && freq(w, u) >= 3) return 3;
    /* NUM.match: ^[\d.,/:\-]+[A-Z]?$ | ^\d+(ST|ND|RD|TH)$ ; or [\d.,\-/:]+[NSEWKD]? */
    {
        size_t i = strspn(w, "0123456789.,/:-");

        num1 = i && (i == bl || (i + 1 == bl && isupper((unsigned char)w[i])));
        num2 = i && (i == bl || (i + 1 == bl && strchr("NSEWKD", w[i])));
        if (!num1) {
            size_t d = strspn(w, "0123456789");

            num1 = d && (!strcmp(w + d, "ST") || !strcmp(w + d, "ND") || !strcmp(w + d, "RD") || !strcmp(w + d, "TH"));
        }
        if (num1 || num2) return 3;
    }
    for (const char *p = w; *p; p += k) {
        unsigned c = cp_at(p, &k);

        n++;
        alnum |= (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        v |= vowel(c);
        odd |= !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c < 0x80 && strchr(".,-/:()'", (int)c) && c) || c == 0x2019);
    }
    {
        int run = 0;

        for (const char *p = w; *p; p += k) {
            unsigned c = cp_at(p, &k);

            run = (is_word(c) && !vowel(c) && !(c >= '0' && c <= '9')) ? run + 1 : 0;
            if (run >= 5) run5 = true;
        }
    }
    if (!alnum) return 1;
    if (n <= 2 || !v || run5 || odd) return -2;
    return 0;
}

static int score_ws(char *const *w, int n, navfu_freq_t f, void *u)
{
    int s = 0;

    for (int i = 0; i < n; i++) s += navfu_score(w[i], f, u);
    return s;
}

/* score(x.split()) */
static int score_str(const char *s, navfu_freq_t f, void *u)
{
    words_t W;
    int     r;

    if (!split_ws(s, &W)) {
        words_free(&W);
        return 0;
    }
    r = score_ws(W.w, W.n, f, u);
    words_free(&W);
    return r;
}

/* ------------------------------------------------------------------ one line */

typedef struct {
    char **v;
    int    n, cap;
} cand_t;

static bool cand_add(cand_t *c, const char *s)
{
    if (c->n == c->cap) {
        int    cap = c->cap ? c->cap * 2 : 4;
        char **v = realloc(c->v, (size_t)cap * sizeof(char *));

        if (!v) return false;
        c->v = v;
        c->cap = cap;
    }
    return (c->v[c->n++] = strdup(s)) != NULL;
}

typedef struct {
    words_t *v;   /* the variants of the line */
    int      n;
} line_t;

/* Words as numbers for the matcher: equal words, equal numbers */
static int *word_ids(char *const *w, int n, char ***dict, int *nd)
{
    int *ids = malloc(sizeof(int) * (size_t)(n + 1));

    if (!ids) return NULL;
    for (int i = 0; i < n; i++) {
        int k;

        for (k = 0; k < *nd && strcmp((*dict)[k], w[i]); k++) {}
        if (k == *nd) {
            char **v = realloc(*dict, (size_t)(*nd + 1) * sizeof(char *));

            if (!v) {
                free(ids);
                return NULL;
            }
            *dict = v;
            v[(*nd)++] = w[i];
        }
        ids[i] = k;
    }
    return ids;
}

static bool has_digit(const char *s)
{
    for (; *s; s++)
        if (*s >= '0' && *s <= '9') return true;
    return false;
}

/* fusion_lignes(): the words of the line */
static bool merge_line(line_t *L, navfu_freq_t f, void *u, words_t *out)
{
    int     nv = L->n, *order = malloc(sizeof(int) * (size_t)nv), *sc = malloc(sizeof(int) * (size_t)nv);
    cand_t *cand = NULL;
    words_t *ref;
    char  **dict = NULL;
    int     nd = 0;
    bool    ok = false;

    out->w = NULL;
    out->n = 0;
    if (!order || !sc) goto done;
    for (int i = 0; i < nv; i++) {
        order[i] = i;
        sc[i] = score_ws(L->v[i].w, L->v[i].n, f, u);
    }
    for (int i = 1; i < nv; i++)   /* sorted by score, highest first, stable */
        for (int j = i; j > 0 && sc[order[j]] > sc[order[j - 1]]; j--) {
            int t = order[j];

            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    ref = &L->v[order[0]];
    cand = calloc((size_t)ref->n + 1, sizeof(cand_t));
    if (!cand) goto done;
    for (int i = 0; i < ref->n; i++)
        if (!cand_add(&cand[i], ref->w[i])) goto done;
    for (int oi = 1; oi < nv; oi++) {
        words_t *o = &L->v[order[oi]];
        int     *a = word_ids(ref->w, ref->n, &dict, &nd), *b = a ? word_ids(o->w, o->n, &dict, &nd) : NULL;
        sm_t     m = {0};
        blk_t   *bl = NULL;
        int      nb = 0;

        if (!a || !b || !sm_init(&m, a, ref->n, b, o->n) || !(bl = blocks(&m, &nb))) {
            free(a);
            free(b);
            sm_free(&m);
            goto done;
        }
        sm_free(&m);
        int i = 0, j = 0;

        for (int t = 0; t < nb; t++) {   /* get_opcodes(), what is used of them */
            int ai = bl[t].i, bj = bl[t].j, size = bl[t].k;

            if (i < ai && j < bj) {   /* replace */
                if (ai - i == bj - j) {
                    for (int x = 0; x < ai - i; x++)
                        if (!cand_add(&cand[i + x], o->w[j + x])) goto fail;
                } else if (score_ws(o->w + j, bj - j, f, u) > score_ws(ref->w + i, ai - i, f, u) + 4 && ai > i) {
                    char *s = join(o->w + j, bj - j);

                    if (!s || !cand_add(&cand[i], s)) {
                        free(s);
                        goto fail;
                    }
                    free(s);
                    for (int x = i + 1; x < ai; x++)
                        if (!cand_add(&cand[x], "")) goto fail;
                }
            }
            i = ai + size;
            j = bj + size;
            for (int x = 0; x < size; x++)   /* equal */
                if (!cand_add(&cand[ai + x], o->w[bj + x])) goto fail;
        }
        free(bl);
        free(a);
        free(b);
        continue;
    fail:
        free(bl);
        free(a);
        free(b);
        goto done;
    }
    /* the vote, position by position */
    for (int p = 0; p < ref->n; p++) {
        cand_t *c = &cand[p];
        char  **keys = malloc(sizeof(char *) * (size_t)c->n);
        int    *cnt = malloc(sizeof(int) * (size_t)c->n), nk = 0, top = 0, nbest = 0, bi = -1;
        const char *w;
        char   *doubt = NULL;

        if (!keys || !cnt) {
            free(keys);
            free(cnt);
            goto done;
        }
        for (int i = 0; i < c->n; i++) {   /* counts in the order first seen */
            int k;

            for (k = 0; k < nk && strcmp(keys[k], c->v[i]); k++) {}
            if (k == nk) {
                keys[nk] = c->v[i];
                cnt[nk++] = 0;
            }
            cnt[k]++;
        }
        for (int k = 0; k < nk; k++)
            if (cnt[k] > top) top = cnt[k];
        for (int k = 0; k < nk; k++)
            if (cnt[k] == top) {
                nbest++;
                if (bi < 0) bi = k;
            }
        if (nbest == 1 && (top >= 2 || c->n == 1)) {
            w = keys[bi];
        } else {
            int bs = 0, bc = 0, b = -1;
            int ndig = 0;
            char **digs = malloc(sizeof(char *) * (size_t)nk);

            for (int k = 0; k < nk; k++) {
                int s = score_str(keys[k], f, u);

                if (b < 0 || s > bs || (s == bs && cnt[k] > bc)) {
                    b = k;
                    bs = s;
                    bc = cnt[k];
                }
            }
            w = keys[b];
            if (!digs) {
                free(keys);
                free(cnt);
                goto done;
            }
            for (int k = 0; k < nk; k++) {   /* {re.sub(r'\D', '', x) for x in cnt if re.search(r'\d', x)} */
                if (!has_digit(keys[k])) continue;
                char *d = malloc(strlen(keys[k]) + 1), *q = d;

                if (!d) break;
                for (const char *s = keys[k]; *s; s++)
                    if (*s >= '0' && *s <= '9') *q++ = *s;
                *q = 0;
                int z;

                for (z = 0; z < ndig && strcmp(digs[z], d); z++) {}
                if (z < ndig) free(d);
                else digs[ndig++] = d;
            }
            if (ndig > 1 && has_digit(w)) {   /* digits that differ: not chosen */
                doubt = malloc(strlen(c->v[0]) + sizeof(NAVFU_DOUBT));
                if (doubt) {
                    strcpy(doubt, c->v[0]);
                    strcat(doubt, NAVFU_DOUBT);
                }
                w = doubt;
            }
            for (int z = 0; z < ndig; z++) free(digs[z]);
            free(digs);
        }
        if (w && *w) {
            char **v = realloc(out->w, (size_t)(out->n + 1) * sizeof(char *));

            if (!v || !(v[out->n] = strdup(w))) {
                if (v) out->w = v;
                free(doubt);
                free(keys);
                free(cnt);
                goto done;
            }
            out->w = v;
            out->n++;
        }
        free(doubt);
        free(keys);
        free(cnt);
    }
    ok = true;
done:
    if (cand) {
        for (int p = 0; p < ref->n; p++) {
            for (int i = 0; i < cand[p].n; i++) free(cand[p].v[i]);
            free(cand[p].v);
        }
        free(cand);
    }
    free(dict);
    free(order);
    free(sc);
    return ok;
}

/* ------------------------------------------------------------------ the message */

/* lignes(): the lines, stripped, the empty ones out */
static bool lines_of(const char *tx, words_t *L)
{
    L->w = NULL;
    L->n = 0;
    for (const char *p = tx;;) {
        const char *e = strchr(p, '\n'), *a = p, *z = e ? e : p + strlen(p);
        int         k;

        while (a < z && is_space(cp_at(a, &k))) a += k;
        while (z > a) {
            const char *q = z - 1;

            while (q > a && ((unsigned char)*q & 0xC0) == 0x80) q--;
            if (!is_space(cp_at(q, &k))) break;
            z = q;
        }
        if (z > a) {
            char **v = realloc(L->w, (size_t)(L->n + 1) * sizeof(char *));

            if (!v) return false;
            L->w = v;
            if (!(L->w[L->n] = strndup(a, (size_t)(z - a)))) return false;
            L->n++;
        }
        if (!e) break;
        p = e + 1;
    }
    return true;
}

/* st(): words that read minus twice those that do not */
static int readability(const char *tx, navfu_freq_t f, void *u)
{
    words_t W;
    int     s = 0;

    if (split_ws(tx, &W))
        for (int i = 0; i < W.n; i++) {
            int x = navfu_score(W.w[i], f, u);

            s += (x > 0) - 2 * (x < 0);
        }
    words_free(&W);
    return s;
}

char *navfu_merge(const char *const *copies, int n, navfu_freq_t f, void *u, int *used)
{
    int    *grp = malloc(sizeof(int) * (size_t)(n ? n : 1)), ng = 0, base = -1, best = 0;
    line_t *L = NULL;
    int     nl = 0;
    char   *res = NULL;
    words_t bl = {0};

    if (!grp || n < 1) {
        free(grp);
        return NULL;
    }
    grp[ng++] = 0;
    for (int i = 1; i < n; i++)
        if (same_message(copies[0], copies[i])) grp[ng++] = i;
    if (ng == 1) {
        free(grp);
        if (used) *used = 1;
        return strdup(copies[0]);
    }
    for (int g = 0; g < ng; g++) {
        int s = readability(copies[grp[g]], f, u);

        if (base < 0 || s > best) {
            base = grp[g];
            best = s;
        }
    }
    if (!lines_of(copies[base], &bl)) goto done;
    L = calloc((size_t)bl.n + 1, sizeof(line_t));
    if (!L) goto done;
    for (int i = 0; i < bl.n; i++) {
        L[i].v = malloc(sizeof(words_t));
        if (!L[i].v || !split_ws(bl.w[i], &L[i].v[0])) goto done;
        L[i].n = 1;
        nl++;
    }
    for (int g = 0; g < ng; g++) {
        words_t ol;
        int     prec = -1;

        if (grp[g] == base) continue;
        if (!lines_of(copies[grp[g]], &ol)) {
            words_free(&ol);
            goto done;
        }
        for (int li = 0; li < ol.n; li++) {
            int     bi = -1;
            double  br = 0.5;
            words_t ow;

            for (int i = 0; i < nl; i++) {
                char  *x = join(L[i].v[0].w, L[i].v[0].n);
                double r = x ? ratio_str(x, ol.w[li]) : -1;

                free(x);
                if (r < 0) {
                    words_free(&ol);
                    goto done;
                }
                if (r > br) {
                    bi = i;
                    br = r;
                }
            }
            if (!split_ws(ol.w[li], &ow)) {
                words_free(&ow);
                words_free(&ol);
                goto done;
            }
            if (bi >= 0) {
                words_t *v = realloc(L[bi].v, (size_t)(L[bi].n + 1) * sizeof(words_t));

                if (!v) {
                    words_free(&ow);
                    words_free(&ol);
                    goto done;
                }
                L[bi].v = v;
                v[L[bi].n++] = ow;
                prec = bi;
            } else {
                int neg = 0;

                for (int i = 0; i < ow.n; i++) neg += navfu_score(ow.w[i], f, u) < 0;
                if (ow.n && !neg && score_ws(ow.w, ow.n, f, u) >= 2 * ow.n) {   /* a line the base lacks: at its place */
                    line_t *v = realloc(L, (size_t)(nl + 2) * sizeof(line_t));

                    if (!v) {
                        words_free(&ow);
                        words_free(&ol);
                        goto done;
                    }
                    L = v;
                    memmove(L + prec + 2, L + prec + 1, (size_t)(nl - prec - 1) * sizeof(line_t));
                    L[prec + 1].v = malloc(sizeof(words_t));
                    if (!L[prec + 1].v) {
                        L[prec + 1].n = 0;
                        nl++;
                        words_free(&ow);
                        words_free(&ol);
                        goto done;
                    }
                    L[prec + 1].v[0] = ow;
                    L[prec + 1].n = 1;
                    nl++;
                    prec++;
                } else
                    words_free(&ow);
            }
        }
        words_free(&ol);
    }
    {
        size_t cap = 1, len = 0;

        res = malloc(cap);
        if (!res) goto done;
        res[0] = 0;
        for (int i = 0; i < nl; i++) {
            words_t w;
            char   *s;

            if (!merge_line(&L[i], f, u, &w) || !(s = join(w.w, w.n))) {
                words_free(&w);
                free(res);
                res = NULL;
                goto done;
            }
            words_free(&w);
            size_t sl = strlen(s);
            char  *r = realloc(res, len + sl + 2);

            if (!r) {
                free(s);
                free(res);
                res = NULL;
                goto done;
            }
            res = r;
            if (i) res[len++] = '\n';
            memcpy(res + len, s, sl + 1);
            len += sl;
            free(s);
        }
    }
    if (used) *used = ng;
done:
    if (L)
        for (int i = 0; i < nl; i++) {
            for (int k = 0; k < L[i].n; k++) words_free(&L[i].v[k]);
            free(L[i].v);
        }
    free(L);
    words_free(&bl);
    free(grp);
    return res;
}

bool navfu_same(const char *a, const char *b) { return same_message(a, b); }

bool navfu_known(const char *w) { return bsearch(w, navfu_connus, (size_t)navfu_nconnus, sizeof(char *), str_cmp) != NULL; }

/* The words of a text as numbers (letters and digits, upper case), up to max */
static int word_hashes(const char *t, int *out, int max)
{
    int      n = 0;
    unsigned h = 2166136261u;
    bool     in = false;

    for (const char *p = t; n < max; p++) {
        if (isalnum((unsigned char)*p)) {
            h = (h ^ (unsigned)toupper((unsigned char)*p)) * 16777619u;
            in = true;
            continue;
        }
        if (in) out[n++] = (int)(h & 0x7fffffff);
        h = 2166136261u;
        in = false;
        if (!*p) break;
    }
    return n;
}

bool navfu_within(const char *part, const char *whole)
{
    int   *a = malloc(80 * sizeof(int)), *b = malloc(1500 * sizeof(int));
    int    la, lb, nb, M = 0;
    sm_t   m = {0};
    blk_t *bl = NULL;
    bool   in = false;

    if (a && b && (la = word_hashes(part, a, 80)) >= 8 && (lb = word_hashes(whole, b, 1500)) > 0 && sm_init(&m, a, la, b, lb)) {
        bl = blocks(&m, &nb);
        for (int i = 0; bl && i < nb; i++)
            if (bl[i].k >= 3) M += bl[i].k;   /* runs of 3 words: two forecasts share words, seldom whole runs */
        in = M * 10 >= la * 6;
    }
    sm_free(&m);
    free(bl);
    free(a);
    free(b);
    return in;
}
