/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * MSG > CW on the host. Capture the text instead of keying it. Use the same
 * Quick Log parser and ADIF writer as Log QSO, with a private file and no uploads.
 */
#include "buttons.h"
#include "cfg/cfg_api.h"
#include "cw_encoder.h"
#include "cw_field.h"
#include "cw_macro.h"
#include "dialog_cluster.h"
#include "dialog_field.h"
#include "field/flog.h"
#include "msg_box.h"
#include "params/params.h"
#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Test the DX state without pulling in its popup. quick_log_test drives the actual button. */
#define buttons_refresh(button) ((void)0)
#include "cw_field.c"

#define LOG_PATH "build/cw-macro.adi"

params_t params;
static char sent[512];
static bool accept = true, save = true;
static cw_encoder_state_t state;
static unsigned send_no;

cw_encoder_state_t cw_encoder_state(void) { return state; }
unsigned cw_encoder_sending(void) { return state == CW_ENCODER_IDLE ? 0 : send_no; }

bool cw_encoder_send_qrss(const char *text, int dot_s, bool beacon) {
    assert(0);
    return false;
}

unsigned cw_encoder_send(const char *text, bool beacon) {
    snprintf(sent, sizeof(sent), "%s", text);
    return accept && *text ? ++send_no : 0;
}

ComputedParamInt *cfg_fg_freq, *cfg_cur_mode;
static int freq_param;
int32_t cparam_i_get(const ComputedParamInt *p) {
    return p == cfg_fg_freq ? 14061000 : radio_mode_cw;
}

bool dialog_cluster_call_here(int32_t hz, char *call, size_t size, char *ref, size_t ref_size) { return false; }
void msg_update_text_fmt(const char *fmt, ...) {}
void msg_schedule_text_ms(uint16_t ms, const char *fmt, ...) {}
static int32_t log_frequency(void) { return cparam_i_get(cfg_fg_freq); }
static const char *my_call(void) { return params.callsign.x; }
const char *main_screen_digital_app(void) { return NULL; }
static char gma_ref(const char *ref) { return 0; }

static bool day_log_add(const field_qso_t *q, const char *me, bool udp) {
    field_station_t station = {0};
    snprintf(station.call, sizeof(station.call), "%s", me);
    return save && field_log_add(LOG_PATH, q, &station);
}

/* The CW macro runs on the dial, with a 2.5 W setting and no amplifier. */
bool radio_sat(radio_sat_t *s) { return false; }
radio_qso_t radio_qso(int32_t hz) { return (radio_qso_t){.tx_hz = hz, .sat = ""}; }
#define radio_digi_cap() false
#define tx_player_power() 0
#define param_f_get(p) 2.5f
#define log_power(watts) (watts)
#include "build/cw_macro.inc"

int main(void) {
    field_qso_t q;
    cfg_fg_freq = (ComputedParamInt *)&freq_param;
    strcpy(params.callsign.x, "on6ure");
    remove(LOG_PATH);
    cw_field_dx_decoded("DL1ABC");
    const char *message = "{HIS} TU 73 {LOG} CQ POTA de {CALL} pse k";
    assert(!strcmp(cw_macro_expand(message, NULL, NULL), "DL1ABC TU 73 CQ POTA de ON6URE pse k"));
    assert(field_log_read(LOG_PATH, &q, 1) == 0);
    cw_macro_send(message, false, 0);
    assert(field_log_read(LOG_PATH, &q, 1) == 1);
    assert(q.tx_pwr == 2.5f);
    assert(!strcmp(q.call, "DL1ABC") && q.freq_hz == 14061000 && !strcmp(q.mode, "CW"));
    assert(!strcmp(q.rst_s, "599") && !strcmp(q.rst_r, "599"));
    assert(!strcmp(sent, "DL1ABC TU 73 CQ POTA de ON6URE pse k"));
    cw_field_dx_decoded("DL1ABC"); /* the decoder redraws the old text */
    assert(!*cw_field_dx_call() && !*cw_macro_expand("{HIS}", NULL, NULL));

    message = "{HIS} TU {LOG} {log} CQ";
    cw_field_dx_decoded("DL1XYZ");
    cw_macro_send(message, false, 0);
    assert(field_log_read(LOG_PATH, &q, 1) == 2);
    assert(!strcmp(sent, "DL1XYZ TU CQ"));

    cw_macro_send(message, false, 0);
    assert(field_log_read(LOG_PATH, &q, 1) == 2);
    assert(!strcmp(sent, " TU CQ"));

    cw_field_dx_decoded("F4ABC");
    accept = false;
    cw_macro_send(message, false, 0);
    assert(field_log_read(LOG_PATH, &q, 1) == 2);
    accept = true;
    save = false;
    cw_macro_send(message, false, 0);
    assert(!strcmp(cw_field_dx_call(), "F4ABC"));
    save = true;
    message = "{HIS} TU";
    cw_macro_send(message, false, 0);
    assert(field_log_read(LOG_PATH, &q, 1) == 2);

    /* A delayed beacon can be canceled before its first send. */
    state = CW_ENCODER_BEACON_WAIT;
    cw_macro_send("TU {LOG}", true, 0);
    assert(field_log_read(LOG_PATH, &q, 1) == 2);
    state = CW_ENCODER_IDLE;
    cw_macro_poll();
    assert(field_log_read(LOG_PATH, &q, 1) == 2);

    state = CW_ENCODER_BEACON_WAIT;
    cw_macro_send("TU {LOG}", true, 0);
    cw_field_dx_decoded("DL1ABC");
    cw_macro_poll();
    assert(field_log_read(LOG_PATH, &q, 1) == 2);
    state = CW_ENCODER_BEACON;
    cw_macro_poll();
    cw_macro_poll();
    assert(field_log_read(LOG_PATH, &q, 1) == 3 && !strcmp(q.call, "F4ABC"));
    assert(!strcmp(cw_field_dx_call(), "DL1ABC"));
    remove(LOG_PATH);
    puts("CW macro log passed");
}
