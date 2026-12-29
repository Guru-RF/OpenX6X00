/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE, the station (ale_link.h). The numbers in brackets are the paragraphs of MIL-STD-188-141D, Appendix A; Trw is
 *  a word on the air (392 ms), Tw a third of it.
 */

#include "ale_link.h"

#include <stdlib.h>
#include <string.h>

#define TRW             ALE_WORD_MS
#define NEVER           (INT64_MIN / 2)

#define SETTLE_MS       120                 /* after a retune the audio of the channel before still comes */
#define KEY_AFTER_MS    1000                /* from a retune to the PTT: the base's band filters and the ATU switch */
#define AFTER_TX_MS     100
#define AUDIO_LATE_MS   200                 /* what is heard is told of this much later, at most */

/* The scan: two channels a second (A.4.2.1). With ALE's tones on one it waits for a whole word, wherever that began;
 * in the middle of an address for its first word */
#define DWELL_MS        500
#define DWELL_TONES_MS  (SETTLE_MS + 2 * TRW + AUDIO_LATE_MS)
#define DWELL_WORDS_MS  (SETTLE_MS + 3 * TRW + AUDIO_LATE_MS)
#define SCAN_CHANNEL_MS (2 * TRW)           /* what a channel may take of another station's scan: a call lasts for all */

#define LISTEN_MS       2100                /* before a call: two seconds (A.5.4.7.1) */
#define LISTEN_LEAST_MS 1000                /* somebody heard by then: on to the next channel at once */
#define LOUD_DB         6.0f                /* over the quiet level of the channel: somebody is there */

#define REPLY_MS        ALE_TW_MS(5)        /* the start of an answer, after the other's tuning (annex B) */
#define WORD_DUE_MS     (2 * TRW + AUDIO_LATE_MS)       /* and its first word read */
#define UNDER_WAY_MS    1200                /* a frame under way says something at least as often */
#define FRAME_MAX_MS    12000               /* and is waited for no longer than this: 30 words */
#define ANSWER_MS       (2 * TRW)           /* listened after a call before it is answered (A.5.5.3.3) */
#define ANSWER_LATE_MS  ALE_TW_MS(15)       /* the caller has given this channel up by then */
#define SLOT_LATE_MS    ALE_TW_MS(2)
#define ACK_AFTER_MS    TRW                 /* an answer may still have a word to come (Tlww) */
#define ACK_MS          (ALE_TW_MS(10) + WORD_DUE_MS)
#define RING_MAX_MS     90000               /* the longest call: 50 s for the scan, its address and a message */
#define RING_SILENT_MS  2500
#define SAID_MS         20000
#define CALL_BACK_MS    (5 * 60000)

#define WILD_SLOTS      16                  /* A.5.5.4.5 */
#define MEMBER_WORDS    2                   /* a member's address: a callsign of four to six characters */

/* ---- Slots (A.5.5.4.1) ---- */

int ale_slot_ms(int slot, int caller_words, int member_words, bool report) {
    return ALE_TW_MS(slot * (5 + 6 * caller_words + (report ? 3 : 0)) + 3 * caller_words +
                     3 * member_words * (slot - 1));
}

int ale_wild_slot_ms(int slot, bool report) {
    return ALE_TW_MS(slot * (report ? 23 : 20));
}

static int words_of(const char *addr) {
    return ((int)strlen(addr) + 2) / 3;
}

/* ---- Small things ---- */

static void tell_of(ale_link_t *l, ale_news_type_t type, const char *who, const char *to, ale_call_t kind, bool over,
                    uint8_t sinad) {
    ale_news_t n = {.type = type, .who = who, .to = to, .kind = kind, .over = over, .hz = l->hz, .sinad = sinad};

    l->io.tell(l->ctx, &n);
}

static void tell(ale_link_t *l, ale_news_type_t type, const char *who) {
    tell_of(l, type, who, l->to, l->kind, false, 31);
}

static void go(ale_link_t *l, ale_state_t s, int64_t now) {
    l->state = s;
    l->since = now;
}

/* What was heard is of another channel, or our own */
static void fresh(ale_link_t *l, int ms) {
    ale_read_start(&l->reader);
    l->word_at = l->alive_at = l->tones_at = NEVER;
    l->io.fresh(l->ctx, ms);
}

static void tune(ale_link_t *l, int32_t hz, int64_t now) {
    l->hz       = hz;
    l->tuned_at = now;
    l->readings = 0;
    l->io.tune(l->ctx, hz);
    fresh(l, SETTLE_MS);
}

/* The call or the link is over: listening where the radio is, and then round the channels again */
static void back(ale_link_t *l, int64_t now) {
    l->peers = 0;
    l->armed = l->over = l->here = false;
    l->until = now + DWELL_MS;
    go(l, l->scanning ? ALE_SCAN : ALE_READY, now);
}

