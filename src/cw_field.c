/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  CW from the keyboard on the main screen (see cw_field.h). Lines typed while
 *  sending wait in a queue, as in the CW keyboard app; the field hides when all is sent.
 */

#include "cw_field.h"

#include "band_plan.h"
#include "buttons.h"
#include "cfg/cfg_api.h"
#include "cw.h"
#include "cw_encoder.h"
#include "cw_macro.h"
#include "dialog.h"
#include "dialog_cluster.h"
#include "dialog_field.h"
#include "field/flog.h"
#include "keyboard.h"
#include "main_screen.h"
#include "mfk.h"
#include "panel.h"
#include "params/params.h"
#include "radio.h"
#include "styles.h"
#include "theme.h"
#include "textarea_window.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define TIMER_MS  100
#define LINE_MAX  64
#define FIELD_W   740
#define FIELD_X   ((BOARD_DISP_W - FIELD_W) / 2)   /* the arrow to the MFK fits in the left margin */
#define FIELD_H   64
#define WPM_W     150
#define FIELD_FONT sony_44   /* big: read at arm's length while keying */

static lv_obj_t *field, *text_lbl, *wpm_lbl, *mfk_lbl, *arrow;
static cfg_ctrl_t prev_mfk;             /* the MFK's control before the field took it for the speed */
static char      input[LINE_MAX + 1];  /* typed */
static char      sending[512];         /* being keyed */
static char      queue[512];           /* waiting */
static char      queued_log[16];       /* {HIS} as it went into the queue */
static char      done[LINE_MAX + 1];   /* Live: the line keyed so far, until Enter or Esc */

/* CW / CW-R, VFO in a CW segment (or on QO-100, #394), no app open: what is queued goes on air */
static bool can_send(void) {
    int32_t m = cparam_i_get(cfg_cur_mode);

    return (m == radio_mode_cw || m == radio_mode_cwr) &&
           (band_plan_is_cw(cparam_i_get(cfg_fg_freq)) || radio_sat(NULL)) && !dialog_is_run();
}

/* The dial among the DX spots: on QO-100 it is its converter's IF, on none of their bands */
static int32_t spot_dial(void) {
    return radio_sat(NULL) ? 0 : cparam_i_get(cfg_fg_freq);
}

/* ... and a keyboard to type on */
static bool ready(void) {
    return can_send() && keyboard_ready();
}

static bool busy(void) {
    return cw_encoder_state() != CW_ENCODER_IDLE;
}

/* Like karaoke: the chars keyed so far (the one on the key included) turn yellow, the rest of the line stays white,
   the queue grey, then what is typed */
