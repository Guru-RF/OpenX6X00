/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of what a Bluetooth headset's buttons do as a PTT (src/bt_button.h, Settings > Bluetooth >
 *  BUTTON PTT): the call button keys and unkeys with the switches on or off, play/pause does with its switch on, a
 *  speaker-microphone's PTT button keys while it is held, and any headset's fast forward keys until rewind with "PTT on
 *  fast-forward / rewind" on; a TX a button keyed can always be stopped; several presses seen at once key nothing
 *  (#506), nor do another device's keys, nor a music speaker's with the switches off; what Last press calls each key;
 *  and why the headset's mic has to leave the air by itself (the headset gone, the safety stop). See the Makefile.
 */

#include "bt_button.h"

#include <stdio.h>

#define HEADSET "AA:BB:CC:DD:EE:FF"     /* the one whose hands-free mic is in use */
#define SPEAKER "11:22:33:44:55:66"     /* another device: a music speaker */

static int checks, failed;

static void check(bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAIL %s\n", what);
    }
}

/* The GUI's side as btn_poll_cb has it: the keys since the last look, the switch, and what they make of the TX */
static struct {
    bt_button_t     b;
    bt_tx_t         tx;
    bool            on;             /* PTT on play/pause */
    bool            ffrew;          /* PTT on fast-forward / rewind */
    const char     *headset;
    int64_t         us;
    bt_key_event_t  ev[BT_KEYS_MAX];
    int             n;
    int             presses;
} w;

static void fresh(bool on) {
    memset(&w, 0, sizeof(w));
    w.on      = on;
    w.headset = HEADSET;
    w.us      = 1000000000;
}

static void after(double s) {
    w.us += (int64_t)(s * 1e6);
}

/* A key heard now, from a device that is one of bt_who_t */
static void key_of(bt_key_t k, const char *addr, bt_who_t who) {
    bt_key_event_t *e = &w.ev[w.n++];

    e->key = k;
    e->us  = w.us;
    e->who = who;
    snprintf(e->addr, sizeof(e->addr), "%s", addr);
}

/* mic: from a speaker-microphone, else from an ordinary headset */
static void key(bt_key_t k, const char *addr, bool mic) {
    key_of(k, addr, mic ? BT_WHO_SPEAKER_MIC : BT_WHO_HEADSET);
}

/* The next look; the radio may key */
static bt_button_act_t look_lost(bool lost) {
    bt_button_act_t a = bt_button_step(&w.b, w.ev, w.n, lost, w.tx, w.on, w.ffrew, w.headset, &w.presses);

    w.n = 0;
    if (a == BT_BUTTON_STOP) w.tx = BT_TX_OFF;
    if (a == BT_BUTTON_KEY) w.tx = BT_TX_PRESS;
    if (a == BT_BUTTON_KEY_HELD || a == BT_BUTTON_KEY_FFWD) w.tx = BT_TX_HELD;
    after(0.1);
    return a;
}

static bt_button_act_t look(void) {
    return look_lost(false);
}

static bt_button_act_t press(bt_key_t k, const char *addr) {
    key(k, addr, false);
    return look();
}

static bt_button_act_t mic_key(bt_key_t k) {
    key(k, HEADSET, true);
    return look();
}

/* One press keys, the next lets go, over and over */
static void toggles(bt_key_t k, const char *addr, const char *what) {
    char text[100];

    for (int i = 0; i < 5; i++) {
        snprintf(text, sizeof(text), "%s: press %d keys", what, 2 * i + 1);
        check(press(k, addr) == BT_BUTTON_KEY && w.tx == BT_TX_PRESS, text);
        after(1.0);
        check(look() == BT_BUTTON_NONE && w.tx == BT_TX_PRESS, "... and stays on the air with no press");
        after(1.0);
        snprintf(text, sizeof(text), "%s: press %d lets go", what, 2 * i + 2);
        check(press(k, addr) == BT_BUTTON_STOP && w.tx == BT_TX_OFF, text);
        after(1.0);
    }
}

