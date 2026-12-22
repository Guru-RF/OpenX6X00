/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of a speaker-microphone on a USB Bluetooth dongle (#526), from what BlueZ, PulseAudio and the
 *  kernel say to the transmitter: its call button keys its mic and the next press unkeys, its PTT button (rewind
 *  pressed and let go, the two packets an X6200's monitor showed) keys while it is held, not while it says that it is
 *  muted; with "PTT on fast-forward / rewind" any other headset's fast forward keys until rewind; gone while it is on
 *  the air, whichever way, the radio lets go at once (#506); a music speaker's keys do nothing with the switches off;
 *  on the radio's own Bluetooth, or an adapter that cannot be told, there is no mic. The real bt_dev.c, audio.c and
 *  audio_owner.c, and screen_main.c's PTT functions as they are; see the Makefile for what is stood in for. No radio,
 *  no Bluetooth of the PC's, no PulseAudio.
 */

#include "headset_fakes.h"

#include "audio.h"
#include "bt_avkey.h"
#include "bt_dev.h"
#include "btaudio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define A2DP  "0000110b"
#define AVRCP "0000110e"

static int  checks, failed;
static char where[80];      /* the part of the test, for a failure's line */

static void check_(bool ok, const char *what, int line) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAIL %s (%s, line %d; on the screen: \"%s\")\n", what, where, line, scr.said);
    }
}
#define check(ok, what) check_(ok, what, __LINE__)

/* What the GUI does every 100 ms. The headset known to be gone before one: off the air after it */
static void gui(void) {
    bool gone = screen_keyed_by() != NOTHING && (bt_dev_link_lost() || audio_mic_bt_lost());

    screen_step();
    if (gone) check(!scr.modem && screen_keyed_by() == NOTHING, "the headset gone: off the air at the next look");
}

/* Up to 3 s for it to come true */
#define until(cond) ({                                                                  \
    bool ok_ = (cond);                                                                  \
    for (int i_ = 0; i_ < 3000 && !ok_; i_++) { usleep(1000); gui(); ok_ = (cond); }    \
    ok_;                                                                                \
})

/* All that was sent dealt with, and what the GUI's side asked in turn: whatever was to come of it has */
static void quiet(void) {
    for (int i = 0; i < 8; i++) {
        bus_settle();
        gui();
        usleep(1000);
    }
}

static void adapters(const char *list) {
    FILE *f = fopen(BOARD_DATA "/bt_adapters.txt", "w");

    if (!f) exit(1);
    fputs(list, f);
    fclose(f);
}

/* How often the log has it */
static int logged_n(const char *what) {
    static char all[65536];
    FILE       *f = fopen("/tmp/bt_pair.log", "r");     /* the test's own (bluez_fake.c) */
    size_t      n = f ? fread(all, 1, sizeof(all) - 1, f) : 0;
    int         times = 0;

    if (f) fclose(f);
    all[n] = '\0';
    for (const char *p = all; (p = strstr(p, what)) != NULL; p++) times++;
    return times;
}

static bool logged(const char *what) {
    return logged_n(what) > 0;
}

/* btaudio-ctl's part: the headset on the hands-free profile, its mic named in the file */
static void hands_free(int dev) {
    char src[80];

    snprintf(src, sizeof(src), "bluez_source.%s.handsfree_head_unit", dev_addr[dev]);
    for (char *p = src; *p; p++) {
        if (*p == ':') *p = '_';
    }
    pulse_source(dev, true);
    mic_state_write(src);
}

static void wear(int dev) {
    hands_free(dev);
    bluez_connected(dev, true);
    bluez_control(dev, true);
    quiet();
}

static void take_off(int dev) {
    bluez_connected(dev, false);
    pulse_source(dev, false);
    mic_state_write("");
    quiet();
}

/* A press, a second after what came before it */
static void call(int dev) {
    bus_settle();
    clock_skip(1);
    pulse_button(dev, "AT+CHUP");
}

static void fresh(const char *part, bool button_ptt) {
    snprintf(where, sizeof(where), "%s", part);
    scr              = (screen_t){.said = ""};
    set.button_ptt   = button_ptt;
    set.button_ffrew = 0;
    bt_dev_ffrew_set(false);        /* as the GUI's next look passes it on */
    clock_skip(5);
}

static bool on_the_headset(int dev) {
    char addr[18];

    snprintf(addr, sizeof(addr), "%s", dev_addr[dev]);
    for (char *p = addr; *p; p++) {
        if (*p == ':') *p = '_';
    }
    return strstr(pulse_recording(), addr) != NULL;
}

/* ---- The adapter ---- */

static void test_adapter(void) {
    char src[128], name[16];
    bool dongle;

    /* The dongle beside the radio's own (main() starts so): in use, the headset's mic is one */
    fresh("adapter", false);
    check(bt_adapter_sys(name, sizeof(name), &dongle) && dongle && strcmp(name, "hci1") == 0, "a dongle: in use");
    check(btaudio_mic_source(src, sizeof(src)) && strstr(src, "AA_BB_CC_DD_EE_01"), "... the headset's mic is there");
    check(!bt_adapter_untold(), "... and it can be told");
    check(until(air_open()), "... its remote control keys are read");

    /* Without one: the radio's own chip, or an adapter that could be it. No mic, whatever btaudio-ctl's file still says,
     * and so no key; no remote control keys read either */
    static const struct {
        const char *list, *what;
        bool        untold;
    } none[] = {
        {"hci0 own\n", "the radio's own", false},
        {"hci0 unknown\n", "an adapter that cannot be told from it", true},
        {"hci0 own\nhci1 unknown\n", "it beside the radio's own", true},
        {"hci0 own\nhci1 own\n", "a dongle that counts as the radio's own", true},
        {"", "no adapter", false},
    };
    for (size_t i = 0; i < sizeof(none) / sizeof(none[0]); i++) {
        fresh(none[i].what, true);
        adapters(none[i].list);
        check(!bt_adapter_sys(NULL, 0, &dongle) || !dongle, "not a dongle");
        check(!btaudio_mic_source(src, sizeof(src)), "no hands-free mic");
        check(bt_adapter_untold() == none[i].untold, "Settings says that it is not recognised, or not");
        call(MIC);
        check(until(strstr(scr.said, "no hands-free mic")), "the call button: says why it does not key");
        check(!scr.keyed && !pulse_recording()[0], "... and does not");
        check(screen_side_key(true) && scr.ptt && !scr.modem, "the side PTT key: the radio's own mic, as ever");
        screen_side_key(false);
        check(!scr.ptt, "... let go");
        bluez_stop();       /* it comes back: looked at right away, not only at the next 5 s */
        bluez_start();
        check(until(!air_open()), "the remote control keys are not read");
    }
    /* With the setting off a dongle is not used at all */
    fresh("USB dongle off", true);
    adapters("hci0 own\nhci1 dongle\n");
    bt_dev_dongle_set(false);
    check(bt_adapter_sys(name, sizeof(name), &dongle) && !dongle && strcmp(name, "hci0") == 0, "the radio's own in use");
    check(!btaudio_mic_source(src, sizeof(src)), "no hands-free mic");
    bt_dev_dongle_set(true);
    bluez_stop();
    bluez_start();
    check(until(air_open()), "on again: the remote control keys are read");
}

