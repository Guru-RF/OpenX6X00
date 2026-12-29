/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE: words, tones, addresses and frames (ale.h). The numbers in brackets are the paragraphs of MIL-STD-188-141D,
 *  Appendix A.
 */

#include "ale.h"

#include <math.h>
#include <string.h>

/* ---- The Golay code (A.5.2.2.2) ---- */

#define GOLAY_GEN 0xAE3     /* x^11 + x^9 + x^7 + x^6 + x^5 + x + 1 */

/* The 12 check bits: what is left of the data over the generator, and a last bit that makes the whole even */
static uint32_t golay_check(uint32_t data) {
    uint32_t rest = data << 11;

    for (int i = 22; i >= 11; i--)
        if (rest >> i & 1) rest ^= (uint32_t)GOLAY_GEN << (i - 11);
    return rest << 1 | (uint32_t)(__builtin_popcount(data << 11 | rest) & 1);
}

uint32_t ale_golay(uint32_t data) {
    data &= 0xFFF;
    return data << 12 | golay_check(data);
}

/* Up to three wrong bits are found by trying which of the data's they are: with those turned back, what still differs
 * are check bits. Four are seen, not put right (the standard's mode 3/4) */
int ale_golay_read(uint32_t code, uint32_t *data) {
    uint32_t d = code >> 12 & 0xFFF, diff = golay_check(d) ^ (code & 0xFFF), row[12];

    if (__builtin_popcount(diff) <= 3) {
        *data = d;
        return __builtin_popcount(diff);
    }
    for (int i = 0; i < 12; i++) row[i] = golay_check(1u << i);
    for (int i = 0; i < 12; i++) {
        uint32_t one = diff ^ row[i];

        if (__builtin_popcount(one) <= 2) {
            *data = d ^ 1u << i;
            return 1 + __builtin_popcount(one);
        }
        for (int j = 0; j < i; j++) {
            uint32_t two = one ^ row[j];

            if (__builtin_popcount(two) <= 1) {
                *data = d ^ 1u << i ^ 1u << j;
                return 2 + __builtin_popcount(two);
            }
            for (int k = 0; k < j; k++)
                if (two == row[k]) {
                    *data = d ^ 1u << i ^ 1u << j ^ 1u << k;
                    return 3;
                }
        }
    }
    return -1;
}

/* ---- Words ---- */

ale_word_t ale_word(ale_pre_t pre, const char ch[3]) {
    return (ale_word_t)pre << 21 | (ale_word_t)(ch[0] & 0x7F) << 14 | (ale_word_t)(ch[1] & 0x7F) << 7 | (ch[2] & 0x7F);
}

ale_pre_t ale_word_pre(ale_word_t w) {
    return (ale_pre_t)(w >> 21 & 7);
}

void ale_word_chars(ale_word_t w, char ch[4]) {
    ch[0] = (char)(w >> 14 & 0x7F);
    ch[1] = (char)(w >> 7 & 0x7F);
    ch[2] = (char)(w & 0x7F);
    ch[3] = '\0';
}

/* The two halves of the word, coded each, a bit of the one and a bit of the other in turn; the check bits of the
 * second half inverted; a stuff bit of 0 at the end (A.5.2.2.3) */
uint64_t ale_word_bits(ale_word_t w) {
    uint32_t a = ale_golay(w >> 12), b = ale_golay(w) ^ 0xFFF;
    uint64_t bits = 0;

    for (int i = 23; i >= 0; i--) bits = bits << 2 | (a >> i & 1) << 1 | (b >> i & 1);
    return bits << 1;
}

int ale_bits_word(uint64_t bits, ale_word_t *w) {
    uint32_t a = 0, b = 0, hi, lo;
    int      na, nb;

    for (int i = 48; i > 0; i -= 2) {
        a = a << 1 | (uint32_t)(bits >> i & 1);
        b = b << 1 | (uint32_t)(bits >> (i - 1) & 1);
    }
    na = ale_golay_read(a, &hi);
    nb = na < 0 ? -1 : ale_golay_read(b ^ 0xFFF, &lo);
    if (nb < 0) return -1;
    *w = hi << 12 | lo;
    return na + nb;
}

/* Neighbouring tones differ in one bit (A.5.1.2) */
unsigned ale_tone_bits(unsigned tone) {
    return tone ^ tone >> 1;
}