static void test_presses(void) {
    /* No key: nothing, whatever the state */
    for (int tx = BT_TX_OFF; tx <= BT_TX_HELD; tx++) {
        for (int on = 0; on <= 1; on++) {
            fresh(on);
            w.tx = tx;
            check(look() == BT_BUTTON_NONE && w.tx == (bt_tx_t)tx, "no key: nothing");
        }
    }

    /* The call button: a PTT with the switch on or off */
    fresh(false);
    toggles(BT_KEY_CALL, HEADSET, "call button, switch off");
    fresh(true);
    toggles(BT_KEY_CALL, HEADSET, "call button, switch on");

    /* Play/pause: with the switch on, whether or not BlueZ's call could be told whose it was; off, nothing */
    fresh(true);
    toggles(BT_KEY_PLAY, HEADSET, "play/pause, switch on");
    fresh(true);
    toggles(BT_KEY_PLAY, "", "play/pause, switch on, not known whose");
    fresh(false);
    check(press(BT_KEY_PLAY, HEADSET) == BT_BUTTON_NONE, "play/pause, switch off: nothing");
    key(BT_KEY_PLAY, "", false);
    key(BT_KEY_PLAY, "", false);
    check(look() == BT_BUTTON_NONE, "play/pause twice, switch off: nothing");

    /* On the air through a button: any press lets go, also with the switch off since */
    fresh(false);
    w.tx = BT_TX_PRESS;
    check(press(BT_KEY_PLAY, HEADSET) == BT_BUTTON_STOP, "a button's TX, switched off since, play/pause: lets go");
    w.tx = BT_TX_HELD;
    after(1);
    check(press(BT_KEY_CALL, HEADSET) == BT_BUTTON_STOP, "the PTT button's TX, the call button: lets go");

    /* On the air through the side PTT key, with the headset's mic */
    fresh(true);
    w.tx = BT_TX_SIDE;
    check(press(BT_KEY_PLAY, HEADSET) == BT_BUTTON_STOP, "the side key's TX, play/pause, switch on: lets go, as before");
    fresh(false);
    w.tx = BT_TX_SIDE;
    check(press(BT_KEY_PLAY, HEADSET) == BT_BUTTON_NONE, "the side key's TX, play/pause, switch off: dropped, as before");
    check(press(BT_KEY_CALL, HEADSET) == BT_BUTTON_STOP, "the side key's TX, the call button: lets go");

    /* Several at once (#506) */
    fresh(true);
    key(BT_KEY_PLAY, HEADSET, false);
    after(0.4);
    key(BT_KEY_PLAY, HEADSET, false);
    check(look() == BT_BUTTON_UNSURE && w.presses == 2 && w.tx == BT_TX_OFF,
          "receive, a press to key and one to let go seen at once: nothing keyed");
    after(1);
    key(BT_KEY_CALL, HEADSET, false);
    after(0.4);
    key(BT_KEY_CALL, HEADSET, false);
    after(0.4);
    key(BT_KEY_CALL, HEADSET, false);
    check(look() == BT_BUTTON_UNSURE && w.presses == 3, "receive, three presses at once: nothing keyed");
    after(1);
    w.tx = BT_TX_PRESS;
    key(BT_KEY_CALL, HEADSET, false);
    after(0.4);
    key(BT_KEY_CALL, HEADSET, false);
    check(look() == BT_BUTTON_STOP, "on the air, two presses at once: lets go, not keyed again");

    /* One press that comes twice, by either link or both: one, also over two looks */
    fresh(true);
    key(BT_KEY_CALL, HEADSET, false);
    after(0.05);
    key(BT_KEY_PLAY, "", false);
    check(look() == BT_BUTTON_KEY, "one press by both links: one");
    check(press(BT_KEY_CALL, HEADSET) == BT_BUTTON_NONE && w.tx == BT_TX_PRESS, "... its echo in the next look: none");
    after(0.5);
    check(press(BT_KEY_CALL, HEADSET) == BT_BUTTON_STOP, "... and the next press lets go");
    check(press(BT_KEY_PLAY, "") == BT_BUTTON_NONE && w.tx == BT_TX_OFF, "... whose echo keys nothing");
    fresh(false);
    key(BT_KEY_PLAY, "", false);
    after(0.05);
    key(BT_KEY_CALL, HEADSET, false);
    check(look() == BT_BUTTON_KEY, "switch off, play/pause first and the call button after it: the call button keys");
}