/* ---- The call button and the radio's own PTT ---- */

static void test_call_button(void) {
    bt_heard_t heard;
    char       addr[18];

    for (int on = 0; on <= 1; on++) {
        fresh(on ? "call button, switch on" : "call button, switch off", on);
        check(bt_dev_mic(addr, sizeof(addr)) && strcmp(addr, dev_addr[MIC]) == 0, "the speaker-microphone is the mic");
        for (int i = 0; i < 3; i++) {
            call(MIC);
            check(until(scr.modem) && screen_keyed_by() == PRESS, "a press keys");
            check(on_the_headset(MIC), "... its own mic is the one recorded");
            check(!scr.ptt, "... the radio's own PTT, and so its mic, is not in it");
            check(strcmp(scr.said, "TX: MIC BT") == 0, "... the screen says so");
            quiet();
            check(scr.modem, "... and it stays on the air");
            call(MIC);
            check(until(!scr.modem) && screen_keyed_by() == NOTHING, "the next press unkeys");
            check(!pulse_recording()[0], "... and its mic is let go");
        }
    }
    check(bt_dev_button_last(&heard) && heard == BT_HEARD_CALL, "Settings > Last press: the call button");

    /* Answered instead of hung up: the same button */
    clock_skip(1);
    pulse_button(MIC, "ATA");
    check(until(scr.modem), "ATA: keys too");
    call(MIC);
    check(until(!scr.modem), "... and unkeys");

    /* The side PTT key as it was: while it is held, the headset's mic; the call button beside it */
    fresh("side PTT key", false);
    check(screen_side_key(true) && scr.modem && !scr.ptt && screen_keyed_by() == SIDE, "down: the headset's mic");
    check(on_the_headset(MIC), "... is recorded");
    quiet();
    check(scr.modem, "... while it is held");
    screen_side_key(false);
    check(!scr.modem && !pulse_recording()[0], "up: off");
    screen_side_key(true);
    call(MIC);
    check(until(!scr.modem), "held, and the call button: off");
    screen_side_key(false);
    quiet();
    check(!scr.modem && scr.keyed == 2, "... let go: stays off");
    take_off(MIC);
    fresh("side PTT key, no headset", false);
    check(screen_side_key(true) && scr.ptt && !scr.modem, "no headset: the radio's own mic, as ever");
    screen_side_key(false);
    check(!scr.ptt, "... let go");
    wear(MIC);

    /* Two presses before the GUI looked: which came last is not known */
    fresh("two presses at once", false);
    call(MIC);
    call(MIC);
    bus_settle();
    quiet();
    check(strstr(scr.said, "2 presses at once") && !scr.keyed, "nothing keyed");
}

/* ---- Muted ---- */

static void test_muted(void) {
    fresh("muted", false);
    pulse_volume(0);
    call(MIC);
    check(until(strstr(scr.said, "mic is muted")) && !scr.keyed, "the call button does not key");
    clock_skip(1);
    air_press(MIC, BT_AVKEY_REWIND);
    scr.said[0] = '\0';
    check(until(strstr(scr.said, "mic is muted")) && !scr.keyed, "nor does the PTT button");
    air_let_go(MIC, BT_AVKEY_REWIND);
    quiet();
    pulse_volume(7);
    call(MIC);
    check(until(scr.modem), "not muted any more, however soft: keys");
    pulse_volume(0);
    quiet();
    call(MIC);
    check(until(!scr.modem), "muted on the air: the press still unkeys");
    check(screen_side_key(true) && scr.modem, "muted, the side PTT key: as before");
    screen_side_key(false);
    pulse_volume(100);

    fresh("PulseAudio silent", false);
    check(!audio_mic_bt_muted(pulse_recording()), "no such source: not muted, and no wait");
    pulse_deaf = true;
    check(!audio_mic_bt_muted("bluez_source.AA_BB_CC_DD_EE_01.handsfree_head_unit"), "no answer: the wait has an end");
    pulse_deaf = false;
}

/* ---- The headset gone while it is on the air ---- */

static void drop_link(void) {
    bluez_connected(MIC, false);
}

static void drop_device(void) {
    bluez_removed(MIC);
}

static void drop_bluetoothd(void) {
    bluez_stop();
}

static void drop_source(void) {
    pulse_source(MIC, false);
}

