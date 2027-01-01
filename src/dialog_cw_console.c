/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the CW Console: a CW QSO on one screen. What the station sends is read and shown as it comes, what we
 *  send is typed or picked and keyed, each turn on its own line; over it how well the station is tuned and read,
 *  under it the station worked, the reports and the calls heard.
 *
 *  The idea of one CW screen with a neural decoder, the station's call and report picked out of the text and
 *  ready-made QSO messages is YO2CR CW's, Liviu Robert Corseanschi's Windows program (https://yo2cr.ro), as its
 *  manual describes it; none of its code is here (it is not published). The neural reader is e04's DeepCW (MIT),
 *  run by our own C code (src/deepcw, cw_deep.c).
 *
 *  Reading: DeepCW, or the classic CW decoder with the Decoder button. That is the main screen's setting and the main
 *  screen's reader (cw.cpp): while the console is open their text comes here. The classic decoder always runs beside
 *  DeepCW: it follows the tone (the tuning bar, Zero, the bins DeepCW reads), measures the speed and reads our own
 *  keying off the sidetone while we send by hand.
 *
 *  Sending: a typed line with Enter or Send, a message button or CapsLock plus a number. Nothing is keyed by
 *  itself, and never from what was decoded. It goes through the keyer (cw_encoder.c) as the CW Keyboard's does,
 *  with every guard of it and of the radio (the mode, the band limits, KEY Train, the TX time limit).
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "dialog_cw_console.h"

#include "buttons.h"
#include "cfg/cfg_api.h"
#include "cw.h"
#include "cw_console_qso.h"
#include "cw_decoder.h"
#include "cw_deep.h"
#include "cw_encoder.h"
#include "cw_macro.h"
#include "cw_field.h"
#include "cw_parse.h"
#include "cw_tune_view.h"
#include "events.h"
#include "keyboard.h"
#include "msg.h"
#include "params/params.h"
#include "radio.h"
#include "radio_controls.h"
#include "recolor_rows.h"
#include "scheduler.h"
#include "styles.h"
#include "textarea_window.h"
#include "theme.h"
#include "voice.h"

#include <ctype.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TIMER_MS     100
#define LINE_MAX     64
#define TEXT_W       (DIALOG_W - 20)
#define LINES_SHOWN  9          /* the newest lines laid out: the box holds fewer rows */
#define RUNS         160
#define OWN_MS       700        /* a character decoded this long after the radio left TX is still our sidetone's */
#define PAUSE_MS     4000       /* no text for this long: the next starts a new line */
#define TUNE_SPAN_HZ 60         /* the tuning bar's ends */

static void construct_cb(lv_obj_t *parent);
static void destruct_cb(void);
static void key_cb(lv_event_t *e);
static void send_btn_cb(button_data_t *btn);
static void stop_btn_cb(button_data_t *btn);
static void zero_btn_cb(button_data_t *btn);
static void dx_btn_cb(button_data_t *btn);
static void macro_btn_cb(button_data_t *btn);
static void rst_btn_cb(button_data_t *btn);
static void rst_hold_cb(button_data_t *btn);
static void log_btn_cb(button_data_t *btn);
static void deep_btn_cb(button_data_t *btn);
static void clear_btn_cb(button_data_t *btn);
static void msg_btn_cb(button_data_t *btn);
static void timer_cb(lv_timer_t *t);

/* The station worked, the report we send */
static char dx[CWQ_CALL];
static char rst_sent[4] = "599";

static const char *rst_label(void) {
    static char l[16];

    snprintf(l, sizeof(l), "RST:\n%s", rst_sent);
    return l;
}

static const char *deep_label(void) {
    return cw_reads_deep() ? "Decoder:\nDeepCW" : "Decoder:\nClassic";
}

/* The QSO's usual turns: {DX} the station's call, {RST} our report, {CALL} our own call */
static const char *const macros[] = {
    "CQ CQ DE {CALL} {CALL} K",
    "{DX} DE {CALL} {CALL} K",
    "{DX} DE {CALL} UR {RST} {RST} BK",
    "{DX} TU 73 DE {CALL} E E",
};

/* Its label until construct_cb()'s pages_load(): the window loads the first page before it calls that */
static button_data_t btn_p1    = {.type = BTN_TEXT, .label = "(CONSOLE 1:3)", .press = button_next_page_cb};
static button_data_t btn_send  = {.type = BTN_TEXT, .label = "Send", .press = send_btn_cb};
static button_data_t btn_stop  = {.type = BTN_TEXT, .label = "Stop", .press = stop_btn_cb};
static button_data_t btn_zero  = {.type = BTN_TEXT, .label = "Zero", .press = zero_btn_cb};
static button_data_t btn_dx    = {.type = BTN_TEXT, .label = "DX", .press = dx_btn_cb};

static button_data_t btn_p2    = {.type = BTN_TEXT, .press = button_next_page_cb};
static button_data_t btn_macro[] = {
    {.type = BTN_TEXT, .label = "CQ", .press = macro_btn_cb},
    {.type = BTN_TEXT, .label = "Call", .press = macro_btn_cb},
    {.type = BTN_TEXT, .label = "Report", .press = macro_btn_cb},
    {.type = BTN_TEXT, .label = "73", .press = macro_btn_cb},
};

static button_data_t btn_p3    = {.type = BTN_TEXT, .press = button_next_page_cb};
static button_data_t btn_rst   = {.type = BTN_TEXT_FN, .label_fn = rst_label, .press = rst_btn_cb, .hold = rst_hold_cb};
static button_data_t btn_log   = {.type = BTN_TEXT, .label = "Log QSO", .press = log_btn_cb};
static button_data_t btn_deep  = {.type = BTN_TEXT_FN, .label_fn = deep_label, .press = deep_btn_cb};
static button_data_t btn_clear = {.type = BTN_TEXT, .label = "Clear", .press = clear_btn_cb};

static buttons_page_t page_1 = {{&btn_p1, &btn_send, &btn_stop, &btn_zero, &btn_dx}};
static buttons_page_t page_2 = {{&btn_p2, &btn_macro[0], &btn_macro[1], &btn_macro[2], &btn_macro[3]}};
static buttons_page_t page_3 = {{&btn_p3, &btn_rst, &btn_log, &btn_deep, &btn_clear}};

/* The MSG > CW messages, as the CW Keyboard has them: up to eight, four a page, after the console's own pages */
#define MSGS 8
static int            msg_count;
static char           msgs[MSGS][PARAMS_MSG_CW_LEN];
static char           msg_label[MSGS][16];
static button_data_t  btn_msg[MSGS];
static buttons_page_t page_msg[2];
static button_data_t  btn_pm[2] = {
    {.type = BTN_TEXT, .press = button_next_page_cb},
    {.type = BTN_TEXT, .press = button_next_page_cb},
};

static void pages_load(void) {
    static char p_label[5][32];
    int         np, pages;

    msg_count = params_msg_cw_list(msgs, MSGS);
    np        = (msg_count + 3) / 4;
    pages     = 3 + np;

    for (int i = 0; i < MSGS; i++) {
        btn_msg[i] = (button_data_t){.type = BTN_TEXT, .label = msg_label[i], .press = msg_btn_cb};
        snprintf(msg_label[i], sizeof(msg_label[i]), "%.10s", msgs[i]);
        page_msg[i / 4].items[1 + i % 4] = i < msg_count ? &btn_msg[i] : NULL;
    }
    for (int k = 0; k < 5; k++) {
        snprintf(p_label[k], sizeof(p_label[k]), "(CONSOLE %d:%d)", k + 1, pages);
    }
    btn_p1.label = p_label[0];
    btn_p1.next  = &page_2;
    btn_p2.label = p_label[1];
    btn_p2.next  = &page_3;
    btn_p3.label = p_label[2];
    btn_p3.next  = np ? &page_msg[0] : &page_1;
    for (int k = 0; k < 2; k++) {
        btn_pm[k].label      = p_label[3 + k];
        btn_pm[k].next       = k + 1 < np ? &page_msg[k + 1] : &page_1;
        page_msg[k].items[0] = &btn_pm[k];
    }
}

static dialog_t dialog = {
    .run          = false,
    .construct_cb = construct_cb,
    .destruct_cb  = destruct_cb,
    .btn_page     = &page_1,
    .audio_cb     = NULL,
    .key_cb       = NULL,
};

dialog_t *dialog_cw_console = &dialog;

static lv_obj_t   *head, *info, *tune, *tune_lbl, *log_lbl, *qso_lbl, *input, *state_lbl;
static lv_timer_t *timer;
static bool        on_screen_kbd;
static bool        dirty;

/* Sending: the line on the key, and what waits behind it */
static char     sending[512];
static char     queue[512];
static char     queued_log[48]; /* Log QSO line captured with the message */
static unsigned send_no;        /* the keyer's number of the line on the key */
static int      send_seen;      /* how far the keyer was seen to get with it */
static int      shown_sent = -1;

/* What DeepCW reads of the last 2 s for now, shown ahead of the text */
static char ahead[128];

/* The time the radio was last seen transmitting (audio thread and timer) */
static _Atomic int64_t  tx_seen_ms;
static int64_t          rx_ms;          /* heard text last came then */
static int64_t          console_tx_ms;  /* a line of the console's was on the key then */

static int64_t now_ms(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static bool cw_mode(void) {
    int32_t m = cparam_i_get(cfg_cur_mode);

    return m == radio_mode_cw || m == radio_mode_cwr;
}

static bool busy(void) {
    return cw_encoder_state() != CW_ENCODER_IDLE;
}

/* ---- The text heard ---- */

typedef struct {
    bool own;       /* our keying, read off the sidetone */
    char text[63];
} rx_text_t;

/* The station worked, when none is set: the one that signed after DE */
static void rx_added(void) {
    if (!dx[0] && cwq_sender()[0]) {
        snprintf(dx, sizeof(dx), "%s", cwq_sender());
    }
    dirty = true;
}

/* LVGL thread. Our own keying comes from the classic decoder whichever reads the band: by hand it is shown as keyed,
 * the console's own lines are there already as sent */
static void rx_text(void *arg) {
    const rx_text_t *t = arg;

    if (!dialog.run) {
        return;
    }
    if (t->own) {
        /* the decoder gives a line's last letters a moment after the keyer is done with it */
        if (!sending[0] && now_ms() - console_tx_ms > 1500) {
            cwq_add(CWQ_KEY, t->text);
            dirty = true;
        }
    } else {
        int64_t now = now_ms();

        if (now - rx_ms > PAUSE_MS) {   /* the station was silent: its next turn on a new line */
            cwq_break();
        }
        rx_ms = now;
        cwq_add(CWQ_RX, t->text);
        rx_added();
    }
}

/* The text read, from the audio thread or DeepCW's. While DeepCW reads, our own keying comes marked (cw.cpp), and what
 * the station sent before our transmission may come in it. The classic decoder reads both: its text is ours in TX and
 * a moment after */
static void sink_text(const char *text, bool own) {
    rx_text_t t;
    int64_t   now = now_ms();

    if (radio_get_state() == RADIO_TX) {
        atomic_store(&tx_seen_ms, now);
    }
    t.own = own || (!cw_deep_running() && now - atomic_load(&tx_seen_ms) < OWN_MS);
    for (size_t at = 0, n = strlen(text); at < n; at += sizeof(t.text) - 1) {
        snprintf(t.text, sizeof(t.text), "%s", text + at);
        scheduler_put(rx_text, &t, sizeof(t));
    }
}

/* The decoder tells a speed only when it changes: the head asks for it (cw_get_wpm) */
static void sink_wpm(int wpm) {
    (void)wpm;
}

static void ahead_set(void *arg) {
    if (dialog.run && strcmp(ahead, arg)) {
        snprintf(ahead, sizeof(ahead), "%s", (const char *)arg);
        dirty = true;
    }
}

/* DeepCW's thread */
static void deep_ahead(const char *text) {
    char a[sizeof(ahead)];

    snprintf(a, sizeof(a), "%s", text);
    scheduler_put(ahead_set, a, strlen(a) + 1);
}

/* DeepCW chosen, and it could not start */
static void deep_note(void) {
    if (param_i_get(cfg_cw_deep) && !cw_reads_deep()) {
        msg_update_text_fmt("DeepCW is not on this card: Classic");
    }
}

/* ---- The view ---- */

static uint32_t word_color(const char *w, size_t n, bool finished) {
    if (finished && cw_parse_is_call(w, n) && cw_parse_confirmed(cwq_text(), w, n)) {
        return theme_hex(TC_accent);
    }
    if (finished) {
        cwp_class_t c = cw_parse_class(w, n);

        return theme_hex(c == CWP_ABBR ? TC_text_dim : c == CWP_RST ? TC_text_head : TC_text);
    }
    return theme_hex(TC_text);
}

/* The newest lines into the label: a heard line word by word in the words' colours (a call, a report, the usual
 * words), a sent one in the TX colour behind "> "; then the line on the key, bright up to the key, and what waits;
 * or what DeepCW reads ahead, faint. Each line cut into the label's rows with its colours (recolor_rows.h) */
static void show_text(void) {
    static char   buf[8192];
    recolor_run_t runs[RUNS];
    const char   *text = cwq_text(), *from = text + strlen(text);
    size_t        len = 0;
    lv_coord_t    w   = TEXT_W - 20;
    int           sent = busy() ? cw_encoder_sent() : 0, n_send = strlen(sending);
    uint32_t      tx = theme_hex(TC_tx), faint = theme_hex(TC_text_faint);

    for (int lines = 0; from > text; from--) {
        if (from[-1] == '\n' && ++lines == LINES_SHOWN) {
            break;
        }
    }
    buf[0] = 0;
    for (const char *line = from; *line || line == from;) {
        size_t     k    = strcspn(line, "\n");
        bool       last = !line[k];
        cwq_side_t who  = cwq_side(line - text);
        int        n    = 0;

        if (k && who != CWQ_RX) {
            runs[n++] = (recolor_run_t){"> ", 2, tx};
            runs[n++] = (recolor_run_t){line, k, tx};
        } else {
            for (size_t p = 0; p < k && n < RUNS - 4;) {
                size_t wl = strcspn(line + p, " \n"), sp = strspn(line + p + wl, " ");

                /* its blanks with the word: a row is never cut inside a run's colour mark */
                runs[n++] = (recolor_run_t){line + p, wl + sp, word_color(line + p, wl, line[p + wl] != 0)};
                p += wl + sp;
            }
        }
        if (last) {
            if (n_send || queue[0]) {
                bool fresh = k == 0;    /* our turn starts a line of its own */

                sent = sent > n_send ? n_send : sent;
                if (!fresh && len + 2 < sizeof(buf)) {
                    len += recolor_rows(buf + len, sizeof(buf) - len - 2, runs, n, lv_obj_get_style_text_font(log_lbl, 0),
                                        lv_obj_get_style_text_letter_space(log_lbl, 0), w);
                    buf[len++] = '\n';
                }
                n = 0;
                runs[n++] = (recolor_run_t){"> ", 2, tx};
                runs[n++] = (recolor_run_t){sending, (size_t)sent, tx};
                runs[n++] = (recolor_run_t){sending + sent, (size_t)(n_send - sent), theme_hex(TC_accent)};
                runs[n++] = (recolor_run_t){" ", 1, tx};
                runs[n++] = (recolor_run_t){queue, strlen(queue), faint};
            } else if (ahead[0]) {
                if (k && who != CWQ_RX) {   /* after our turn: theirs, on the next line */
                    len += recolor_rows(buf + len, sizeof(buf) - len - 2, runs, n, lv_obj_get_style_text_font(log_lbl, 0),
                                        lv_obj_get_style_text_letter_space(log_lbl, 0), w);
                    buf[len++] = '\n';
                    n = 0;
                }
                runs[n++] = (recolor_run_t){ahead, strlen(ahead), faint};
            }
        }
        if (n && len + 2 < sizeof(buf)) {
            len += recolor_rows(buf + len, sizeof(buf) - len - 2, runs, n, lv_obj_get_style_text_font(log_lbl, 0),
                                lv_obj_get_style_text_letter_space(log_lbl, 0), w);
        }
        if (last) {
            break;
        }
        if (len + 2 < sizeof(buf)) {
            buf[len++] = '\n';
        }
        line += k + 1;
    }
    buf[len] = 0;
    lv_label_set_text(log_lbl, buf);
}

/* The station worked, the reports and the calls heard, on one line */
static void show_qso(void) {
    char        line[256];
    int         n;
    const char *rr = cwq_report();

    n = snprintf(line, sizeof(line), "#%06x DX# #%06x %s#  #%06x RST# %s #%06x rcvd# %s", (unsigned)theme_hex(TC_text_dim),
                 (unsigned)theme_hex(dx[0] ? TC_accent : TC_text_faint), dx[0] ? dx : "none",
                 (unsigned)theme_hex(TC_text_dim), rst_sent, (unsigned)theme_hex(TC_text_dim), rr[0] ? rr : "---");
    for (int i = 0, any = 0; cwq_call(i) && n < (int)sizeof(line) - 40; i++) {
        if (!strcmp(cwq_call(i), dx)) {
            continue;
        }
        n += snprintf(line + n, sizeof(line) - n, "%s #%06x %s#",
                      any++ ? "" : "   ", (unsigned)theme_hex(cwq_call_sure(i) ? TC_text : TC_text_faint), cwq_call(i));
    }
    lv_label_set_text(qso_lbl, line);
}

static void show_state(void) {
    char  line[96];
    int   wpm = cw_get_wpm(), hz = 0, n;
    bool  tone = cw_tune_recent(&hz);
    bool  deep = cw_reads_deep();
    float snr  = cw_get_snr();

    lv_label_set_text_fmt(head, "CW CONSOLE  #%06x %i WPM#", (unsigned)theme_hex(TC_text), (int)param_i_get(cfg_key_speed));

    n = snprintf(line, sizeof(line), "%s", deep ? "DeepCW" : "Classic");
    if (deep && cw_deep_step_ms() > 0) {    /* its work: the time of a step, of each period */
        n += snprintf(line + n, sizeof(line) - n, " %d%%", 100 * cw_deep_step_ms() / cw_deep_period_ms());
    }
    if (wpm > 0) {
        n += snprintf(line + n, sizeof(line) - n, "  RX %d WPM", wpm);
    }
    if (tone) {
        snprintf(line + n, sizeof(line) - n, "  %s %d dB", snr >= 20 ? "good" : snr >= 12 ? "fair" : "weak", (int)snr);
    }
    lv_label_set_text(info, line);

    if (tone) {
        lv_label_set_text_fmt(tune_lbl, abs(hz) <= 10 ? "on tone" : "%d Hz off", abs(hz));
    } else {
        lv_label_set_text(tune_lbl, cw_mode() ? "no tone" : "");
    }
    lv_obj_invalidate(tune);

    if (!cw_mode()) {
        lv_label_set_text(state_lbl, "NOT CW");
        lv_obj_set_style_bg_color(state_lbl, TC(warn_bg), 0);
        lv_obj_set_style_text_color(state_lbl, TC(warn), 0);
    } else if (busy()) {
        lv_label_set_text(state_lbl, "ON AIR");
        lv_obj_set_style_bg_color(state_lbl, TC(tx_bg), 0);
        lv_obj_set_style_text_color(state_lbl, TC(text), 0);
    } else {
        lv_label_set_text(state_lbl, "READY");
        lv_obj_set_style_bg_color(state_lbl, TC(chip), 0);
        lv_obj_set_style_text_color(state_lbl, TC(text_head), 0);
    }
}

/* The tuning bar: the middle is the key tone, the mark the station, on the side the main screen's Tuner bars light
 * (cw_tune_view.c): green within 10 Hz, yellow within 20, red further off; no mark while no tone is followed */
static void tune_draw_cb(lv_event_t *e) {
    lv_draw_ctx_t     *ctx = lv_event_get_draw_ctx(e);
    lv_obj_t          *o   = lv_event_get_target(e);
    lv_draw_rect_dsc_t d;
    lv_area_t          a;
    lv_coord_t         w = lv_obj_get_width(o), h = lv_obj_get_height(o), mid = o->coords.x1 + w / 2;
    int                hz;

    lv_draw_rect_dsc_init(&d);
    d.bg_color = TC(text_faint);
    d.bg_opa   = LV_OPA_COVER;
    a = (lv_area_t){o->coords.x1, o->coords.y1 + h / 2 - 1, o->coords.x2, o->coords.y1 + h / 2};
    lv_draw_rect(ctx, &d, &a);
    d.bg_color = TC(text_dim);
    a = (lv_area_t){mid - 1, o->coords.y1, mid, o->coords.y2};
    lv_draw_rect(ctx, &d, &a);
    if (cw_tune_recent(&hz)) {
        lv_coord_t off = LV_CLAMP(-TUNE_SPAN_HZ, hz, TUNE_SPAN_HZ) * (w / 2 - 4) / TUNE_SPAN_HZ;

        d.bg_color = abs(hz) <= 10 ? TC(ok) : abs(hz) <= 20 ? TC(tune_good) : TC(err);
        d.radius   = 3;
        a = (lv_area_t){mid - off - 4, o->coords.y1 + 1, mid - off + 3, o->coords.y2 - 1};
        lv_draw_rect(ctx, &d, &a);
    }
}

/* ---- Sending ---- */

static void clear_dx(void) {
    dx[0] = 0;
    cwq_forget_sender();
    dirty = true;
}

static void log_macro(const char *line) {
    /* DX may have changed while this line waited behind another send. */
    size_t n = strcspn(line, " ");
    if (cw_field_log_qso(line) && strlen(dx) == n && !strncmp(dx, line, n)) {
        clear_dx();
    }
}

/* The line the keyer is done with goes to the text, as far as it was keyed; the next waiting line goes on the key.
 * Only lines the operator put in the queue ever get here */
static void timer_cb(lv_timer_t *t) {
    (void)t;
    if (radio_get_state() == RADIO_TX) {
        atomic_store(&tx_seen_ms, now_ms());
    }
    if (sending[0]) {
        console_tx_ms = now_ms();
    }
    if (busy()) {
        int s = cw_encoder_sent();

        send_seen = s > send_seen ? s : send_seen;
    } else {
        if (sending[0]) {
            if (cw_encoder_done() != send_no) {     /* stopped or refused: what went, no more */
                sending[send_seen < (int)strlen(sending) ? send_seen : (int)strlen(sending)] = 0;
            }
            cwq_add(CWQ_TX, sending);
            sending[0] = 0;
            dirty      = true;
        }
        if (queue[0] && cw_mode()) {
            snprintf(sending, sizeof(sending), "%s", queue);
            queue[0]  = 0;
            send_seen = 0;
            send_no   = cw_macro_send_queued(sending, queued_log, log_macro);
            if (!send_no) {         /* the keyer took nothing */
                sending[0] = 0;
            }
            dirty = true;
        }
    }
    cw_macro_poll_queued();
    int sent = busy() ? cw_encoder_sent() : -1;

    if (dirty || sent != shown_sent) {
        dirty      = false;
        shown_sent = sent;
        show_text();
        show_qso();
    }
    show_state();
}

static void log_line(char *line, size_t size) {
    snprintf(line, size, "%s %s %s", dx, rst_sent, cwq_report());
}

/* A line for the keyer, behind what waits: {DX} and {RST} filled in, then {CALL}, in upper case. False: not in CW,
 * or it asks for a station and none is set: nothing is queued */
static bool enqueue(const char *text) {
    char        line[256];
    const char *t, *log_call;
    size_t      len = strlen(queue);

    if (!cw_mode()) {
        msg_update_text_fmt("Set CW mode to transmit");
        return false;
    }
    if (!cwq_expand(text, dx, rst_sent, line, sizeof(line))) {
        msg_update_text_fmt("Set the DX call first");
        return false;
    }
    if (len >= sizeof(queue) - 1) return false;
    t = cw_macro_expand(line, dx, &log_call);
    if (strstr(t, "{CALL}")) {      /* cwq_expand() left it in upper case; the keyer has no callsign for it */
        msg_update_text_fmt("No callsign: Settings > General > STATION");
        return false;
    }
    if (!len) queued_log[0] = 0;
    if (log_call && !queued_log[0] && len + strlen(t) < sizeof(queue) - 1) {
        log_line(queued_log, sizeof(queued_log));
    }
    for (; *t && len < sizeof(queue) - 2; t++) {
        if (*t != '#') {
            queue[len++] = toupper((unsigned char)*t);
        }
    }
    if (((unsigned char)*t & 0xC0) == 0x80) {   /* the queue filled partway through a letter */
        while (len && ((unsigned char)queue[len - 1] & 0xC0) == 0x80) len--;
        if (len) len--;   /* drop its lead byte too */
    }
    queue[len++] = ' ';
    queue[len]   = 0;
    timer_cb(NULL);
    return true;
}

static void send_input(void) {
    const char *text = lv_textarea_get_text(input);

    if (*text && enqueue(text)) {
        lv_textarea_set_text(input, "");
    }
}

static void stop(void) {
    queue[0] = 0;
    if (busy()) {
        send_seen = cw_encoder_sent() > send_seen ? cw_encoder_sent() : send_seen;
    }
    cw_encoder_stop();
    timer_cb(NULL);
}

static void change_speed(int d) {
    int32_t v = param_i_get(cfg_key_speed) + d;

    if (v >= 5 && v <= 60) {
        param_i_set(cfg_key_speed, v);
    }
    show_state();
    voice_delay_say_text_fmt("%d W P M", (int)param_i_get(cfg_key_speed));
}

/* The on-screen keyboard, for a radio without one: the line typed there is sent with its OK */

static void osk_end(void) {
    textarea_window_close();
    on_screen_kbd = false;
    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);
}

static bool osk_ok(void) {
    const char *val = textarea_window_get();

    if (val && *val) {
        enqueue(val);
    }
    osk_end();
    return true;
}

static bool osk_cancel(void) {
    osk_end();
    return true;
}

static void osk_open(void) {
    if (on_screen_kbd) {
        return;
    }
    on_screen_kbd = true;
    lv_group_remove_obj(dialog.obj);    /* the text area gets the keys only when the window is out of the group */
    textarea_window_open(osk_ok, osk_cancel);
}

static void key_cb(lv_event_t *e) {
    uint32_t key = *((uint32_t *)lv_event_get_param(e));

    switch (key) {
        case LV_KEY_ENTER:
        case '\r':
            send_input();
            break;
        case LV_KEY_BACKSPACE:
            if (*lv_textarea_get_text(input)) {
                lv_textarea_del_char(input);
                voice_say_text_fmt("deleted");
            }
            break;
        case LV_KEY_ESC:
            if (busy() || queue[0]) {
                stop();
            } else {
                dialog_destruct();
            }
            break;
        case LV_KEY_LEFT:
        case LV_KEY_DOWN:
            change_speed(-1);
            break;
        case LV_KEY_RIGHT:
        case LV_KEY_UP:
            change_speed(1);
            break;
        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:
            radio_change_vol(-1);
            break;
        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT:
            radio_change_vol(1);
            break;
        default:
            if (key >= ' ' && key < 127 && key != '#') {
                char c[2] = {(char)toupper((int)key), 0};

                lv_textarea_add_text(input, c);
                voice_say_text_fmt("%s", c[0] == ' ' ? "space" : c);
            }
            break;
    }
}

/* MFK press: send the line, or type one on screen */
static void click_cb(lv_event_t *e) {
    lv_indev_t *indev = lv_indev_get_act();

    (void)e;
    if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_ENCODER) {
        return;
    }
    if (*lv_textarea_get_text(input)) {
        send_input();
    } else {
        osk_open();
    }
}