static void test_ptt(void) {
    /* A speaker-microphone's PTT button: on the air while it is held, however often it says so, the switch off */
    fresh(false);
    for (int i = 0; i < 3; i++) {
        check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_KEY_HELD && w.tx == BT_TX_HELD, "PTT button down: keys");
        after(0.2);
        check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_NONE && w.tx == BT_TX_HELD, "... down again while held: nothing");
        after(20);
        check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_NONE && w.tx == BT_TX_HELD, "... and again 20 s on: nothing");
        check(mic_key(BT_KEY_PTT_UP) == BT_BUTTON_STOP && w.tx == BT_TX_OFF, "... up: lets go");
        after(0.3);
    }

    /* Down and up before the GUI looked: nothing keyed */
    key(BT_KEY_PTT_DOWN, HEADSET, true);
    key(BT_KEY_PTT_DOWN, HEADSET, true);
    key(BT_KEY_PTT_UP, HEADSET, true);
    check(look() == BT_BUTTON_NONE && w.tx == BT_TX_OFF, "PTT button down and up in one look: nothing keyed");
    key(BT_KEY_PTT_DOWN, HEADSET, true);
    key(BT_KEY_PTT_UP, HEADSET, true);
    key(BT_KEY_PTT_DOWN, HEADSET, true);
    check(look() == BT_BUTTON_KEY_HELD, "... and down again by then: keys, it is held");
    check(mic_key(BT_KEY_PTT_UP) == BT_BUTTON_STOP, "... until it comes up");
    key(BT_KEY_PTT_DOWN, HEADSET, true);
    key(BT_KEY_CALL, HEADSET, true);
    check(look() == BT_BUTTON_UNSURE && w.presses == 2, "PTT button and call button at once: nothing keyed");
    mic_key(BT_KEY_PTT_UP);

    /* On the air already: down adds nothing, up lets go whatever keyed it */
    for (int tx = BT_TX_SIDE; tx <= BT_TX_PRESS; tx++) {
        w.tx = tx;
        check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_NONE && w.tx == (bt_tx_t)tx, "on the air, PTT button down: nothing");
        check(mic_key(BT_KEY_PTT_UP) == BT_BUTTON_STOP, "... up: lets go");
    }

    /* Its link gone while it is held: lets go. A TX a press keyed does not need that link */
    mic_key(BT_KEY_PTT_DOWN);
    check(mic_key(BT_KEY_PTT_GONE) == BT_BUTTON_STOP, "held, its link gone: lets go");
    mic_key(BT_KEY_PTT_DOWN);
    check(press(BT_KEY_PTT_GONE, "") == BT_BUTTON_STOP, "held, nobody to hear it any more: lets go");
    w.tx = BT_TX_PRESS;
    check(mic_key(BT_KEY_PTT_GONE) == BT_BUTTON_NONE, "a press's TX, that link gone: goes on");
    w.tx = BT_TX_SIDE;
    check(mic_key(BT_KEY_PTT_GONE) == BT_BUTTON_NONE, "the side key's TX, that link gone: goes on");

    /* Let go by the safety stop or a lost link, the button still down: no repeat keys again, a new press does */
    fresh(false);
    mic_key(BT_KEY_PTT_DOWN);
    after(180);
    w.tx = BT_TX_OFF;
    bt_button_cut(&w.b, w.us);
    for (int i = 0; i < 10; i++) {
        after(2);
        check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_NONE && w.tx == BT_TX_OFF, "cut off, still held, repeating: nothing");
    }
    check(mic_key(BT_KEY_PTT_UP) == BT_BUTTON_NONE, "... up: nothing more to let go");
    check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_KEY_HELD, "... down again: keys");
    w.tx = BT_TX_OFF;
    bt_button_cut(&w.b, w.us);
    after(4);
    check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_KEY_HELD, "cut off, its coming up never heard: the next press keys");

    /* Its coming up never heard and still on the air: pressed again and let go, it stops */
    after(10);
    check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_NONE && w.tx == BT_TX_HELD, "on the air, down again: nothing");
    check(mic_key(BT_KEY_PTT_UP) == BT_BUTTON_STOP, "... up: lets go");
}