static void test_drop(void) {
    static const struct {
        const char *what;
        void (*drop)(void);
    } ways[] = {
        {"out of reach or switched off (BlueZ: no longer connected)", drop_link},
        {"the dongle pulled (BlueZ: the device is gone)", drop_device},
        {"bluetoothd gone", drop_bluetoothd},
        {"its source gone (PulseAudio)", drop_source},
        {"its audio link closed (PulseAudio: suspended)", pulse_suspend},
    };

    for (size_t i = 0; i < sizeof(ways) / sizeof(ways[0]); i++) {
        for (keyed_by_t by = SIDE; by <= HELD; by++) {
            int64_t t;

            fresh(ways[i].what, false);
            if (by == SIDE) {
                screen_side_key(true);
            } else if (by == PRESS) {
                call(MIC);
            } else {
                air_press(MIC, BT_AVKEY_REWIND);
            }
            check(until(scr.modem) && screen_keyed_by() == by, "on the air");
            quiet();
            t = clock_us();
            ways[i].drop();
            check(until(!scr.modem), "off the air");
            check(scr.off_us - t < 500000, "... at once");
            check(!scr.ptt, "... not on the radio's own mic instead");
            check(!pulse_recording()[0], "... the mic let go");
            check(strstr(scr.said, "the headset is gone"), "... and the screen says why");
            /* It comes back, the button still held as it may be: silent until the next press */
            if (i == 2) bluez_start();
            wear(MIC);
            if (by == HELD) air_press(MIC, BT_AVKEY_REWIND);
            quiet();
            check(!scr.modem && scr.keyed == 1, "back again: not keyed by itself");
            if (by == HELD) air_let_go(MIC, BT_AVKEY_REWIND);
            if (by == SIDE) screen_side_key(false);
            quiet();
            call(MIC);
            check(until(scr.modem), "... the next press keys");
            call(MIC);
            check(until(!scr.modem), "... and unkeys");
        }
    }

    /* A press and the link's end before the GUI looked: whatever it makes of the press, it is not on the air after it */
    fresh("pressed as it goes", false);
    call(MIC);
    check(until(scr.modem), "on the air");
    call(MIC);
    bluez_connected(MIC, false);
    bus_settle();
    check(until(!scr.modem), "off");
    quiet();
    check(!scr.modem && scr.keyed == 1, "... and it stays off");
    wear(MIC);

    /* Another device's end is not the headset's */
    fresh("another device goes", false);
    bluez_connected(SPEAKER, true);
    call(MIC);
    check(until(scr.modem), "on the air");
    bluez_connected(SPEAKER, false);
    bluez_removed(SPEAKER);
    quiet();
    check(scr.modem, "a music speaker gone: goes on");
    call(MIC);
    check(until(!scr.modem), "off");
}

/* ---- The PTT button ---- */

/* A speaker-microphone's: rewind pressed as it goes down, let go as it comes up */
static void test_ptt_button(void) {
    bt_heard_t heard;

    fresh("PTT button", false);
    for (int i = 0; i < 3; i++) {
        air_press(MIC, BT_AVKEY_REWIND);
        check(until(scr.modem) && screen_keyed_by() == HELD, "down: keys");
        check(on_the_headset(MIC) && !scr.ptt, "... its own mic");
        check(!screen_rewind_hint(), "... the banner says: let go to stop");
        check(bt_dev_button_last(&heard) && heard == BT_HEARD_REWIND, "... Settings > Last press: rewind");
        clock_skip(0.5);
        air_press(MIC, BT_AVKEY_REWIND);
        quiet();
        check(scr.modem && scr.keyed == i + 1, "... down again while it is held: goes on");
        air_let_go(MIC, BT_AVKEY_REWIND);
        check(until(!scr.modem), "up: off");
        clock_skip(1);
    }
    check(bt_dev_button_last(&heard) && heard == BT_HEARD_REWIND, "Settings > Last press: rewind, let go or not");

    /* PTT on fast-forward / rewind on as well: the same */
    fresh("PTT button, fast-forward / rewind on", false);
    set.button_ffrew = 1;
    air_press(MIC, BT_AVKEY_REWIND);
    check(until(scr.modem) && screen_keyed_by() == HELD && !screen_rewind_hint(), "down: keys, let go to stop");
    air_let_go(MIC, BT_AVKEY_REWIND);
    check(until(!scr.modem), "up: off");

    /* Its fast forward, which it does not send: shown, and it keys nothing, the switch on or off */
    for (int on = 0; on <= 1; on++) {
        fresh(on ? "PTT button's fast forward, switch on" : "PTT button's fast forward, switch off", false);
        set.button_ffrew = on;
        clock_skip(1);
        air_key(MIC, BT_AVKEY_FORWARD);
        quiet();
        check(!scr.keyed && !scr.said[0], "fast forward: nothing");
        check(bt_dev_button_last(&heard) && heard == BT_HEARD_FORWARD, "... Last press shows it");
    }

    /* The link that brings it goes while it is held; the kernel ends the monitor */
    fresh("PTT button, its link", false);
    air_press(MIC, BT_AVKEY_REWIND);
    check(until(scr.modem), "down: keys");
    bluez_control(MIC, false);
    check(until(!scr.modem), "its remote control link gone: off");
    bluez_control(MIC, true);
    air_let_go(MIC, BT_AVKEY_REWIND);
    clock_skip(1);
    quiet();
    air_press(MIC, BT_AVKEY_REWIND);
    check(until(scr.modem), "there again: keys");
    air_close();
    check(until(!scr.modem), "the monitor gone: off");
    check(!air_open(), "... it is");
    bluez_stop();
    bluez_start();
    wear(MIC);
    check(until(air_open()), "... and opened again");
    call(MIC);
    check(until(scr.modem), "a press keys");
    bluez_control(MIC, false);
    quiet();
    check(scr.modem, "its remote control link gone: a press's TX goes on");
    call(MIC);
    check(until(!scr.modem), "off");
    bluez_control(MIC, true);

    /* What is not a key, or not from the dongle in use */
    fresh("other packets", true);
    static const uint8_t good[BT_AVKEY_LEN] = {5, 0, 1, 0, 16, 0, 0x40, 0x20, 12, 0, 8, 0, 0x41, 0, 0x10, 0x11, 0x0e,
                                               0x00, 0x48, 0x7c, BT_AVKEY_REWIND, 0};
    static const struct {
        int     at;
        uint8_t is;
        const char *what;
    } other[] = {
        {0, 4, "a packet sent"},                {2, 2, "another adapter's"},      {4, 17, "another length"},
        {7, 0x10, "a packet's later part"},     {8, 13, "another HCI length"},    {10, 9, "another L2CAP length"},
        {14, 0x12, "an answer"},                {14, 0x14, "the first of several"}, {16, 0x0f, "another profile"},
        {17, 0x01, "a question"},               {18, 0x50, "not to the panel"},   {19, 0x00, "vendor dependent"},
        {20, 0x41, "volume up"},                {20, 0x4b, "next"},               {20, 0x49, "its fast forward"},
        {20, 0xc9, "its fast forward let go"},  {20, 0xc8, "rewind let go, nothing held"},
    };
    for (size_t i = 0; i < sizeof(other) / sizeof(other[0]); i++) {
        uint8_t p[BT_AVKEY_LEN + 1] = {0};

        memcpy(p, good, sizeof(good));
        p[other[i].at] = other[i].is;
        clock_skip(5);
        air_raw(p, BT_AVKEY_LEN);
        quiet();
        check(!scr.keyed, other[i].what);
    }
    uint8_t longer[BT_AVKEY_LEN + 1] = {0};

    memcpy(longer, good, sizeof(good));
    air_raw(longer, sizeof(longer));
    air_raw(good, BT_AVKEY_LEN - 1);
    quiet();
    check(!scr.keyed, "a byte more, a byte less");
    air_raw(good, BT_AVKEY_LEN);
    check(until(scr.modem), "the key itself: keys");
    air_let_go(MIC, BT_AVKEY_REWIND);
    check(until(!scr.modem), "... and let go: off");
    /* a handle no link has: not known whose, nor what it is, the switch on too */
    fresh("not known whose", true);
    set.button_ffrew = 1;
    uint8_t p[BT_AVKEY_LEN];

    memcpy(p, good, sizeof(p));
    p[6] = 0x77;
    air_raw(p, sizeof(p));
    p[20] = BT_AVKEY_FORWARD;
    air_raw(p, sizeof(p));
    quiet();
    check(!scr.keyed, "keys nothing");

    /* More than there is room for, in one look */
    fresh("too many keys", false);
    for (int i = 0; i < 12; i++) {
        air_press(MIC, BT_AVKEY_REWIND);
        air_let_go(MIC, BT_AVKEY_REWIND);
        bus_settle();
        clock_skip(4);
    }
    air_press(MIC, BT_AVKEY_REWIND);
    bus_settle();
    quiet();
    check(!scr.keyed, "nothing keyed: what came last is lost");
    air_let_go(MIC, BT_AVKEY_REWIND);
    clock_skip(4);
    quiet();
    air_press(MIC, BT_AVKEY_REWIND);
    check(until(scr.modem), "... the next press keys");
    air_let_go(MIC, BT_AVKEY_REWIND);
    check(until(!scr.modem), "... and unkeys");
}

