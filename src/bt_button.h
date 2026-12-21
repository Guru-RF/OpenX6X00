/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - what the buttons of a Bluetooth headset do as a PTT, a step every 100 ms (screen_main.c, btn_poll_cb):
 *  from the keys taken since the last one (bt_dev_keys_take), what has the headset's mic on the air now, and the
 *  switch "PTT on play/pause" (Settings > Bluetooth > BUTTON PTT). The keys:
 *  - the call button of a headset that is hands-free: one press keys, the next lets go. No switch: it does nothing
 *    else there. A music speaker that has a mic too sends the same from its play/pause: with the switch only;
 *  - play/pause, the same with the switch on: many headsets have only that one, and it is in the way in a pocket;
 *  - the PTT button of a speaker-microphone, which it sends as two keys, one as it goes down and one as it comes up:
 *    on the air while it is held. No switch for a speaker-microphone known by its name. For any other with the switch
 *    on, and only once a short press of it was heard with both keys: on an ordinary headset the first one is its fast
 *    forward, which no second key ever ends.
 *
 *  Fail closed (#506):
 *  - a press lets go of a TX a button keyed, also with the switch off since: it can always be stopped;
 *  - the PTT button coming up lets go whatever had the headset's mic on the air, and so does its link going down while
 *    it is held;
 *  - from receive one press alone keys: several seen at once (the GUI held up for a moment, a press to key and one to
 *    let go) leave unknown which came last, and they key nothing. Nor does the PTT button down and up again by then;
 *  - a key from another device than the headset whose mic is in use does nothing (a music speaker's), and a PTT button
 *    keys nothing where it is not known whose it is;
 *  - more keys than there is room for: a button's TX lets go, and nothing is keyed.
 *  Whether the radio may key (CW, the hands-free mic, the headset muted, an app on the air, the band) screen_main.c
 *  says after it. Header only, for bt_dev.c, screen_main.c and the host test (tools/bt_button).
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

#define BT_PRESS_GAP_US     250000      /* presses closer than this: one (sent twice, or by both links) */
#define BT_PTT_STALE_US     3000000     /* the PTT button not heard down for this long with no TX: a press is a new one */
#define BT_KEYS_MAX         16          /* kept between two steps */

typedef enum {
    BT_KEY_PLAY,            /* play/pause */
    BT_KEY_CALL,            /* the call button */
    BT_KEY_PTT_DOWN,        /* a speaker-microphone's PTT button goes down */
    BT_KEY_PTT_UP,          /* ... and comes up */
    BT_KEY_PTT_GONE,        /* the link that brings it is gone */
} bt_key_t;

/* What a device is: what its buttons may do without the switch */
typedef enum {
    BT_WHO_UNKNOWN,         /* not looked at yet: as a speaker */
    BT_WHO_SPEAKER,         /* a music speaker: nothing */
    BT_WHO_HEADSET,         /* its call button keys */
    BT_WHO_SPEAKER_MIC,     /* and its PTT button */
} bt_who_t;

/* The name a speaker-microphone with a PTT button starts with: that button has two music keys of its own, and on
 * another headset they are fast forward and rewind */
#define BT_SPEAKER_MIC      "KST"

typedef struct {
    bt_key_t key;
    int64_t  us;            /* when, monotonic */
    char     addr[18];      /* whose, "AA:BB:CC:DD:EE:FF"; "" where that is not known */
    bt_who_t who;
} bt_key_event_t;

/* What has the headset's mic on the air */
typedef enum {
    BT_TX_OFF,
    BT_TX_SIDE,             /* the radio's side PTT key */
    BT_TX_PRESS,            /* a press of the headset's button: the next one lets go */
    BT_TX_HELD,             /* its PTT button, held */
} bt_tx_t;

typedef enum {
    BT_BUTTON_NONE,         /* nothing */
    BT_BUTTON_STOP,         /* let go of the headset's TX */
    BT_BUTTON_KEY,          /* key the headset's mic until the next press, where the radio may */
    BT_BUTTON_KEY_HELD,     /* key it while the PTT button is held, where the radio may */
    BT_BUTTON_UNSURE,       /* several presses at once from receive: nothing keyed */
} bt_button_act_t;

typedef struct {
    bool    held;           /* the PTT button is down */
    int64_t down_us;        /* last heard down */
    char    down[18];       /* ... whose */
    int64_t press_us;       /* the last press that counted, 0 none */
    char    pair[18];       /* the headset whose PTT button was heard down and up */
} bt_button_t;

static inline bool bt_addr_same(const char *a, const char *b) {
    return a[0] && strcasecmp(a, b) == 0;
}

/* name: "" for none; cls: its class of device, 0 for none; music: it plays music (an A2DP sink). A device that plays
 * music and calls itself a loudspeaker, portable or car audio, a set-top box, a hi-fi or a display with loudspeakers is
 * a music speaker, whatever it has beside that; anything else that is worn or held is a headset */
static inline bt_who_t bt_who(const char *name, uint32_t cls, bool music) {
    unsigned minor = cls >> 2 & 0x3f;

    if (strncmp(name, BT_SPEAKER_MIC, strlen(BT_SPEAKER_MIC)) == 0) {
        return BT_WHO_SPEAKER_MIC;
    }
    if (music && (cls >> 8 & 0x1f) == 4 && (minor == 5 || (minor >= 7 && minor <= 10) || minor == 15)) {
        return BT_WHO_SPEAKER;
    }
    return BT_WHO_HEADSET;
}

/* The n keys in ev, in turn. headset: the address of the one whose mic is in use, "" for none. lost: more came than
 * these. presses (may be NULL): how many counted, for BT_BUTTON_UNSURE's message */
static inline bt_button_act_t bt_button_step(bt_button_t *b, const bt_key_event_t *ev, int n, bool lost, bt_tx_t tx,
                                             bool enabled, const char *headset, int *presses) {
    bool by_button = tx == BT_TX_PRESS || tx == BT_TX_HELD;
    bool stop = lost && by_button;
    bool down = false;
    int  count = 0;

    for (int i = 0; i < n; i++) {
        const bt_key_event_t *e   = &ev[i];
        bool                  ptt = e->who == BT_WHO_SPEAKER_MIC || (enabled && bt_addr_same(e->addr, b->pair));

        if (e->addr[0] && headset[0] && !bt_addr_same(e->addr, headset)) {
            continue;       /* another device's */
        }
        switch (e->key) {
        case BT_KEY_PLAY:
        case BT_KEY_CALL:
            if (!enabled && !by_button && (e->key == BT_KEY_PLAY || e->who < BT_WHO_HEADSET)) {
                break;
            }
            if (!b->press_us || e->us - b->press_us >= BT_PRESS_GAP_US) {
                count++;
            }
            b->press_us = e->us;
            break;

        case BT_KEY_PTT_DOWN:
            if (!e->addr[0]) {
                break;
            }
            /* Sent twice as it goes down, and the button may have come up unheard: a new press after a while */
            if (ptt && (!b->held || (tx == BT_TX_OFF && e->us - b->down_us > BT_PTT_STALE_US))) {
                down = true;
            }
            b->held    = true;
            b->down_us = e->us;
            memcpy(b->down, e->addr, sizeof(b->down));
            break;

        case BT_KEY_PTT_UP:
            if (b->held && bt_addr_same(e->addr, b->down) && e->us - b->down_us < BT_PTT_STALE_US) {
                memcpy(b->pair, e->addr, sizeof(b->pair));
            }
            b->held = false;
            down    = false;
            stop    = stop || ptt || by_button;
            break;

        case BT_KEY_PTT_GONE:
            b->held = false;
            down    = false;
            stop    = stop || tx == BT_TX_HELD;
            break;
        }
    }
    if (lost) {
        b->held = false;    /* how it ended is among the ones lost */
    }
    if (presses) {
        *presses = count + down;
    }
    if (tx != BT_TX_OFF) {
        return stop || count ? BT_BUTTON_STOP : BT_BUTTON_NONE;
    }
    if (count + down > 1 || (count + down && lost)) {
        return BT_BUTTON_UNSURE;
    }
    return count ? BT_BUTTON_KEY : down ? BT_BUTTON_KEY_HELD : BT_BUTTON_NONE;
}

/* The headset's TX let go for another reason than its buttons (the headset gone, the safety stop): a PTT button still
 * down then keys nothing more, however often it repeats, until it goes down again */
static inline void bt_button_cut(bt_button_t *b, int64_t now_us) {
    b->down_us = now_us;
}

/* The headset's mic on the air, looked at every 100 ms (screen_main.c, mic_tick_cb): why it has to stop, if it has to */
typedef enum {
    BT_MIC_ON,
    BT_MIC_GONE,            /* the headset: its link, or its audio (#506) */
    BT_MIC_LET_GO,          /* the radio let go of the modem: the SWR protection, the band's end */
    BT_MIC_SAFETY,          /* a button keyed it too long ago */
} bt_mic_t;

static inline bt_mic_t bt_mic_step(bool gone, bool modem, bt_tx_t tx, uint32_t on_ms, uint32_t max_ms) {
    if (gone) return BT_MIC_GONE;
    if (!modem) return BT_MIC_LET_GO;
    return (tx == BT_TX_PRESS || tx == BT_TX_HELD) && on_ms >= max_ms ? BT_MIC_SAFETY : BT_MIC_ON;
}