/* The same two keys from a headset not known by its name: "PTT on fast-forward / rewind" */
static void test_ffrew(void) {
    /* Both switches off: they never key */
    fresh(false);
    for (int i = 0; i < 3; i++) {
        check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_NONE && w.tx == BT_TX_OFF,
              "switches off, fast forward: nothing");
        after(0.5);
        check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_NONE, "... rewind: nothing");
        after(1);
    }

    /* The play/pause switch has no say in them: a short press heard whole makes no PTT button of them */
    fresh(true);
    for (int i = 0; i < 3; i++) {
        check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_NONE && w.tx == BT_TX_OFF,
              "play/pause's switch, fast forward: nothing");
        after(0.5);
        check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_NONE, "... rewind: nothing");
        after(1);
    }
    for (int i = 0; i < 6; i++) {
        check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_NONE && w.tx == BT_TX_OFF,
              "... fast forward alone: never keys");
        after(5);
    }

    /* Their switch on: fast forward keys until rewind, however often it comes and however long; then over again */
    fresh(false);
    w.ffrew = true;
    for (int i = 0; i < 3; i++) {
        after(1);
        check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD && w.tx == BT_TX_HELD,
              "switch on, fast forward: keys");
        after(0.3);
        check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_NONE && w.tx == BT_TX_HELD, "... again: goes on");
        after(30);
        check(look() == BT_BUTTON_NONE && w.tx == BT_TX_HELD, "... 30 s on with no key: goes on");
        check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_STOP && w.tx == BT_TX_OFF, "... rewind: lets go");
        check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_NONE, "... rewind again: nothing more");
    }
    w.ffrew = false;
    after(1);
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_NONE, "switched off again: nothing");
    press(BT_KEY_PTT_UP, HEADSET);

    /* Switched off while fast forward has it on the air: rewind, or any press, still lets go */
    fresh(false);
    w.ffrew = true;
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD, "on the air by fast forward");
    w.ffrew = false;
    after(1);
    check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_STOP, "... switched off since, rewind: lets go");
    w.ffrew = true;
    after(1);
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD, "on the air by fast forward again");
    w.ffrew = false;
    after(1);
    check(press(BT_KEY_PLAY, HEADSET) == BT_BUTTON_STOP, "... switched off since, play/pause: lets go");

    /* A music speaker's, or a device not looked at yet: only with their switch, whatever play/pause's is */
    for (int who = BT_WHO_UNKNOWN; who <= BT_WHO_SPEAKER; who++) {
        fresh(true);
        key_of(BT_KEY_PTT_DOWN, HEADSET, who);
        check(look() == BT_BUTTON_NONE && w.tx == BT_TX_OFF, "a music speaker's fast forward, its switch off: nothing");
        after(0.5);
        key_of(BT_KEY_PTT_UP, HEADSET, who);
        check(look() == BT_BUTTON_NONE, "... rewind: nothing");
        w.ffrew = true;
        after(1);
        key_of(BT_KEY_PTT_DOWN, HEADSET, who);
        check(look() == BT_BUTTON_KEY_FFWD, "... its switch on: keys");
        after(1);
        key_of(BT_KEY_PTT_UP, HEADSET, who);
        check(look() == BT_BUTTON_STOP, "... rewind lets go");
    }

    /* A speaker-microphone known by its name: its PTT button, the switch on or not */
    fresh(false);
    w.ffrew = true;
    check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_KEY_HELD, "a speaker-microphone, the switch on: its PTT button, held");
    check(mic_key(BT_KEY_PTT_UP) == BT_BUTTON_STOP, "... up: lets go");

    /* Rewind with the switch on lets go of whatever keyed the headset's mic; with it off, of a button's only */
    fresh(false);
    w.tx = BT_TX_SIDE;
    check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_NONE, "the side key's TX, an ordinary headset's rewind: goes on");
    w.tx = BT_TX_PRESS;
    check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_STOP, "a button's TX, rewind: lets go");
    w.ffrew = true;
    w.tx    = BT_TX_SIDE;
    check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_STOP, "the side key's TX, rewind with the switch on: lets go");

    /* Fail closed as the PTT button is: not known whose, both at once, its link gone, keys lost */
    fresh(false);
    w.ffrew = true;
    key(BT_KEY_PTT_DOWN, "", false);
    check(look() == BT_BUTTON_NONE, "fast forward, not known whose: keys nothing");
    after(4);
    key(BT_KEY_PTT_DOWN, HEADSET, false);
    key(BT_KEY_PTT_UP, HEADSET, false);
    check(look() == BT_BUTTON_NONE && w.tx == BT_TX_OFF, "fast forward and rewind in one look: nothing keyed");
    after(1);
    key(BT_KEY_PTT_DOWN, HEADSET, false);
    key(BT_KEY_CALL, HEADSET, false);
    check(look() == BT_BUTTON_UNSURE && w.presses == 2, "fast forward and the call button at once: nothing keyed");
    press(BT_KEY_PTT_UP, HEADSET);
    after(1);
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD, "on the air by fast forward");
    check(press(BT_KEY_PTT_GONE, HEADSET) == BT_BUTTON_STOP, "... the link that brings rewind gone: lets go");
    after(1);
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD, "on the air by fast forward again");
    check(look_lost(true) == BT_BUTTON_STOP, "... keys lost: lets go");

    /* Let go by the safety stop: fast forward again at once keys nothing, a while later or after rewind it does */
    fresh(false);
    w.ffrew = true;
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD, "on the air by fast forward");
    after(120);
    w.tx = BT_TX_OFF;
    bt_button_cut(&w.b, w.us);
    after(1);
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_NONE, "the safety stop, fast forward a second later: nothing");
    after(4);
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD, "... 4 s later: a new press, keys");
    check(press(BT_KEY_PTT_UP, HEADSET) == BT_BUTTON_STOP, "... rewind lets go");
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD, "... and fast forward after rewind keys at once");
}

