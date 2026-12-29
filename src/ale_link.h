/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE, the station (MIL-STD-188-141D A.5.5; #272): it goes round the channels and listens, calls and is called, and
 *  keeps the link. No radio, no clock and no window in here: what it needs done goes through ale_io_t, what it hears
 *  comes from ale_modem.c, and tools/ale lets several of them talk to each other.
 *
 *  It transmits for three reasons only, each a key of the operator: a call (ale_link_call, with the acknowledgment that
 *  ends it), the answer to a call (ale_link_answer), and the end of a link (ale_link_end). A call that comes in is
 *  shown; nothing is answered by itself, where the standard's stations do (A.5.5.3.2, "unless otherwise directed by the
 *  operator"). No sounds are sent. The operator's PTT or a turn of the dial stops all of it (ale_link_ptt,
 *  ale_link_moved).
 *
 *  Everything here is for one thread, the GUI's. Times are in milliseconds of a clock that only goes forward.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "ale.h"
#include "ale_lqa.h"
#include "ale_modem.h"
#include "ale_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ALE_OFF = 0,        /* closed: it hears nothing and sends nothing */
    ALE_READY,          /* on one channel, listening for calls */
    ALE_SCAN,           /* round the channels, listening for calls */
    ALE_RINGING,        /* a call for this station, coming in or just over */
    ALE_ANSWER,         /* the operator takes it: the answer waits for its time, or goes out */
    ALE_WAIT_ACK,       /* answered: the caller's acknowledgment is due */
    ALE_LISTEN,         /* a call: is the channel free? */
    ALE_CALL,           /* a call goes out */
    ALE_WAIT_REPLY,     /* its answers are due */
    ALE_ACK,            /* answered: the acknowledgment goes out */
    ALE_LINKED,         /* the operators talk */
    ALE_ENDING          /* the end of the link goes out */
} ale_state_t;

/* What happens, for the window and its log */
typedef enum {
    ALE_NEWS_STATION,       /* who was heard: calling to, or nobody (a sound) */
    ALE_NEWS_RINGING,       /* a call that may be for this station begins */
    ALE_NEWS_NOT_US,        /* it was for to */
    ALE_NEWS_GROUP,         /* it was for a group with this station in it: shown, and may be called back */
    ALE_NEWS_LOST,          /* it broke off, or its caller could not be read */
    ALE_NEWS_CALLED,        /* it was for this station (kind) */
    ALE_NEWS_MISSED,        /* nobody answered it in its time */
    ALE_NEWS_TRYING,        /* our call: this channel now */
    ALE_NEWS_IN_USE,        /* the channel is in use */
    ALE_NEWS_ANSWERED,      /* a station answered our call */
    ALE_NEWS_SILENCE,       /* nobody did, on this channel */
    ALE_NEWS_FAILED,        /* on none of the channels */
    ALE_NEWS_REFUSED,       /* the station answered that it does not want to */
    ALE_NEWS_NO_ACK,        /* our answer was not acknowledged */
    ALE_NEWS_NOT_TAKEN,     /* the caller took others */
    ALE_NEWS_LINKED,
    ALE_NEWS_LEFT,          /* the other station ended the link, or left it */
    ALE_NEWS_IDLE,          /* the link was not used any more */
    ALE_NEWS_ENDED,         /* the end we sent went out */
    ALE_NEWS_NOT_SENT,      /* our transmission was refused or cut off */
    ALE_NEWS_STOPPED,       /* by the operator */
    ALE_NEWS_NO_CHANNELS    /* nothing to scan */
} ale_news_type_t;

typedef struct {
    ale_news_type_t type;
    const char     *who;    /* the other station, "" not known */
    const char     *to;     /* the address called, "" none */
    ale_call_t      kind;
    bool            over;   /* a call that wants no answer (TWAS) */
    int32_t         hz;
    uint8_t         sinad;  /* dB, 31 not known */
} ale_news_t;

typedef struct {
    void     (*tune)(void *ctx, int32_t hz);
    void     (*fresh)(void *ctx, int ms);           /* ale_ear_fresh */
    int      (*busy)(void *ctx, int ms);            /* ale_ear_busy */
    /* On the air: ale_tx_send, ale_tx_stop and ale_tx_state */
    bool     (*send)(void *ctx, const ale_frame_t *f);
    void     (*stop)(void *ctx);
    ale_tx_t (*sending)(void *ctx);
    bool     (*may_send)(void *ctx, int32_t hz);    /* the radio may transmit there */
    unsigned (*dice)(void *ctx);
    int64_t  (*clock)(void *ctx);                   /* the time of day, in seconds */
    void     (*tell)(void *ctx, const ale_news_t *news);
} ale_io_t;

typedef struct {
    ale_self_t self;
    int        call_ms;     /* a call goes on for this long, for stations that scan; longer when our own scan takes longer */
    int        tune_ms;     /* the other station may tune for this long before it answers */
    int        idle_ms;     /* a link nobody uses is over after this long; 0 never */
    bool       reports;     /* calls ask how they are heard */
    bool       listen;      /* listen before a call goes out */
} ale_cfg_t;

#define ALE_CHANNELS 64

typedef struct {
    int32_t hz;
    bool    scan;           /* the scan stops here, and calls go out here */
    bool    quiet_known;
    float   quiet;          /* the S-meter there with nobody on it, dB */
} ale_channel_t;

