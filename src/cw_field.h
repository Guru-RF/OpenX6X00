/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  CW from the keyboard on the main screen: in CW / CW-R, inside a CW segment of the band plan,
 *  with a USB or Bluetooth keyboard, typing opens a one-line field; Enter keys the line.
 */

#pragma once

#include "gui_events.h"
#include "lvgl/lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

void cw_field_init(lv_obj_t *parent);

/* A main screen key: true when the field took it */
bool cw_field_key(uint32_t key);

/* CapsLock+1 to 5 (screen_main.c): MSG > CW message n (1-5, in list order) keyed as if typed and sent with Enter,
 * where the field keys. False: not there, or no such message */
bool cw_field_message(int n);

/* CapsLock+L (screen_main.c): the line typed is the QSO to log (cw_field_log_qso), cleared and not sent. False: not
 * where the field keys, or nothing typed */
bool cw_field_log_line(void);

/* A line to key after the queue, as typed plus Enter ({CALL} expanded) */
void cw_field_send_text(const char *text);

/* The CW page's DX call, shared by {HIS} and Quick Log. The panel reports the last
 * confirmed call, "" for none and NULL on a mode change to forget edits too. */
extern struct button_data_t btn_cw_dx;
void cw_field_dx_decoded(const char *call);
const char *cw_field_dx_call(void);

/* Log a QSO into the day's log: "CALL [rst sent [rst rcvd]]", the order of Field Ops' Log QSO; a report left out
 * is 599 in CW, 59 otherwise */
bool cw_field_log_qso(const char *text);

/* {LOG} from the main screen, MSG or CW Keyboard. Clear the saved DX only. */
void cw_field_log_macro(const char *call);

/* The "Log QSO" button: a line to type the QSO in (keyboard or on-screen keys) */
void cw_field_log_open(void);
/* The same with the line there already ("CALL sent rcvd", the CW Console's), to check, change and save or cancel */
void cw_field_log_open_with(const char *line);

/* A front key pressed: with the Log QSO or DX call box up, a key of the buttons under it (F1-F5, GEN, APP, KEY, MSG, DFN, DFL,
 * VM) closes it as Esc does, nothing logged. True: the box took the press, the key does nothing more (#381) */
bool cw_field_log_front_key(keypad_key_t key);

/* The field is on screen */
bool cw_field_visible(void);

#ifdef __cplusplus
}
#endif