/* The speaker-microphone's PTT button as an X6200's monitor showed it (#526): two presses, the same two packets each
 * time, and no fast forward. Rewind pressed as it goes down (the AV/C frame's 0x48), let go as it comes up (0xc8).
 * Sent as they came but for two bytes: there the dongle was hci0 and the link's handle 0x002, here hci1 and 0x040 +
 * MIC (bluez_fake.c) */
static const char ptt_down_hex[] = "05000000100002200c000800440090110e00487c4800";
static const char ptt_up_hex[]   = "05000000100002200c0008004400a0110e00487cc800";

static void captured(const char *hex, uint8_t *p) {
    for (int i = 0; i < BT_AVKEY_LEN; i++) {
        unsigned b = 0;

        sscanf(hex + 2 * i, "%2x", &b);
        p[i] = (uint8_t)b;
    }
}

static void air_captured(const char *hex) {
    uint8_t p[BT_AVKEY_LEN];

    captured(hex, p);
    p[2] = 1;
    p[6] = (uint8_t)(0x40 + MIC);
    air_raw(p, sizeof(p));
}

static void test_ptt_captured(void) {
    static const char down_log[] = "button: PTT down (rewind pressed) AA:BB:CC:DD:EE:01";
    static const char up_log[]   = "button: PTT let go (rewind released) AA:BB:CC:DD:EE:01";
    uint8_t           p[BT_AVKEY_LEN];
    bt_avkey_t        k;
    bt_heard_t        heard;
    int               downs, ups;

    /* As they came: the parser takes them */
    fresh("the PTT button as captured", false);
    check(strlen(ptt_down_hex) == 2 * BT_AVKEY_LEN && strlen(ptt_up_hex) == 2 * BT_AVKEY_LEN, "22 bytes each");
    captured(ptt_down_hex, p);
    check(bt_avkey_parse(p, BT_AVKEY_LEN, &k) && k.adapter == 0 && k.handle == 2 && k.key == BT_AVKEY_REWIND &&
              !k.released,
          "down: hci0, link 2, rewind pressed");
    captured(ptt_up_hex, p);
    check(bt_avkey_parse(p, BT_AVKEY_LEN, &k) && k.adapter == 0 && k.handle == 2 && k.key == BT_AVKEY_REWIND &&
              k.released,
          "up: the same link, rewind let go");

    /* Let go with nothing held, after a call button's press and the next: keys nothing, and is no press */
    call(MIC);
    check(until(scr.modem), "a call button press keys");
    call(MIC);
    check(until(!scr.modem), "... the next unkeys");
    clock_skip(1);
    quiet();
    scr.said[0] = '\0';
    ups         = logged_n(up_log);
    air_captured(ptt_up_hex);
    check(until(logged_n(up_log) == ups + 1), "let go with nothing held: in the log");
    quiet();
    check(!scr.modem && scr.keyed == 1 && !scr.said[0], "... keys nothing, says nothing");
    check(bt_dev_button_last(&heard) && heard == BT_HEARD_CALL, "... Last press still the call button");

    /* Pressed: keys; let go: off. Each in the log */
    downs = logged_n(down_log);
    clock_skip(1);
    air_captured(ptt_down_hex);
    check(until(scr.modem) && screen_keyed_by() == HELD && scr.keyed == 2, "pressed: keys while it is held");
    check(on_the_headset(MIC) && !scr.ptt && !screen_rewind_hint(), "... its own mic, let go to stop");
    check(until(logged_n(down_log) == downs + 1), "... the log has it go down");
    check(bt_dev_button_last(&heard) && heard == BT_HEARD_REWIND, "... Last press: rewind");
    clock_skip(1);
    air_captured(ptt_up_hex);
    check(until(!scr.modem) && !pulse_recording()[0], "let go: off, the mic let go");
    check(until(logged_n(up_log) == ups + 2), "... the log has it let go");

    /* Pressed again, and again while it is held: keyed once, until it is let go */
    clock_skip(1);
    air_captured(ptt_down_hex);
    check(until(scr.modem) && scr.keyed == 3, "pressed again: keys");
    clock_skip(0.5);
    air_captured(ptt_down_hex);
    quiet();
    check(scr.modem && scr.keyed == 3, "a second press while it is held: not keyed again, goes on");
    check(until(logged_n(down_log) == downs + 3), "... both in the log");
    clock_skip(1);
    air_captured(ptt_up_hex);
    check(until(!scr.modem), "let go: off");

    /* Its link gone while it is held: off at once (#506); let go after that, nothing more */
    clock_skip(1);
    air_captured(ptt_down_hex);
    check(until(scr.modem) && scr.keyed == 4, "pressed: keys");
    bluez_control(MIC, false);
    check(until(!scr.modem), "its remote control link gone while it is held: off");
    bluez_control(MIC, true);
    air_captured(ptt_up_hex);
    quiet();
    check(!scr.modem && scr.keyed == 4, "let go after: nothing more");
    clock_skip(1);
    air_captured(ptt_down_hex);
    check(until(scr.modem) && scr.keyed == 5, "the next press keys");
    air_captured(ptt_up_hex);
    check(until(!scr.modem), "... and let go, off");
}