/* To be read by the window, written by ale_link.c alone */
typedef struct {
    ale_io_t      io;
    void         *ctx;
    ale_cfg_t     cfg;
    ale_lqa_t    *lqa;
    ale_channel_t ch[ALE_CHANNELS];
    int           channels;

    ale_state_t   state;
    bool          scanning;     /* the scan goes on when the call or the link is over */
    int           cur;          /* where the scan is */
    int32_t       hz;           /* where the radio is */
    int64_t       since;        /* of the state */
    int64_t       tuned_at;
    int           readings;     /* of the S-meter since then */
    int64_t       until;        /* the state's time is up */

    /* What comes in */
    ale_reader_t  reader;
    int64_t       word_at;      /* the end of the last word */
    int64_t       alive_at;     /* a word came, or tones where one was due */
    int64_t       tones_at;
    bool          deaf;         /* sending: nothing of what is heard counts */
    int           loud, meters; /* S-meter readings while listening, those over the quiet level and all of them */

    /* The call in hand, or the one the link was made with */
    bool          ours;         /* we called */
    ale_call_t    kind;
    char          to[ALE_ADDR_LEN];
    char          from[ALE_ADDR_LEN];
    int           net;          /* which one, for ALE_CALL_NET */
    bool          over;         /* a call for us: it has come in */
    bool          armed;        /* to be answered as soon as it has */
    bool          asked;        /* it wants a report */
    bool          here;         /* the station called is on this channel, not scanning */
    int64_t       over_at;      /* the end of it on the air */
    int64_t       send_at;      /* our answer's time */
    int64_t       ack_until;

    /* Our call's channels: the best first, those in use once more after the others */
    int32_t       try_hz[ALE_CHANNELS], later[ALE_CHANNELS];
    int           tries, at, laters;
    bool          second, heard_nobody;

    char          peer[ALE_CALLED_MAX][ALE_ADDR_LEN];   /* who answered, or who is in the link */
    int           peers;
    int64_t       used_at;      /* the link */

    char          said[ALE_ADDR_LEN];   /* the station last told of, and when: a sound says its name over and over */
    int64_t       said_at;

    /* The last call that was not answered: Answer calls it back for some minutes */
    char          missed[ALE_ADDR_LEN];
    int32_t       missed_hz;
    int64_t       missed_at;
} ale_link_t;

/* ---- The operator ---- */

void ale_link_open(ale_link_t *l, const ale_io_t *io, void *ctx, const ale_cfg_t *cfg, ale_lqa_t *lqa, int32_t hz,
                   int64_t now);
void ale_link_close(ale_link_t *l);     /* at once, whatever goes on; nothing is sent for it */
void ale_link_config(ale_link_t *l, const ale_cfg_t *cfg);
/* The channels, the scan flag of each. The quiet levels known stay */
void ale_link_set_channels(ale_link_t *l, const ale_channel_t *ch, int n);

void ale_link_scan(ale_link_t *l, bool on, int64_t now);

typedef enum {
    ALE_CALL_STARTED = 0,
    ALE_CALL_BUSY,          /* something else goes on, a link too */
    ALE_CALL_NO_ADDRESS,    /* this station has none */
    ALE_CALL_BAD_ADDRESS,
    ALE_CALL_SELF,
    ALE_CALL_NO_CHANNEL     /* none where the radio may transmit */
} ale_call_result_t;

/* A call to a station, a net of ours, a pattern with ? or ALE_ALLCALL: on the channel hz, or with hz 0 on those of the
 * scan, the best for it first, then those not measured from where the radio is on, until it is answered */
ale_call_result_t ale_link_call(ale_link_t *l, const char *to, int32_t hz, int64_t now);

/* Take the call that comes in, or call back the one that was missed. False: there is none */
bool ale_link_answer(ale_link_t *l, int64_t now);
bool ale_link_can_answer(const ale_link_t *l, int64_t now);

/* Ends the link, and tells the other station. Any call going on, ours or theirs, is dropped */
void ale_link_end(ale_link_t *l, int64_t now);

/* The operator's own PTT, at every change and while it is pressed. In a link it is the talk; anywhere else the operator
 * has the radio now: what was being sent stops, and so do the call and the scan */
void ale_link_ptt(ale_link_t *l, int64_t now);
/* The dial was turned by hand */
void ale_link_moved(ale_link_t *l, int32_t hz, int64_t now);

/* ---- The radio ---- */

void ale_link_heard(ale_link_t *l, const ale_heard_t *h, int64_t at, int64_t now);   /* at: when it ended on the air */
void ale_link_meter(ale_link_t *l, float db, int64_t now);      /* a new S-meter reading */
void ale_link_voice(ale_link_t *l, int64_t now);                /* somebody is heard in the link: it is used */
void ale_link_tick(ale_link_t *l, int64_t now);                 /* every 20 ms or so */

/* ---- Times of the slots, for the tests ---- */

/* From the end of a net call to the start of the answer in a slot, 1 the first: the caller's and the members' words of
 * address, and whether answers carry a report. Slot slots + 1: when all answers are over (A.5.5.4.1) */
int ale_slot_ms(int slot, int caller_words, int member_words, bool report);
int ale_wild_slot_ms(int slot, bool report);    /* a wildcard call's: 1 to 16 */

#ifdef __cplusplus
}
#endif