/* ---- The buttons ---- */

static void send_btn_cb(button_data_t *btn) {
    (void)btn;
    if (*lv_textarea_get_text(input)) {
        send_input();
    } else {
        osk_open();
    }
}

static void stop_btn_cb(button_data_t *btn) {
    (void)btn;
    stop();
}

/* The dial onto the station the decoder follows: it then sounds at the key tone (CW ZAP) */
static void zero_btn_cb(button_data_t *btn) {
    int hz;

    (void)btn;
    if (!cw_tune_recent(&hz)) {
        msg_update_text_fmt("No tone to zero on");
        return;
    }
    controls_cw_zap(NULL);
}

/* The station worked: a call typed on the line, else the next of the calls heard, after the last none */
static void dx_btn_cb(button_data_t *btn) {
    char call[CWQ_CALL];
    int  at = -1;

    (void)btn;
    if (cwq_is_call(lv_textarea_get_text(input), call)) {
        lv_textarea_set_text(input, "");
    } else {
        for (int i = 0; cwq_call(i); i++) {
            if (!strcmp(cwq_call(i), dx)) {
                at = i;
            }
        }
        snprintf(call, sizeof(call), "%s", cwq_call(at + 1) ? cwq_call(at + 1) : "");
    }
    if (call[0]) {
        snprintf(dx, sizeof(dx), "%s", call);
    } else {
        clear_dx();
    }
    msg_update_text_fmt(dx[0] ? "DX: %s" : "DX: none", dx);
    show_qso();
}

