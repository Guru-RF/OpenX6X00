/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - what the headset test (bt_headset_test.c) stands in for: BlueZ and the Bluetooth packets (bluez_fake.c),
 *  PulseAudio (pulse_fake.c), and the radio and the rest of the main screen (screen_part.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* RUN_DIR: the test's own folder, for the files that are in /tmp on the radio (the Makefile) */

/* The test's clock, monotonic: the real one, put forward by clock_skip (the safety stop, a press a while later) */
int64_t clock_us(void);
void    clock_skip(double s);

/* ---- BlueZ on a bus of its own, and the kernel's side of the dongle ---- */

typedef enum {
    MIC,            /* a speaker-microphone, by its name: a PTT button and a call button */
    HEADSET,        /* an ordinary headset */
    SPEAKER,        /* a music speaker with a mic, hands-free too */
    DEVS,
} dev_t_;

extern const char *const dev_addr[DEVS];

void bus_start(void);                       /* a private dbus-daemon, the test's system bus */
void bus_settle(void);                      /* until the GUI's side has dealt with all that was sent to it */
void bluez_start(void);                     /* bluetoothd comes, with the devices on hci1 */
void bluez_stop(void);                      /* ... and goes */
void bluez_connected(int dev, bool on);     /* Device1's Connected */
void bluez_control(int dev, bool on);       /* MediaControl1's: the remote control's link */
void bluez_removed(int dev);                /* the device forgotten, or its adapter pulled */
void bluez_play(const char *method);        /* BlueZ calls the GUI's media player; the device that sent it is not told */
bool bluez_player(void);                    /* the GUI's media player is registered */
/* ConnectProfile: how often asked with that uuid; what BlueZ makes of it */
int  bluez_asked(int dev, const char *uuid);
void bluez_asked_clear(void);
extern bool bluez_sink_brings_control;      /* the remote control's link with the music's, as BlueZ's policy does */
extern bool bluez_sink_refused;

void pulse_button(int dev, const char *cmd);    /* PulseAudio's signal of the call button (buildroot/pulseaudio, 0101) */

/* A remote control key over the air, as the kernel's monitor shows it: pressed, let go, or both at once */
void air_press(int dev, uint8_t key);
void air_let_go(int dev, uint8_t key);
void air_key(int dev, uint8_t key);
void air_raw(const uint8_t *p, int n);      /* any packet of the monitor's */
int  air_open(void);                        /* the GUI reads the monitor */
void air_close(void);                       /* the kernel ends it */
extern bool air_denied;                     /* no right to the monitor */

/* ---- PulseAudio ---- */

void        pulse_source(int dev, bool there);  /* the headset's source comes, or goes with its streams */
void        pulse_volume(int percent);          /* of it: the headset's own gain, 0 while it is muted there */
void        pulse_suspend(void);                /* the headset closed its audio link */
extern bool pulse_deaf;                         /* the server answers nothing */
const char *pulse_recording(void);              /* the source recorded from now, "" none */

/* ---- The radio and the rest of the main screen ---- */

typedef struct {
    bool    modem;          /* on the air with the codec's audio: an app, or the headset's mic */
    bool    ptt;            /* ... with the radio's own mic */
    bool    refuses;        /* out of the band */
    bool    cw;
    bool    voice_app;      /* an internet voice app's window open */
    int     keyed;          /* how often the modem went on the air */
    int64_t off_us;         /* when it left it */
    int     others;         /* a voice message or a beacon told of a PTT */
    char    said[96];       /* the last message on the screen */
} screen_t;

extern screen_t scr;

typedef struct {
    int button_ptt;         /* Settings > Bluetooth > PTT on play/pause */
    int button_ffrew;       /* ... PTT on fast-forward / rewind */
    int safety_s;
} settings_t;

extern settings_t set;

typedef enum { NOTHING, SIDE, PRESS, HELD } keyed_by_t;

keyed_by_t screen_keyed_by(void);           /* what has the headset's mic on the air */
bool       screen_rewind_hint(void);        /* fast forward keyed it: its banner says that rewind stops it */
bool       screen_side_key(bool down);      /* the radio's side PTT key */
void       screen_step(void);               /* the timers the GUI runs every 100 ms, once */
void       mic_state_write(const char *source);     /* btaudio-ctl's file; "" empties it */
