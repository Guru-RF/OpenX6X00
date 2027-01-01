/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the CW Console (src/dialog_cw_console.c, src/cw_console_qso.c): the real dialog and its
 *  text model on the PC build's LVGL, opened as on the radio. The test plays what reads the band (cw.cpp: the sinks
 *  the dialog registers), the keyboard and the buttons, and stands in for the keyer: every text that reaches
 *  cw_encoder_send() is written down.
 *
 *  The text model (cw_console_qso.c):
 *  - a station's turn is read: the calls listed, the newest first, "sure" when sent after DE or twice; our own call
 *    never; the station that signed after DE; a report as figures (5NN is 599);
 *  - words that ran together are split ("CQDEDL1ABC"); each side's turn on a line of its own; a pause starts a line;
 *  - more text than it keeps: the oldest lines go, the newest stay;
 *  - {DX} and {RST} filled in, {CALL} left for the keyer; a message with {DX} and no station: refused.
 *
 *  The dialog, what is keyed and what is not:
 *  - a station heard for a long time, with calls, reports, even "{CALL}" and macro words in its text: nothing is sent
 *    to the keyer, whatever time passes; the station that signed is taken as DX;
 *  - letters typed: nothing sent until Enter; Enter sends the line once, in upper case;
 *  - not in CW: Enter, a message button and Send send nothing, and the typed line stays;
 *  - Call, Report and 73 without a station: nothing sent; with one: the message with the call and the report;
 *  - no callsign set: a message with {CALL} is not sent;
 *  - Esc and Stop while a line is keyed: the keyer stopped, the waiting lines dropped, and the text shows only what
 *    went out;
 *  - closing the console stops the keyer and the reading for it, and gives the text back;
 *  - our own keying by hand, read off the sidetone, is shown as ours and never as the station's (no call taken); what
 *    DeepCW read of the station just before, coming while we transmit, is the station's;
 *  - the Decoder button switches the one setting of both screens (cfg_cw_deep), DeepCW until it was changed, and the
 *    console starts no reader of its own: cw_deep_start() is not even there to link; no weight file: Classic;
 *  - Log QSO puts "CALL sent rcvd" in the log box and logs nothing itself; without a station it does nothing.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "lvgl/lvgl.h"
#include "app_window.h"
#include "button_bar.h"
#include "cfg/cfg_api.h"
#include "cw.h"
#include "cw_console_qso.h"
#include "cw_decoder.h"
#include "cw_deep.h"
#include "cw_encoder.h"
#include "cw_field.h"
#include "cw_tune_view.h"
#include "dialog_cw_console.h"
#include "fonts/font_select.h"
#include "gui_styles.h"
#include "key_input.h"
#include "msg_box.h"
#include "params/params.h"
#include "radio.h"
#include "radio_controls.h"
#include "scheduler.h"
#include "text_popup.h"
#include "theme.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---- What the dialog calls, stood in for ---- */

theme_shape_t theme_shape;

uint32_t theme_hex(theme_color_t c) {
    switch (c) {
#define FIRST(name, a, b, c, d) \
    case TC_##name:             \
        return a;
        THEME_COLORS(FIRST)
#undef FIRST
        default:
            return 0;
    }
}

params_t params;

static int32_t speed = 20, mode = radio_mode_cw, deep_setting = 1;

ParamInt         *cfg_key_speed = (ParamInt *)&speed;
ParamInt         *cfg_cw_deep   = (ParamInt *)&deep_setting;
ComputedParamInt *cfg_cur_mode  = (ComputedParamInt *)&mode;

int32_t param_i_get(const ParamInt *p) {
    return *(const int32_t *)p;
}

void param_i_set(ParamInt *p, int32_t v) {
    *(int32_t *)p = v;
}

int32_t cparam_i_get(const ComputedParamInt *p) {
    return *(const int32_t *)p;
}

/* Stored messages and two lines to fill the queue through the middle of a letter. */
static int stored = 4;

int params_msg_cw_list(char (*out)[PARAMS_MSG_CW_LEN], int max) {
    if (max > 0) {
        snprintf(out[0], PARAMS_MSG_CW_LEN, "%s", "{HIS} de {CALL} tu {LOG}");
    }
    if (max > 1) strcpy(out[1], "CAFÉ");
    if (max > 2) {
        memset(out[2], 'A', 62);
        out[2][62] = 0;
    }
    if (max > 3) strcpy(out[3], "12345É");
    for (int i = 4; i < stored && i < max; i++) snprintf(out[i], PARAMS_MSG_CW_LEN, "MSG %d", i + 1);
    return max < stored ? max : stored;
}