/* The one way out to the air */
static void put_out(ale_link_t *l, const ale_frame_t *f, int64_t now) {
    if (l->io.send(l->ctx, f)) {
        l->deaf = true;
        return;
    }
    tell(l, ALE_NEWS_NOT_SENT, "");
    back(l, now);
}

static bool under_way(const ale_link_t *l, int64_t now) {
    return now - l->alive_at < UNDER_WAY_MS && now - l->until < FRAME_MAX_MS;
}

/* Our side of the link quality: how the other station was heard here a moment ago (A.5.4.2) */
static ale_report_t report(const ale_link_t *l, const char *who, bool ask) {
    ale_report_t           r = {.ask = ask, .mp = 7, .sinad = 31, .ber = 31};
    const ale_lqa_entry_t *e = ale_lqa_get(l->lqa, who, l->hz);

    if (e && e->rx_at && l->io.clock(l->ctx) - e->rx_at < CALL_BACK_MS / 1000) {
        r.sinad = e->rx_sinad;
        r.ber   = e->rx_ber;
    }
    return r;
}

static ale_channel_t *channel(ale_link_t *l) {
    for (int i = 0; i < l->channels; i++)
        if (l->ch[i].hz == l->hz) return &l->ch[i];
    return NULL;
}

/* ---- The scan ---- */

static void next_channel(ale_link_t *l, int64_t now) {
    int to = -1, n = 0;

    for (int i = 1; i <= l->channels; i++) {
        int c = (l->cur + i) % l->channels;

        if (!l->ch[c].scan) continue;
        if (to < 0) to = c;
        n++;
    }
    if (!n) {
        l->scanning = false;
        tell_of(l, ALE_NEWS_NO_CHANNELS, "", "", ALE_CALL_OTHER, false, 31);
        go(l, ALE_READY, now);
        return;
    }
    l->cur   = to;
    l->until = now + DWELL_MS;
    if (l->ch[to].hz != l->hz) tune(l, l->ch[to].hz, now);      /* one channel alone is not left */
}

static void stay(ale_link_t *l, int64_t until) {
    if (until > l->until) l->until = until;
}

/* ---- The link ---- */

static void linked(ale_link_t *l, int64_t now) {
    go(l, ALE_LINKED, now);
    l->used_at = now;
    for (int i = 0; i < l->peers; i++) {
        ale_lqa_linked(l->lqa, l->peer[i], l->hz);
        if (!strcmp(l->peer[i], l->missed)) l->missed[0] = '\0';
    }
    tell(l, ALE_NEWS_LINKED, l->peers ? l->peer[0] : "");
}

static int peer_at(const ale_link_t *l, const char *addr) {
    for (int i = 0; i < l->peers; i++)
        if (!strcmp(l->peer[i], addr)) return i;
    return -1;
}

static void add_peer(ale_link_t *l, const char *addr) {
    if (l->peers < ALE_CALLED_MAX && peer_at(l, addr) < 0) strcpy(l->peer[l->peers++], addr);
}

/* ---- Our call (A.5.5.3.1) ---- */

static void try_channel(ale_link_t *l, int64_t now) {
    int32_t hz = l->try_hz[l->at];
    bool    there = hz == l->hz;

    if (there) fresh(l, 0);
    else tune(l, hz, now);
    l->loud = l->meters = 0;
    l->until = l->cfg.listen ? now + LISTEN_MS + (there ? 0 : SETTLE_MS) : l->tuned_at + KEY_AFTER_MS;
    go(l, ALE_LISTEN, now);
    tell(l, ALE_NEWS_TRYING, "");
}

/* On to the next channel; those in use come once more after the others (A.5.4.7) */
static void try_next(ale_link_t *l, bool in_use, int64_t now) {
    if (in_use) l->later[l->laters++] = l->try_hz[l->at];
    else l->heard_nobody = true;
    l->at++;
    if (l->at == l->tries && l->laters && !l->second) {
        memcpy(l->try_hz, l->later, sizeof(l->later[0]) * (size_t)l->laters);
        l->tries  = l->laters;
        l->laters = l->at = 0;
        l->second = true;
    }
    if (l->at < l->tries) {
        try_channel(l, now);
        return;
    }
    tell(l, l->heard_nobody ? ALE_NEWS_FAILED : ALE_NEWS_IN_USE, "");
    back(l, now);
}

static bool in_use(const ale_link_t *l) {
    return l->tones_at > l->since || l->alive_at > l->since || (l->meters >= 4 && 2 * l->loud > l->meters) ||
           l->io.busy(l->ctx, 4000) == 1;
}