/* What Settings > Bluetooth > Last press calls each key, as the headset sent it: a speaker-microphone's PTT button
 * going down is rewind, as another headset's rewind is */
static void test_names(void) {
    check(strcmp(bt_heard_name(BT_HEARD_PLAY), "play/pause") == 0, "Last press: play/pause");
    check(strcmp(bt_heard_name(BT_HEARD_CALL), "call button") == 0, "Last press: the call button");
    check(strcmp(bt_heard_name(BT_HEARD_FORWARD), "fast-forward") == 0, "Last press: fast-forward");
    check(strcmp(bt_heard_name(BT_HEARD_REWIND), "rewind") == 0, "Last press: rewind");
    check(bt_heard_name(BT_HEARD_NONE)[0] == '\0', "a key let go, or a link gone, is no press");
}

/* Keys that are not the headset's */
static void test_whose(void) {
    static const bt_key_t all[] = {BT_KEY_PLAY, BT_KEY_CALL, BT_KEY_PTT_DOWN, BT_KEY_PTT_UP, BT_KEY_PTT_GONE};

    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        for (int tx = BT_TX_OFF; tx <= BT_TX_HELD; tx++) {
            for (int ffrew = 0; ffrew <= 1; ffrew++) {
                fresh(true);
                w.ffrew = ffrew;
                w.tx    = tx;
                key(all[i], SPEAKER, all[i] >= BT_KEY_PTT_DOWN);
                check(look() == BT_BUTTON_NONE && w.tx == (bt_tx_t)tx,
                      "another device's key: nothing, on the air or not");
            }
        }
    }
    fresh(true);
    key(BT_KEY_PLAY, SPEAKER, false);
    after(0.4);
    key(BT_KEY_CALL, HEADSET, false);
    check(look() == BT_BUTTON_KEY, "a music speaker's key beside the headset's: the headset's alone counts");

    fresh(true);
    key(BT_KEY_PTT_DOWN, "", false);
    check(look() == BT_BUTTON_NONE, "a PTT button, not known whose: keys nothing");
    w.tx = BT_TX_HELD;
    check(press(BT_KEY_PTT_UP, "") == BT_BUTTON_STOP, "... coming up: lets go of a button's TX");
    w.tx = BT_TX_SIDE;
    check(press(BT_KEY_PTT_UP, "") == BT_BUTTON_NONE, "... not of the side key's");

    /* An address is the same in small letters */
    fresh(false);
    check(press(BT_KEY_CALL, "aa:bb:cc:dd:ee:ff") == BT_BUTTON_KEY, "an address in small letters: the same headset");

    /* No hands-free mic: a press asks for the TX all the same, so that the GUI says what is missing */
    fresh(true);
    w.headset = "";
    check(press(BT_KEY_PLAY, "") == BT_BUTTON_KEY, "no hands-free mic, play/pause: the GUI says so");
    fresh(false);
    w.headset = "";
    check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_KEY_HELD, "no hands-free mic, the PTT button: the GUI says so");
    fresh(false);
    w.ffrew   = true;
    w.headset = "";
    check(press(BT_KEY_PTT_DOWN, HEADSET) == BT_BUTTON_KEY_FFWD,
          "no hands-free mic, fast forward, its switch on: the same");
}