lv_obj_t *dialog_init(lv_obj_t *parent) {
    lv_obj_t *win = lv_obj_create(parent);

    lv_obj_remove_style_all(win);
    lv_obj_set_size(win, BOARD_DISP_W, DIALOG_H);
    lv_obj_set_pos(win, 0, DIALOG_Y);
    lv_obj_clear_flag(win, LV_OBJ_FLAG_SCROLLABLE);
    return win;
}

static int closed;

void dialog_destruct() {
    closed++;
}

void buttons_load_page(buttons_page_t *page) {
    (void)page;
}

void buttons_refresh(button_data_t *data) {
    (void)data;
}

void button_next_page_cb(button_data_t *data) {
    (void)data;
}

lv_group_t *keyboard_group;

static char note[128];      /* the last message shown */

void msg_update_text_fmt(const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(note, sizeof(note), fmt, ap);
    va_end(ap);
}

uint16_t radio_change_vol(int16_t df) {
    (void)df;
    return 0;
}

static radio_state_t radio_state = RADIO_RX;

radio_state_t radio_get_state() {
    return radio_state;
}

lv_style_t msg_style, dialog_item_focus_style;
lv_color_t bg_color;

bool keyboard_ready(void) { return false; }

/* The keyer: every send written down; keying_on leaves it on the line until told */
static char     sent_log[8][512];
static int      sends, stops;
static bool     keying_on;
static int      key_at;
static unsigned send_no, done_no;
static cw_encoder_state_t keyer = CW_ENCODER_IDLE;

static bool refused, refuse_first_key;
static unsigned keyed_no;
bool radio_key_refused(int32_t *hz) {
    if (hz) *hz = 7100000;
    return refused;
}
bool radio_say_no_tx(const char *what, int32_t hz, bool now) {
    (void)what; (void)hz; (void)now;
    return true;
}
bool radio_say_no_data(const char *what, bool now) { (void)what; (void)now; return false; }
const char *cw_field_dx_call(void) { return "DL1ABC"; }
unsigned cw_encoder_keyed(void) { return keyed_no; }
unsigned cw_encoder_sending(void) { return keyer == CW_ENCODER_IDLE ? 0 : send_no; }

unsigned cw_encoder_send(const char *text, bool beacon) {
    (void)beacon;
    if (sends < 8) {
        snprintf(sent_log[sends], sizeof(sent_log[0]), "%s", text);
    }
    sends++;
    send_no++;
    if (!refuse_first_key) keyed_no = send_no;
    key_at = 0;
    if (keying_on) {
        keyer = CW_ENCODER_SEND;
    } else if (!refuse_first_key) {
        done_no = send_no;      /* keyed to its end at once */
    }
    return send_no;
}

void cw_encoder_stop() {
    stops++;
    keyer = CW_ENCODER_IDLE;
}

cw_encoder_state_t cw_encoder_state() {
    return keyer;
}

int cw_encoder_sent() {
    return keyer == CW_ENCODER_IDLE ? 0 : key_at;
}

unsigned cw_encoder_done(void) {
    return done_no;
}

/* What reads the band (cw.cpp): the sinks the dialog registers; DeepCW, when chosen and there, while it reads for the
 * console */
static void (*sink_text)(const char *, bool);
static void (*sink_wpm)(int);
static void (*deep_ahead)(const char *);
static bool   deep_there = true;

void cw_decoder_set_sink(void (*text)(const char *, bool), void (*wpm)(int)) {
    sink_text = text;
    sink_wpm  = wpm;
}

void cw_console_set(void (*ahead)(const char *)) {
    deep_ahead = ahead;
}

bool cw_reads_deep(void) {
    return deep_setting && deep_there;
}

bool cw_deep_running(void) {
    return deep_ahead && cw_reads_deep();
}

float cw_get_snr(void) {
    return 21.0f;
}

int cw_get_wpm(void) {
    return 24;
}

static bool tone_there = true;

bool cw_tune_recent(int *hz) {
    *hz = 30;
    return tone_there;
}