static void send_call(ale_link_t *l, int64_t now) {
    ale_report_t ask = report(l, l->to, true);
    ale_frame_t  f;
    int          ms = 0;

    for (int i = 0; i < l->channels; i++) ms += l->ch[i].scan ? SCAN_CHANNEL_MS : 0;
    if (ms < l->cfg.call_ms) ms = l->cfg.call_ms;
    if (l->here) ms = 0;
    go(l, ALE_CALL, now);
    ale_frame(&f, l->to, l->cfg.self.addr, (ms + TRW - 1) / TRW,
              l->cfg.reports && l->kind != ALE_CALL_ALL ? &ask : NULL, false);
    put_out(l, &f, now);
}

/* From the end of our call: until when its answers may come */
static int replies_ms(const ale_link_t *l) {
    switch (l->kind) {
        case ALE_CALL_NET:
            return ale_slot_ms(l->cfg.self.net[l->net].slots + 1, words_of(l->cfg.self.addr), MEMBER_WORDS,
                               l->cfg.reports) + WORD_DUE_MS;
        case ALE_CALL_WILD:
        case ALE_CALL_ANY:
            return ale_wild_slot_ms(WILD_SLOTS + 1, l->cfg.reports) + WORD_DUE_MS;
        default:
            return REPLY_MS + l->cfg.tune_ms + WORD_DUE_MS;
    }
}

static void acknowledge(ale_link_t *l, int64_t now) {
    l->send_at = l->word_at + ACK_AFTER_MS;
    go(l, ALE_ACK, now);
}

/* To the station, to the net, or to those of a pattern that answered (A.5.5.3.4, A.5.5.4.2.3, A.5.5.4.3.6) */
static void send_ack(ale_link_t *l, int64_t now) {
    const char *self = l->cfg.self.addr;
    ale_report_t r = report(l, l->peer[0], false);
    ale_frame_t  f;

    if (l->kind == ALE_CALL_NET) ale_frame(&f, l->to, self, 0, NULL, false);
    else if (l->peers > 1) l->peers = ale_frame_group(&f, l->peer, l->peers, self, false);
    else ale_frame(&f, l->peer[0], self, 0, l->asked ? &r : NULL, false);
    put_out(l, &f, now);
}

static void replies_over(ale_link_t *l, int64_t now) {
    if (l->peers) {
        acknowledge(l, now);
        return;
    }
    if (l->kind == ALE_CALL_INDIVIDUAL) ale_lqa_failed(l->lqa, l->to, l->hz, l->io.clock(l->ctx));
    tell(l, ALE_NEWS_SILENCE, "");
    try_next(l, false, now);
}

/* A frame while our call waits for its answers. An answer is addressed to this station alone (A.5.5.3.3) */
static void reply(ale_link_t *l, ale_call_t kind, int64_t now) {
    const ale_reader_t *r = &l->reader;

    if (kind != ALE_CALL_INDIVIDUAL || !r->have_from) return;
    if (l->kind == ALE_CALL_INDIVIDUAL && strcmp(r->from, l->to)) return;       /* another one that calls us */
    if (l->kind == ALE_CALL_WILD && !ale_addr_match(l->to, r->from)) return;
    if (r->over) {
        if (l->kind != ALE_CALL_INDIVIDUAL) return;
        tell(l, ALE_NEWS_REFUSED, r->from);
        back(l, now);
        return;
    }
    l->asked = r->have_report && r->report.ask;
    add_peer(l, r->from);
    tell(l, ALE_NEWS_ANSWERED, r->from);
    if (l->kind == ALE_CALL_INDIVIDUAL ||
        (l->kind == ALE_CALL_NET && l->peers >= l->cfg.self.net[l->net].slots))
        acknowledge(l, now);
}

static void start_call(ale_link_t *l, const char *to, ale_call_t kind, int net, const int32_t *hz, int n, bool here,
                       int64_t now) {
    int order[ALE_CHANNELS];

    memmove(l->to, to, strlen(to) + 1);
    ale_lqa_order(l->lqa, kind == ALE_CALL_NET ? ALE_ALLCALL : l->to, hz, n, kind == ALE_CALL_ALL,
                  l->io.clock(l->ctx), order);
    for (int i = 0; i < n; i++) l->try_hz[i] = hz[order[i]];
    l->from[0] = '\0';
    l->ours    = true;
    l->kind    = kind;
    l->net     = net;
    l->here    = here;
    l->tries   = n;
    l->at      = l->laters = l->peers = 0;
    l->second  = l->heard_nobody = l->asked = l->armed = l->over = false;
    try_channel(l, now);
}