static void macro_btn_cb(button_data_t *btn) {
    enqueue(macros[btn - btn_macro]);
}

static void msg_btn_cb(button_data_t *btn) {
    enqueue(msgs[btn - btn_msg]);
}

bool dialog_cw_console_message(int n) {
    if (!dialog.run || textarea_window_is_open() || lv_group_get_focused(keyboard_group) != dialog.obj) {
        return false;
    }
    if (n >= 1 && n <= msg_count && msgs[n - 1][0]) {
        enqueue(msgs[n - 1]);
    }
    return true;
}

/* The report we send: the strength a step down at each press, 9 after 1; held, 599 again */
static void rst_btn_cb(button_data_t *btn) {
    rst_sent[1] = rst_sent[1] > '1' ? rst_sent[1] - 1 : '9';
    buttons_refresh(btn);
    show_qso();
}

static void rst_hold_cb(button_data_t *btn) {
    strcpy(rst_sent, "599");
    buttons_refresh(btn);
    show_qso();
}

/* The QSO into the log box, to look over and save: the station, our report, theirs if one was heard */
static void log_btn_cb(button_data_t *btn) {
    char line[48];

    (void)btn;
    if (!dx[0]) {
        msg_update_text_fmt("Set the DX call first");
        return;
    }
    if (textarea_window_is_open()) {
        msg_update_text_fmt("Close the keyboard first");
        return;
    }
    log_line(line, sizeof(line));
    cw_field_log_open_with(line);
}

