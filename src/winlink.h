/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - Winlink: the radio's side of the Winlink modems and Pat (winlink.c)
 *
 *  The modem (ardopcf, x6x00-mercury, xara, VerityRF or x6x00-data2g) has no sound card here. It connects
 *  to the GUI on a UNIX socket, hears the receiver through it and sends its audio and its PTT back, and the
 *  GUI keys the transmitter as for its own digital modes. Pat, the mail client, tunes the radio
 *  through a rigctld of the GUI's own on 127.0.0.1. Both listen from the start and do nothing until
 *  a client comes; x6100-winlink starts the chosen modem and Pat when Winlink is on.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "board.h"
#include "aprs.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The modem's audio and PTT: SOCK_SEQPACKET, 0600 (ardopcf ... SOCK:/run/ardop.sock, x6x00-mercury
 * SOCK:/run/ardop.sock, xara --audio x6x00 --capture /run/ardop.sock, x6x00-data2g /run/ardop.sock ...) */
#ifndef WINLINK_ARDOP_SOCK
#ifdef HOST_BUILD
#define WINLINK_ARDOP_SOCK  BOARD_DATA "/run/ardop.sock"
#else
#define WINLINK_ARDOP_SOCK  "/run/ardop.sock"
#endif
#endif

/* Temporary modem choice made in APP > Mail or a Winlink browser tab. */
#ifdef HOST_BUILD
#define WINLINK_VERITYRF_PAGE BOARD_DATA "/run/winlink/verityrf.page"
#else
#define WINLINK_VERITYRF_PAGE "/run/winlink/verityrf.page"
#endif

/* The radio's state for the Winlink web page and the supervisor, key=value lines, while a modem is connected */
#ifndef WINLINK_RADIO_FILE
#ifdef HOST_BUILD
#define WINLINK_RADIO_FILE  BOARD_DATA "/run/winlink/radio"
#else
#define WINLINK_RADIO_FILE  "/run/winlink/radio"
#endif
#endif

/* APP > Mail's P2P listening for Pat (#357), key=value lines, fresh only while the app listens: transport=, hz=,
 * call=, up_ms= (the time since boot as it was written) */
#ifndef WINLINK_LISTEN_FILE
#ifdef HOST_BUILD
#define WINLINK_LISTEN_FILE BOARD_DATA "/run/winlink/listen"
#else
#define WINLINK_LISTEN_FILE "/run/winlink/listen"
#endif
#endif

/* The Mail page owns the temporary Data2G choice. The supervisor checks this lock
 * so even a GUI exit without a destruct callback releases the choice. */
#ifndef WINLINK_MAIL_MODEM
#ifdef HOST_BUILD
#define WINLINK_MAIL_MODEM BOARD_DATA "/run/winlink/mail-modem"
#else
#define WINLINK_MAIL_MODEM "/run/winlink/mail-modem"
#endif
#endif
void winlink_mail_page(bool active);

/* Held shared (flock) by Pat while a connection is under way (tools/pat, 0013; x6100-winlink's SESSION_LOCK) */
#ifndef WINLINK_SESSION_LOCK
#ifdef HOST_BUILD
#define WINLINK_SESSION_LOCK BOARD_DATA "/run/winlink/session.lock"
#else
#define WINLINK_SESSION_LOCK "/run/winlink/session.lock"
#endif
#endif

/* Pat's hamlib rig: TCP on 127.0.0.1 */
#ifndef WINLINK_RIG_PORT
#define WINLINK_RIG_PORT    4532
#endif

/* Starts the modem bridge, the rigctld server and the radio file's writer: once, after audio_init() */
void winlink_init(void);

/* A Winlink connection holds the radio: the modem connected, and keying, or Pat's tune or the modem's last key less
 * than a minute ago (a connection under way, as the keys go by it). Any thread: TUNE for an external tuner asks */
bool winlink_busy(void);

/* Winlink sets USB-D to connect or to listen, and once it is done the band has the mode from before again (#466). This
 * does it now, done or not: the radio is switched off. Nothing when there is none to go back to. The LVGL thread */
void winlink_mode_back(void);

/* APP > Mail's Connect (#322), the LVGL thread. The first press: the radio on a gateway's dial frequency hz, in USB-D
 * as for Pat's QSY, nothing transmitted, so the antenna tuner can be run there before the call. False, and why (n
 * bytes), when the radio may not go there: on the air, an app or LOCK holds the frequency, not one it can tune, or Pat
 * tuned the radio in the last seconds (a connection that begins, before Pat says it is dialing) */
bool winlink_preset(int32_t hz, char *why, size_t n);

/* That first press was for hz and the radio is still there: the next press calls */
bool winlink_preset_at(int32_t hz);

/* No call after all, or (after_call) the connection the second press began is over: back to where the radio was
 * before the first press, frequency and mode, unless the dial was turned since. On the air (the modem's last frame),
 * once that is over. With no call from the app, not when Pat tuned there since the first press: a connection from the
 * web mailbox has the radio */
void winlink_preset_back(bool after_call);

/* In its place when APP > Mail's "After call" is Stay (#336): the radio stays on the gateway's frequency, and no later
 * winlink_preset_back() moves it; the mode from before goes back there within a second or two (#466). The next press
 * there is a first one again. Nothing while a way back asked earlier waits for the radio to be off the air */
void winlink_preset_stay(void);

/* APP > Mail's Listen (#357), the LVGL thread. Pat answers P2P calls only while the app is open with Listen on, with
 * its operator at the radio: on, the radio listens where it is, in USB-D as for a connection, and Pat is told so
 * through transport (ardop or varahf); call is for the file's readers. False, and why (n bytes), when a call could
 * not be answered there: an app holds the radio, on the air, Pat's tune of a connection a moment ago, split, XIT,
 * RIT, a TX shift, a frequency the radio may not transmit on, no data from the base, an SWR hold there, the mode
 * held by an app, the screen dark */
bool winlink_listen_start(const char *transport, const char *call, char *why, size_t n);

/* Each second while on, from the app's timer: Pat is told again. False, listening stopped, and why, when the radio
 * left the frequency or its mode, or one of the above came since */
bool winlink_listen_keep(char *why, size_t n);

/* Off at once: Pat stops listening within a second. Nothing when off */
void winlink_listen_stop(void);

/* The frequency listened on, 0 when off */
int32_t winlink_listen_hz(void);

/* APP > Mail > APRS, LVGL thread. Start returns NULL on success. A nonblocking read
 * returns bytes, zero for idle, -1 for a lost modem or a change of frequency/mode. */
const char *winlink_aprs_start(void);
int winlink_aprs_read(uint8_t *buf, size_t size);
bool winlink_aprs_send(const uint8_t beacon[APRS_BEACON_SIZE], char *why, size_t size);
void winlink_aprs_stop(void);

/* Mail Listen, LVGL thread. Apply the saved Monitor switch when Pat is listening on Mercury
 * and idle. The two most recent identified stations for the Listen page, empty when off. */
void winlink_monitor_update(bool ready);
void winlink_monitor_text(char *out, size_t n);

#ifdef __cplusplus
}
#endif