ale_call_result_t ale_link_call(ale_link_t *l, const char *to, int32_t hz, int64_t now) {
    int32_t    list[ALE_CHANNELS];
    int        n = 0, net = -1;
    ale_call_t kind = ALE_CALL_INDIVIDUAL;

    if ((l->state != ALE_READY && l->state != ALE_SCAN) || l->deaf) return ALE_CALL_BUSY;
    if (ale_addr_type(l->cfg.self.addr) != ALE_ADDR_PLAIN) return ALE_CALL_NO_ADDRESS;
    switch (ale_addr_type(to)) {
        case ALE_ADDR_PLAIN:
            if (!strcmp(to, l->cfg.self.addr)) return ALE_CALL_SELF;
            for (int i = 0; i < l->cfg.self.nets; i++)
                if (!strcmp(to, l->cfg.self.net[i].name)) {
                    kind = ALE_CALL_NET;
                    net  = i;
                }
            break;
        case ALE_ADDR_WILD: kind = ALE_CALL_WILD; break;
        case ALE_ADDR_ALL:  kind = ALE_CALL_ALL; break;
        case ALE_ADDR_ANY:  kind = ALE_CALL_ANY; break;
        default:            return ALE_CALL_BAD_ADDRESS;
    }
    if (hz) {
        if (l->io.may_send(l->ctx, hz)) list[n++] = hz;
    } else {
        /* The nearest to where the radio is first: that decides where nothing was measured (ale_lqa_order leaves
         * equals as they are) */
        for (int i = 0; i < l->channels; i++) {
            int32_t f = l->ch[i].hz;
            int     k = n;

            if (!l->ch[i].scan || !l->io.may_send(l->ctx, f)) continue;
            for (; k > 0 && abs(list[k - 1] - l->hz) > abs(f - l->hz); k--) list[k] = list[k - 1];
            list[k] = f;
            n++;
        }
    }
    if (!n) return ALE_CALL_NO_CHANNEL;
    start_call(l, to, kind, net, list, n, false, now);
    return ALE_CALL_STARTED;
}

/* ---- A call for this station (A.5.5.3.2) ---- */

/* Its first word: a scanning call says no more until its end, and other addresses may begin the same */
static void ring(ale_link_t *l, ale_word_t w, int64_t now) {
    char ch[4];

    ale_word_chars(w, ch);
    l->ours  = l->over = l->armed = l->asked = l->here = false;
    l->kind  = ale_call_for(&l->cfg.self, ch, &l->net);
    l->peers = 0;
    l->from[0] = '\0';
    strcpy(l->to, ch);
    l->until = now + RING_MAX_MS;
    go(l, ALE_RINGING, now);
    tell(l, ALE_NEWS_RINGING, "");
}

/* When the answer goes, and until when the acknowledgment is waited for. False: its time has gone */
static bool answer_time(ale_link_t *l, int64_t now) {
    int caller = words_of(l->from), slot;

    if (l->kind == ALE_CALL_NET) {
        l->send_at   = l->over_at + ale_slot_ms(l->cfg.self.net[l->net].slot, caller, MEMBER_WORDS, l->asked);
        l->ack_until = l->over_at + 2 * TRW + WORD_DUE_MS +
                       ale_slot_ms(l->cfg.self.net[l->net].slots + 1, caller, MEMBER_WORDS, l->asked);
        return now <= l->send_at + SLOT_LATE_MS;
    }
    if (l->kind == ALE_CALL_WILD || l->kind == ALE_CALL_ANY) {
        /* Any slot of those still to come. A callsign of two words answering another runs a word into the next one:
         * the standard would have it shortened, a radio amateur gives it whole */
        slot = (int)((now - l->over_at) / ale_wild_slot_ms(1, l->asked)) + 1;
        if (slot > WILD_SLOTS) return false;
        slot += (int)(l->io.dice(l->ctx) % (unsigned)(WILD_SLOTS + 1 - slot));
        l->send_at   = l->over_at + ale_wild_slot_ms(slot, l->asked);
        l->ack_until = l->over_at + 2 * TRW + WORD_DUE_MS + ale_wild_slot_ms(WILD_SLOTS + 1, l->asked);
        return true;
    }
    l->send_at = l->over_at + ANSWER_MS;
    return now <= l->over_at + ANSWER_LATE_MS;
}

static void miss(ale_link_t *l, ale_news_type_t type, int64_t now) {
    strcpy(l->missed, l->from);
    l->missed_hz = l->hz;
    l->missed_at = now;
    tell(l, type, l->from);
    back(l, now);
}

/* The operator wants it, and it is over */
static void take_call(ale_link_t *l, int64_t now) {
    if (answer_time(l, now)) {
        go(l, ALE_ANSWER, now);
        return;
    }
    miss(l, ALE_NEWS_MISSED, now);
    ale_link_answer(l, now);        /* too late for that: call it back */
}