/* The main screen's reader too: cw.cpp follows the setting */
static void deep_btn_cb(button_data_t *btn) {
    param_i_set(cfg_cw_deep, !cw_reads_deep());
    deep_note();
    buttons_refresh(btn);
}

static void clear_btn_cb(button_data_t *btn) {
    (void)btn;
    cwq_clear(params.callsign.x);
    dx[0]    = 0;
    ahead[0] = 0;
    strcpy(rst_sent, "599");
    buttons_refresh(&btn_rst);
    lv_textarea_set_text(input, "");
    dirty = true;
    timer_cb(NULL);
}

/* ---- The window ---- */

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color) {
    lv_obj_t *l = lv_label_create(parent);

    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

static void construct_cb(lv_obj_t *parent) {
    lv_coord_t box_h = DIALOG_H - 36 - 30 - 52;

    dialog.obj = dialog_init(parent);
    pages_load();
    buttons_load_page(&page_1);

    cwq_clear(params.callsign.x);
    dx[0] = ahead[0] = sending[0] = queue[0] = 0;
    strcpy(rst_sent, "599");
    rx_ms = console_tx_ms = 0;
    atomic_store(&tx_seen_ms, 0);
    shown_sent = -1;

    /* The head: the console and our speed; how the station is read; how it is tuned */
    head = label(dialog.obj, &sony_20, theme_hex(TC_text_head));
    lv_label_set_recolor(head, true);
    lv_obj_set_pos(head, 14, 8);
    info = label(dialog.obj, &sony_18, theme_hex(TC_text_dim));
    lv_obj_set_pos(info, 236, 10);
    tune = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(tune);
    lv_obj_set_size(tune, 120, 20);
    lv_obj_set_pos(tune, DIALOG_W - 14 - 100 - 8 - 120, 8);
    lv_obj_add_event_cb(tune, tune_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    tune_lbl = label(dialog.obj, &sony_18, theme_hex(TC_text_dim));
    lv_obj_set_width(tune_lbl, 100);
    lv_obj_set_style_text_align(tune_lbl, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(tune_lbl, DIALOG_W - 14 - 100, 10);

    /* The text, the newest at the bottom */
    lv_obj_t *box = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, DIALOG_W - 20, box_h);
    lv_obj_set_pos(box, 10, 36);
    lv_obj_set_style_bg_color(box, TC(panel), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(box, TC(panel_border), 0);
    lv_obj_set_style_border_width(box, theme_shape.border, 0);
    lv_obj_set_style_radius(box, 8, 0);
    lv_obj_set_style_pad_all(box, 8, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    log_lbl = label(box, &sony_22, theme_hex(TC_text));
    lv_label_set_recolor(log_lbl, true);
    lv_label_set_long_mode(log_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(log_lbl, TEXT_W - 20);
    lv_obj_align(log_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    /* The station worked, the reports, the calls heard */
    qso_lbl = label(dialog.obj, &sony_20, theme_hex(TC_text));
    lv_label_set_recolor(qso_lbl, true);
    lv_label_set_long_mode(qso_lbl, LV_LABEL_LONG_CLIP);
    lv_obj_set_size(qso_lbl, DIALOG_W - 28, 26);
    lv_obj_set_pos(qso_lbl, 14, 36 + box_h + 4);

    /* The line to send and the state */
    input = lv_textarea_create(dialog.obj);
    lv_obj_remove_style(input, NULL, LV_STATE_ANY | LV_PART_MAIN);
    lv_obj_set_size(input, DIALOG_W - 20 - 166, 42);
    lv_obj_set_pos(input, 10, DIALOG_H - 48);
    lv_obj_set_style_bg_color(input, TC(side), 0);
    lv_obj_set_style_bg_opa(input, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(input, 8, 0);
    lv_obj_set_style_pad_hor(input, 10, 0);
    lv_obj_set_style_pad_top(input, 6, 0);
    lv_obj_set_style_text_font(input, &sony_28, 0);
    lv_obj_set_style_text_color(input, TC(text), 0);
    lv_obj_set_style_bg_color(input, TC(text), LV_PART_CURSOR);
    lv_obj_set_style_bg_opa(input, LV_OPA_80, LV_PART_CURSOR);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, LINE_MAX);
    lv_textarea_set_placeholder_text(input, "type, Enter sends");
    lv_obj_add_state(input, LV_STATE_FOCUSED);   /* shows the cursor; not in the group */
    lv_obj_clear_flag(input, LV_OBJ_FLAG_CLICKABLE);

    state_lbl = label(dialog.obj, &sony_28, theme_hex(TC_text_head));
    lv_obj_set_size(state_lbl, 156, 42);
    lv_obj_set_pos(state_lbl, DIALOG_W - 10 - 156, DIALOG_H - 48);
    lv_obj_set_style_bg_opa(state_lbl, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(state_lbl, 8, 0);
    lv_obj_set_style_text_align(state_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(state_lbl, 5, 0);

    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_obj_add_event_cb(dialog.obj, key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(dialog.obj, click_cb, LV_EVENT_CLICKED, NULL);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);

    /* The band is read for the console whether the main screen's decoder is on or off, the text here and not on the
     * panel */
    cw_decoder_set_sink(sink_text, sink_wpm);
    cw_console_set(deep_ahead);
    deep_note();
    buttons_refresh(&btn_deep);

    dirty = true;
    timer = lv_timer_create(timer_cb, TIMER_MS, NULL);
    timer_cb(NULL);
}

static void destruct_cb(void) {
    cw_encoder_stop();
    cw_macro_poll_queued();
    cw_console_set(NULL);
    cw_decoder_set_sink(NULL, NULL);
    if (on_screen_kbd) {
        textarea_window_close();
        on_screen_kbd = false;
    }
    if (timer) {
        lv_timer_del(timer);
        timer = NULL;
    }
    lv_group_remove_obj(dialog.obj);
    sending[0] = queue[0] = 0;
}
