/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include "cw_macro.h"
#include "cw_encoder.h"
#include "cw_field.h"
#include "panel.h"
#include "params/params.h"
#include "radio.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* {CALL}: my callsign. {HIS}: the call the caller passed, else the CW page's DX call,
 * else the last call the decoder confirmed. Nothing when all of those are empty. */
const char *cw_macro_expand(const char *text, const char *his, const char **log_call) {
    static char buf[512];
    const char *call = params.callsign.x;
    size_t      n    = 0;

    if (log_call) *log_call = NULL;
    if (!his && strchr(text, '{')) {
        const char *dx = cw_field_dx_call();
        his = dx && *dx ? dx : panel_last_call();
    }
    for (; *text && n < sizeof(buf) - 1; text++) {
        if (call[0] && !strncasecmp(text, "{CALL}", 6)) {
            for (const char *c = call; *c && n < sizeof(buf) - 1; c++) {
                buf[n++] = toupper((unsigned char)*c);
            }
            text += 5;
        } else if (!strncasecmp(text, "{HIS}", 5)) {
            for (const char *c = his; *c && n < sizeof(buf) - 1; c++) {
                buf[n++] = toupper((unsigned char)*c);
            }
            text += 4;
        } else if (!strncasecmp(text, "{LOG}", 5)) {
            if (log_call && *his) *log_call = his;
            text += 4;
            /* A token between words leaves just one word space. */
            if (text[1] == ' ' && (!n || buf[n - 1] == ' ')) text++;
            else if (!text[1] && n && buf[n - 1] == ' ') n--;
        } else {
            buf[n++] = *text;
        }
    }
    buf[n] = 0;
    return buf;
}

/* A scheduled beacon can wait for hours or be canceled. Keep the call that
 * went into its text and log only once, when that same send starts. */
static unsigned waiting;
static char waiting_call[16];

void cw_macro_poll(void) {
    if (!waiting) return;
    if (cw_encoder_sending() != waiting) {
        waiting = 0;
    } else if (cw_encoder_state() != CW_ENCODER_BEACON_WAIT) {
        waiting = 0;
        cw_field_log_qso(waiting_call);
    }
}

bool cw_macro_send(const char *text, bool beacon, int qrss) {
    const char *log_call;
    const char *expanded = cw_macro_expand(text, NULL, &log_call);
    bool started = qrss ? cw_encoder_send_qrss(expanded, qrss, beacon) : cw_encoder_send(expanded, beacon) != 0;

    waiting = 0;
    if (started && log_call) {
        if (beacon && cw_encoder_state() == CW_ENCODER_BEACON_WAIT) {
            snprintf(waiting_call, sizeof(waiting_call), "%s", log_call);
            waiting = cw_encoder_sending();
        } else {
            cw_field_log_qso(log_call);
        }
    }
    return started;
}

/* A send number only means the thread started. Keep its log line separate
 * from the next message, which can be queued before the first key down. */
static unsigned queued_no;
static char queued_line[48];

void cw_macro_poll_queued(void) {
    if (!queued_no) return;
    bool ended = cw_encoder_sending() != queued_no;
    bool keyed = cw_encoder_keyed() == queued_no;
    if (ended || keyed) queued_no = 0;
    if (keyed) cw_field_log_qso(queued_line);
}

unsigned cw_macro_send_queued(const char *text, const char *log_line) {
    int32_t hz;

    cw_macro_poll_queued();     /* the previous line can have finished between ticks */
    if (radio_key_refused(&hz)) {
        radio_say_no_tx("No TX", hz, true);
        return 0;
    }
    if (radio_say_no_data("No TX", true)) return 0;

    unsigned n = cw_encoder_send(text, false);
    if (n && log_line[0]) {
        snprintf(queued_line, sizeof(queued_line), "%s", log_line);
        queued_no = n;
    }
    return n;
}
