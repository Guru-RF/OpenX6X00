/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Bluetooth devices over BlueZ D-Bus (Settings -> Bluetooth): list, scan,
 *  pair, connect, disconnect, remove, and the pairing agent.
 *  Ported from openx6100 (bt_dev.c by SP2KMO and randal007).
 */

#pragma once

#include "bt_button.h"

#include <stdbool.h>
#include <time.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BT_DEV_MAX 12

typedef struct {
    char addr[18];
    char name[32];
    bool paired;
    bool connected;
    bool audio;     /* headphones, a headset or a speaker (A2DP sink or hands-free unit) */
    bool input;     /* keyboard or other HID device */
    bool serial;    /* serial port service or positioning receiver */
    bool phone;     /* Class major 0x02 or Icon "phone": a CAT client */
} bt_dev_t;

typedef struct {
    bool seen;          /* a refresh has run */
    bool bluez;         /* bluetoothd answers on D-Bus */
    bool present;       /* the adapter is there (the chip's is gone while WiFi has it powered down) */
    bool powered;
    bool discoverable;
    bool pairable;
    char addr[18];
} bt_adapter_t;

/* Worker and agent threads; the agent answers pairing only while the
 * pairing window is open (btcat-ctl discoverable on, or a pairing started
 * here). Call once at startup. */
void bt_dev_init(void);

/* Asynchronous refresh of the snapshot read by bt_dev_count/get. */
void bt_dev_refresh(void);
int  bt_dev_count(void);
bool bt_dev_get(int idx, bt_dev_t *out);

/* Connect; a device not paired yet is paired first (headphones in pairing
 * mode, keyboard after its pairing key: a code to type shows in
 * bt_dev_activity). */
void bt_dev_connect(const char *addr);
void bt_dev_disconnect(const char *addr);
/* Disconnect and remove the pairing. */
void bt_dev_forget(const char *addr);

/* 16 s inquiry, LE and classic in turns. Connect ends it early. */
void bt_dev_scan(void);
bool bt_dev_scanning(void);

/* A connect, disconnect or remove is pending or running. */
bool bt_dev_busy(void);

/* What the worker is doing or the last result, "" when idle. */
void bt_dev_activity(char *out, int size);

/* The adapter as the last refresh saw it. */
void bt_dev_adapter(bt_adapter_t *out);

/* The adapter in use: hci0, or with the USB dongle setting on a dongle when one is plugged in, else the radio's own
 * (bt_pick.h). Its name ("hci1") and whether it is a dongle, either may be NULL; false while there is none. Any
 * thread: sysfs only */
bool bt_adapter_sys(char *out, size_t size, bool *dongle);
/* No dongle, but an adapter that may be one and cannot be told from the radio's own (bt_hci_untold): no headset goes
 * hands-free on it. Any thread */
bool bt_adapter_untold(void);

/* Settings > Bluetooth > USB dongle (BTCAT_DONGLE in btcat.conf, btcat-ctl dongle on|off): read at bt_dev_init, set
 * here by the switch */
void bt_dev_dongle_set(bool on);
bool bt_dev_dongle_get(void);

/* Settings > Bluetooth > PTT on fast-forward / rewind, from the GUI thread (screen_main.c, btn_poll_cb): while it is
 * on, the music link of the headset whose mic is in use is kept open for these two keys, as a speaker-microphone's
 * always is. Any thread */
void bt_dev_ffrew_set(bool on);

/* Seconds left in the pairing window (btcat-ctl's), 0 when closed. */
int bt_dev_visible_s(void);

/* The headset's keys (bt_button.h: play/pause, the call button, fast forward and rewind) since the last call, at most
 * max, in turn; lost: more came than there was room for. Any thread */
int    bt_dev_keys_take(bt_key_event_t *ev, int max, bool *lost);
/* The time() of the last key pressed, 0 before any, and which as the headset sent it (bt_heard_name), whether it keyed
 * or not. Any thread */
time_t bt_dev_button_last(bt_heard_t *heard);

/* The headset whose hands-free mic is in use (btaudio_mic_source): its address, "AA:BB:CC:DD:EE:FF". False without one.
 * Any thread */
bool bt_dev_mic(char *addr, size_t size);

/* The headset whose mic goes on the air, by its PulseAudio source (btaudio_mic_source; NULL: none), until the next
 * call: from now on its link going down is latched for bt_dev_link_lost. Down: BlueZ says it is no longer connected,
 * or forgets it (its adapter pulled too), or bluetoothd goes away. GUI thread */
void bt_dev_link_watch(const char *src);
/* True once the watched headset's link went down since bt_dev_link_watch, a reconnection since notwithstanding. Any
 * thread */
bool bt_dev_link_lost(void);

#ifdef __cplusplus
}
#endif