/* A music speaker with a mic of its own, hands-free on the dongle: its one button hangs up the call it was told of. And a
 * device not looked at yet: as one */
static void test_speaker(void) {
    for (int who = BT_WHO_UNKNOWN; who <= BT_WHO_SPEAKER; who++) {
        fresh(false);
        for (int i = 0; i < 3; i++) {
            key_of(BT_KEY_CALL, HEADSET, who);
            check(look() == BT_BUTTON_NONE && w.tx == BT_TX_OFF, "a music speaker's call button, switch off: nothing");
            after(1);
        }
        w.tx = BT_TX_SIDE;
        key_of(BT_KEY_CALL, HEADSET, who);
        check(look() == BT_BUTTON_NONE && w.tx == BT_TX_SIDE, "... the side key's TX goes on");
        w.tx = BT_TX_PRESS;
        after(1);
        key_of(BT_KEY_CALL, HEADSET, who);
        check(look() == BT_BUTTON_STOP, "... a button's TX, switched off since: lets go");
        w.on = true;
        after(1);
        key_of(BT_KEY_CALL, HEADSET, who);
        check(look() == BT_BUTTON_KEY, "a music speaker's call button, switch on: keys, as its play/pause");
        after(1);
        key_of(BT_KEY_CALL, HEADSET, who);
        check(look() == BT_BUTTON_STOP, "... the next lets go");
    }

    /* Which is which. The class: major audio/video, minor 1 headset, 2 hands-free, 5 loudspeaker, 6 headphones, ... */
    static const struct {
        uint32_t cls;
        bt_who_t who;
        const char *what;
    } c[] = {
        {0x240404, BT_WHO_HEADSET, "a headset"},           {0x240408, BT_WHO_HEADSET, "a hands-free unit"},
        {0x240410, BT_WHO_HEADSET, "a microphone"},        {0x240414, BT_WHO_SPEAKER, "a loudspeaker"},
        {0x240418, BT_WHO_HEADSET, "headphones"},          {0x24041c, BT_WHO_SPEAKER, "portable audio"},
        {0x240420, BT_WHO_SPEAKER, "car audio"},           {0x240424, BT_WHO_SPEAKER, "a set-top box"},
        {0x240428, BT_WHO_SPEAKER, "a hi-fi"},             {0x24042c, BT_WHO_HEADSET, "a video recorder"},
        {0x24043c, BT_WHO_SPEAKER, "a display with loudspeakers"},
        {0x240400, BT_WHO_HEADSET, "audio, not said what"}, {0, BT_WHO_HEADSET, "no class"},
        {0x5a020c, BT_WHO_HEADSET, "a phone's class"},     {0x000514, BT_WHO_HEADSET, "minor 5 of another major"},
    };
    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
        check(bt_who("Name", c[i].cls, true) == c[i].who, c[i].what);
        check(bt_who("Name", c[i].cls, false) == BT_WHO_HEADSET, "one that plays no music: a headset, whatever its class");
        check(bt_who("KST_vHMIC010", c[i].cls, true) == BT_WHO_SPEAKER_MIC, "a speaker-microphone by its name");
    }
    check(bt_who("", 0, true) == BT_WHO_HEADSET, "no name: a headset");
    check(bt_who("KS", 0, true) == BT_WHO_HEADSET && bt_who("My KST", 0, true) == BT_WHO_HEADSET,
          "the name has to start with it");
}