static int zaps;

void controls_cw_zap(button_data_t *data) {
    (void)data;
    zaps++;
}

int cw_deep_step_ms(void) {
    return 200;
}

int cw_deep_period_ms(void) {
    return 1000;
}

/* The scheduler: at once, on this thread */
bool scheduler_put(scheduler_fn_t fn, void *arg, size_t arg_size) {
    (void)arg_size;
    fn(arg);
    return true;
}

static char log_line[64];
static int  log_opened, logged;
static bool save = true;

bool cw_field_log_qso(const char *line) {
    if (!save) return false;
    snprintf(log_line, sizeof(log_line), "%s", line);
    logged++;
    return true;
}

void cw_field_log_open_with(const char *line) {
    snprintf(log_line, sizeof(log_line), "%s", line);
    log_opened++;
}

const char *i18n_font(void) {
    return NULL;
}

static uint32_t now = 1000;

uint32_t lv_tick_get(void) {
    return now;
}

uint32_t lv_tick_elaps(uint32_t prev_tick) {
    return now - prev_tick;
}

/* ---- The test ---- */

static int cases, good;

static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    cases++;
    good += ok;
    printf("%s ", ok ? "  ok " : "  BAD");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
    fflush(stdout);
}

static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *px) {
    (void)a;
    (void)px;
    lv_disp_flush_ready(d);
}

static void display(void) {
    static lv_disp_draw_buf_t draw_buf;
    static lv_disp_drv_t      drv;
    static lv_color_t         px[800 * 480];

    lv_init();
    lv_style_init(&msg_style);
    lv_style_init(&dialog_item_focus_style);
    lv_disp_draw_buf_init(&draw_buf, px, NULL, 800 * 480);
    lv_disp_drv_init(&drv);
    drv.hor_res  = 800;
    drv.ver_res  = 480;
    drv.flush_cb = flush;
    drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&drv);
    keyboard_group = lv_group_create();
}

/* Time passes: the dialog's timer runs, the screen is drawn */
static void pass(int ms) {
    for (; ms > 0; ms -= 50) {
        now += 50;
        lv_timer_handler();
    }
    lv_refr_now(NULL);
}

static void key(uint32_t k) {
    lv_event_send(dialog_cw_console->obj, LV_EVENT_KEY, &k);
}

static void type(const char *s) {
    for (; *s; s++) {
        key((uint32_t)*s);
    }
}

/* The button at page (0: the first) and place 1 to 4, pressed */
static button_data_t *button(int page, int place) {
    buttons_page_t *p = dialog_cw_console->btn_page;

    for (; page > 0; page--) {
        p = p->items[0]->next;
    }
    return p->items[place];
}

static void press(int page, int place) {
    button_data_t *b = button(page, place);

    b->press(b);
    pass(100);
}

static void open_console(void) {
    sends = stops = 0;
    keyer = CW_ENCODER_IDLE;
    note[0] = 0;
    dialog_cw_console->construct_cb(lv_scr_act());
    dialog_cw_console->run = true;      /* as app_window.c marks an open window */
    pass(200);
}

static void close_console(void) {
    dialog_cw_console->destruct_cb();
    dialog_cw_console->run = false;
    lv_obj_del(dialog_cw_console->obj);
    dialog_cw_console->obj = NULL;
}

/* The line of the input field and the log label's text, as the dialog laid them out: the box is the fifth child
 * (head, info, tuning bar, its label, the box), the line the seventh */
static const char *typed(void) {
    return lv_textarea_get_text(lv_obj_get_child(dialog_cw_console->obj, 6));
}

static const char *shown(void) {
    return lv_label_get_text(lv_obj_get_child(lv_obj_get_child(dialog_cw_console->obj, 4), 0));
}

static const char *qso_row(void) {
    return lv_label_get_text(lv_obj_get_child(dialog_cw_console->obj, 5));
}

/* The Decoder button: page 3, place 3 */
static const char *reader(void) {
    const char *l = button(2, 3)->label_fn(), *name = strchr(l, '\n');

    return name ? name + 1 : l;
}