/* ---- Play/pause, and whose it is ---- */

static void test_play(void) {
    bt_heard_t heard;

    fresh("play/pause, switch off", false);
    air_key(MIC, BT_AVKEY_PLAY);
    bluez_play("Play");
    quiet();
    check(!scr.keyed, "keys nothing");
    check(bt_dev_button_last(&heard) && heard == BT_HEARD_PLAY, "... Settings > Last press still shows it");

    fresh("play/pause, switch on", true);
    for (int i = 0; i < 2; i++) {
        clock_skip(1);
        air_key(MIC, BT_AVKEY_PLAY);
        bluez_play("Play");
        check(until(scr.modem) && screen_keyed_by() == PRESS, "keys");
        clock_skip(1);
        air_key(MIC, BT_AVKEY_PAUSE);
        bluez_play("Pause");
        check(until(!scr.modem), "the next unkeys");
    }
    clock_skip(2);
    bluez_play("Pause");
    check(until(scr.modem), "not known whose (as before): keys");
    clock_skip(2);
    bluez_play("Pause");
    check(until(!scr.modem), "... and unkeys");
    clock_skip(2);
    bluez_play("Next");
    bluez_play("Previous");
    quiet();
    check(scr.keyed == 3, "next and previous: nothing");

    /* A music speaker beside the headset */
    fresh("a music speaker's keys", true);
    bluez_connected(SPEAKER, true);
    quiet();
    clock_skip(2);
    air_key(SPEAKER, BT_AVKEY_PLAY);
    bluez_play("Play");
    clock_skip(2);
    air_key(SPEAKER, BT_AVKEY_FORWARD);
    clock_skip(2);
    pulse_button(SPEAKER, "AT+CHUP");
    quiet();
    check(!scr.keyed, "key nothing, the switch on or not");
    call(MIC);
    check(until(scr.modem), "the headset on the air");
    clock_skip(2);
    air_key(SPEAKER, BT_AVKEY_PAUSE);
    bluez_play("Pause");
    pulse_button(SPEAKER, "AT+CHUP");
    air_key(SPEAKER, BT_AVKEY_REWIND);
    quiet();
    check(scr.modem, "... they do not cut it off either");
    call(MIC);
    check(until(!scr.modem), "off");

    /* That music speaker's own mic in use, hands-free: its one button is play/pause, with the switch only */
    take_off(MIC);
    wear(SPEAKER);
    fresh("a music speaker's mic, switch off", false);
    call(SPEAKER);
    quiet();
    check(!scr.keyed, "its button keys nothing");
    fresh("a music speaker's mic, switch on", true);
    call(SPEAKER);
    check(until(scr.modem) && on_the_headset(SPEAKER), "its button keys its mic");
    set.button_ptt = 0;
    call(SPEAKER);
    check(until(!scr.modem), "... and unkeys, switched off since");
    take_off(SPEAKER);

    /* An ordinary headset: its call button keys without the switch, its fast forward not without its own */
    wear(HEADSET);
    fresh("a headset", false);
    air_key(HEADSET, BT_AVKEY_FORWARD);
    quiet();
    check(!scr.keyed, "fast forward: nothing");
    air_key(HEADSET, BT_AVKEY_REWIND);
    quiet();
    call(HEADSET);
    check(until(scr.modem) && on_the_headset(HEADSET), "the call button keys its mic");
    call(HEADSET);
    check(until(!scr.modem), "... and unkeys");
    take_off(HEADSET);

    /* Music only: no mic, and no button is a PTT */
    fresh("music only", true);
    mic_state_write("");
    bluez_connected(HEADSET, true);
    clock_skip(2);
    air_key(HEADSET, BT_AVKEY_PLAY);
    bluez_play("Play");
    check(until(strstr(scr.said, "no hands-free mic")) && !scr.keyed && !scr.ptt, "keys nothing, and says why");
    bluez_connected(HEADSET, false);
    wear(MIC);
}

/* ---- PTT on fast-forward / rewind ---- */

/* Any headset's fast forward and rewind, an ordinary one's here: with the switch off they key nothing and Last press
 * shows them; on, fast forward keys and rewind unkeys, refused and let go as every button is */