/* The call has come in whole: for whom, and from whom */
static void called(ale_link_t *l, ale_call_t kind, int net, const char *to, uint8_t sinad, int64_t now) {
    const ale_reader_t *r = &l->reader;

    if (r->to_n) strcpy(l->to, to);
    if (!r->to_n || !r->have_from) {
        l->kind = kind;
        tell(l, ALE_NEWS_LOST, r->have_from ? r->from : "");
        back(l, now);
        return;
    }
    if (kind == ALE_CALL_OTHER || kind == ALE_CALL_LINK) {
        tell_of(l, ALE_NEWS_NOT_US, r->from, l->to, kind, r->over, sinad);
        back(l, now);
        return;
    }
    l->kind    = kind;
    l->net     = net;
    l->over    = true;
    l->over_at = l->word_at;
    l->asked   = r->have_report && r->report.ask;
    l->alive_at = l->tones_at = NEVER;          /* what comes now is somebody else */
    strcpy(l->from, r->from);
    if (r->group && (kind == ALE_CALL_INDIVIDUAL || kind == ALE_CALL_NET)) {
        miss(l, ALE_NEWS_GROUP, now);           /* its slots are not worked out here (A.5.5.4.3) */
        return;
    }
    tell_of(l, ALE_NEWS_CALLED, l->from, l->to, kind, r->over, sinad);
    if (r->over) {                      /* it wants no answer */
        back(l, now);
        return;
    }
    if (kind == ALE_CALL_ALL || (kind == ALE_CALL_NET && !l->cfg.self.net[net].slot)) {
        l->peers = 0;                   /* listen, and do not answer (A.5.5.4.4, A.4.3.2) */
        add_peer(l, l->from);
        linked(l, now);
        return;
    }
    if (l->armed) {
        take_call(l, now);
        return;
    }
    answer_time(l, now);
    l->until = kind == ALE_CALL_NET          ? l->send_at + SLOT_LATE_MS
               : kind == ALE_CALL_INDIVIDUAL ? l->over_at + ANSWER_LATE_MS
                                             : l->over_at + ale_wild_slot_ms(WILD_SLOTS, l->asked);
}

static void send_answer(ale_link_t *l, int64_t now) {
    ale_report_t r = report(l, l->from, l->cfg.reports);
    ale_frame_t  f;

    ale_frame(&f, l->from, l->cfg.self.addr, 0, l->asked ? &r : NULL, false);
    put_out(l, &f, now);
}

/* A frame while our answer waits for its acknowledgment (A.5.5.3.4) */
static void acknowledged(ale_link_t *l, ale_call_t kind, int net, int64_t now) {
    const ale_reader_t *r = &l->reader;

    if (!r->have_from || strcmp(r->from, l->from)) return;      /* another member's answer */
    if (kind != ALE_CALL_INDIVIDUAL && !(kind == ALE_CALL_NET && l->kind == ALE_CALL_NET && net == l->net)) {
        tell(l, ALE_NEWS_NOT_TAKEN, l->from);
        back(l, now);
        return;
    }
    if (r->over) {
        tell(l, ALE_NEWS_LEFT, l->from);
        back(l, now);
        return;
    }
    l->peers = 0;
    add_peer(l, l->from);
    linked(l, now);
}

/* Listening to a call to everybody: its caller may be called back (A.5.5.4.4) */
static bool listener(const ale_link_t *l) {
    return l->state == ALE_LINKED && !l->ours &&
           (l->kind == ALE_CALL_ALL || (l->kind == ALE_CALL_NET && !l->cfg.self.net[l->net].slot));
}

bool ale_link_can_answer(const ale_link_t *l, int64_t now) {
    if (l->deaf || ale_addr_type(l->cfg.self.addr) != ALE_ADDR_PLAIN) return false;
    if (l->state == ALE_RINGING) return !l->armed && l->kind != ALE_CALL_ALL;
    if (listener(l)) return true;
    return (l->state == ALE_READY || l->state == ALE_SCAN) && l->missed[0] && now - l->missed_at < CALL_BACK_MS;
}

bool ale_link_answer(ale_link_t *l, int64_t now) {
    if (!ale_link_can_answer(l, now)) return false;
    if (l->state == ALE_RINGING) {
        l->armed = true;
        if (l->over) take_call(l, now);
        return true;
    }
    if (l->state == ALE_LINKED) {
        int32_t hz = l->hz;

        if (!l->io.may_send(l->ctx, hz)) return false;
        start_call(l, l->from, ALE_CALL_INDIVIDUAL, -1, &hz, 1, true, now);
        return true;
    }
    return ale_link_call(l, l->missed, l->missed_hz, now) == ALE_CALL_STARTED;
}

/* ---- In the link (A.5.5.3.5) ---- */