static void model(void) {
    char out[128], call[CWQ_CALL];

    puts("The text model");
    cwq_clear("ON6URE");
    cwq_add(CWQ_RX, "CQ CQ DE DL1ABC DL1ABC K ");
    check(cwq_call(0) && !strcmp(cwq_call(0), "DL1ABC") && cwq_call_sure(0) && !cwq_call(1), "a CQ: its call, sure");
    check(!strcmp(cwq_sender(), "DL1ABC"), "the station that signed after DE");
    cwq_add(CWQ_RX, "ON6URE DE DL1ABC UR 5NN 5NN ");
    check(!cwq_call(1), "our own call is not listed");
    check(!strcmp(cwq_report(), "599"), "5NN is 599: [%s]", cwq_report());
    cwq_add(CWQ_RX, "UR 579 ");
    check(!strcmp(cwq_report(), "579"), "the last report: [%s]", cwq_report());
    cwq_add(CWQ_RX, "QRZ F5XYZ ");
    check(cwq_call(0) && !strcmp(cwq_call(0), "F5XYZ") && !cwq_call_sure(0) && !strcmp(cwq_call(1), "DL1ABC"),
          "a call sent once: listed first, not sure");
    check(!strcmp(cwq_sender(), "DL1ABC"), "and not the station on the key");

    cwq_clear("ON6URE");
    cwq_add(CWQ_RX, "CQDEDL1ABC DL1ABC ");
    check(strstr(cwq_text(), "CQ DE DL1ABC DL1ABC") != NULL, "words that ran together are split: [%s]", cwq_text());

    cwq_clear("ON6URE");
    cwq_add(CWQ_RX, "CQ DE DL1ABC K ");
    cwq_add(CWQ_TX, "DL1ABC DE ON6URE ");
    cwq_add(CWQ_RX, "ON6URE GM");
    check(!strcmp(cwq_text(), "CQ DE DL1ABC K\nDL1ABC DE ON6URE\nON6URE GM"), "each turn on its line: [%s]", cwq_text());
    check(cwq_side(0) == CWQ_RX && cwq_side(16) == CWQ_TX && cwq_side(strlen(cwq_text()) - 1) == CWQ_RX,
          "whose each line is");
    cwq_break();
    cwq_add(CWQ_RX, " TU");
    check(!strcmp(cwq_text() + strlen(cwq_text()) - 12, "ON6URE GM\nTU"), "a pause starts a line: [%s]", cwq_text());

    cwq_clear("ON6URE");
    for (int i = 0; i < 400; i++) {
        char w[24];

        snprintf(w, sizeof(w), "W%d ", i);
        cwq_add(i % 7 == 3 ? CWQ_TX : CWQ_RX, w);
    }
    cwq_add(CWQ_RX, "THE END ");
    check(strlen(cwq_text()) <= CWQ_TEXT && strstr(cwq_text(), "W399") && strstr(cwq_text(), "THE END")
              && !strstr(cwq_text(), "W0 "),
          "more than it keeps: %zu characters, the newest there", strlen(cwq_text()));

    check(cwq_expand("{dx} de {CALL} ur {RST} {rst} bk", "dl1abc", "579", out, sizeof(out))
              && !strcmp(out, "DL1ABC DE {CALL} UR 57N 57N BK"),
          "{DX} and {RST} filled in, {CALL} left: [%s]", out);
    check(!cwq_expand("{DX} DE {CALL}", "", "599", out, sizeof(out)) && !out[0], "{DX} without a station: refused");
    check(!cwq_expand("{HIS} TU", NULL, "599", out, sizeof(out)) && !out[0], "{HIS} without a station: refused");
    check(!cwq_expand("{DX} {DX} {DX}", "DL1ABC", "599", out, 12) && !out[0], "a message that does not fit: refused");
    check(cwq_is_call(" dl1abc ", call) && !strcmp(call, "DL1ABC") && !cwq_is_call("CQ TEST", call)
              && !cwq_is_call("", call) && !cwq_is_call("HELLO", call),
          "a call and nothing else");
}

static void hear(const char *text) {
    sink_text(text, false);
}

