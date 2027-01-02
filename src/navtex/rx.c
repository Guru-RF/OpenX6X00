/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - small backtracking regular expressions, see rx.h
 *
 *  The pattern is parsed into a tree, then compiled to a program (R. Cox, "Regular
 *  Expression Matching: the Virtual Machine Approach"): SPLIT tries its first branch
 *  first, which gives Python's order. The matcher backtracks with its own stack (the
 *  branches left and the captures to put back), bounded so that no text can hang it.
 */

#include "rx.h"

#include <stdlib.h>
#include <string.h>

#define STEP_LIMIT 5000000

/* ------------------------------------------------------------------ characters */

static int u8len(unsigned char c) { return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; }

static unsigned cp_at(const char *s, int len, int i, int *n)
{
    const unsigned char *u = (const unsigned char *)s + i;
    int                  k = u8len(u[0]);
    unsigned             c;

    if (i + k > len) k = 1;
    c = k == 1 ? u[0] : k == 2 ? u[0] & 0x1F : k == 3 ? u[0] & 0x0F : u[0] & 0x07;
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

static int prev_start(const char *s, int i)
{
    int p = i - 1;

    while (p > 0 && ((unsigned char)s[p] & 0xC0) == 0x80) p--;
    return p;
}

static bool is_digit(unsigned c) { return c >= '0' && c <= '9'; }
static bool is_space(unsigned c) { return c == ' ' || (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x1F) || c == 0x85 || c == 0xA0; }

static bool is_word(unsigned c)
{
    if (c < 0x80) return c == '_' || is_digit(c) || (c | 0x20) - 'a' < 26;
    if (c == 0xAA || c == 0xB5 || c == 0xBA) return true;
    if (c >= 0xC0 && c <= 0x24F) return c != 0xD7 && c != 0xF7;
    if (c >= 0x370 && c <= 0x3FF) return c != 0x37E && c != 0x387;
    return false;
}

/* ------------------------------------------------------------------ tree */

enum { N_CHAR, N_ANY, N_CLASS, N_BOL, N_EOL, N_WB, N_NWB, N_BREF, N_GROUP, N_CAT, N_ALT, N_REP };

typedef struct {
    unsigned lo, hi;
} range_t;

typedef struct {
    range_t *r;
    int      nr;
    unsigned sets;   /* 1 \d 2 \D 4 \s 8 \S 16 \w 32 \W */
    bool     neg;
} cls_t;

typedef struct node {
    int           type;
    unsigned      c;      /* N_CHAR; N_BREF group */
    int           cls;    /* N_CLASS */
    int           group;  /* N_GROUP: number, -1 not capturing */
    int           min, max;   /* N_REP, max -1 no limit */
    bool          lazy;
    struct node **kids;
    int           nk;
} node_t;

enum { I_CHAR, I_ANY, I_CLASS, I_SPLIT, I_JMP, I_SAVE, I_BOL, I_EOL, I_WB, I_NWB, I_BREF, I_MATCH };

typedef struct {
    int      op;
    unsigned c;   /* char, class, save slot, group */
    int      x, y;
} inst_t;

struct rx {
    inst_t *code;
    int     n, cap;
    cls_t  *cls;
    int     ncls;
    int     groups;
};

typedef struct {
    const char *p;
    rx_t       *rx;
    bool        err;
} parser_t;

static node_t *nnew(parser_t *P, int type)
{
    node_t *n = calloc(1, sizeof(*n));

    if (!n) P->err = true;
    else n->type = type;
    return n;
}

static void nadd(parser_t *P, node_t *n, node_t *k)
{
    node_t **v;

    if (!n || !k) {
        P->err = true;
        return;
    }
    v = realloc(n->kids, (size_t)(n->nk + 1) * sizeof(*v));
    if (!v) {
        P->err = true;
        return;
    }
    n->kids = v;
    n->kids[n->nk++] = k;
}

static void nfree(node_t *n)
{
    if (!n) return;
    for (int i = 0; i < n->nk; i++) nfree(n->kids[i]);
    free(n->kids);
    free(n);
}

static unsigned next_cp(parser_t *P)
{
    int      n;
    unsigned c = cp_at(P->p, (int)strlen(P->p), 0, &n);

    P->p += n;
    return c;
}

static node_t *p_alt(parser_t *P);

static int add_class(parser_t *P, cls_t *c)
{
    cls_t *v = realloc(P->rx->cls, (size_t)(P->rx->ncls + 1) * sizeof(*v));

    if (!v) {
        P->err = true;
        free(c->r);
        return 0;
    }
    P->rx->cls = v;
    v[P->rx->ncls] = *c;
    return P->rx->ncls++;
}

static void cls_range(parser_t *P, cls_t *c, unsigned lo, unsigned hi)
{
    range_t *v = realloc(c->r, (size_t)(c->nr + 1) * sizeof(*v));

    if (!v) {
        P->err = true;
        return;
    }
    c->r = v;
    c->r[c->nr].lo = lo;
    c->r[c->nr].hi = hi;
    c->nr++;
}

static unsigned set_bit(char e)
{
    switch (e) {
    case 'd': return 1;
    case 'D': return 2;
    case 's': return 4;
    case 'S': return 8;
    case 'w': return 16;
    case 'W': return 32;
    }
    return 0;
}

static unsigned esc_char(char e)
{
    switch (e) {
    case 'n': return '\n';
    case 't': return '\t';
    case 'r': return '\r';
    case 'f': return '\f';
    case 'v': return '\v';
    }
    return (unsigned char)e;
}

static node_t *p_class(parser_t *P)
{
    cls_t  c = {0};
    node_t *n;
    bool   first = true;

    if (*P->p == '^') {
        c.neg = true;
        P->p++;
    }
    while (*P->p && (*P->p != ']' || first)) {
        unsigned lo;

        first = false;
        if (*P->p == '\\') {
            char e = P->p[1];

            if (!e) break;
            P->p += 2;
            if (set_bit(e)) {
                c.sets |= set_bit(e);
                continue;
            }
            lo = esc_char(e);
        } else
            lo = next_cp(P);
        if (P->p[0] == '-' && P->p[1] && P->p[1] != ']') {
            unsigned hi;

            P->p++;
            if (*P->p == '\\') {
                hi = esc_char(P->p[1]);
                P->p += 2;
            } else
                hi = next_cp(P);
            cls_range(P, &c, lo, hi);
        } else
            cls_range(P, &c, lo, lo);
    }
    if (*P->p != ']') {
        P->err = true;
        free(c.r);
        return NULL;
    }
    P->p++;
    n = nnew(P, N_CLASS);
    if (n) n->cls = add_class(P, &c);
    else free(c.r);
    return n;
}

static node_t *p_atom(parser_t *P)
{
    node_t *n;
    char    ch = *P->p;

    if (ch == '(') {
        int g = -1;

        P->p++;
        if (P->p[0] == '?' && P->p[1] == ':') P->p += 2;
        else if (P->p[0] == '?') {
            P->err = true;
            return NULL;
        } else {
            g = ++P->rx->groups;
            if (g >= RX_MAXGROUPS) {
                P->err = true;
                return NULL;
            }
        }
        node_t *k = p_alt(P);

        if (*P->p != ')') {
            P->err = true;
            nfree(k);
            return NULL;
        }
        P->p++;
        n = nnew(P, N_GROUP);
        if (n) n->group = g;
        nadd(P, n, k);
        return n;
    }
    if (ch == '[') {
        P->p++;
        return p_class(P);
    }
    if (ch == '.') {
        P->p++;
        return nnew(P, N_ANY);
    }
    if (ch == '^') {
        P->p++;
        return nnew(P, N_BOL);
    }
    if (ch == '$') {
        P->p++;
        return nnew(P, N_EOL);
    }
    if (ch == '\\') {
        char e = P->p[1];

        if (!e) {
            P->err = true;
            return NULL;
        }
        P->p += 2;
        if (e == 'b') return nnew(P, N_WB);
        if (e == 'B') return nnew(P, N_NWB);
        if (e >= '1' && e <= '9') {
            n = nnew(P, N_BREF);
            if (n) n->c = (unsigned)(e - '0');
            return n;
        }
        if (set_bit(e)) {
            cls_t c = {0};

            c.sets = set_bit(e);
            n = nnew(P, N_CLASS);
            if (n) n->cls = add_class(P, &c);
            return n;
        }
        n = nnew(P, N_CHAR);
        if (n) n->c = esc_char(e);
        return n;
    }
    n = nnew(P, N_CHAR);
    if (n) n->c = next_cp(P);
    return n;
}

/* {m}, {m,}, {m,n} at P->p: true and the bounds, else not a quantifier ('{' literal) */
static bool p_braces(parser_t *P, int *mn, int *mx)
{
    const char *q = P->p + 1;
    int         a = 0, b;
    bool        da = false;

    while (*q >= '0' && *q <= '9') {
        a = a * 10 + (*q++ - '0');
        da = true;
    }
    if (!da) return false;
    if (*q == '}') {
        *mn = *mx = a;
        P->p = q + 1;
        return true;
    }
    if (*q != ',') return false;
    q++;
    if (*q == '}') {
        *mn = a;
        *mx = -1;
        P->p = q + 1;
        return true;
    }
    b = 0;
    if (!(*q >= '0' && *q <= '9')) return false;
    while (*q >= '0' && *q <= '9') b = b * 10 + (*q++ - '0');
    if (*q != '}') return false;
    *mn = a;
    *mx = b;
    P->p = q + 1;
    return true;
}

static node_t *p_seq(parser_t *P)
{
    node_t *cat = nnew(P, N_CAT);

    while (!P->err && *P->p && *P->p != '|' && *P->p != ')') {
        node_t *a = p_atom(P);
        int     mn = -2, mx = 0;

        if (!a) {
            P->err = true;
            break;
        }
        for (;;) {
            char q = *P->p;

            if (q == '*') {
                mn = 0;
                mx = -1;
                P->p++;
            } else if (q == '+') {
                mn = 1;
                mx = -1;
                P->p++;
            } else if (q == '?') {
                mn = 0;
                mx = 1;
                P->p++;
            } else if (!(q == '{' && p_braces(P, &mn, &mx)))
                break;
            node_t *r = nnew(P, N_REP);

            if (r) {
                r->min = mn;
                r->max = mx;
                if (*P->p == '?') {
                    r->lazy = true;
                    P->p++;
                }
            }
            nadd(P, r, a);
            a = r;
            break;
        }
        nadd(P, cat, a);
    }
    return cat;
}

static node_t *p_alt(parser_t *P)
{
    node_t *first = p_seq(P);

    if (*P->p != '|') return first;
    node_t *alt = nnew(P, N_ALT);

    nadd(P, alt, first);
    while (!P->err && *P->p == '|') {
        P->p++;
        nadd(P, alt, p_seq(P));
    }
    return alt;
}

/* ------------------------------------------------------------------ program */

static int emit(rx_t *r, int op, unsigned c, int x, int y)
{
    if (r->n == r->cap) {
        int     cap = r->cap ? r->cap * 2 : 64;
        inst_t *v = realloc(r->code, (size_t)cap * sizeof(*v));

        if (!v) return -1;
        r->code = v;
        r->cap = cap;
    }
    r->code[r->n] = (inst_t){op, c, x, y};
    return r->n++;
}

static bool gen(rx_t *r, const node_t *n);

static bool gen_star(rx_t *r, const node_t *k, bool lazy)
{
    int s = emit(r, I_SPLIT, 0, 0, 0);

    if (s < 0 || !gen(r, k) || emit(r, I_JMP, 0, s, 0) < 0) return false;
    if (lazy) {
        r->code[s].x = r->n;
        r->code[s].y = s + 1;
    } else {
        r->code[s].x = s + 1;
        r->code[s].y = r->n;
    }
    return true;
}

static bool gen(rx_t *r, const node_t *n)
{
    switch (n->type) {
    case N_CHAR: return emit(r, I_CHAR, n->c, 0, 0) >= 0;
    case N_ANY: return emit(r, I_ANY, 0, 0, 0) >= 0;
    case N_CLASS: return emit(r, I_CLASS, (unsigned)n->cls, 0, 0) >= 0;
    case N_BOL: return emit(r, I_BOL, 0, 0, 0) >= 0;
    case N_EOL: return emit(r, I_EOL, 0, 0, 0) >= 0;
    case N_WB: return emit(r, I_WB, 0, 0, 0) >= 0;
    case N_NWB: return emit(r, I_NWB, 0, 0, 0) >= 0;
    case N_BREF: return emit(r, I_BREF, n->c, 0, 0) >= 0;
    case N_CAT:
        for (int i = 0; i < n->nk; i++)
            if (!gen(r, n->kids[i])) return false;
        return true;
    case N_GROUP:
        if (n->group >= 0 && emit(r, I_SAVE, (unsigned)(2 * n->group), 0, 0) < 0) return false;
        if (!gen(r, n->kids[0])) return false;
        return n->group < 0 || emit(r, I_SAVE, (unsigned)(2 * n->group + 1), 0, 0) >= 0;
    case N_ALT: {
        int  jumps[64], nj = 0;

        if (n->nk > 64) return false;
        for (int i = 0; i < n->nk; i++) {
            int s = -1;

            if (i < n->nk - 1 && (s = emit(r, I_SPLIT, 0, 0, 0)) < 0) return false;
            if (s >= 0) r->code[s].x = s + 1;
            if (!gen(r, n->kids[i])) return false;
            if (i < n->nk - 1) {
                if ((jumps[nj++] = emit(r, I_JMP, 0, 0, 0)) < 0) return false;
                r->code[s].y = r->n;
            }
        }
        for (int i = 0; i < nj; i++) r->code[jumps[i]].x = r->n;
        return true;
    }
    case N_REP: {
        const node_t *k = n->kids[0];

        for (int i = 0; i < n->min; i++)
            if (!gen(r, k)) return false;
        if (n->max < 0) return gen_star(r, k, n->lazy);
        /* (x(x(x)?)?)? for the optional ones, each skipping to the end */
        int opt = n->max - n->min, splits[64], ns = 0;

        if (opt > 64) return false;
        for (int i = 0; i < opt; i++) {
            int s = emit(r, I_SPLIT, 0, 0, 0);

            if (s < 0) return false;
            splits[ns++] = s;
            if (!gen(r, k)) return false;
        }
        for (int i = 0; i < ns; i++) {
            if (n->lazy) {
                r->code[splits[i]].x = r->n;
                r->code[splits[i]].y = splits[i] + 1;
            } else {
                r->code[splits[i]].x = splits[i] + 1;
                r->code[splits[i]].y = r->n;
            }
        }
        return true;
    }
    }
    return false;
}

rx_t *rx_compile(const char *pattern)
{
    rx_t    *r = calloc(1, sizeof(*r));
    parser_t P = {pattern, r, false};
    node_t  *t;

    if (!r) return NULL;
    t = p_alt(&P);
    if (P.err || *P.p || !t || emit(r, I_SAVE, 0, 0, 0) < 0 || !gen(r, t) || emit(r, I_SAVE, 1, 0, 0) < 0 ||
        emit(r, I_MATCH, 0, 0, 0) < 0) {
        nfree(t);
        rx_free(r);
        return NULL;
    }
    nfree(t);
    return r;
}

void rx_free(rx_t *r)
{
    if (!r) return;
    for (int i = 0; i < r->ncls; i++) free(r->cls[i].r);
    free(r->cls);
    free(r->code);
    free(r);
}

int rx_groups(const rx_t *r) { return r->groups; }

/* ------------------------------------------------------------------ matching */

static bool cls_has(const cls_t *c, unsigned ch)
{
    bool in = false;

    for (int i = 0; i < c->nr && !in; i++) in = ch >= c->r[i].lo && ch <= c->r[i].hi;
    if (!in && c->sets) {
        in = ((c->sets & 1) && is_digit(ch)) || ((c->sets & 2) && !is_digit(ch)) || ((c->sets & 4) && is_space(ch)) ||
             ((c->sets & 8) && !is_space(ch)) || ((c->sets & 16) && is_word(ch)) || ((c->sets & 32) && !is_word(ch));
    }
    return in != c->neg;
}

typedef struct {
    int kind;   /* 0 branch, 1 capture to put back */
    int pc, sp; /* branch; capture: slot, old value */
} bt_t;

static bool word_at(const char *s, int len, int i)
{
    int n;

    return i < len && is_word(cp_at(s, len, i, &n));
}

static bool word_before(const char *s, int i) { return i > 0 && is_word(cp_at(s, i, prev_start(s, i), &(int){0})); }

static bool push(bt_t **st, int *n, int *cap, int kind, int a, int b)
{
    if (*n == *cap) {
        int   c2 = *cap ? *cap * 2 : 64;
        bt_t *v = realloc(*st, (size_t)c2 * sizeof(*v));

        if (!v) return false;
        *st = v;
        *cap = c2;
    }
    (*st)[(*n)++] = (bt_t){kind, a, b};
    return true;
}

static bool run(const rx_t *r, const char *s, int len, int start, bool full, int *slot)
{
    bt_t *st = NULL;
    int   nst = 0, cap = 0, pc = 0, sp = start;
    long  steps = 0;
    bool  ok = false;

    for (int i = 0; i < 2 * RX_MAXGROUPS; i++) slot[i] = -1;
#define PUSH(k, a, b) do { if (!push(&st, &nst, &cap, (k), (a), (b))) goto done; } while (0)
    for (;;) {
        const inst_t *in;
        bool          fail = false;

        if (++steps > STEP_LIMIT) goto done;
        in = &r->code[pc];
        switch (in->op) {
        case I_CHAR: {
            int n;

            if (sp < len && cp_at(s, len, sp, &n) == in->c) {
                sp += n;
                pc++;
            } else
                fail = true;
            break;
        }
        case I_ANY: {
            int      n;
            unsigned c;

            if (sp < len && (c = cp_at(s, len, sp, &n)) != '\n') {
                sp += n;
                pc++;
            } else
                fail = true;
            break;
        }
        case I_CLASS: {
            int n;

            if (sp < len && cls_has(&r->cls[in->c], cp_at(s, len, sp, &n))) {
                sp += n;
                pc++;
            } else
                fail = true;
            break;
        }
        case I_SPLIT:
            PUSH(0, in->y, sp);
            pc = in->x;
            break;
        case I_JMP: pc = in->x; break;
        case I_SAVE:
            PUSH(1, (int)in->c, slot[in->c]);
            slot[in->c] = sp;
            pc++;
            break;
        case I_BOL:
            if (sp == 0) pc++;
            else fail = true;
            break;
        case I_EOL:
            if (sp == len || (sp == len - 1 && s[sp] == '\n')) pc++;
            else fail = true;
            break;
        case I_WB: case I_NWB: {
            bool b = word_before(s, sp) != word_at(s, len, sp);

            if (b == (in->op == I_WB)) pc++;
            else fail = true;
            break;
        }
        case I_BREF: {
            int g = (int)in->c, a = slot[2 * g], e = slot[2 * g + 1];

            if (a < 0 || e < 0) {
                fail = true;   /* Python: a group not set never matches */
                break;
            }
            if (sp + (e - a) <= len && !memcmp(s + sp, s + a, (size_t)(e - a))) {
                sp += e - a;
                pc++;
            } else
                fail = true;
            break;
        }
        case I_MATCH:
            if (!full || sp == len) {
                ok = true;
                goto done;
            }
            fail = true;
            break;
        }
        if (!fail) continue;
        for (;;) {   /* back to the last branch, captures put back on the way */
            if (!nst) goto done;
            bt_t b = st[--nst];

            if (b.kind == 1) {
                slot[b.pc] = b.sp;
                continue;
            }
            pc = b.pc;
            sp = b.sp;
            break;
        }
    }
done:
#undef PUSH
    free(st);
    return ok;
}

bool rx_exec(const rx_t *r, const char *s, int len, int from, rx_mode_t mode, rx_caps_t *caps)
{
    int slot[2 * RX_MAXGROUPS];

    for (int st = from; st <= len;) {
        if (run(r, s, len, st, mode == RX_FULL, slot)) {
            if (caps)
                for (int g = 0; g < RX_MAXGROUPS; g++) {
                    caps->so[g] = slot[2 * g];
                    caps->eo[g] = slot[2 * g + 1];
                    if (caps->so[g] < 0 || caps->eo[g] < 0) caps->so[g] = caps->eo[g] = -1;
                }
            return true;
        }
        if (mode != RX_SEARCH || st == len) break;
        st += u8len((unsigned char)s[st]);
    }
    return false;
}
