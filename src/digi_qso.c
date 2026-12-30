/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - QSO state for the keyboard digital modes
 */

#include "digi_qso.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cfg/cfg_api.h"
#include "cw_parse.h"
#include "dialog_field.h"
#include "log_power.h"
#include "msg.h"
#include "params/params.h"
#include "qth/qth.h"
#include "radio.h"
#include "station.h"
#include "tx_player.h"

static char    qso_dx[16];
static char    rst_s[4] = "599";
static char    rst_r[4] = "599";
static char    word[16];
static size_t  wl;
static bool    after_de;
static bool    autograb = true;

const char *digi_qso_dx(void) { return qso_dx; }

void digi_qso_set_dx(const char *call) {
    size_t o = 0;

    if (!call) {
        qso_dx[0] = '\0';
        return;
    }
    for (const char *p = call; *p && o + 1 < sizeof(qso_dx); p++) {
        qso_dx[o++] = (char)toupper((unsigned char)*p);
    }
    qso_dx[o] = '\0';
}

void digi_qso_clear(void) {
    qso_dx[0] = '\0';
    strcpy(rst_s, "599");
    strcpy(rst_r, "599");
    wl = 0;
    after_de = false;
}

const char *digi_qso_rst_sent(void) { return rst_s; }
const char *digi_qso_rst_rcvd(void) { return rst_r; }

bool digi_qso_set_rst(bool received, const char *rst) {
    if (!rst || strlen(rst) != 3 || rst[0] < '1' || rst[0] > '5' ||
        rst[1] < '1' || rst[1] > '9' || rst[2] < '1' || rst[2] > '9')
        return false;
    strcpy(received ? rst_r : rst_s, rst);
    return true;
}

static uint8_t rst_change(char *rst, int16_t df) {
    if (df) {
        rst[1] += df > 0 ? 1 : -1;
        if (rst[1] < '1') rst[1] = '9';
        if (rst[1] > '9') rst[1] = '1';
    }
    return rst[1] - '0';
}

uint8_t digi_qso_change_rst_sent(int16_t df) {
    return rst_change(rst_s, df);
}

uint8_t digi_qso_change_rst_rcvd(int16_t df) {
    return rst_change(rst_r, df);
}

bool digi_qso_autograb(void) { return autograb; }

bool digi_qso_toggle_autograb(void) {
    autograb = !autograb;
    return autograb;
}

/* Does this word look like an amateur callsign? Requires a digit and at
 * least one letter after it - enough to reject ordinary words without
 * rejecting real calls, including the /P and /QRP forms. */
static bool looks_like_call(const char *w) {
    size_t len = strlen(w);
    bool   has_digit = false, letter_after_digit = false;

    if (len < 3 || len > 12) return false;

    for (size_t i = 0; i < len; i++) {
        char c = w[i];

        if (c >= '0' && c <= '9') {
            has_digit = true;
        } else if (c >= 'A' && c <= 'Z') {
            if (has_digit) letter_after_digit = true;
        } else if (c != '/') {
            return false;                 /* anything else disqualifies */
        }
    }
    return has_digit && letter_after_digit;
}

/* Only an explicit DE identifies the sender for PSK Reporter. A bare
 * call can fill an empty DX field, but must not displace a selected QSO.
 * Use the panel's callsign shape for it, not the looser DE check. */
const char *digi_qso_feed_rx(char c) {
    bool is_word;

    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');

    is_word = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/';
    if (is_word) {
        if (wl + 1 < sizeof(word)) word[wl++] = c;
        return NULL;
    }

    if (wl == 0) return NULL;             /* separator run */
    word[wl] = '\0';
    wl = 0;

    if (strcmp(word, "DE") == 0) {
        after_de = true;
        return NULL;
    }
    bool sender = after_de && looks_like_call(word);
    after_de = false;
    if (autograb && strcasecmp(word, params.callsign.x) &&
        (sender || (!qso_dx[0] && cw_parse_is_call(word, strlen(word)) && !qth_grid_check(word)))) {
        digi_qso_set_dx(word);
        msg_update_text_fmt("DX: %s", qso_dx);
    }
    return sender ? word : NULL;
}

/* On the GUI thread, as for a manually logged JS8 QSO. Keep the DX
 * field intact, including /P etc. SQLite indexes the base call itself. */
void digi_qso_log(qso_log_mode_t mode, uint32_t freq_hz) {
    if (!params.callsign.x[0] || strpbrk(params.callsign.x, " \t\r\n")) {
        msg_update_text_fmt("No callsign: Settings > General > STATION");
        return;
    }
    if (!strpbrk(qso_dx, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") || !strpbrk(qso_dx, "0123456789") ||
        strspn(qso_dx, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/") != strlen(qso_dx) ||
        !strcasecmp(qso_dx, params.callsign.x)) {
        msg_update_text_fmt("Set the DX call before logging");
        return;
    }
    radio_qso_t      at  = radio_qso((int32_t)freq_hz);     /* on QO-100 (#394) the satellite's frequencies */
    qso_log_record_t rec = qso_log_record_create(params.callsign.x, qso_dx, time(NULL), mode, atoi(rst_s),
                                                 atoi(rst_r), at.tx_hz, NULL, NULL, station_qth(), NULL);
    rec.tx_pwr = log_power(tx_player_power());
    qso_log_record_sat(&rec, at.rx_hz, at.sat);
    int saved = qso_log_record_save(rec);
    if (saved <= 0) {
        msg_update_text_fmt(saved ? "QSO not saved" : "QSO already logged");
        return;
    }
    if (dialog_field_day_log(&rec))
        msg_update_text_fmt("Logged %s %s %s", rec.remote_call, rst_s, rst_r);
}