static void dialog(void) {
    puts("The dialog");
    snprintf(params.callsign.x, sizeof(params.callsign.x), "%s", "ON6URE");
    fonts_apply(FONT_SONY);

    open_console();
    check(deep_ahead && sink_text && deep_setting == 1 && !strcmp(reader(), "DeepCW"),
          "open: read for the console, by DeepCW [%s]", reader());

    /* a long turn of the station, with everything in it that could look like a command */
    hear("CQ CQ DE DL1ABC DL1ABC K ");
    for (int i = 0; i < 40; i++) {
        hear("ON6URE DE DL1ABC UR 5NN 5NN {CALL} {DX} SEND CQ K ");
        deep_ahead("ON6");
        pass(1000);
    }
    check(sends == 0, "a station heard for 40 s: nothing sent to the keyer (%d)", sends);
    check(strstr(qso_row(), "DL1ABC") && strstr(qso_row(), "599"), "its call is the DX, its report read: [%s]", qso_row());
    check(strstr(shown(), "DL1ABC") && !strcmp(shown() + strlen(shown()) - 3, "ON6"),
          "its text is shown, and behind it what is read ahead");
    deep_ahead("");
    pass(100);
    check(strcmp(shown() + strlen(shown()) - 3, "ON6"), "which goes once it is settled");

    type("dl1abc gm");
    pass(3000);
    check(sends == 0 && !strcmp(typed(), "DL1ABC GM"), "typed: nothing sent before Enter [%s]", typed());
    key(LV_KEY_ENTER);
    pass(300);
    check(sends == 1 && !strcmp(sent_log[0], "DL1ABC GM ") && !typed()[0], "Enter: the line sent once [%s]", sent_log[0]);
    pass(3000);
    check(sends == 1, "and not again");
    check(strstr(cwq_text(), "\nDL1ABC GM") != NULL, "it is in the text, on our line");

    mode = radio_mode_usb;
    type("test");
    key(LV_KEY_ENTER);
    press(1, 1);
    press(0, 1);
    pass(2000);
    check(sends == 1 && !strcmp(typed(), "TEST") && strstr(note, "CW"), "not in CW: nothing sent, the line stays [%s]", note);
    mode = radio_mode_cw;
    pass(2000);
    check(sends == 1, "back in CW: still nothing by itself");
    key(LV_KEY_BACKSPACE);
    key(LV_KEY_BACKSPACE);
    key(LV_KEY_BACKSPACE);
    key(LV_KEY_BACKSPACE);

    press(1, 2);
    check(sends == 2 && !strcmp(sent_log[1], "DL1ABC DE ON6URE ON6URE K "), "Call: [%s]", sent_log[1]);
    press(2, 1);    /* RST: 589 */
    press(1, 3);
    check(sends == 3 && !strcmp(sent_log[2], "DL1ABC DE ON6URE UR 58N 58N BK "), "Report, RST a step down: [%s]", sent_log[2]);
    press(3, 1);
    check(sends == 4 && !strcmp(sent_log[3], "DL1ABC DE ON6URE TU "), "a MSG > CW message, {HIS} the DX: [%s]", sent_log[3]);

    check(logged == 1 && !strcmp(log_line, "DL1ABC 589 599"), "{LOG} takes the console's Log QSO line [%s]", log_line);
    hear("TU ");
    pass(200);
    check(strstr(qso_row(), "none") && strstr(qso_row(), "DL1ABC") && strstr(qso_row(), "589"),
          "{LOG} clears DX and keeps the calls heard and reports [%s]", qso_row());
    press(3, 1);
    check(sends == 4 && logged == 1 && strstr(note, "DX"), "the previous station is no longer {HIS}");
    press(0, 4); /* select the call from the list again */
    press(2, 2);
    check(log_opened == 1 && !strcmp(log_line, "DL1ABC 589 599"), "Log QSO: the box with [%s], nothing logged by itself", log_line);

    refused = true;
    press(3, 1);
    refused = false;
    pass(300);
    check(sends == 4 && logged == 1, "a refused {LOG} neither starts the keyer nor waits for a new frequency");

    /* Esc while a line is on the key and another waits */
    keying_on = true;
    type("first line");
    key(LV_KEY_ENTER);
    pass(200);
    press(3, 1);   /* a queued {LOG}, stopped before its send */
    type("second");
    key(LV_KEY_ENTER);
    key_at = 5;
    pass(300);
    check(sends == 5 && keyer == CW_ENCODER_SEND, "a line on the key, one waiting");
    stops = 0;
    key(LV_KEY_ESC);
    pass(500);
    check(stops >= 1 && keyer == CW_ENCODER_IDLE && sends == 5 && closed == 0, "Esc: the keyer stopped, the waiting line dropped, the console stays");
    check(strstr(cwq_text(), "FIRST") && !strstr(cwq_text(), "FIRST LINE") && !strstr(cwq_text(), "SECOND"),
          "the text has what went out, no more");
    pass(3000);
    check(sends == 5 && logged == 1, "nothing sent or logged after the stop");

    type("again");
    key(LV_KEY_ENTER);
    pass(200);
    stops = 0;
    press(0, 2);
    check(stops >= 1 && keyer == CW_ENCODER_IDLE && logged == 1, "Stop: the keyer stopped, no stale log");
    keying_on = false;
    refuse_first_key = true;
    press(3, 1);
    pass(300);
    check(sends == 7 && logged == 1 && !strstr(qso_row(), "none"), "a refused first key keeps DX");
    refuse_first_key = false;

    press(0, 3);
    check(zaps == 1, "Zero: the dial onto the tone followed");
    tone_there = false;
    press(0, 3);
    check(zaps == 1, "Zero without a tone: nothing");
    tone_there = true;

    key(LV_KEY_ESC);
    check(closed == 1, "Esc with nothing on the key: the console closes");
    stops = 0;
    close_console();
    check(stops >= 1 && !deep_ahead && !sink_text && deep_setting == 1,
          "closed: keyer stopped, the reading and its text given back, the setting as it was");

    /* a new console: no station, no callsign */
    open_console();
    press(1, 2);
    press(1, 3);
    press(1, 4);
    press(3, 1);
    check(sends == 0 && strstr(note, "DX"), "Call, Report, 73, {HIS} without a station: nothing sent [%s]", note);
    press(2, 2);
    check(log_opened == 1, "Log QSO without a station: nothing");
    type("f5xyz");
    press(0, 4);
    check(strstr(qso_row(), "F5XYZ") && !typed()[0] && sends == 0, "DX: the call typed is the station, not sent");
    params.callsign.x[0] = 0;
    press(1, 2);
    check(sends == 0 && strstr(note, "callsign"), "no callsign set: a message with {CALL} is not sent [%s]", note);
    snprintf(params.callsign.x, sizeof(params.callsign.x), "%s", "ON6URE");

    /* our own keying by hand: the classic decoder reads the sidetone */
    radio_state = RADIO_TX;
    sink_text("DL1ABC DE ON6URE ", true);
    pass(300);
    check(cwq_side(0) == CWQ_KEY && !cwq_call(0) && sends == 0, "keyed by hand: shown as ours, no call taken from it");
    hear("QRZ DE G4AAA ");
    radio_state = RADIO_RX;
    pass(300);
    check(cwq_side(strlen(cwq_text()) - 1) == CWQ_RX && cwq_call(0) && !strcmp(cwq_call(0), "G4AAA") && sends == 0,
          "DeepCW's text of the station just before, given while we transmit: the station's [%s]", cwq_text());
    press(0, 4);
    press(0, 4);
    check(!strstr(qso_row(), "F5XYZ"), "DX pressed again with no call heard: none");

    /* Classic: the main screen's setting, and that decoder's text, which is ours in TX */
    note[0] = 0;
    press(2, 3);
    check(deep_setting == 0 && !strcmp(reader(), "Classic") && !note[0], "Decoder: Classic, kept as the setting");
    hear("CQ DE DL1ABC DL1ABC K ");
    pass(300);
    check(strstr(cwq_text(), "CQ DE DL1ABC DL1ABC K") && sends == 0, "Classic: that decoder's text is shown");
    radio_state = RADIO_TX;
    hear("F5XYZ ");
    radio_state = RADIO_RX;
    pass(300);
    check(cwq_side(strlen(cwq_text()) - 1) == CWQ_KEY && strcmp(cwq_call(0), "F5XYZ"), "Classic, in TX: our own keying");
    close_console();
    open_console();
    check(deep_setting == 0 && !strcmp(reader(), "Classic"), "opened again: still Classic");
    press(2, 3);
    check(deep_setting == 1 && !strcmp(reader(), "DeepCW") && !note[0], "Decoder: DeepCW again");
    close_console();

    deep_there = false;
    open_console();
    check(deep_setting == 1 && !strcmp(reader(), "Classic") && strstr(note, "Classic"), "no weight file: Classic [%s]", note);
    hear("CQ DE DL1ABC DL1ABC K ");
    pass(300);
    check(strstr(cwq_text(), "CQ DE DL1ABC DL1ABC K") && sends == 0, "and that decoder's text is shown");
    press(0, 1);
    check(textarea_window_on_screen_keys() && sends == 0, "Send with an empty line opens the keyboard");
    textarea_window_set("DRAFT");
    check(!dialog_cw_console_message(2) && !sends, "CapsLock+2 while typing in the popup does nothing");
    press(2, 2);
    check(log_opened == 1 && !strcmp(textarea_window_get(), "DRAFT"), "Log QSO leaves the draft alone");
    textarea_window_cancel();
    check(lv_group_get_focused(keyboard_group) == dialog_cw_console->obj, "Cancel returns to the console");
    press(2, 2);
    check(log_opened == 2, "Log QSO works after Cancel");
    press(0, 1);
    check(textarea_window_on_screen_keys() && sends == 0, "Send reopens the keyboard");
    textarea_window_set("TEST");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    check(sends == 1 && !strcmp(sent_log[0], "TEST "), "OK reads the new field");
    close_console();
    check(!lv_obj_get_child_cnt(lv_scr_act()), "No window left over");

    open_console();
    press(3, 2);
    check(sends == 1 && !strcmp(sent_log[0], "CAFÉ "), "Stored message keeps its final accented letter");
    keyer = CW_ENCODER_SEND;
    for (int i = 0; i < 8; i++) press(3, 3);    /* 504 bytes, six left before space and NUL */
    press(3, 4);
    keyer = CW_ENCODER_IDLE;
    pass(200);
    check(sends == 2 && !strcmp(sent_log[1] + 504, "12345 "), "No partial letter at the queue limit");
    close_console();
}