static void test_ffrew(void) {
    bt_heard_t heard;
    int64_t    t;

    take_off(MIC);
    wear(HEADSET);
    for (int play = 0; play <= 1; play++) {
        fresh(play ? "fast-forward / rewind off, play/pause on" : "fast-forward / rewind off", play);
        clock_skip(1);
        air_key(HEADSET, BT_AVKEY_FORWARD);
        quiet();
        check(!scr.keyed && !scr.said[0], "fast forward: nothing");
        check(bt_dev_button_last(&heard) && strcmp(bt_heard_name(heard), "fast-forward") == 0,
              "... Last press shows it");
        clock_skip(1);
        air_key(HEADSET, BT_AVKEY_REWIND);
        quiet();
        check(!scr.keyed && !scr.said[0], "rewind: nothing");
        check(bt_dev_button_last(&heard) && strcmp(bt_heard_name(heard), "rewind") == 0, "... Last press shows it");
    }

    fresh("fast-forward / rewind on", false);
    set.button_ffrew = 1;
    for (int i = 0; i < 3; i++) {
        clock_skip(1);
        air_key(HEADSET, BT_AVKEY_FORWARD);
        check(until(scr.modem) && screen_keyed_by() == HELD, "fast forward keys");
        check(on_the_headset(HEADSET) && !scr.ptt, "... the headset's own mic, not the radio's");
        check(strcmp(scr.said, "TX: MIC BT") == 0 && screen_rewind_hint(), "... the banner says: rewind to stop");
        clock_skip(1);
        air_key(HEADSET, BT_AVKEY_FORWARD);
        quiet();
        check(scr.modem && scr.keyed == i + 1, "... fast forward again: goes on");
        clock_skip(1);
        air_key(HEADSET, BT_AVKEY_REWIND);
        check(until(!scr.modem) && !pulse_recording()[0], "rewind unkeys, the mic let go");
    }
    check(bt_dev_button_last(&heard) && heard == BT_HEARD_REWIND, "Settings > Last press: rewind");

    /* What is let go is nothing here, rewind's too (a speaker-microphone's PTT button coming up): pressed, it unkeys */
    clock_skip(1);
    air_press(HEADSET, BT_AVKEY_FORWARD);
    check(until(scr.modem) && scr.keyed == 4, "fast forward pressed: keys");
    air_let_go(HEADSET, BT_AVKEY_FORWARD);
    clock_skip(1);
    air_let_go(HEADSET, BT_AVKEY_REWIND);
    quiet();
    check(scr.modem && scr.keyed == 4, "... fast forward let go, rewind let go: goes on");
    air_press(HEADSET, BT_AVKEY_REWIND);
    check(until(!scr.modem), "... rewind pressed: off");
    air_let_go(HEADSET, BT_AVKEY_REWIND);
    set.button_ffrew = 0;
    clock_skip(1);
    air_key(HEADSET, BT_AVKEY_FORWARD);
    quiet();
    check(!scr.modem && scr.keyed == 4, "switched off: fast forward keys nothing again");
    air_key(HEADSET, BT_AVKEY_REWIND);
    quiet();

    /* Refused as every button is: muted, CW, an internet voice app open */
    fresh("fast-forward / rewind on, muted", false);
    set.button_ffrew = 1;
    pulse_volume(0);
    clock_skip(1);
    air_key(HEADSET, BT_AVKEY_FORWARD);
    check(until(strstr(scr.said, "mic is muted")) && !scr.keyed, "muted: fast forward does not key");
    air_key(HEADSET, BT_AVKEY_REWIND);
    quiet();
    pulse_volume(100);

    fresh("fast-forward / rewind on, CW", false);
    set.button_ffrew = 1;
    scr.cw = true;
    clock_skip(1);
    air_key(HEADSET, BT_AVKEY_FORWARD);
    check(until(strstr(scr.said, "not in CW")) && !scr.keyed && !scr.ptt, "CW: not keyed");
    air_key(HEADSET, BT_AVKEY_REWIND);
    quiet();

    fresh("fast-forward / rewind on, a voice app open", false);
    set.button_ffrew = 1;
    scr.voice_app = true;
    clock_skip(1);
    air_key(HEADSET, BT_AVKEY_FORWARD);
    check(until(strstr(scr.said, "voice app is open")) && !scr.keyed && !scr.ptt,
          "Zello or SVXConnect open: not keyed");
    air_key(HEADSET, BT_AVKEY_REWIND);
    quiet();

    /* Gone while fast forward has it on the air, three ways: off at once (#506), and not on again by itself */
    static const char *const gone[] = {
        "fast-forward / rewind on, out of reach",
        "fast-forward / rewind on, its audio gone",
        "fast-forward / rewind on, its remote control gone",
    };

    for (int way = 0; way < 3; way++) {
        fresh(gone[way], false);
        set.button_ffrew = 1;
        clock_skip(1);
        air_key(HEADSET, BT_AVKEY_FORWARD);
        check(until(scr.modem), "on the air");
        quiet();
        t = clock_us();
        if (way == 0) {
            bluez_connected(HEADSET, false);
        } else if (way == 1) {
            pulse_source(HEADSET, false);
        } else {
            bluez_control(HEADSET, false);
        }
        check(until(!scr.modem), "off the air");
        check(scr.off_us - t < 500000, "... at once");
        check(!scr.ptt && !pulse_recording()[0], "... not on the radio's own mic instead, the headset's let go");
        if (way < 2) check(strstr(scr.said, "the headset is gone"), "... and the screen says why");
        wear(HEADSET);
        quiet();
        check(!scr.modem && scr.keyed == 1, "back again: not keyed by itself");
        air_key(HEADSET, BT_AVKEY_REWIND);
        quiet();
        clock_skip(1);
        air_key(HEADSET, BT_AVKEY_FORWARD);
        check(until(scr.modem), "... the next fast forward keys");
        air_key(HEADSET, BT_AVKEY_REWIND);
        check(until(!scr.modem), "... and rewind unkeys");
    }

    /* The safety stop, 2 min by default, ends it; a fast forward at once after it keys nothing again */
    set.safety_s = 120;
    fresh("fast-forward / rewind on, the safety stop", false);
    set.button_ffrew = 1;
    clock_skip(1);
    air_key(HEADSET, BT_AVKEY_FORWARD);
    check(until(scr.modem), "on the air");
    clock_skip(119);
    quiet();
    check(scr.modem, "just before 2 min: goes on");
    clock_skip(1);
    quiet();
    check(!scr.modem && strstr(scr.said, "2 min safety stop"), "2 min: off, and the screen says why");
    clock_skip(1);
    air_key(HEADSET, BT_AVKEY_FORWARD);
    quiet();
    check(!scr.modem && scr.keyed == 1, "fast forward again at once: not keyed again");
    air_key(HEADSET, BT_AVKEY_REWIND);
    quiet();
    clock_skip(1);
    air_key(HEADSET, BT_AVKEY_FORWARD);
    check(until(scr.modem), "after rewind, fast forward keys");
    air_key(HEADSET, BT_AVKEY_REWIND);
    check(until(!scr.modem), "... and rewind unkeys");
    set.safety_s = 180;
    take_off(HEADSET);

    /* A music speaker used hands-free: its skip keys only with the switch, whatever play/pause's is */
    wear(SPEAKER);
    fresh("a music speaker's skip keys, switch off", true);
    clock_skip(1);
    air_key(SPEAKER, BT_AVKEY_FORWARD);
    quiet();
    check(!scr.keyed && !scr.said[0], "fast forward: nothing");
    check(bt_dev_button_last(&heard) && heard == BT_HEARD_FORWARD, "... Last press shows it");
    air_key(SPEAKER, BT_AVKEY_REWIND);
    quiet();
    fresh("a music speaker's skip keys, switch on", false);
    set.button_ffrew = 1;
    clock_skip(1);
    air_key(SPEAKER, BT_AVKEY_FORWARD);
    check(until(scr.modem) && on_the_headset(SPEAKER), "fast forward keys its mic, the owner asked for it");
    air_key(SPEAKER, BT_AVKEY_REWIND);
    check(until(!scr.modem), "... rewind unkeys");
    take_off(SPEAKER);
    wear(MIC);
}