/* More keys than there is room for */
static void test_lost(void) {
    fresh(true);
    check(look_lost(true) == BT_BUTTON_NONE, "receive, keys lost: nothing");
    key(BT_KEY_CALL, HEADSET, false);
    check(look_lost(true) == BT_BUTTON_UNSURE && w.tx == BT_TX_OFF, "receive, a press and keys lost: nothing keyed");
    after(1);
    key(BT_KEY_PTT_DOWN, HEADSET, true);
    check(look_lost(true) == BT_BUTTON_UNSURE && w.tx == BT_TX_OFF, "receive, PTT button and keys lost: nothing keyed");
    after(0.2);
    check(mic_key(BT_KEY_PTT_DOWN) == BT_BUTTON_KEY_HELD, "... down once more: keys");
    check(look_lost(true) == BT_BUTTON_STOP, "the PTT button's TX, keys lost: lets go");
    w.tx = BT_TX_PRESS;
    check(look_lost(true) == BT_BUTTON_STOP, "a press's TX, keys lost: lets go");
    w.tx = BT_TX_SIDE;
    check(look_lost(true) == BT_BUTTON_NONE, "the side key's TX, keys lost: goes on, its key lets go");
}

/* Why the headset's mic leaves the air by itself */
static void test_mic(void) {
    const uint32_t max = 180000;

    for (int tx = BT_TX_SIDE; tx <= BT_TX_HELD; tx++) {
        check(bt_mic_step(false, true, tx, 0, max) == BT_MIC_ON, "the headset there: goes on");
        check(bt_mic_step(true, true, tx, 0, max) == BT_MIC_GONE, "the headset gone: off, whatever keyed it");
        check(bt_mic_step(true, false, tx, max, max) == BT_MIC_GONE, "... and that is what is said");
        check(bt_mic_step(false, false, tx, 0, max) == BT_MIC_LET_GO, "the modem let go: off");
        check(bt_mic_step(false, true, tx, max - 1, max) == BT_MIC_ON, "just before the safety stop: goes on");
        check(bt_mic_step(false, true, tx, max, max) == (tx == BT_TX_SIDE ? BT_MIC_ON : BT_MIC_SAFETY),
              "the safety stop: off for a button's, the side key's has none");
    }
}

int main(void) {
    test_presses();
    test_ptt();
    test_ffrew();
    test_names();
    test_whose();
    test_speaker();
    test_lost();
    test_mic();
    printf("bt_button: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