static void shortcuts(void) {
    int before = logged;

    check(!dialog_cw_console_message(1), "a closed console leaves number chords alone");
    stored = 8;
    open_console();
    mode = radio_mode_cwr;
    type("draft 8");
    check(dialog_cw_console_message(8) && sends == 1 && !strcmp(sent_log[0], "MSG 8 ") &&
          !strcmp(typed(), "DRAFT 8"), "CapsLock+8 uses the second MSG page and keeps the draft");
    lv_group_remove_obj(dialog_cw_console->obj);
    check(!dialog_cw_console_message(2) && sends == 1, "no shortcut without keyboard focus");
    close_console();

    stored = 4;
    open_console();
    dialog_cw_console_message(8);
    dialog_cw_console_message(1);
    check(!sends && strstr(note, "DX"), "an absent slot and a missing {HIS} send nothing");
    mode = radio_mode_usb;
    dialog_cw_console_message(2);
    mode = radio_mode_cw;
    pass(200);
    check(!sends && strstr(note, "CW"), "a shortcut outside CW queues nothing");
    hear("CQ DE DL1EJD DL1EJD K ");
    save = false;
    dialog_cw_console_message(1);
    pass(200);
    check(sends == 1 && !strcmp(sent_log[0], "DL1EJD DE ON6URE TU ") && logged == before &&
          !strstr(qso_row(), "none"), "CapsLock+1 uses the console DX and a failed save keeps it");
    save = true;
    keyer = CW_ENCODER_SEND;
    dialog_cw_console_message(1);
    type("DL1EJD/P");
    press(0, 4);
    check(sends == 1 && logged == before, "the shortcut waits behind the current send");
    keyer = CW_ENCODER_IDLE;
    pass(300);
    check(sends == 2 && logged == before + 1 && !strcmp(log_line, "DL1EJD 599 ") &&
          strstr(qso_row(), "DL1EJD/P"), "a queued log saves the original call and keeps the new DX");
    dialog_cw_console_message(1);
    pass(300);
    check(sends == 3 && logged == before + 2 && strstr(qso_row(), "none"),
          "CapsLock+1 logs once and clears the matching DX");
    hear("DE G4AAA G4AAA K ");
    pass(200);
    check(!strstr(qso_row(), "none") && strstr(qso_row(), "G4AAA"), "a fresh DE fills DX again");
    close_console();
}

int main(void) {
    display();
    model();
    dialog();
    shortcuts();
    printf("cw console: %d of %d%s\n", good, cases, good == cases ? ": OK" : ": FAILED");
    return good == cases ? 0 : 1;
}