/* ---- Where the radio may not, and the safety stop ---- */

static void test_refused(void) {
    fresh("CW", true);
    scr.cw = true;
    call(MIC);
    check(until(strstr(scr.said, "not in CW")) && !scr.keyed && !scr.ptt, "not keyed");

    fresh("a voice app open", true);
    scr.voice_app = true;
    call(MIC);
    check(until(strstr(scr.said, "voice app is open")) && !scr.keyed && !scr.ptt, "the radio is not keyed");
    clock_skip(1);
    air_press(MIC, BT_AVKEY_REWIND);
    scr.said[0] = '\0';
    check(until(strstr(scr.said, "voice app is open")) && !scr.keyed, "nor with the PTT button");
    air_let_go(MIC, BT_AVKEY_REWIND);
    quiet();

    fresh("out of the band", true);
    scr.refuses = true;
    call(MIC);
    quiet();
    check(!scr.modem && screen_keyed_by() == NOTHING && !pulse_recording()[0], "not keyed, the mic let go");

    fresh("an app on the air", true);
    scr.modem = true;
    call(MIC);
    quiet();
    check(scr.modem && screen_keyed_by() == NOTHING && !scr.others, "its TX goes on, with its own audio");
    scr.modem = false;
    call(MIC);
    check(until(scr.modem), "after it: keys");
    call(MIC);
    check(until(!scr.modem), "... and unkeys");

    fresh("the hand mic on the air", true);
    scr.ptt = true;
    call(MIC);
    quiet();
    check(scr.ptt && !scr.modem, "its TX goes on");
    scr.ptt = false;

    fresh("PulseAudio has no such source", true);
    pulse_source(MIC, false);
    call(MIC);
    check(until(strstr(scr.said, "busy")) && !scr.keyed, "not keyed");
    pulse_source(MIC, true);

    /* The radio lets go of the modem itself (the SWR protection): off, and the button is a new press after it */
    fresh("the SWR protection", true);
    call(MIC);
    check(until(scr.modem), "on the air");
    scr.modem = false;
    check(until(screen_keyed_by() == NOTHING), "let go");
    call(MIC);
    check(until(scr.modem) && scr.keyed == 2, "the next press keys, not unkeys");
    call(MIC);
    check(until(!scr.modem), "... and unkeys");
}

static void test_safety(void) {
    set.safety_s = 90;
    for (keyed_by_t by = SIDE; by <= HELD; by++) {
        fresh("the safety stop", false);
        if (by == SIDE) {
            screen_side_key(true);
        } else if (by == PRESS) {
            call(MIC);
        } else {
            air_press(MIC, BT_AVKEY_REWIND);
        }
        check(until(scr.modem), "on the air");
        clock_skip(89);
        quiet();
        check(scr.modem, "just before it: goes on");
        clock_skip(1);
        quiet();
        if (by == SIDE) {
            check(scr.modem, "the side PTT key has none: held on purpose");
            screen_side_key(false);
            continue;
        }
        check(!scr.modem && strstr(scr.said, "90 s safety stop"), "off, and the screen says why");
        if (by == HELD) {
            for (int i = 0; i < 5; i++) {
                clock_skip(2);
                air_press(MIC, BT_AVKEY_REWIND);
                quiet();
            }
            check(!scr.modem && scr.keyed == 1, "the button still down: not keyed again");
            air_let_go(MIC, BT_AVKEY_REWIND);
            quiet();
        }
        call(MIC);
        check(until(scr.modem), "the next press keys");
        call(MIC);
        check(until(!scr.modem), "... and unkeys");
    }
    set.safety_s = 180;
}

/* ---- The speaker-microphone's music link, which brings its PTT button ---- */

/* Looked at every 5 s; here as BlueZ says something of it */
static void look_again(int dev, double later) {
    clock_skip(later);
    bluez_connected(dev, true);
    quiet();
}