static void in_link(ale_link_t *l, ale_call_t kind, const char *to, uint8_t sinad, int64_t now) {
    const ale_reader_t *r = &l->reader;
    int                 at = r->have_from ? peer_at(l, r->from) : -1;

    l->used_at = now;
    if (at < 0 || !r->over || kind == ALE_CALL_OTHER) {
        if (at < 0 && kind != ALE_CALL_OTHER) tell_of(l, ALE_NEWS_CALLED, r->from, to, kind, r->over, sinad);
        return;
    }
    l->peers--;
    memmove(l->peer[at], l->peer[at + 1], sizeof(l->peer[0]) * (size_t)(l->peers - at));
    tell(l, ALE_NEWS_LEFT, r->from);
    if (!l->peers) back(l, now);
}

static void send_end(ale_link_t *l, int64_t now) {
    const char *self = l->cfg.self.addr;
    ale_frame_t f;

    go(l, ALE_ENDING, now);
    if (!l->ours) ale_frame(&f, l->from, self, 0, NULL, true);
    else if (l->kind == ALE_CALL_NET || l->kind == ALE_CALL_ALL) ale_frame(&f, l->to, self, 0, NULL, true);
    else if (l->peers > 1) ale_frame_group(&f, l->peer, l->peers, self, true);
    else ale_frame(&f, l->peer[0], self, 0, NULL, true);
    put_out(l, &f, now);
}

void ale_link_end(ale_link_t *l, int64_t now) {
    switch (l->state) {
        case ALE_OFF:
        case ALE_READY:
        case ALE_SCAN:
        case ALE_ENDING:
            return;
        case ALE_LINKED:
            if (!listener(l)) {
                send_end(l, now);
                return;
            }
            break;
        default:
            break;
    }
    if (l->deaf) l->io.stop(l->ctx);
    tell(l, ALE_NEWS_STOPPED, "");
    back(l, now);
}

/* ---- The operator has the radio ---- */

static void take(ale_link_t *l, int64_t now) {
    bool idle = l->state == ALE_READY;

    if (l->deaf) l->io.stop(l->ctx);
    l->scanning = false;
    if (!idle) tell(l, ALE_NEWS_STOPPED, "");
    back(l, now);
}

void ale_link_ptt(ale_link_t *l, int64_t now) {
    if (l->state == ALE_LINKED) l->used_at = now;
    else if (l->state != ALE_OFF && (l->state != ALE_READY || l->deaf)) take(l, now);
}

void ale_link_moved(ale_link_t *l, int32_t hz, int64_t now) {
    if (l->state == ALE_OFF || hz == l->hz) return;
    if (l->state == ALE_LINKED && abs(hz - l->hz) <= 500) {
        l->hz = hz;                 /* the voice brought into tune */
        return;
    }
    take(l, now);
    l->hz       = hz;
    l->tuned_at = now;
    l->readings = 0;
    if (!l->deaf) fresh(l, SETTLE_MS);
}

/* ---- What is heard ---- */

/* A word of a frame that goes on */
static void word(ale_link_t *l, ale_word_t w, int64_t now) {
    ale_pre_t pre = ale_word_pre(w);

    if (l->state != ALE_SCAN && l->state != ALE_READY) return;
    if (ale_word_for(&l->cfg.self, w)) {
        ring(l, w, now);
        return;
    }
    if (l->state != ALE_SCAN) return;
    switch (pre) {
        case ALE_TO:
        case ALE_THRU:
        case ALE_CMD:
            l->until = now;                             /* for another station: it can take half a minute */
            break;
        case ALE_TIS:
        case ALE_TWAS:
        case ALE_FROM:
            stay(l, now + 2 * TRW + AUDIO_LATE_MS);     /* who that is */
            break;
        default:
            stay(l, l->reader.part && !l->reader.called ? now + 2 * TRW + AUDIO_LATE_MS : l->tuned_at + DWELL_WORDS_MS);
            break;
    }
}