static void update_view(void) {
    static char buf[sizeof(sending) + sizeof(queue) + sizeof(done) + LINE_MAX + 64];
    int         sent = busy() ? cw_encoder_sent() + 1 : 0;
    int         n    = strlen(sending);

    if (!input[0] && !sending[0] && !queue[0] && !done[0]) {
        if (!lv_obj_has_flag(field, LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_add_flag(field, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(arrow, LV_OBJ_FLAG_HIDDEN);
            mfk_set_ctrl_quiet(prev_mfk);
        }
        return;
    }
    lv_label_set_text_fmt(wpm_lbl, "%i WPM", (int)param_i_get(cfg_key_speed));
    if (sent > n) {
        sent = n;
    }
    snprintf(buf, sizeof(buf), "#%06x %s%.*s##%06x %s##%06x %s#%s_", theme_hex(TC_accent), done, sent, sending,
             theme_hex(TC_text), sending + sent, theme_hex(TC_text_faint), queue, input);
    lv_label_set_text(text_lbl, buf);
    /* A long line shows its end */
    snprintf(buf, sizeof(buf), "%s%s%s%s_", done, sending, queue, input);
    lv_obj_set_style_text_align(text_lbl,
                                lv_txt_get_width(buf, strlen(buf), &FIELD_FONT, 0, LV_TEXT_FLAG_NONE) > FIELD_W - 20 - WPM_W
                                    ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, 0);
    if (lv_obj_has_flag(field, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_clear_flag(field, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(arrow, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(field);  /* over the CW decoder panel */
        prev_mfk = mfk_ctrl;            /* the MFK sets the keyer speed (the same as KEY > Speed) */
        mfk_set_ctrl_quiet(CTRL_KEY_SPEED);   /* the speed shows in the field */
    }
}

/* The finished line is gone, the queue goes on air; out of the conditions nothing new starts */
static void timer_cb(lv_timer_t *t) {
    (void)t;
    if (!can_send()) {
        queue[0] = 0;
        if (!busy()) {
            input[0] = sending[0] = done[0] = 0;
        }
    }
    if (!busy()) {
        if (param_i_get(cfg_cw_live)) {     /* the keyed letters stay on the line, its end when long */
            size_t d = strlen(done), n = strlen(sending);

            if (n >= LINE_MAX) {
                d = 0;
            } else if (d + n > LINE_MAX) {
                memmove(done, done + d + n - LINE_MAX, LINE_MAX - n);
                d = LINE_MAX - n;
            }
            snprintf(done + d, sizeof(done) - d, "%s", sending + (n > LINE_MAX ? n - LINE_MAX : 0));
        } else {
            done[0] = 0;
        }
        sending[0] = 0;
        if (queue[0]) {
            snprintf(sending, sizeof(sending), "%s", queue);
            queue[0] = 0;
            if (cw_encoder_send(sending, false) && queued_log[0]) cw_field_log_macro(queued_log);
        }
    }
    update_view();
}

static void add_text(const char *text, bool space);

void cw_field_send_text(const char *text) {
    add_text(text, true);
}

/* space: a word space after the text; without it the Link paddle sends letter by letter */
static void add_text(const char *text, bool space) {
    size_t      q = strlen(queue);
    const char *log_call;

    if (q >= sizeof(queue) - 1) return;
    text = cw_macro_expand(text, NULL, &log_call);
    if (!q) queued_log[0] = 0;
    if (log_call && !queued_log[0] && q + strlen(text) < sizeof(queue) - 1) {
        snprintf(queued_log, sizeof(queued_log), "%s", log_call);
    }
    /* '#' would break the colours */
    for (; *text && q < sizeof(queue) - 2; text++) {
        if (*text != '#') {
            queue[q++] = toupper((unsigned char)*text);
        }
    }
    if (space) {
        queue[q++] = ' ';
    }
    queue[q]   = 0;
}

bool cw_field_log_qso(const char *text) {
    char        call[32] = "", rs[8] = "", rr[8] = "", head[72], line[256], spot[16], ref[16];
    const char *comma = strchr(text, ',');
    field_qso_t extra = {0};

    /* "CALL [sent [rcvd]]", then ", name, QTH LOCATOR, comment", each one may be left out (#195) */
    snprintf(head, sizeof(head), "%.*s", comma ? (int)(comma - text) : (int)strlen(text), text);
    if (sscanf(head, "%31s %7s %7s", call, rs, rr) < 1) {
        return false;
    }
    field_log_extra(text, &extra);
    snprintf(line, sizeof(line), "%s|%s|%s|%s|%s|%s||%s", call, rs, rr, extra.name, extra.qth, extra.grid,
             extra.comment);
    /* The spot the radio is on and the call its own: its park, summit, bunker... into the QSO (#245) */
    if (!dialog_cluster_call_here(spot_dial(), spot, sizeof(spot), ref, sizeof(ref)) ||
        strcasecmp(spot, call) != 0) {
        ref[0] = 0;
    }
    return dialog_field_qso_log_ref(line, ref);
}

/* Quick Log and DX call share the same popup and front-key handling. */
static lv_obj_t *log_window;

static void log_deleted_cb(lv_event_t *e) {
    if (lv_event_get_target(e) == log_window) {
        log_window = NULL;
    }
}

static bool log_done(void) {
    textarea_window_close();
    lv_obj_t *app = dialog_obj();
    if (app) {
        lv_group_add_obj(keyboard_group, app);
        lv_group_focus_obj(app);
        lv_group_set_editing(keyboard_group, true);
    } else {
        main_screen_keys_enable(true);
    }
    return true;
}

static bool log_ok(void) {
    cw_field_log_qso(textarea_window_get());
    return log_done();
}

/* The box closed as with Esc, nothing logged; false: the text window open, if any, is not the log's */
static bool log_close(void) {
    if (!textarea_window_is(log_window)) {
        return false;
    }
    textarea_window_cancel();
    return true;
}

bool cw_field_log_front_key(keypad_key_t key) {
    switch (key) {
        case KEYPAD_F1: case KEYPAD_F2: case KEYPAD_F3: case KEYPAD_F4: case KEYPAD_F5:
        case KEYPAD_GEN: case KEYPAD_APP: case KEYPAD_KEY: case KEYPAD_MSG: case KEYPAD_DFN: case KEYPAD_DFL:
        case KEYPAD_VM:
            return log_close();
        default:    /* PTT, band, mode and the like work with the box up */
            return false;
    }
}

void cw_field_log_open(void) {
    cw_field_log_open_with(NULL);
}

static void open_box(textarea_window_cb_t ok, const char *label) {
    log_close();    /* never two: no key closed the first one any more (#381) */
    /* In xOTA Hunter the list has the knob. Leave only the keyboard
     * in the group until the operator saves or cancels. */
    lv_obj_t *app = dialog_obj();
    if (app) lv_group_remove_obj(app);
    else main_screen_keys_enable(false);
    log_window = textarea_window_open_w_label(ok, log_done, label);
    lv_obj_add_event_cb(log_window, log_deleted_cb, LV_EVENT_DELETE, NULL);
}

/* The decoder keeps following the band while an operator's correction is in use.
 * Saving an empty field or holding DX call returns to the decoder. */
static char decoded[16], edited[16];
static bool dx_cleared;

const char *cw_field_dx_call(void) {
    if (dx_cleared) return "";
    return edited[0] ? edited : decoded;
}

void cw_field_log_macro(const char *call) {
    if (cw_field_log_qso(call) && !strcasecmp(call, cw_field_dx_call())) {
        /* The panel reports the same call on every redraw. Remember it until
         * a different call arrives, even if we just logged a correction. */
        edited[0] = 0;
        dx_cleared = true;
        buttons_refresh(&btn_cw_dx);
    }
}

void cw_field_dx_decoded(const char *call) {
    if (!call) {
        edited[0] = decoded[0] = 0;
    } else {
        if (!strcmp(decoded, call)) return;
        snprintf(decoded, sizeof(decoded), "%s", call);
        if (edited[0]) return;
    }
    dx_cleared = false;
    buttons_refresh(&btn_cw_dx);
}

static const char *dx_label(void) {
    static char label[32];
    const char *call = cw_field_dx_call();

    snprintf(label, sizeof(label), "DX call\n%s", *call ? call : "---");
    return label;
}

static bool dx_ok(void) {
    const char *call = textarea_window_get();
    size_t i;

    for (i = 0; call[i] && i + 1 < sizeof(edited); i++) edited[i] = toupper((unsigned char)call[i]);
    edited[i] = 0;
    dx_cleared = false;
    buttons_refresh(&btn_cw_dx);
    return log_done();
}

static void dx_press(button_data_t *b) {
    (void)b;
    if (textarea_window_is_open()) return;
    open_box(dx_ok, "DX call:");
    lv_obj_t *text = textarea_window_text();
    lv_textarea_set_max_length(text, sizeof(edited) - 1);
    lv_textarea_set_accepted_chars(text, "0123456789/ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz");
    textarea_window_set(cw_field_dx_call());
}

static void dx_hold(button_data_t *b) {
    edited[0] = 0;
    dx_cleared = false;
    buttons_refresh(b);
}

button_data_t btn_cw_dx = {.type = BTN_TEXT_FN, .label_fn = dx_label, .press = dx_press, .hold = dx_hold};

void cw_field_log_open_with(const char *given) {
    char spot[16], ref[16], line[24];

    open_box(log_ok, "Call [sent [rcvd]]: ");
    if (given) {    /* the CW Console's: the station it works, the reports sent and heard */
        textarea_window_set(given);
        return;
    }
    /* On the main CW screen offer exactly what {HIS} uses. The cluster uses
     * the frequency on the screen, so a QO-100 spot matches the satellite
     * dial. Hunter still prefers the spot, and RTTY can still offer a received call. */
    int32_t     mode = cparam_i_get(cfg_cur_mode);
    bool        cw   = mode == radio_mode_cw || mode == radio_mode_cwr;
    const char *call = cw && !dialog_obj() ? cw_field_dx_call() : "";

    if (!*call) {
        if (dialog_cluster_call_here(spot_dial(), spot, sizeof(spot), ref, sizeof(ref))) {
            call = spot;
        } else if ((!cw || !dx_cleared) && panel_shown() && *panel_last_call()) {
            call = panel_last_call();
        }
    }
    if (*call) {
        snprintf(line, sizeof(line), "%s ", call);
        textarea_window_set(line);
    }
}

bool cw_field_message(int n) {
    char msgs[5][PARAMS_MSG_CW_LEN];

    if (!ready() || n < 1 || n > 5 || params_msg_cw_list(msgs, n) < n) {
        return false;
    }
    cw_field_send_text(msgs[n - 1]);
    timer_cb(NULL);
    return true;
}

bool cw_field_log_line(void) {
    if (!ready() || !input[0]) {
        return false;
    }
    cw_field_log_qso(input);
    input[0] = 0;
    timer_cb(NULL);
    return true;
}

bool cw_field_key(uint32_t key) {
    size_t len = strlen(input);

    if (!ready()) {
        return false;
    }
    /* Hidden: a letter or digit opens it, the other keys keep their main screen use */
    if (lv_obj_has_flag(field, LV_OBJ_FLAG_HIDDEN) && !(key < 127 && isalnum((int)key))) {
        return false;
    }
    switch (key) {
        case LV_KEY_ENTER:
        case '\r':
            done[0] = 0;    /* Live: a new line */
            if (input[0]) {
                cw_field_send_text(input);
                input[0] = 0;
            }
            break;
        case LV_KEY_BACKSPACE:
            if (len) {
                input[len - 1] = 0;
            } else if (param_i_get(cfg_cw_live) && queue[0]) {   /* Live: the last letter not keyed yet */
                queue[strlen(queue) - 1] = 0;
            }
            break;
        case LV_KEY_ESC:
            input[0] = queue[0] = done[0] = 0;
            if (sending[0]) {
                cw_encoder_stop();
                sending[0] = 0;
            }
            break;
        default:
            /* '#' would break the colours */
            if (key < ' ' || key >= 127 || key == '#') {
                return false;
            }
            if (param_i_get(cfg_cw_live)) {      /* keyed at once, letter by letter; a space is the word gap */
                char c[2] = {(char)key, 0};
                add_text(c, false);
            } else if (len < LINE_MAX) {
                input[len]     = toupper((int)key);
                input[len + 1] = 0;
            }
            break;
    }
    timer_cb(NULL);
    return true;
}

bool cw_field_visible(void) {
    return field && !lv_obj_has_flag(field, LV_OBJ_FLAG_HIDDEN);
}

void cw_field_init(lv_obj_t *parent) {
    bool again = arrow != NULL;   /* a theme change: the old arrow goes, the timer stays */

    if (again) lv_obj_del(arrow);
    field = lv_obj_create(parent);
    lv_obj_remove_style_all(field);
    lv_obj_set_size(field, FIELD_W, FIELD_H);
    lv_obj_set_pos(field, FIELD_X, BOARD_DISP_H - BTN_HEIGHT - FIELD_H - 8);
    lv_obj_set_style_bg_color(field, TC(panel), 0);
    lv_obj_set_style_bg_opa(field, LV_OPA_80, 0);
    lv_obj_set_style_border_color(field, TC(panel_border), 0);
    lv_obj_set_style_border_width(field, theme_shape.border, 0);
    lv_obj_set_style_radius(field, 6, 0);
    lv_obj_set_style_shadow_color(field, lv_color_black(), 0);
    lv_obj_set_style_shadow_opa(field, LV_OPA_60, 0);
    lv_obj_set_style_shadow_width(field, 14, 0);
    lv_obj_set_style_shadow_ofs_y(field, 3, 0);
    lv_obj_set_style_pad_hor(field, 8, 0);
    lv_obj_clear_flag(field, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(field, LV_OBJ_FLAG_HIDDEN);

    text_lbl = lv_label_create(field);
    lv_obj_set_width(text_lbl, FIELD_W - 16 - WPM_W);
    lv_obj_set_style_text_font(text_lbl, &FIELD_FONT, 0);
    lv_obj_set_style_text_color(text_lbl, TC(text), 0);
    lv_label_set_recolor(text_lbl, true);
    lv_label_set_long_mode(text_lbl, LV_LABEL_LONG_CLIP);
    lv_obj_align(text_lbl, LV_ALIGN_LEFT_MID, WPM_W, 0);

    wpm_lbl = lv_label_create(field);
    lv_obj_set_style_text_font(wpm_lbl, &sony_22, 0);
    lv_obj_set_style_text_color(wpm_lbl, TC(accent), 0);
    lv_obj_align(wpm_lbl, LV_ALIGN_LEFT_MID, 58, 0);

    /* While the field is up the MFK turns the speed: say so above the value */
    mfk_lbl = lv_label_create(field);
    lv_obj_set_style_text_font(mfk_lbl, &sony_18, 0);
    lv_obj_set_style_text_color(mfk_lbl, TC(panel), 0);
    lv_obj_set_style_bg_color(mfk_lbl, TC(accent), 0);
    lv_obj_set_style_bg_opa(mfk_lbl, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(mfk_lbl, 3, 0);
    lv_obj_set_style_pad_hor(mfk_lbl, 4, 0);
    lv_label_set_text(mfk_lbl, "MFK");
    lv_obj_align(mfk_lbl, LV_ALIGN_LEFT_MID, 6, 0);   /* clear of the arrow's start */

    /* An arrow from the tag out of the screen's left edge, toward the MFK below it; on the top layer, over the buttons */
    static lv_point_t shaft[] = {{34, 8}, {5, 36}};
    static lv_point_t head[]  = {{8, 21}, {5, 36}, {20, 34}};
    arrow = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(arrow);
    lv_obj_set_size(arrow, 46, 48);              /* a real size, or hiding it would leave the lines on screen */
    lv_obj_set_pos(arrow, 0, BOARD_DISP_H - BTN_HEIGHT - 8 - FIELD_H / 2 - 10);
    lv_obj_add_flag(arrow, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(arrow, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 0; i < 4; i++) {               /* a dark outline under, then the yellow line */
        lv_obj_t *line = lv_line_create(arrow);
        lv_line_set_points(line, i % 2 ? head : shaft, i % 2 ? 3 : 2);
        /* 1bit: an ink arrow in a paper halo (the outline in paper, solid) */
        lv_obj_set_style_line_color(line, i < 2 ? (theme_shape.mono ? TC(panel) : lv_color_black()) : TC(accent), 0);
        lv_obj_set_style_line_opa(line, i < 2 && !theme_shape.mono ? LV_OPA_60 : LV_OPA_COVER, 0);
        lv_obj_set_style_line_width(line, i < 2 ? 9 : 5, 0);
        lv_obj_set_style_line_rounded(line, true, 0);
    }

    if (!again) lv_timer_create(timer_cb, TIMER_MS, NULL);
}