static void test_music_link(void) {
    take_off(MIC);
    fresh("music link", false);
    bluez_asked_clear();
    hands_free(MIC);
    bluez_connected(MIC, true);
    check(until(bluez_asked(MIC, A2DP) == 1 && bluez_asked(MIC, AVRCP) == 1), "connected without it: opened");
    look_again(MIC, 60);
    look_again(MIC, 60);
    check(bluez_asked(MIC, A2DP) == 1, "... up: not asked again");
    air_press(MIC, BT_AVKEY_REWIND);
    check(until(scr.modem), "its PTT button keys");
    air_let_go(MIC, BT_AVKEY_REWIND);
    check(until(!scr.modem), "... and unkeys");
    bluez_control(MIC, false);
    quiet();
    look_again(MIC, 5);
    check(until(bluez_asked(MIC, A2DP) == 2), "closed by the headset: opened again");
    quiet();

    /* Up already, its remote control not: that one is asked for itself */
    fresh("music link up, no remote control", false);
    bluez_sink_brings_control = false;
    bluez_control(MIC, false);
    bluez_asked_clear();
    look_again(MIC, 5);
    check(until(bluez_asked(MIC, AVRCP) == 1), "the remote control asked for");
    quiet();
    bluez_sink_brings_control = true;

    /* Refused: three more times in turn, then every 30 s */
    fresh("music link refused", false);
    bluez_sink_refused = true;
    bluez_control(MIC, false);
    quiet();
    bluez_asked_clear();
    for (int i = 0; i < 20; i++) look_again(MIC, 5);    /* 100 s */
    check(bluez_asked(MIC, A2DP) >= 5 && bluez_asked(MIC, A2DP) <= 7, "asked now and then, not all the time");
    check(!bluez_asked(MIC, AVRCP), "... and nothing on top");
    call(MIC);
    check(until(scr.modem), "its call button keys all the same");
    call(MIC);
    check(until(!scr.modem), "... and unkeys");
    bluez_sink_refused = false;
    look_again(MIC, 30);
    check(until(bluez_asked(MIC, AVRCP) == 1), "it takes it: open");

    /* Never another device's: an ordinary headset, or a speaker-microphone whose mic is not the one in use */
    take_off(MIC);
    fresh("another headset", false);
    bluez_asked_clear();
    hands_free(HEADSET);
    bluez_connected(HEADSET, true);
    bluez_connected(MIC, true);
    quiet();
    look_again(HEADSET, 60);
    look_again(MIC, 60);
    check(!bluez_asked(HEADSET, "") && !bluez_asked(MIC, ""), "nothing opened");

    /* PTT on fast-forward / rewind on: the headset in use, whatever it is, has it opened too; still no other device */
    fresh("another headset, fast-forward / rewind on", false);
    set.button_ffrew = 1;
    quiet();                                    /* passed on by the GUI's look (btn_poll_cb) */
    bluez_asked_clear();
    look_again(HEADSET, 60);
    check(until(bluez_asked(HEADSET, A2DP) == 1 && bluez_asked(HEADSET, AVRCP) == 1), "the headset in use: opened");
    look_again(MIC, 60);
    look_again(HEADSET, 60);
    check(!bluez_asked(MIC, "") && bluez_asked(HEADSET, A2DP) == 1,
          "... a speaker-microphone not in use: not; up: not again");
    take_off(HEADSET);
    wear(MIC);
}

/* ---- Settings > Bluetooth ---- */

static void test_settings(void) {
    bt_dev_t d, mic = {0};
    char     addr[18];

    fresh("Settings > Bluetooth", false);
    bt_dev_refresh();
    check(until(bt_dev_count() == DEVS), "the devices are listed");
    for (int i = 0; bt_dev_get(i, &d); i++) {
        if (strcmp(d.addr, dev_addr[MIC]) == 0) mic = d;
        check(d.audio, "... each as an audio device");
    }
    check(mic.connected && mic.paired && strcmp(mic.name, "KST_vHMIC010") == 0, "the speaker-microphone, connected");
    check(bt_dev_mic(addr, sizeof(addr)) && bt_addr_same(addr, mic.addr), "... it is the one whose mic is in use");
    take_off(MIC);
    check(!bt_dev_mic(addr, sizeof(addr)), "off: no mic in use");
    wear(MIC);
}

int main(void) {
    alarm(60);      /* it takes seconds: one that waits for ever ends, as a failure */
    setvbuf(stdout, NULL, _IOLBF, 0);
    fclose(fopen("/tmp/bt_pair.log", "w"));     /* the test's own (bluez_fake.c) */
    adapters("hci0 own\nhci1 dongle\n");
    FILE *f = fopen(BOARD_DATA "/btcat.conf", "w");

    fputs("BTCAT_DONGLE=\"yes\"\n", f);
    fclose(f);
    snprintf(where, sizeof(where), "start");
    mic_state_write("");

    /* Without the right to the kernel's monitor (on a PC): said once, the rest goes on */
    air_denied = true;
    bus_start();
    bluez_start();
    audio_init();
    bt_dev_init();
    check(until(bluez_player()), "the media player is registered on the dongle");
    check(until(logged("no PTT keys, the Bluetooth monitor: Operation not permitted")), "no right to the monitor: said");
    wear(MIC);
    call(MIC);
    check(until(scr.modem), "... the call button keys all the same");
    call(MIC);
    check(until(!scr.modem), "... and unkeys");
    air_denied = false;
    bluez_stop();
    bluez_start();
    wear(MIC);
    check(logged("AA:BB:CC:DD:EE:01 is a speaker-microphone"), "the speaker-microphone is known by its name");

    test_adapter();
    test_call_button();
    test_muted();
    test_drop();
    test_ptt_button();
    test_ptt_captured();
    test_play();
    test_ffrew();
    test_refused();
    test_safety();
    test_music_link();
    test_settings();
    printf("bt_headset%s: %d checks, %d failed\n",
#ifdef BOARD_X6200
           " (X6200)",
#else
           " (X6100)",
#endif
           checks, failed);
    return failed ? 1 : 0;
}