/* A frame has come in whole */
static void frame(ale_link_t *l, int64_t now) {
    const ale_reader_t *r = &l->reader;
    ale_call_t          kind = ALE_CALL_OTHER;
    const char         *to = r->to_n ? r->to[0] : "";
    int                 net = -1;
    uint8_t             sinad, ber;

    ale_read_quality(r, &sinad, &ber);
    for (int i = 0; i < r->to_n && kind == ALE_CALL_OTHER; i++) {
        kind = ale_call_for(&l->cfg.self, r->to[i], &net);
        if (kind != ALE_CALL_OTHER) to = r->to[i];
    }
    if (r->have_from && strcmp(r->from, l->cfg.self.addr)) {
        ale_lqa_heard(l->lqa, r->from, l->hz, sinad, ber, l->io.clock(l->ctx));
        if (r->have_report && kind != ALE_CALL_OTHER)
            ale_lqa_told(l->lqa, r->from, l->hz, r->report.sinad, r->report.ber, l->io.clock(l->ctx));
    }
    switch (l->state) {
        case ALE_RINGING:
            /* Once more for us while it rings: the caller tries again. Another member's answer to it is not */
            if (!l->over || kind != ALE_CALL_OTHER) called(l, kind, net, to, sinad, now);
            break;
        case ALE_WAIT_REPLY:
            reply(l, kind, now);
            break;
        case ALE_WAIT_ACK:
            acknowledged(l, kind, net, now);
            break;
        case ALE_LINKED:
            in_link(l, kind, to, sinad, now);
            break;
        default:
            if (r->have_from && (strcmp(l->said, r->from) || now - l->said_at > SAID_MS)) {
                strcpy(l->said, r->from);
                l->said_at = now;
                tell_of(l, ALE_NEWS_STATION, r->from, to, kind, r->over, sinad);
            }
            if (l->state == ALE_SCAN) l->until = now;
            break;
    }
}

static void heard(ale_link_t *l, ale_read_t r, int64_t now) {
    if (r == ALE_READ_DONE) frame(l, now);
    if (r == ALE_READ_STATION) {        /* a sound goes on for as long as a call: who it is, is known */
        if (l->state == ALE_SCAN || l->state == ALE_READY) frame(l, now);
        return;
    }
    if (r == ALE_READ_BROKEN) {
        if (l->state == ALE_RINGING && !l->over) {
            tell(l, ALE_NEWS_LOST, "");
            back(l, now);
        } else if (l->state == ALE_SCAN) {
            l->until = now;
        }
    }
    if (r != ALE_READ_MORE) ale_read_start(&l->reader);
}

void ale_link_heard(ale_link_t *l, const ale_heard_t *h, int64_t at, int64_t now) {
    if (l->state == ALE_OFF || l->deaf) return;
    switch (h->type) {
        case ALE_HEARD_TONES:
            l->tones_at = now;
            if (l->state == ALE_SCAN) stay(l, l->tuned_at + DWELL_TONES_MS);
            return;
        case ALE_HEARD_GAP:
            if (h->tones) l->alive_at = now;
            heard(l, ale_read_gap(&l->reader, h->tones), now);
            return;
        default:
            break;
    }
    if (h->fresh) ale_read_start(&l->reader);       /* another station's, over the one before (A.5.5.3.6) */
    ale_read_t r = ale_read_word(&l->reader, h->word, h->votes, h->noise);

    if (r == ALE_READ_DONE) {                       /* it begins the next frame: the one before ended with the last word */
        heard(l, r, now);
        r = ale_read_word(&l->reader, h->word, h->votes, h->noise);
    }
    l->word_at = at;
    l->alive_at = now;
    heard(l, r, now);
    if (r == ALE_READ_MORE) word(l, h->word, now);
}

/* The quiet level of a channel goes down with the readings and up slowly: the scan's, while nothing of ALE is there.
 * The first reading after a retune may still be of the channel before */
void ale_link_meter(ale_link_t *l, float db, int64_t now) {
    ale_channel_t *c = channel(l);

    if (!c || l->deaf || ++l->readings < 2 || now - l->tuned_at < SETTLE_MS) return;
    if (l->state == ALE_LISTEN) {
        if (!c->quiet_known) return;
        l->meters++;
        if (db > c->quiet + LOUD_DB) l->loud++;
    } else if ((l->state == ALE_SCAN || l->state == ALE_READY) && now - l->tones_at > 2000 && now - l->alive_at > 2000) {
        if (!c->quiet_known) c->quiet = db;
        c->quiet_known = true;
        c->quiet += (db < c->quiet ? 0.5f : 0.05f) * (db - c->quiet);
    }
}

void ale_link_voice(ale_link_t *l, int64_t now) {
    if (l->state == ALE_LINKED) l->used_at = now;
}

/* ---- Time ---- */

/* What we sent is over */
static void sent(ale_link_t *l, bool whole, int64_t now) {
    if (!whole && (l->state == ALE_CALL || l->state == ALE_ANSWER || l->state == ALE_ACK || l->state == ALE_ENDING)) {
        tell(l, ALE_NEWS_NOT_SENT, "");
        back(l, now);
        return;
    }
    switch (l->state) {
        case ALE_CALL:
            if (l->kind == ALE_CALL_ALL) {      /* nobody answers that one: the operator speaks */
                linked(l, now);
                break;
            }
            l->until = now + replies_ms(l);
            go(l, ALE_WAIT_REPLY, now);
            break;
        case ALE_ANSWER:
            l->until = l->kind == ALE_CALL_INDIVIDUAL ? now + ACK_MS : l->ack_until;
            go(l, ALE_WAIT_ACK, now);
            break;
        case ALE_ACK:
            linked(l, now);
            break;
        case ALE_ENDING:
            tell(l, ALE_NEWS_ENDED, "");
            back(l, now);
            break;
        default:
            break;
    }
}