void ale_word_tones(ale_word_t w, uint8_t tones[ALE_WORD_TONES]) {
    uint64_t bits = ale_word_bits(w);
    int      at = 48;       /* the next bit; after the last the first again: three times 49 bits are 49 tones */

    for (int i = 0; i < ALE_WORD_TONES; i++) {
        unsigned v = 0;

        for (int k = 0; k < 3; k++) {
            v  = v << 1 | (unsigned)(bits >> at & 1);
            at = at ? at - 1 : 48;
        }
        tones[i] = (uint8_t)(v ^ v >> 1 ^ v >> 2);
    }
}

/* ---- Addresses (A.5.2.4) ---- */

static bool alnum(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

ale_addr_t ale_addr_type(const char *a) {
    size_t n = strlen(a);
    bool   wild = false;

    if (!strcmp(a, "?@?")) return ALE_ADDR_LINK;
    if (n == 3 && a[0] == '@') {
        if (a[1] == '@') return a[2] == '@' ? ALE_ADDR_NULL : a[2] == '?' || alnum(a[2]) ? ALE_ADDR_ANY : ALE_ADDR_BAD;
        if (a[2] == '@') return a[1] == '?' || alnum(a[1]) ? ALE_ADDR_ALL : ALE_ADDR_BAD;
        return alnum(a[1]) && (alnum(a[2]) || a[2] == '?') ? ALE_ADDR_ANY : ALE_ADDR_BAD;
    }
    if (n < 1 || n >= ALE_ADDR_LEN) return ALE_ADDR_BAD;
    for (; *a; a++) {
        if (*a == '?') wild = true;
        else if (!alnum(*a)) return ALE_ADDR_BAD;
    }
    return wild ? ALE_ADDR_WILD : ALE_ADDR_PLAIN;
}

int ale_addr_words(ale_pre_t pre, const char *addr, ale_word_t out[ALE_ADDR_WORDS]) {
    int n = (int)strlen(addr), words = 0;

    if (ale_addr_type(addr) == ALE_ADDR_BAD) return 0;
    for (int i = 0; i < n; i += 3) {
        char ch[3];

        for (int k = 0; k < 3; k++) ch[k] = i + k < n ? addr[i + k] : '@';     /* the last word filled up */
        out[words] = ale_word(!words ? pre : words & 1 ? ALE_DATA : ALE_REP, ch);
        words++;
    }
    return words;
}

void ale_addr_from_call(const char *call, char out[ALE_ADDR_LEN]) {
    char   part[4][ALE_ADDR_LEN];
    int    len[4] = {0}, parts = 1, main = 0;
    size_t n = 0;

    for (; *call; call++) {
        char c = *call >= 'a' && *call <= 'z' ? (char)(*call - 'a' + 'A') : *call;

        if (c == '/') {
            if (len[parts - 1] && parts < 4) parts++;
        } else if (alnum(c) && len[parts - 1] < ALE_ADDR_LEN - 1) {
            part[parts - 1][len[parts - 1]++] = c;
        }
    }
    for (int i = 0; i < parts; i++)
        if (len[i] >= len[main]) main = i;      /* the longest is the call itself, the last of two as long */
    for (int i = 0; i < parts; i++) {
        char c = len[i] == 1 && i > main ? part[i][0] : 0;

        if (c == 'M') c = '1';
        else if (c == 'P') c = '2';
        else if (!(c >= '0' && c <= '9')) c = 0;
        if (c) {
            if (n < ALE_ADDR_LEN - 1) out[n++] = c;
            continue;
        }
        if (i > main && len[i] && n < ALE_ADDR_LEN - 1) out[n++] = '1';
        for (int k = 0; k < len[i] && n < ALE_ADDR_LEN - 1; k++) out[n++] = part[i][k];
    }
    out[n] = '\0';
}

bool ale_addr_match(const char *pattern, const char *addr) {
    for (; *pattern && *addr; pattern++, addr++)
        if (*pattern != *addr && !(*pattern == '?' && alnum(*addr))) return false;
    return !*pattern && !*addr;
}

ale_call_t ale_call_for(const ale_self_t *self, const char *to, int *net) {
    size_t n = strlen(self->addr);
    char   last = n ? self->addr[n - 1] : 0, before = n > 1 ? self->addr[n - 2] : 0;

    switch (ale_addr_type(to)) {
        case ALE_ADDR_PLAIN:
            if (!strcmp(to, self->addr)) return ALE_CALL_INDIVIDUAL;
            for (int i = 0; i < self->nets; i++)
                if (!strcmp(to, self->net[i].name)) {
                    if (net) *net = i;
                    return ALE_CALL_NET;
                }
            return ALE_CALL_OTHER;
        case ALE_ADDR_WILD:
            return ale_addr_match(to, self->addr) ? ALE_CALL_WILD : ALE_CALL_OTHER;
        case ALE_ADDR_ALL:
            return to[1] == '?' || to[1] == last ? ALE_CALL_ALL : ALE_CALL_OTHER;
        case ALE_ADDR_ANY:
            return (to[1] == '@' || to[1] == before) && (to[2] == '?' || to[2] == last) ? ALE_CALL_ANY : ALE_CALL_OTHER;
        case ALE_ADDR_LINK:
            return ALE_CALL_LINK;
        default:
            return ALE_CALL_OTHER;
    }
}

/* The first three characters of addr, filled up as they are sent */
static bool first_word_is(const char *ch, const char *addr, bool wild) {
    size_t n = strlen(addr);

    for (size_t i = 0; n && i < 3; i++) {
        char c = i < n ? addr[i] : '@';

        if (ch[i] != c && !(wild && ch[i] == '?' && c != '@')) return false;
    }
    return n > 0;
}

bool ale_word_for(const ale_self_t *self, ale_word_t w) {
    char ch[4];

    if (ale_word_pre(w) != ALE_TO) return false;
    ale_word_chars(w, ch);
    if (ch[0] == '@') return ale_call_for(self, ch, NULL) != ALE_CALL_OTHER;    /* those are one word */
    if (first_word_is(ch, self->addr, true)) return true;
    for (int i = 0; i < self->nets; i++)
        if (first_word_is(ch, self->net[i].name, false)) return true;
    return false;
}

/* ---- The link quality word (A.5.4.2) ---- */

ale_word_t ale_report_word(const ale_report_t *r) {
    return (ale_word_t)ALE_CMD << 21 | (ale_word_t)'a' << 14 | (ale_word_t)r->ask << 13 | (ale_word_t)(r->mp & 7) << 10 |
           (ale_word_t)(r->sinad & 31) << 5 | (r->ber & 31);
}

bool ale_word_report(ale_word_t w, ale_report_t *r) {
    if (ale_word_pre(w) != ALE_CMD || (w >> 14 & 0x7F) != 'a') return false;
    r->ask   = w >> 13 & 1;
    r->mp    = w >> 10 & 7;
    r->sinad = w >> 5 & 31;
    r->ber   = w & 31;
    return true;
}

/* ---- Frames, built (A.5.2.5) ---- */

static void add(ale_frame_t *f, const ale_word_t *w, int n) {
    for (int i = 0; i < n && f->n < ALE_FRAME_WORDS; i++) f->w[f->n++] = w[i];
}

bool ale_frame(ale_frame_t *f, const char *to, const char *from, int scan, const ale_report_t *report, bool over) {
    ale_word_t a[ALE_ADDR_WORDS], b[ALE_ADDR_WORDS];
    int        na = ale_addr_words(ALE_TO, to, a), nb = ale_addr_words(over ? ALE_TWAS : ALE_TIS, from, b);

    f->n = 0;
    if (!na || !nb || ale_addr_type(from) != ALE_ADDR_PLAIN) return false;
    if (scan > ALE_SCAN_WORDS) scan = ALE_SCAN_WORDS;
    for (int i = 0; i < scan; i++) add(f, a, 1);        /* the first word alone, for the stations that scan */
    for (int i = 0; i < 2; i++) add(f, a, na);          /* the whole address, twice */
    if (report) {
        ale_word_t w = ale_report_word(report);

        add(f, &w, 1);
    }
    add(f, b, nb);
    return true;
}

int ale_frame_group(ale_frame_t *f, const char to[][ALE_ADDR_LEN], int n, const char *from, bool over) {
    ale_word_t b[ALE_ADDR_WORDS];
    int        nb = ale_addr_words(over ? ALE_TWAS : ALE_TIS, from, b), named = 0;

    f->n = 0;
    if (!nb || ale_addr_type(from) != ALE_ADDR_PLAIN) return 0;
    for (int round = 0; round < 2; round++) {
        ale_pre_t pre = ALE_TO;     /* TO, but REP right after another address of one TO word */
        int       words = 0;

        named = 0;
        for (int i = 0; i < n; i++) {
            ale_word_t a[ALE_ADDR_WORDS];
            int        na = ale_addr_words(pre, to[i], a);

            if (!na || words + na > ALE_CALLED_MAX) break;
            add(f, a, na);
            words += na;
            named++;
            pre = na == 1 && pre == ALE_TO ? ALE_REP : ALE_TO;
        }
    }
    if (!named) {
        f->n = 0;
        return 0;
    }
    add(f, b, nb);
    return named;
}

int ale_frame_ms(const ale_frame_t *f) {
    return f->n * ALE_WORD_MS;
}

/* ---- Frames, read (figure A-14, A.5.5.3.2) ---- */

enum { START, GROUP_SCAN, CALLING, MESSAGE, QUICK_ID, CLOSING };

#define LOST_IN_CALL     3      /* words in a row that may be lost and the frame goes on */
#define LOST_IN_MESSAGE  75     /* a message is not read: its words need not come through, half a minute at most */

void ale_read_start(ale_reader_t *r) {
    memset(r, 0, sizeof(*r));
}

static void addr_begin(ale_reader_t *r, ale_pre_t pre, const char *ch) {
    memcpy(r->ch, ch, 4);
    r->ch_words = 1;
    r->ch_pre   = pre;
    r->ch_bad   = false;
}

/* DATA, REP, DATA and REP go on with it: in another order one is missing */
static void addr_more(ale_reader_t *r, ale_pre_t pre, const char *ch) {
    if (!r->ch_words || r->ch_words == ALE_ADDR_WORDS || pre != (r->ch_words & 1 ? ALE_DATA : ALE_REP)) {
        r->ch_bad = true;
        return;
    }
    memcpy(r->ch + 3 * r->ch_words, ch, 4);
    r->ch_words++;
}

/* The address read, without what filled up its last word: false when it did not come whole, or is none */
static bool addr_whole(const ale_reader_t *r, char out[ALE_ADDR_LEN]) {
    int n = 3 * r->ch_words;

    if (!n || r->ch_bad) return false;
    memcpy(out, r->ch, (size_t)n + 1);
    if (out[0] != '@' && strcmp(out, "?@?"))
        for (int i = 0; i < 2 && out[n - 1] == '@'; i++) out[--n] = '\0';
    return ale_addr_type(out) != ALE_ADDR_BAD;
}

/* An address called, listed once: the leading call says them all twice */
static void called(ale_reader_t *r) {
    char a[ALE_ADDR_LEN];
    bool whole = addr_whole(r, a);

    r->ch_words = 0;
    for (int i = 0; whole && i < r->to_n; i++)
        if (!strcmp(r->to[i], a)) whole = false;
    if (whole && r->to_n < ALE_CALLED_MAX) memcpy(r->to[r->to_n++], a, sizeof(a));
}

static bool sender(ale_reader_t *r) {
    char a[ALE_ADDR_LEN];

    if (!addr_whole(r, a) || ale_addr_type(a) != ALE_ADDR_PLAIN) return false;
    memcpy(r->from, a, sizeof(a));
    r->have_from = true;
    return true;
}

static void message(ale_reader_t *r, ale_word_t w) {
    r->part = MESSAGE;
    if (ale_word_pre(w) != ALE_CMD) return;
    if (ale_word_report(w, &r->report)) r->have_report = true;
    else r->message = true;
}

static void closing(ale_reader_t *r, ale_pre_t pre, const char *ch) {
    r->part = CLOSING;
    r->over = pre == ALE_TWAS;
    addr_begin(r, pre, ch);
}

ale_read_t ale_read_word(ale_reader_t *r, ale_word_t w, int votes, float noise) {
    ale_pre_t pre = ale_word_pre(w);
    bool      end = pre == ALE_TIS || pre == ALE_TWAS;
    char      ch[4];

    ale_word_chars(w, ch);
    r->lost = 0;
    r->words++;
    r->votes += votes;
    if (noise >= 0.0f) {
        r->noise += noise;
        r->noise_n++;
    }
    switch (r->part) {
        case START:
            if (pre == ALE_TO) {
                r->called = true;
                r->part   = CALLING;
                addr_begin(r, pre, ch);
            } else if (pre == ALE_THRU) {
                r->called = r->group = true;
                r->part   = GROUP_SCAN;
            } else if (end) {
                closing(r, pre, ch);
            }       /* else the middle of something: what comes next says of what */
            return ALE_READ_MORE;

        case GROUP_SCAN:
            if (pre == ALE_THRU || pre == ALE_REP) return ALE_READ_MORE;
            if (pre != ALE_TO) return ALE_READ_BROKEN;
            r->part = CALLING;
            addr_begin(r, pre, ch);
            return ALE_READ_MORE;

        case CALLING:
            switch (pre) {
                case ALE_TO:
                    /* TO after one word of TO is that word again: a scanning call says the first word alone, and only
                     * the last of them, whole, is the address */
                    if (r->ch_words != 1 || r->ch_pre != ALE_TO) called(r);
                    addr_begin(r, pre, ch);
                    break;
                case ALE_REP:
                    if (r->ch_words == 1 && !r->ch_bad) {   /* another station of a group */
                        called(r);
                        r->group = true;
                        addr_begin(r, pre, ch);
                        break;
                    }
                    /* fallthrough */
                case ALE_DATA:
                    addr_more(r, pre, ch);
                    break;
                case ALE_FROM:
                    called(r);
                    r->part = QUICK_ID;
                    break;
                case ALE_CMD:
                    called(r);
                    message(r, w);
                    break;
                case ALE_TIS:
                case ALE_TWAS:
                    called(r);
                    closing(r, pre, ch);
                    break;
                default:
                    return ALE_READ_BROKEN;
            }
            return ALE_READ_MORE;

        case QUICK_ID:
        case MESSAGE:
            if (end) closing(r, pre, ch);
            else if (pre == ALE_CMD) message(r, w);
            else if (pre != ALE_DATA && pre != ALE_REP) return ALE_READ_BROKEN;
            return ALE_READ_MORE;

        default:    /* CLOSING */
            if (end) {              /* a sound: its address over and over */
                bool whole = sender(r);

                closing(r, pre, ch);
                return whole ? ALE_READ_STATION : ALE_READ_MORE;
            }
            if (pre == ALE_DATA || pre == ALE_REP) {
                addr_more(r, pre, ch);
                return ALE_READ_MORE;
            }
            sender(r);              /* another frame right behind it */
            return ALE_READ_DONE;
    }
}

ale_read_t ale_read_gap(ale_reader_t *r, bool tones) {
    if (r->part == CLOSING && !tones) {     /* nothing more: the sender's address is whole */
        sender(r);
        return ALE_READ_DONE;
    }
    if (!r->words) return ALE_READ_MORE;    /* nothing was begun */
    r->words++;
    r->votes += 48;
    r->lost++;
    if (r->ch_words) r->ch_bad = true;
    switch (r->part) {
        case START:
            return ALE_READ_BROKEN;
        case CLOSING:
            /* Something was sent and not read, the rest of the address perhaps. A sound says it again */
            if (r->called) return ALE_READ_DONE;
            return r->lost <= LOST_IN_CALL ? ALE_READ_MORE : r->have_from ? ALE_READ_DONE : ALE_READ_BROKEN;
        case MESSAGE:
            return r->lost <= LOST_IN_MESSAGE ? ALE_READ_MORE : ALE_READ_BROKEN;
        default:
            return r->lost <= LOST_IN_CALL ? ALE_READ_MORE : ALE_READ_BROKEN;
    }
}

void ale_read_quality(const ale_reader_t *r, uint8_t *sinad, uint8_t *ber) {
    *ber   = 31;
    *sinad = 31;
    if (r->words) {
        int v = (r->votes + r->words / 2) / r->words;

        *ber = (uint8_t)(v > 30 ? 30 : v);
    }
    if (r->noise_n) {
        float db = -10.0f * log10f(fmaxf(r->noise / (float)r->noise_n, 1e-4f));

        *sinad = (uint8_t)(db < 0.0f ? 0 : db > 30.0f ? 30 : lroundf(db));
    }
}
