/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE, automatic link establishment (MIL-STD-188-141D, Appendix A; #272): the words, their coding and their tones,
 *  the addresses, and the frames made of them, built and read. Written from the published standard; the paragraphs and
 *  figures named in ale.c are its own. No audio, no clock and no radio in here: ale_modem.c makes and hears the tones,
 *  ale_link.c is the station. tools/ale tests them.
 *
 *  A word is a preamble and three characters, 24 bits. On the air it is 49 bits, sent three times over in 49 tones of
 *  8 ms. A frame is words without a gap: whom it calls (TO), what it carries (CMD), who sends it (TIS: "this is", it goes
 *  on; TWAS: "this was", it is over).
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ALE_TONES        8
#define ALE_TONE_HZ(i)   (750 + 250 * (i))
#define ALE_BAUD         125
#define ALE_WORD_TONES   49         /* a word with its two repeats */
#define ALE_WORD_MS      392        /* Trw */
#define ALE_TW_MS(n)     ((n) * 392 / 3)    /* n times Tw, the word once: 130.67 ms */

#define ALE_ADDR_WORDS   5
#define ALE_ADDR_LEN     16         /* 15 characters and the end */
#define ALE_ALLCALL      "@?@"

typedef enum {
    ALE_DATA = 0,
    ALE_THRU = 1,
    ALE_TO   = 2,
    ALE_TWAS = 3,
    ALE_FROM = 4,
    ALE_TIS  = 5,
    ALE_CMD  = 6,
    ALE_REP  = 7
} ale_pre_t;

/* ---- A word ---- */

typedef uint32_t ale_word_t;        /* 24 bits, the standard's W1 the highest */

ale_word_t ale_word(ale_pre_t pre, const char ch[3]);
ale_pre_t  ale_word_pre(ale_word_t w);
void       ale_word_chars(ale_word_t w, char ch[4]);    /* 7 bits each, whatever they are, and the end */

/* 12 bits to the 24 of the Golay code, the data first; and back: how many bits were wrong (0 to 3), -1 when it is more
 * than the code can put right */
uint32_t ale_golay(uint32_t data);
int      ale_golay_read(uint32_t code, uint32_t *data);

/* The word's 49 bits in the order they are sent, the first the highest; and back: the bits put right, -1 not a word */
uint64_t ale_word_bits(ale_word_t w);
int      ale_bits_word(uint64_t bits, ale_word_t *w);

/* The 49 tones of a word, 0 the lowest */
void ale_word_tones(ale_word_t w, uint8_t tones[ALE_WORD_TONES]);
/* A tone's three bits, the first sent the highest */
unsigned ale_tone_bits(unsigned tone);

/* ---- Addresses ---- */

typedef enum {
    ALE_ADDR_BAD = 0,   /* no address, or a pattern the standard reserves */
    ALE_ADDR_PLAIN,     /* a station's or a net's: A-Z and 0-9 */
    ALE_ADDR_WILD,      /* with ? for any character in its place */
    ALE_ADDR_ALL,       /* @?@ every station, @A@ those whose address ends in A: they listen, nobody replies */
    ALE_ADDR_ANY,       /* @@?, @@A, @AB and @A?: whoever hears it replies */
    ALE_ADDR_LINK,      /* ?@? the stations in the link */
    ALE_ADDR_NULL       /* @@@ nobody */
} ale_addr_t;

ale_addr_t ale_addr_type(const char *addr);

/* An address in its words: the first with preamble pre, then DATA, REP, DATA, REP. How many, 0 when it is no address */
int ale_addr_words(ale_pre_t pre, const char *addr, ale_word_t out[ALE_ADDR_WORDS]);

/* A callsign as an ALE address, the way HFLink writes them: letters and digits alone, a prefix run together with the
 * call (VR2/KQ6XA: VR2KQ6XA), /M as 1, /P as 2, /4 as 4, a longer suffix after a 1 (KQ6XA/MM: KQ6XA1MM). At most 15 */
void ale_addr_from_call(const char *call, char out[ALE_ADDR_LEN]);

/* addr is one of those pattern means: the same length, ? any character. A plain pattern: the same address */
bool ale_addr_match(const char *pattern, const char *addr);

#define ALE_NETS 8

/* What a station answers to */
typedef struct {
    char addr[ALE_ADDR_LEN];        /* its own address */
    struct {
        char    name[ALE_ADDR_LEN];
        uint8_t slot, slots;        /* its place in the net's replies, 1 the first, and how many there are */
    } net[ALE_NETS];
    int  nets;
} ale_self_t;

/* Whom a call is for. An individual and a net address look the same on the air: the station's own list of nets tells
 * them apart */
typedef enum {
    ALE_CALL_OTHER = 0,     /* not this station */
    ALE_CALL_INDIVIDUAL,
    ALE_CALL_NET,
    ALE_CALL_ALL,
    ALE_CALL_WILD,
    ALE_CALL_ANY,
    ALE_CALL_LINK
} ale_call_t;

/* net (may be NULL): which one for ALE_CALL_NET */
ale_call_t ale_call_for(const ale_self_t *self, const char *to, int *net);
/* The same of the first word alone, as a scan meets it: false when it can be no call for this station */
bool ale_word_for(const ale_self_t *self, ale_word_t w);

/* ---- The link quality word (CMD, "a") ---- */

typedef struct {
    bool    ask;        /* the other station's report wanted */
    uint8_t mp;         /* multipath in ms, 7 not measured */
    uint8_t sinad;      /* dB, 0 to 30, 31 not measured */
    uint8_t ber;        /* votes not unanimous a word, 0 to 30, 31 not measured (table A-XIII) */
} ale_report_t;

ale_word_t ale_report_word(const ale_report_t *r);
bool       ale_word_report(ale_word_t w, ale_report_t *r);

/* ---- Frames, built ---- */

#define ALE_CALLED_MAX   12         /* addresses, and words of address, in one leading call */
#define ALE_SCAN_WORDS   128        /* the longest scanning call: 50 s, for a hundred channels */
#define ALE_FRAME_WORDS  (ALE_SCAN_WORDS + 2 * ALE_CALLED_MAX + 1 + ALE_ADDR_WORDS)

typedef struct {
    int        n;
    ale_word_t w[ALE_FRAME_WORDS];
} ale_frame_t;

/* A call, a response, an acknowledgment or the end of a link: they are one form (A.5.2.5). scan: the words of the
 * scanning call before it, 0 for a station known to be on the channel. report: a link quality word, or NULL. over: TWAS
 * at the end instead of TIS. False when an address is none, or from is not a plain one */
bool ale_frame(ale_frame_t *f, const char *to, const char *from, int scan, const ale_report_t *report, bool over);
/* The acknowledgment to several stations at once (A.5.5.4.3.6): their whole addresses in the leading call, twice, as
 * many of them as go in its twelve words. It names the first so many: how many, 0 none */
int ale_frame_group(ale_frame_t *f, const char to[][ALE_ADDR_LEN], int n, const char *from, bool over);
int ale_frame_ms(const ale_frame_t *f);

/* ---- Frames, read ---- */

typedef enum {
    ALE_READ_MORE = 0,      /* it goes on */
    ALE_READ_STATION,       /* a sound: the station's address is whole, and it goes on */
    ALE_READ_DONE,          /* over: what it was is in the reader */
    ALE_READ_BROKEN         /* lost, or no frame */
} ale_read_t;

typedef struct {
    /* What it says */
    bool         called;                /* it calls somebody; else a sound, or the end of a frame */
    char         to[ALE_CALLED_MAX][ALE_ADDR_LEN];
    int          to_n;                  /* 0: nobody's address came through whole */
    bool         group;                 /* a group call */
    bool         have_from;
    char         from[ALE_ADDR_LEN];
    bool         over;                  /* TWAS */
    bool         have_report;
    ale_report_t report;
    bool         message;               /* it carries another message (a text, a command): not read here */
    /* How it came in */
    int          words;                 /* those of the frame, the lost ones too */
    int          votes;                 /* their votes that were not unanimous, 48 for a lost one */
    float        noise;                 /* noise and distortion over the whole, a word's, added up */
    int          noise_n;
    /* The reader's own */
    int          part;
    int          lost;                  /* words lost in a row */
    char         ch[ALE_ADDR_WORDS * 3 + 1];
    int          ch_words;              /* the address being read, 0 none */
    ale_pre_t    ch_pre, last;
    bool         ch_bad;
} ale_reader_t;

void ale_read_start(ale_reader_t *r);
/* The next word. votes: those that were not unanimous; noise: noise and distortion over the whole, below 0 not known */
ale_read_t ale_read_word(ale_reader_t *r, ale_word_t w, int votes, float noise);
/* The next word is due and did not come: tones was a signal there all the same */
ale_read_t ale_read_gap(ale_reader_t *r, bool tones);

/* The frame's quality: SINAD in dB (0 to 30, 31 not known) and its votes a word (0 to 30, 31 none) */
void ale_read_quality(const ale_reader_t *r, uint8_t *sinad, uint8_t *ber);

#ifdef __cplusplus
}
#endif