void ale_link_tick(ale_link_t *l, int64_t now) {
    if (l->state == ALE_OFF) return;
    if (l->deaf) {
        ale_tx_t tx = l->io.sending(l->ctx);

        if (tx == ALE_TX_ON) return;
        l->deaf = false;
        fresh(l, AFTER_TX_MS);
        sent(l, tx == ALE_TX_SENT, now);
        return;
    }
    switch (l->state) {
        case ALE_SCAN:
            if (now >= l->until) next_channel(l, now);
            break;
        case ALE_RINGING:
            if (l->over) {
                if (now >= l->until && !under_way(l, now)) miss(l, ALE_NEWS_MISSED, now);
            } else if (now >= l->until || now - l->alive_at > RING_SILENT_MS) {
                tell(l, ALE_NEWS_LOST, "");
                back(l, now);
            }
            break;
        case ALE_ANSWER:
            if (now < l->send_at) break;
            /* The call was heard, so the channel is ALE's; but for this one answer it must be free (A.5.5.3.3) */
            if (l->kind == ALE_CALL_INDIVIDUAL &&
                (l->alive_at > l->over_at || l->tones_at > l->over_at ||
                 l->io.busy(l->ctx, (int)(now - l->over_at) - 40) == 1)) {
                tell(l, ALE_NEWS_IN_USE, "");
                miss(l, ALE_NEWS_MISSED, now);
                break;
            }
            send_answer(l, now);
            break;
        case ALE_WAIT_ACK:
            if (now < l->until || under_way(l, now)) break;
            tell(l, ALE_NEWS_NO_ACK, l->from);
            back(l, now);
            break;
        case ALE_LISTEN:
            if (l->cfg.listen && now - l->since >= LISTEN_LEAST_MS && in_use(l)) {
                tell(l, ALE_NEWS_IN_USE, "");
                try_next(l, true, now);
            } else if (now >= l->until) {
                send_call(l, now);
            }
            break;
        case ALE_WAIT_REPLY:
            if (now >= l->until && !under_way(l, now)) replies_over(l, now);
            break;
        case ALE_ACK:
            if (now >= l->send_at) send_ack(l, now);
            break;
        case ALE_LINKED:
            if (l->cfg.idle_ms && now - l->used_at >= l->cfg.idle_ms) {
                tell(l, ALE_NEWS_IDLE, "");         /* and nothing is sent for it: nobody asked for it */
                back(l, now);
            }
            break;
        default:
            break;
    }
}

/* ---- Open and closed ---- */

void ale_link_open(ale_link_t *l, const ale_io_t *io, void *ctx, const ale_cfg_t *cfg, ale_lqa_t *lqa, int32_t hz,
                   int64_t now) {
    memset(l, 0, sizeof(*l));
    l->io       = *io;
    l->ctx      = ctx;
    l->cfg      = *cfg;
    l->lqa      = lqa;
    l->hz       = hz;
    l->tuned_at = now;
    l->cur      = -1;
    l->net      = -1;
    l->said_at  = l->missed_at = NEVER;
    go(l, ALE_READY, now);
    fresh(l, SETTLE_MS);
}

void ale_link_close(ale_link_t *l) {
    if (l->state == ALE_OFF) return;
    if (l->deaf) l->io.stop(l->ctx);
    l->state    = ALE_OFF;
    l->scanning = l->deaf = false;
}

void ale_link_config(ale_link_t *l, const ale_cfg_t *cfg) {
    l->cfg = *cfg;
}

void ale_link_set_channels(ale_link_t *l, const ale_channel_t *ch, int n) {
    static ale_channel_t was[ALE_CHANNELS];
    int                  had = l->channels;

    memcpy(was, l->ch, sizeof(was));
    if (n > ALE_CHANNELS) n = ALE_CHANNELS;
    l->channels = n;
    l->cur      = -1;
    for (int i = 0; i < n; i++) {
        l->ch[i] = ch[i];
        l->ch[i].quiet_known = false;
        for (int k = 0; k < had; k++)
            if (was[k].hz == ch[i].hz) {
                l->ch[i].quiet_known = was[k].quiet_known;
                l->ch[i].quiet       = was[k].quiet;
            }
        if (ch[i].hz == l->hz) l->cur = i;
    }
}

void ale_link_scan(ale_link_t *l, bool on, int64_t now) {
    if (l->state == ALE_OFF) return;
    l->scanning = on;
    if (l->state == ALE_READY || l->state == ALE_SCAN) back(l, now);
}
