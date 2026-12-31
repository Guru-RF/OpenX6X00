/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE window (MIL-STD-188-141D, Appendix A; #272). The station is ale_link.c, what it hears with ale_ear.c and what
 *  it sends with ale_tx.c; here are the screen and the keys, and the radio as the station asks for it.
 *
 *  ALE is on while this window is open, and off again once it closes. It listens on one channel, or with Scan on those
 *  of its list in turn (HFLink's, or the operator's own: ale_setup.c), the speaker quiet until a call comes. It sends
 *  what the operator asks for and nothing else: a call, the answer to one, the end of a link. The operator's PTT, or a
 *  hand on the dial, ends the scan and whatever is being sent. In a link the PTT is the talk.
 *
 *  All in USB, as HFLink's channels are; tx_player.c sends in USB-D, as it does for every app in USB. Outside a link
 *  the receiver and the transmitter are open wide enough for the tones, 750 to 2500 Hz, with nothing that hunts steady
 *  tones (NR, NB, the notches); in a link they are the operator's own. The bands it tuned across get their dial back on
 *  close (band_keep.h).
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "dialog_ale.h"

#include "ale_ear.h"
#include "ale_link.h"
#include "ale_setup.h"
#include "ale_tx.h"
#include "app_frame.h"
#include "audio.h"
#include "band_keep.h"
#include "band_plan.h"
#include "board.h"
#include "buttons.h"
#include "cfg/cfg_api.h"
#include "dsp.h"
#include "events.h"
#include "keyboard.h"
#include "meter.h"
#include "msg_box.h"
#include "params/params.h"
#include "radio.h"
#include "screen_light.h"
#include "screen_main.h"
#include "styles.h"
#include "text_popup.h"
#include "theme.h"
#include "voice.h"
#include "voice_focus.h"

#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>

#define SETUP_PATH   BOARD_DATA "/ale.conf"
#define CHANS_PATH   BOARD_DATA "/ale_channels.txt"
#define LQA_PATH     BOARD_DATA "/ale_lqa.txt"

#define TICK_MS      20
#define DRAW_TICKS   10             /* the screen, five times a second */
#define LIST_MS      5000           /* the list's ages */
#define LQA_SAVE_MS  (5 * 60000)    /* a power-off with the window open loses no more than this */
#define OWN_TX_MS    1000           /* the base still says TX for a moment after ours */
#define VOICE_MS     1000

#define RX_LOW       600            /* the receive filter passes at least this */
#define RX_HIGH      2700
#define TX_LOW       160            /* the X6100's own default */
#define TX_HIGH      3000

#define LEFT_W       372
#define COLS         4
#define STATIONS_MAX 60
#define LOG_MAX      60
#define LOG_LEN      72

_Static_assert(AUDIO_CAPTURE_RATE / AUDIO_DECIM == ALE_RX_RATE, "ALE receiver rate");

typedef enum { STATIONS = 0, LOG, CHANNELS, VIEWS } view_t;

static void construct_cb(lv_obj_t *parent);
static void destruct_cb(void);
static void audio_cb(unsigned int n, float *samples);

/* ---- The station and what it works with ---- */

static ale_link_t      ale;             /* ALE_OFF while the window is closed */
static ale_ear_t       ear;
static ale_lqa_t       lqa;
static ale_setup_t     setup;
static ale_chan_t      chans[ALE_CHANNELS];
static int             chans_n;
static bool            alive;           /* the window is open */
static bool            listen_first = true;     /* before a call; on again each time the window opens */
static bool            on_best = true;  /* calls go out on the best channel first, or on the dial's alone */
static bool            cfg_changed;     /* setup or listen_first: to the station when nothing goes on */
static char            called[ALE_ADDR_LEN];    /* the last one, for the next */

static pthread_mutex_t ear_mux = PTHREAD_MUTEX_INITIALIZER;
static bool            ear_on;

static int64_t         own_tx_at;       /* ours was on the air then */
static int64_t         tx_at;           /* it began */
static int             tx_ms;           /* and lasts */
static int64_t         saved_at;
static uint32_t        meter_was;

/* ---- The screen ---- */

typedef struct {
    time_t at;
    char   text[LOG_LEN];
} line_t;

static line_t        lines[LOG_MAX];    /* kept when the window closes, not over a restart */
static int           lines_n, lines_at;

static app_frame_t   frame;
static lv_obj_t     *lbl_state, *lbl_freq, *lbl_who, *lbl_info, *lbl_none, *list, *history;
static lv_timer_t   *timer, *focus_timer;
static view_t        view;
static int           sel[VIEWS];
static int           rows;
static ale_station_t stations[STATIONS_MAX];
static int           stations_n;
static bool          list_old = true;   /* to be made again */
static int64_t       list_at;
static bool          input_active;      /* the text box is open */

static int64_t now_ms(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* "7.102", "5.3545" */
static const char *mhz(char *buf, size_t size, int32_t hz) {
    snprintf(buf, size, hz % 1000 ? "%.4f" : "%.3f", hz / 1e6);
    return buf;
}

/* ---- Buttons ---- */

static const char *scan_label(void);
static const char *answer_label(void);
static const char *end_label(void);
static const char *list_label(void);
static const char *where_label(void);
static const char *listen_label(void);
static const char *in_scan_label(void);
static const char *call_time_label(void);
static const char *idle_label(void);
static const char *reports_label(void);
static const char *reply_label(void);
static void        scan_cb(button_data_t *b);
static void        call_cb(button_data_t *b);
static void        answer_cb(button_data_t *b);
static void        end_cb(button_data_t *b);
static void        list_cb(button_data_t *b);
static void        all_cb(button_data_t *b);
static void        all_hold_cb(button_data_t *b);
static void        where_cb(button_data_t *b);
static void        listen_cb(button_data_t *b);
static void        in_scan_cb(button_data_t *b);
static void        add_cb(button_data_t *b);
static void        remove_cb(button_data_t *b);
static void        hflink_cb(button_data_t *b);
static void        hflink_hold_cb(button_data_t *b);
static void        address_cb(button_data_t *b);
static void        nets_cb(button_data_t *b);
static void        call_time_cb(button_data_t *b);
static void        idle_cb(button_data_t *b);
static void        reports_cb(button_data_t *b);
static void        reply_cb(button_data_t *b);

static buttons_page_t page_1, page_2, page_3, page_4, page_5;

#define PAGE_BTN(text, after, before)                                                                    \
    {.type = BTN_TEXT, .label = text, .press = button_next_page_cb, .hold = button_prev_page_cb, .next = &after, \
     .prev = &before}

static button_data_t btn_p1 = PAGE_BTN("(ALE 1:5)", page_2, page_5);
static button_data_t btn_p2 = PAGE_BTN("(ALE 2:5)", page_3, page_1);
static button_data_t btn_p3 = PAGE_BTN("(ALE 3:5)", page_4, page_2);
static button_data_t btn_p4 = PAGE_BTN("(ALE 4:5)", page_5, page_3);
static button_data_t btn_p5 = PAGE_BTN("(ALE 5:5)", page_1, page_4);

static button_data_t btn_scan      = {.type = BTN_TEXT_FN, .label_fn = scan_label, .press = scan_cb};
static button_data_t btn_call      = {.type = BTN_TEXT, .label = "Call", .press = call_cb};
static button_data_t btn_answer    = {.type = BTN_TEXT_FN, .label_fn = answer_label, .press = answer_cb, .mark_ok = true};
static button_data_t btn_end       = {.type = BTN_TEXT_FN, .label_fn = end_label, .press = end_cb};
static button_data_t btn_list      = {.type = BTN_TEXT_FN, .label_fn = list_label, .press = list_cb};
static button_data_t btn_all       = {.type = BTN_TEXT, .label = "All call\n(hold)", .press = all_cb, .hold = all_hold_cb};
static button_data_t btn_where     = {.type = BTN_TEXT_FN, .label_fn = where_label, .press = where_cb};
static button_data_t btn_listen    = {.type = BTN_TEXT_FN, .label_fn = listen_label, .press = listen_cb};
static button_data_t btn_in_scan   = {.type = BTN_TEXT_FN, .label_fn = in_scan_label, .press = in_scan_cb};
static button_data_t btn_add       = {.type = BTN_TEXT, .label = "Add\nthe dial", .press = add_cb};
static button_data_t btn_remove    = {.type = BTN_TEXT, .label = "Remove", .press = remove_cb};
static button_data_t btn_hflink    = {.type = BTN_TEXT, .label = "HFLink\n(hold)", .press = hflink_cb,
                                      .hold = hflink_hold_cb};
static button_data_t btn_address   = {.type = BTN_TEXT, .label = "Address", .press = address_cb};
static button_data_t btn_nets      = {.type = BTN_TEXT, .label = "Nets", .press = nets_cb};
static button_data_t btn_call_time = {.type = BTN_TEXT_FN, .label_fn = call_time_label, .press = call_time_cb};
static button_data_t btn_idle      = {.type = BTN_TEXT_FN, .label_fn = idle_label, .press = idle_cb};
static button_data_t btn_reports   = {.type = BTN_TEXT_FN, .label_fn = reports_label, .press = reports_cb};
static button_data_t btn_reply     = {.type = BTN_TEXT_FN, .label_fn = reply_label, .press = reply_cb};

static buttons_page_t page_1 = {.items = {&btn_p1, &btn_scan, &btn_call, &btn_answer, &btn_end}};
static buttons_page_t page_2 = {.items = {&btn_p2, &btn_list, &btn_all, &btn_where, &btn_listen}};
static buttons_page_t page_3 = {.items = {&btn_p3, &btn_in_scan, &btn_add, &btn_remove, &btn_hflink}};
static buttons_page_t page_4 = {.items = {&btn_p4, &btn_address, &btn_nets, &btn_call_time, &btn_idle}};
static buttons_page_t page_5 = {.items = {&btn_p5, &btn_reports, &btn_reply, &btn_dig_pwr, &btn_ext_tune}};

static dialog_t dialog = {
    .construct_cb  = construct_cb,
    .destruct_cb   = destruct_cb,
    .btn_page      = &page_1,
    .audio_cb      = audio_cb,
    .restore_radio = true,
};

dialog_t *dialog_ale = &dialog;

static void refresh(button_data_t *b) {
    if (b->disp_btn) buttons_refresh(b);
}

/* ---- The radio, as the station asks for it (ale_io_t) ---- */

static void usb(void) {
    if (cparam_i_get(cfg_cur_mode) != radio_mode_usb) cparam_i_set(cfg_cur_mode, radio_mode_usb);
}

/* ALE's filters, or the operator's own again. Only the receive filter is a setting (USB's), and only one that is too
 * narrow is touched; the others go to the radio alone. In USB, whose filter it is */
static void filters(bool for_ale) {
    static bool    on;
    static int32_t low, high;       /* the operator's */

    if (on == for_ale) return;
    on = for_ale;
    if (on) {
        low  = cparam_i_get(cfg_cur_filter_low);
        high = cparam_i_get(cfg_cur_filter_high);
    }
    if (low > RX_LOW || high < RX_HIGH) {
        /* The top first: each edge is checked against the other */
        cparam_i_set(cfg_cur_filter_high, on ? LV_MAX(high, RX_HIGH) : high);
        cparam_i_set(cfg_cur_filter_low, on ? LV_MIN(low, RX_LOW) : low);
    }
    radio_set_tx_filter(on ? TX_LOW : param_i_get(cfg_tx_filter_low), on ? TX_HIGH : param_i_get(cfg_tx_filter_high));
    radio_set_rx_dsp_off(on);
}

void dialog_ale_poweroff(void) {
    if (!alive) return;
    lv_timer_pause(timer);     /* no further tick may widen the filter */
    usb();
    filters(false);
}

static void io_tune(void *ctx, int32_t hz) {
    (void)ctx;
    band_keep_tune(hz);
    cparam_i_set(cfg_fg_freq, hz);      /* first: a tune into another band loads that band's mode (dialog_scan.c) */
    usb();
}

static void io_fresh(void *ctx, int ms) {
    (void)ctx;
    ale_ear_fresh(&ear, ms, now_ms());
}

static int io_busy(void *ctx, int ms) {
    (void)ctx;
    return ale_ear_busy(&ear, ms, now_ms());
}

/* Split, a TX shift and XIT send elsewhere than ALE listens */
static bool tx_on_dial(void) {
    return radio_tx_freq() + param_i_get(cfg_xit) == cparam_i_get(cfg_fg_freq);
}

static bool io_send(void *ctx, const ale_frame_t *f) {
    (void)ctx;
    if (!tx_on_dial()) {
        msg_update_text_fmt("ALE: turn split and XIT off");
        return false;
    }
    if (cparam_i_get(cfg_fg_freq) != ale.hz) return false;      /* turned a moment ago */
    filters(true);
    tx_at = now_ms();
    tx_ms = ale_frame_ms(f);
    return ale_tx_send(f);
}

static void io_stop(void *ctx) {
    (void)ctx;
    ale_tx_stop();
}

static ale_tx_t io_sending(void *ctx) {
    (void)ctx;
    return ale_tx_state();
}

static bool io_may_send(void *ctx, int32_t hz) {
    (void)ctx;
    return !cfg_tx_refusal(hz);
}

static unsigned io_dice(void *ctx) {
    unsigned v;

    (void)ctx;
    return getrandom(&v, sizeof(v), 0) == sizeof(v) ? v : (unsigned)now_ms();
}

static int64_t io_clock(void *ctx) {
    (void)ctx;
    return time(NULL);
}

static void io_tell(void *ctx, const ale_news_t *n);

static const ale_io_t io = {
    .tune = io_tune, .fresh = io_fresh, .busy = io_busy, .send = io_send, .stop = io_stop, .sending = io_sending,
    .may_send = io_may_send, .dice = io_dice, .clock = io_clock, .tell = io_tell,
};

/* The audio thread, a tenth of a second at a time */
static void audio_cb(unsigned int n, float *samples) {
    pthread_mutex_lock(&ear_mux);
    if (ear_on) ale_ear_put(&ear, samples, n, now_ms());
    pthread_mutex_unlock(&ear_mux);
}

/* The radio is on the air, and it is not ALE's doing: the PTT key, the hand mic's, CAT, a headset, a tune */
static bool operator_sends(int64_t now) {
    if (ale_tx_state() == ALE_TX_ON) own_tx_at = now;
    if (radio_get_ptt()) return true;
    return now - own_tx_at > OWN_TX_MS && (radio_get_modem() || radio_get_state() != RADIO_RX);
}

void dialog_ale_ptt_pressed(void) {
    if (!alive) return;
    ale_link_ptt(&ale, now_ms());
    for (int i = 0; i < 15 && ale_tx_state() == ALE_TX_ON; i++) usleep(20000);   /* a block or two of audio */
    filters(false);
}

/* ---- What happened ---- */

static void log_add(const char *text) {
    lines_at = (lines_at + 1) % LOG_MAX;
    if (lines_n < LOG_MAX) lines_n++;
    lines[lines_at].at = time(NULL);
    snprintf(lines[lines_at].text, LOG_LEN, "%s", text);
    list_old = true;
}

/* A line for the log in the language of the screen, or in English for the voice. False: nothing to say */
static bool news_text(char *out, size_t size, const ale_news_t *n, bool spoken) {
    char        f[16];
    const char *who = n->who[0] ? n->who : spoken ? "a station" : _("a station");

    mhz(f, sizeof(f), n->hz);
#define SAY(text) (spoken ? N_(text) : _(text))
    switch (n->type) {
        case ALE_NEWS_STATION:
        case ALE_NEWS_NOT_US:
            if (n->to[0]) snprintf(out, size, SAY("%s calls %s on %s"), who, n->to, f);
            else snprintf(out, size, SAY("%s heard on %s"), who, f);
            return true;
        case ALE_NEWS_CALLED:
            if (n->over) snprintf(out, size, SAY("%s: it is over"), who);
            else if (n->kind == ALE_CALL_ALL) snprintf(out, size, SAY("%s calls all stations on %s"), who, f);
            else if (n->kind == ALE_CALL_NET) snprintf(out, size, SAY("%s calls the net %s on %s"), who, n->to, f);
            else if (n->kind == ALE_CALL_INDIVIDUAL) snprintf(out, size, SAY("%s calls you on %s"), who, f);
            else snprintf(out, size, SAY("%s calls %s on %s"), who, n->to, f);
            return true;
        case ALE_NEWS_GROUP:
            snprintf(out, size, SAY("%s calls a group with you on %s"), who, f);
            return true;
        case ALE_NEWS_LOST:
            snprintf(out, size, SAY("A call on %s broke off"), f);
            return true;
        case ALE_NEWS_MISSED:
            snprintf(out, size, SAY("The call of %s was not answered"), who);
            return true;
        case ALE_NEWS_IN_USE:
            snprintf(out, size, SAY("%s is in use"), f);
            return true;
        case ALE_NEWS_ANSWERED:
            snprintf(out, size, SAY("%s answers"), who);
            return true;
        case ALE_NEWS_SILENCE:
            snprintf(out, size, SAY("%s: no answer on %s"), n->to, f);
            return true;
        case ALE_NEWS_FAILED:
            snprintf(out, size, SAY("%s did not answer"), n->to);
            return true;
        case ALE_NEWS_REFUSED:
            snprintf(out, size, SAY("%s does not take the call"), who);
            return true;
        case ALE_NEWS_NO_ACK:
            snprintf(out, size, SAY("%s did not confirm the link"), who);
            return true;
        case ALE_NEWS_NOT_TAKEN:
            snprintf(out, size, SAY("%s took other stations"), who);
            return true;
        case ALE_NEWS_LINKED:
            if (n->who[0]) snprintf(out, size, SAY("Linked with %s on %s"), who, f);
            else snprintf(out, size, SAY("All stations called on %s: talk now"), f);
            return true;
        case ALE_NEWS_LEFT:
            snprintf(out, size, SAY("%s ended the link"), who);
            return true;
        case ALE_NEWS_IDLE:
            snprintf(out, size, "%s", SAY("The link was not used any more: over"));
            return true;
        case ALE_NEWS_ENDED:
            snprintf(out, size, "%s", SAY("The link is over"));
            return true;
        case ALE_NEWS_NOT_SENT:
            snprintf(out, size, "%s", SAY("Not sent"));
            return true;
        case ALE_NEWS_STOPPED:
            snprintf(out, size, "%s", SAY("Stopped"));
            return true;
        case ALE_NEWS_NO_CHANNELS:
            snprintf(out, size, "%s", SAY("No channel to scan"));
            return true;
        default:
            return false;       /* RINGING, TRYING: the screen shows them while they last */
    }
#undef SAY
}

/* Spoken only where nothing is waited for right after: the receiver gives no audio while the voice speaks */
static bool time_to_speak(ale_news_type_t t) {
    switch (t) {
        case ALE_NEWS_GROUP:
        case ALE_NEWS_MISSED:
        case ALE_NEWS_FAILED:
        case ALE_NEWS_REFUSED:
        case ALE_NEWS_NO_ACK:
        case ALE_NEWS_NOT_TAKEN:
        case ALE_NEWS_LINKED:
        case ALE_NEWS_LEFT:
        case ALE_NEWS_IDLE:
        case ALE_NEWS_ENDED:
        case ALE_NEWS_NOT_SENT:
        case ALE_NEWS_STOPPED:
        case ALE_NEWS_NO_CHANNELS:
            return true;
        default:
            return false;
    }
}

static void io_tell(void *ctx, const ale_news_t *n) {
    char text[LOG_LEN], spelled[2 * LOG_LEN];

    (void)ctx;
    if (n->type == ALE_NEWS_RINGING) {
        if (input_active) {
            voice_msg_hold(true);
            msg_update_text_fmt("ALE: a call comes in");
            voice_msg_hold(false);
        } else if (buttons_get_cur_page() != &page_1) {
            buttons_load_page(&page_1);     /* Answer is there */
        }
        voice_stop();       /* the page too: the receiver is not heard while the voice speaks, and the call goes on */
    }
    if (n->type == ALE_NEWS_CALLED || n->type == ALE_NEWS_GROUP) backlight_tick();      /* a dark screen lights up */
    if (news_text(text, sizeof(text), n, false)) log_add(text);
    if (voice_auto_active() && time_to_speak(n->type) && news_text(text, sizeof(text), n, true)) {
        voice_spell_calls(text, spelled, sizeof(spelled));
        voice_say_text_fmt("%s", spelled);
    }
}

/* ---- The screen ---- */

/* What did not change is not drawn again */
static void put(lv_obj_t *l, const char *text) {
    if (strcmp(lv_label_get_text(l), text)) lv_label_set_text(l, text);
}

/* Whether nothing of a call or a link goes on */
static bool idle(void) {
    return ale.state == ALE_READY || ale.state == ALE_SCAN;
}

/* A call, theirs or ours: the button beside Answer drops it */
static bool in_call(void) {
    switch (ale.state) {
        case ALE_RINGING:
        case ALE_ANSWER:
        case ALE_WAIT_ACK:
        case ALE_LISTEN:
        case ALE_CALL:
        case ALE_WAIT_REPLY:
        case ALE_ACK:
            return true;
        default:
            return false;
    }
}

static const char *state_text(void) {
    switch (ale.state) {
        case ALE_READY:      return N_("LISTENING HERE");
        case ALE_SCAN:       return N_("SCANNING");
        case ALE_RINGING:    return ale.over ? N_("A CALL FOR YOU") : N_("A CALL COMES IN");
        case ALE_ANSWER:     return N_("ANSWERING");
        case ALE_WAIT_ACK:   return N_("ANSWERED, WAITING");
        case ALE_LISTEN:     return N_("IS IT FREE?");
        case ALE_CALL:       return N_("CALLING");
        case ALE_WAIT_REPLY: return N_("CALLED, WAITING");
        case ALE_ACK:        return N_("THEY ANSWERED");
        case ALE_LINKED:     return N_("LINKED");
        case ALE_ENDING:     return N_("ENDING THE LINK");
        default:             return N_("OFF");
    }
}

static lv_color_t state_colour(void) {
    if (ale_tx_state() == ALE_TX_ON) return TC(tx);
    switch (ale.state) {
        case ALE_LINKED:  return TC(ok);
        case ALE_RINGING: return TC(alert);
        case ALE_READY:   return TC(text_dim);
        default:          return TC(accent);
    }
}

/* Whom it is about: the other station, those of the link; else the channel's name */
static void who_text(char *out, size_t size) {
    size_t n = 0;

    out[0] = '\0';
    switch (ale.state) {
        case ALE_READY:
        case ALE_SCAN:
            for (int i = 0; i < chans_n; i++)
                if (chans[i].hz == ale.hz) snprintf(out, size, "%s", chans[i].name);
            return;
        case ALE_RINGING:
        case ALE_ANSWER:
        case ALE_WAIT_ACK:
            snprintf(out, size, "%s", ale.from);
            return;
        case ALE_LISTEN:
        case ALE_CALL:
        case ALE_WAIT_REPLY:
            snprintf(out, size, "%s", strcmp(ale.to, ALE_ALLCALL) ? ale.to : _("All stations"));
            return;
        case ALE_ACK:
        case ALE_LINKED:
        case ALE_ENDING:
            for (int i = 0; i < ale.peers && n < size; i++)
                n += (size_t)snprintf(out + n, size - n, "%s%s", i ? " " : "", ale.peer[i]);
            if (!ale.peers) snprintf(out, size, "%s", _("All stations"));
            return;
        default:
            return;
    }
}

static int in_scan(void) {
    int n = 0;

    for (int i = 0; i < chans_n; i++) n += chans[i].scan;
    return n;
}

/* What the operator can do now, in a sentence or two */
static void info_text(char *out, size_t size) {
    const char *self = ale.cfg.self.addr;
    int         n = in_scan();

    out[0] = '\0';
    if (idle() && param_i_get(cfg_rit)) {
        snprintf(out, size, "%s", _("RIT is on: the receiver is beside the channel.\nTurn it off."));
        return;
    }
    switch (ale.state) {
        case ALE_READY:
            if (self[0]) snprintf(out, size, _("Calls for %s are shown.\nNothing is sent until you press Call or Answer."), self);
            else snprintf(out, size, "%s", _("No callsign yet: set it in Settings, or an address on page 4."));
            return;
        case ALE_SCAN:
            snprintf(out, size, _("%d channels, %d s a round.\nThe speaker is quiet until a call for you comes."), n,
                     (n + 1) / 2);
            return;
        case ALE_RINGING:
            snprintf(out, size, "%s", ale.armed                  ? _("It is answered as soon as it is over.")
                                      : ale.kind == ALE_CALL_ALL ? _("To all stations: nobody answers, listen.")
                                                                 : _("Press Answer to take it."));
            return;
        case ALE_LISTEN:
        case ALE_CALL:
        case ALE_WAIT_REPLY:
            if (ale.tries > 1 && ale.kind != ALE_CALL_ALL)
                snprintf(out, size, _("Channel %d of %d.\nYour PTT or Stop call ends it."), ale.at + 1, ale.tries);
            else snprintf(out, size, "%s", _("Your PTT or Stop call ends it."));
            return;
        case ALE_LINKED:
            snprintf(out, size, "%s", !ale.ours && ale_link_can_answer(&ale, now_ms())
                                          ? _("Listen: it was a call to all.\nCall back calls its sender.")
                                          : _("Talk with your PTT.\nEnd link tells the other station."));
            return;
        default:
            return;
    }
}

static void age_text(char *out, size_t size, int64_t s) {
    if (s < 60) snprintf(out, size, "%s", _("now"));
    else if (s < 3600) snprintf(out, size, _("%d min"), (int)(s / 60));
    else snprintf(out, size, _("%d h"), (int)(s / 3600));
}

/* Each cell is written once, an empty one too: LVGL reads all those of a row it takes away */
static void cell(int row, int col, const char *text) {
    const lv_table_t *t = (const lv_table_t *)list;

    if (!t->cell_data[row * t->col_cnt + col] || strcmp(lv_table_get_cell_value(list, (uint16_t)row, (uint16_t)col), text))
        lv_table_set_cell_value(list, (uint16_t)row, (uint16_t)col, text);
}

static void scroll_to_sel(void) {
    lv_table_t *t = (lv_table_t *)list;
    int         y;

    if (view == LOG || sel[view] >= rows) return;
    y = t->row_h[sel[view]] / 2 - lv_obj_get_content_height(list) / 2;
    for (int i = 0; i < sel[view]; i++) y += t->row_h[i];
    lv_obj_scroll_to_y(list, LV_MAX(0, y), LV_ANIM_OFF);
}

static void visible(lv_obj_t *o, bool on) {
    if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void fill_stations(void) {
    char    was[ALE_ADDR_LEN] = "", text[24];
    int64_t now = time(NULL);
    int     at = sel[STATIONS];

    if (at < stations_n) strcpy(was, stations[at].addr);
    stations_n = ale_lqa_stations(&lqa, now, stations, STATIONS_MAX);
    rows       = stations_n;
    if (!rows) return;
    lv_table_set_row_cnt(list, (uint16_t)rows);
    sel[STATIONS] = 0;
    for (int i = 0; i < rows; i++) {
        if (!strcmp(stations[i].addr, was)) sel[STATIONS] = i;      /* the one chosen, wherever it is now */
        cell(i, 0, stations[i].addr);
        cell(i, 1, mhz(text, sizeof(text), stations[i].hz));
        if (stations[i].sinad <= 30) snprintf(text, sizeof(text), "%d dB", stations[i].sinad);
        else text[0] = '\0';
        cell(i, 2, text);
        age_text(text, sizeof(text), now - stations[i].at);
        cell(i, 3, text);
    }
    if (sel[STATIONS] != at) scroll_to_sel();
}

static void fill_channels(void) {
    char text[24];

    rows = chans_n;
    if (!rows) return;
    lv_table_set_row_cnt(list, (uint16_t)rows);
    if (sel[CHANNELS] >= rows) sel[CHANNELS] = rows - 1;
    for (int i = 0; i < rows; i++) {
        cell(i, 0, mhz(text, sizeof(text), chans[i].hz));
        cell(i, 1, chans[i].name);
        cell(i, 2, chans[i].scan ? _("scan") : "");
        cell(i, 3, cfg_tx_refusal(chans[i].hz) ? _("no TX") : "");
    }
}

static void fill_log(void) {
    rows = lines_n;
    if (!rows) return;
    lv_table_set_row_cnt(history, (uint16_t)rows);
    for (int i = 0; i < rows; i++) {
        const line_t *l = &lines[(lines_at - i + LOG_MAX) % LOG_MAX];
        struct tm     tm;
        char          text[LOG_LEN + 8];

        localtime_r(&l->at, &tm);
        snprintf(text, sizeof(text), "%02d:%02d  %s", tm.tm_hour, tm.tm_min, l->text);
        lv_table_set_cell_value(history, (uint16_t)i, 0, text);
    }
}

static void fill_list(int64_t now) {
    static const char *const none[VIEWS] = {N_("No station heard yet"), N_("Nothing yet"), N_("No channels")};

    list_old = false;
    list_at  = now;
    if (view == STATIONS) fill_stations();
    else if (view == CHANNELS) fill_channels();
    else fill_log();
    visible(list, view != LOG && rows);
    visible(history, view == LOG && rows);
    visible(lbl_none, !rows);
    put(lbl_none, _(none[view]));
    lv_obj_invalidate(list);
}

static void draw_row(lv_event_t *e) {
    lv_obj_draw_part_dsc_t *d = lv_event_get_draw_part_dsc(e);
    int                     row, col;
    bool                    here = false;

    if (d->part != LV_PART_ITEMS) return;
    row = (int)d->id / COLS;
    col = (int)d->id % COLS;
    if (view == CHANNELS && row < chans_n) here = chans[row].hz == ale.hz;
    if (view == STATIONS && row < stations_n)
        for (int i = 0; i < ale.peers; i++) here = here || !strcmp(ale.peer[i], stations[row].addr);
    d->rect_dsc->bg_opa   = LV_OPA_COVER;
    d->rect_dsc->bg_color = row == sel[view] ? TC(sel_bg) : here ? TC(near_bg) : TC(panel);
    d->label_dsc->color   = row == sel[view] ? TC(sel_text) : col ? TC(text_dim) : TC(text);
}

/* The buttons that say what goes on, and those of no use now dimmed: when that changes */
static void draw_buttons(bool all) {
    static int was = -1;
    bool       can = ale_link_can_answer(&ale, now_ms());
    int        is  = (int)ale.state | ale.scanning << 5 | can << 6 | ale.armed << 7;

    if (is == was && !all) return;
    was                 = is;
    btn_scan.mark       = ale.scanning;
    btn_answer.mark     = ale.state == ALE_RINGING && (can || ale.armed);
    btn_answer.disabled = !can && !btn_answer.mark;
    btn_call.disabled   = !idle();
    btn_all.disabled    = !idle();
    btn_end.disabled    = idle() || ale.state == ALE_ENDING;
    refresh(&btn_scan);
    refresh(&btn_answer);
    refresh(&btn_call);
    refresh(&btn_all);
    refresh(&btn_end);
}

static void draw(int64_t now) {
    char text[200], f[16];

    put(lbl_state, _(state_text()));
    lv_obj_set_style_text_color(lbl_state, state_colour(), 0);
    snprintf(text, sizeof(text), "%s MHz", mhz(f, sizeof(f), ale.hz));
    put(lbl_freq, text);
    who_text(text, sizeof(text));
    put(lbl_who, text);
    info_text(text, sizeof(text));
    put(lbl_info, text);

    if (ale_tx_state() == ALE_TX_ON && tx_ms > 0)
        app_frame_bar(&frame, (int)LV_MIN((now - tx_at) * 1000 / tx_ms, 1000), theme_hex(TC_tx));
    else app_frame_bar(&frame, -1, 0);

    snprintf(text, sizeof(text), "ALE   %s", ale.cfg.self.addr);
    put(frame.head_left, text);
    snprintf(text, sizeof(text), _("%d channels"), in_scan());
    for (int i = 0; i < ale.cfg.self.nets; i++) {
        size_t n = strlen(text);

        snprintf(text + n, sizeof(text) - n, "%s%s", i ? " " : "   ", ale.cfg.self.net[i].name);
    }
    put(frame.head_right, text);
    if (list_old || now - list_at >= LIST_MS) fill_list(now);
    else if (view == CHANNELS) lv_obj_invalidate(list);     /* where the scan is */
    put(frame.status, view == CHANNELS                        ? _("Press the MFK knob to tune to the channel chosen")
                      : view == STATIONS && rows && idle()    ? _("Press the MFK knob to call the station chosen")
                      : view == STATIONS && lines_n           ? lines[lines_at].text
                                                              : "");
}

/* ---- Every 20 ms ---- */

/* The settings to the station, and the channels: when no call or link has the ones before in use */
static void configure(void) {
    ale_cfg_t cfg;

    if (!idle()) return;
    ale_setup_cfg(&setup, params.callsign.x, listen_first, &cfg);
    ale_link_config(&ale, &cfg);
    cfg_changed = false;
}

static void set_channels(void) {
    ale_channel_t ch[ALE_CHANNELS] = {0};

    for (int i = 0; i < chans_n; i++) {
        ch[i].hz   = chans[i].hz;
        ch[i].scan = chans[i].scan;
    }
    ale_link_set_channels(&ale, ch, chans_n);
    list_old = true;
}

static void save_lqa(int64_t now) {
    if (lqa.changed) ale_lqa_save(&lqa, LQA_PATH);
    saved_at = now;
}

static void tick_cb(lv_timer_t *t) {
    static int  ticks;
    ale_state_t was = ale.state;
    int64_t     now = now_ms(), ended;
    ale_heard_t h;
    bool        operator_has_it;

    (void)t;
    while (ale_ear_next(&ear, &h, &ended)) ale_link_heard(&ale, &h, ended, now);

    operator_has_it = operator_sends(now) || (ale_tx_state() == ALE_TX_ON && !tx_on_dial());
    if (operator_has_it) ale_link_ptt(&ale, now);
    usb();
    if (cparam_i_get(cfg_fg_freq) != ale.hz) ale_link_moved(&ale, cparam_i_get(cfg_fg_freq), now);

    if (meter_seq() != meter_was) {
        meter_was = meter_seq();
        if (!operator_has_it) ale_link_meter(&ale, meter_get_db(), now);
    }
    if (ale.state == ALE_LINKED && !operator_has_it && ale_ear_busy(&ear, VOICE_MS, now) == 1) ale_link_voice(&ale, now);
    if (cfg_changed) configure();
    ale_link_tick(&ale, now);

    if (ale_tx_state() != ALE_TX_ON) filters(ale.state != ALE_LINKED && !operator_has_it);
    radio_set_scan_mute(ale.state == ALE_SCAN);
    draw_buttons(false);                /* in the dark too: with the voice on, the key that lights it acts */
    if (idle() && now - ale.alive_at > OWN_TX_MS && now - saved_at > LQA_SAVE_MS) save_lqa(now);

    if (!backlight_seen()) return;      /* all goes on with the screen dark: only the drawing waits */
    if (++ticks % DRAW_TICKS == 0 || ale.state != was) draw(now);
}

/* ---- The keys ---- */

static void show(view_t v) {
    view     = v;
    list_old = true;
    refresh(&btn_list);
    refresh(&btn_in_scan);
    draw(now_ms());
    scroll_to_sel();
}

static const char *scan_label(void) {
    return ale.scanning ? "Stop\nscan" : "Scan";
}

static void scan_cb(button_data_t *b) {
    (void)b;
    ale_link_scan(&ale, !ale.scanning, now_ms());
    if (voice_auto_active()) voice_say_text_fmt(ale.scanning ? "Scanning" : "Scan stopped");
    draw(now_ms());
}

static const char *answer_label(void) {
    switch (ale.state) {
        case ALE_RINGING:
        case ALE_ANSWER:
        case ALE_WAIT_ACK:
            return "Answer";
        default:
            return "Call\nback";
    }
}

static void answer_cb(button_data_t *b) {
    (void)b;
    voice_count_bump();     /* the key is not said: the rest of the call would not be heard */
    if (!ale_link_answer(&ale, now_ms())) radio_say_no_tx("ALE: no call", ale.hz, true);
    draw(now_ms());
}

static const char *end_label(void) {
    return ale.state == ALE_RINGING ? "Ignore" : in_call() ? "Stop\ncall" : "End\nlink";
}

static void end_cb(button_data_t *b) {
    (void)b;
    voice_count_bump();     /* the news says it (io_tell) */
    ale_link_end(&ale, now_ms());
    draw(now_ms());
}

static const char *list_label(void) {
    static const char *const names[VIEWS] = {"List:\nStations", "List:\nLog", "List:\nChannels"};

    return names[view];
}

static void list_cb(button_data_t *b) {
    (void)b;
    show((view + 1) % VIEWS);
}

static const char *where_label(void) {
    return on_best ? "Call on:\nBest" : "Call on:\nThis one";
}

static void where_cb(button_data_t *b) {
    on_best = !on_best;
    refresh(b);
}

static const char *listen_label(void) {
    return listen_first ? "Listen 1st:\nOn" : "Listen 1st:\nOff";
}

static void listen_cb(button_data_t *b) {
    listen_first = !listen_first;
    cfg_changed  = true;
    refresh(b);
}

/* ---- Calls ---- */

static void call(const char *to) {
    int32_t hz = on_best ? 0 : ale.hz;

    switch (ale_link_call(&ale, to, hz, now_ms())) {
        case ALE_CALL_STARTED:
            strcpy(called, to);
            break;
        case ALE_CALL_BUSY:
            msg_update_text_fmt(ale.state == ALE_LINKED ? "ALE: end the link first" : "ALE: a call goes on");
            break;
        case ALE_CALL_NO_ADDRESS:
            msg_update_text_fmt("ALE: set your callsign in Settings first");
            break;
        case ALE_CALL_SELF:
            msg_update_text_fmt("ALE: that is your own address");
            break;
        case ALE_CALL_NO_CHANNEL:
            if (!hz || !radio_say_no_tx("ALE: no call", hz, true)) msg_update_text_fmt("ALE: no channel to call on");
            break;
        default:
            msg_update_text_fmt("ALE: no such address");
            break;
    }
    draw(now_ms());
}

/* Typed: a callsign as it is, or an address. False: it is none that can be called */
static bool read_address(const char *text, char out[ALE_ADDR_LEN]) {
    char   up[32];
    size_t n = 0;

    for (; *text && n < sizeof(up) - 1; text++)
        if (!isspace((unsigned char)*text)) up[n++] = (char)toupper((unsigned char)*text);
    up[n] = '\0';
    if (strchr(up, '/')) {
        ale_addr_from_call(up, out);
    } else {
        if (n >= ALE_ADDR_LEN) return false;
        strcpy(out, up);
    }
    switch (ale_addr_type(out)) {
        case ALE_ADDR_PLAIN:
        case ALE_ADDR_WILD:
        case ALE_ADDR_ALL:
        case ALE_ADDR_ANY:
            return true;
        default:
            return false;
    }
}

/* The keyboard goes to the text box and back (as dialog_jtty.c) */
static void input_begin(textarea_window_cb_t ok, textarea_window_cb_t cancel, const char *title, const char *text, int max) {
    input_active = true;
    lv_group_remove_obj(dialog.obj);
    textarea_window_open_w_label(ok, cancel, title);
    lv_textarea_set_max_length(textarea_window_text(), (uint32_t)max);
    if (text[0]) textarea_window_set(text);
}

static void focus_cb(lv_timer_t *t) {
    (void)t;
    focus_timer = NULL;
    if (!alive || input_active) return;
    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);
}

static void input_end(void) {
    input_active = false;
    if (focus_timer) return;
    focus_timer = lv_timer_create(focus_cb, 100, NULL);
    lv_timer_set_repeat_count(focus_timer, 1);
}

static bool cancel_cb(void) {
    input_end();
    return true;
}

static bool call_ok_cb(void) {
    char        to[ALE_ADDR_LEN];
    const char *text = textarea_window_get();

    if (alive && text && text[0]) {
        if (!read_address(text, to)) {
            msg_update_text_fmt("ALE: no such address");
            return false;
        }
        call(to);
    }
    input_end();
    return true;
}

/* A call begins with the address in a box: the one chosen, or the last one. Enter there sends */
static void ask_call(const char *to) {
    if (input_active) return;
    if (!idle()) {
        msg_update_text_fmt(ale.state == ALE_LINKED ? "ALE: end the link first" : "ALE: a call goes on");
        return;
    }
    if (!ale.cfg.self.addr[0]) {
        msg_update_text_fmt("ALE: set your callsign in Settings first");
        return;
    }
    input_begin(call_ok_cb, cancel_cb, "Call:", to, ALE_ADDR_LEN - 1);
}

static const char *chosen(void) {
    return view == STATIONS && sel[STATIONS] < stations_n ? stations[sel[STATIONS]].addr : called;
}

static void call_cb(button_data_t *b) {
    (void)b;
    ask_call(chosen());
}

static void all_cb(button_data_t *b) {
    (void)b;
    msg_update_text_fmt("Hold it to call all stations");
}

static void all_hold_cb(button_data_t *b) {
    (void)b;
    call(ALE_ALLCALL);
}

/* ---- Channels ---- */

static void chans_changed(void) {
    set_channels();
    if (!ale_chans_save(CHANS_PATH, chans, chans_n)) msg_update_text_fmt("ALE: could not write the channels");
    show(CHANNELS);
}

/* The channel buttons work on the list shown: the first press shows it */
static bool chans_shown(void) {
    if (view == CHANNELS) return true;
    show(CHANNELS);
    return false;
}

static const char *in_scan_label(void) {
    return view != CHANNELS || sel[CHANNELS] >= chans_n ? "Channels"
           : chans[sel[CHANNELS]].scan                  ? "In the scan:\nOn"
                                                        : "In the scan:\nOff";
}

static void in_scan_cb(button_data_t *b) {
    (void)b;
    if (!chans_shown() || sel[CHANNELS] >= chans_n) return;
    chans[sel[CHANNELS]].scan = !chans[sel[CHANNELS]].scan;
    chans_changed();
}

static void add_cb(button_data_t *b) {
    int at;

    (void)b;
    if (!chans_shown()) return;
    at = ale_chans_add(chans, &chans_n, ALE_CHANNELS, ale.hz, "");
    if (at < 0) {
        msg_update_text_fmt("ALE: the list is full");
        return;
    }
    sel[CHANNELS] = at;
    chans_changed();
}

static void remove_cb(button_data_t *b) {
    (void)b;
    if (!chans_shown() || sel[CHANNELS] >= chans_n) return;
    ale_chans_remove(chans, &chans_n, sel[CHANNELS]);
    chans_changed();
}

/* The channels the radio can be on */
static void keep_tunable(void) {
    for (int i = chans_n - 1; i >= 0; i--)
        if (!radio_check_freq(chans[i].hz)) ale_chans_remove(chans, &chans_n, i);
}

static void hflink_cb(button_data_t *b) {
    (void)b;
    msg_update_text_fmt("Hold it for HFLink's list");
}

static void hflink_hold_cb(button_data_t *b) {
    (void)b;
    chans_n = ale_chans_hflink(band_plan_region(), chans, ALE_CHANNELS);
    keep_tunable();
    unlink(CHANS_PATH);         /* the list built in from now on, for whatever region */
    set_channels();
    show(CHANNELS);
}

/* The band keys: the next channel up or down. The dial's move ends the scan (tick_cb) */
static void band_cb(lv_event_t *e) {
    int32_t to = 0;
    bool    up = lv_event_get_code(e) == EVENT_BAND_UP;

    if (input_active) return;
    if (ale_tx_state() == ALE_TX_ON) {
        msg_update_text_fmt("ALE: a call goes on");
        return;
    }
    for (int i = 0; i < chans_n; i++) {
        if (up && chans[i].hz > ale.hz && !to) to = chans[i].hz;
        if (!up && chans[i].hz < ale.hz) to = chans[i].hz;
    }
    if (to) io_tune(NULL, to);
}

/* ---- Settings ---- */

static void setup_changed(void) {
    cfg_changed = true;
    if (!ale_setup_save(&setup, SETUP_PATH)) msg_update_text_fmt("ALE: could not write the settings");
}

static bool address_ok_cb(void) {
    char        addr[ALE_ADDR_LEN] = "", call[ALE_ADDR_LEN];
    const char *text = textarea_window_get();

    if (alive && text) {
        if (text[0] && (!read_address(text, addr) || ale_addr_type(addr) != ALE_ADDR_PLAIN)) {
            msg_update_text_fmt("ALE: letters and digits, 15 at most");
            return false;
        }
        ale_addr_from_call(params.callsign.x, call);
        strcpy(setup.addr, strcmp(addr, call) ? addr : "");     /* the callsign's: also when that changes */
        setup_changed();
    }
    input_end();
    return true;
}

static void address_cb(button_data_t *b) {
    (void)b;
    if (!input_active) input_begin(address_ok_cb, cancel_cb, "Address:", ale.cfg.self.addr, ALE_ADDR_LEN - 1);
}

static bool nets_ok_cb(void) {
    char        up[sizeof(setup.nets)];
    const char *text = textarea_window_get();
    ale_self_t  self;
    size_t      n = 0;

    if (alive && text) {
        for (; *text && n < sizeof(up) - 1; text++) up[n++] = (char)toupper((unsigned char)*text);
        up[n] = '\0';
        if (!ale_setup_nets(up, &self)) {
            msg_update_text_fmt("ALE: names like HFL, or HFL:2/5");
            return false;
        }
        strcpy(setup.nets, up);
        setup_changed();
    }
    input_end();
    return true;
}

static void nets_cb(button_data_t *b) {
    (void)b;
    if (!input_active) input_begin(nets_ok_cb, cancel_cb, "Nets:", setup.nets, (int)sizeof(setup.nets) - 1);
}

/* The one after now in a list that goes round, also when now is none of them (typed into the file) */
static int next_of(const int *of, int n, int now) {
    for (int i = 0; i < n; i++)
        if (of[i] == now) return of[(i + 1) % n];
    return of[0];
}

#define NEXT_OF(list, now) next_of(list, (int)(sizeof(list) / sizeof(list[0])), now)

static const char *call_time_label(void) {
    static char buf[24];

    snprintf(buf, sizeof(buf), _("Call time:\n%d s"), setup.call_s);
    return buf;
}

static void call_time_cb(button_data_t *b) {
    static const int s[] = {15, 20, 30, 45, 5, 10};

    setup.call_s = NEXT_OF(s, setup.call_s);
    setup_changed();
    refresh(b);
}

static const char *idle_label(void) {
    static char buf[24];

    if (setup.idle_s) snprintf(buf, sizeof(buf), _("Unused link:\n%d min"), (setup.idle_s + 59) / 60);
    else snprintf(buf, sizeof(buf), "%s", _("Unused link:\nkept"));
    return buf;
}

static void idle_cb(button_data_t *b) {
    static const int s[] = {360, 600, 1800, 0, 120};

    setup.idle_s = NEXT_OF(s, setup.idle_s);
    setup_changed();
    refresh(b);
}

static const char *reports_label(void) {
    return setup.reports ? "Reports:\nOn" : "Reports:\nOff";
}

static void reports_cb(button_data_t *b) {
    setup.reports = !setup.reports;
    setup_changed();
    refresh(b);
}

static const char *reply_label(void) {
    static char buf[24];

    snprintf(buf, sizeof(buf), _("Their tuner:\n%d s"), setup.reply_s);
    return buf;
}

static void reply_cb(button_data_t *b) {
    static const int s[] = {3, 5, 10, 0, 1};

    setup.reply_s = NEXT_OF(s, setup.reply_s);
    setup_changed();
    refresh(b);
}

/* ---- The knob, the keyboard and the screen ---- */

/* The row chosen, said when the knob rests; not while a call is waited for (time_to_speak) */
static void say_row(void) {
    char f[16], text[80];
    int  i = sel[view];

    if (view == LOG || i >= rows || !idle() || !voice_auto_active()) return;
    if (view == STATIONS) {
        voice_spell_calls(stations[i].addr, text, sizeof(text));
        voice_delay_say_text_fmt("%s, %s", text, mhz(f, sizeof(f), stations[i].hz));
    } else {
        voice_delay_say_text_fmt("%s, %s%s", mhz(f, sizeof(f), chans[i].hz), chans[i].name,
                                 chans[i].scan ? ", in the scan" : "");
    }
}

static void step(int dir) {
    if (view == LOG) {
        lv_obj_scroll_by_bounded(history, 0, -dir * 30, LV_ANIM_OFF);
        return;
    }
    if (!rows) return;
    sel[view] = LV_CLAMP(0, sel[view] + dir, rows - 1);
    scroll_to_sel();
    lv_obj_invalidate(list);
    refresh(&btn_in_scan);
    say_row();
}

/* A station: the call to it, asked for first. A channel: the radio goes there */
static void enter(void) {
    if (view == STATIONS) ask_call(chosen());
    else if (view == CHANNELS && sel[CHANNELS] < chans_n && ale_tx_state() != ALE_TX_ON) io_tune(NULL, chans[sel[CHANNELS]].hz);
}

static void key_cb(lv_event_t *e) {
    switch (*(uint32_t *)lv_event_get_param(e)) {
        case LV_KEY_ESC:
            if (in_call()) ale_link_end(&ale, now_ms());
            else dialog_destruct();
            break;
        case LV_KEY_UP:
        case LV_KEY_LEFT:
            step(-1);
            break;
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
            step(1);
            break;
        case LV_KEY_ENTER:
            enter();
            break;
        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:
            radio_change_vol(-1);
            break;
        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT:
            radio_change_vol(1);
            break;
    }
}

/* The MFK's press: the encoder sends a click, not Enter */
static void click_cb(lv_event_t *e) {
    lv_indev_t *indev = lv_indev_get_act();

    (void)e;
    if (indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_ENCODER) enter();
}

/* A touch chooses a row; the one chosen already is entered */
static void tap_cb(lv_event_t *e) {
    uint16_t row = LV_TABLE_CELL_NONE, col;

    (void)e;
    lv_table_get_selected_cell(list, &row, &col);
    if (row >= rows) return;
    if (row == sel[view]) {
        enter();
        return;
    }
    sel[view] = row;
    lv_obj_invalidate(list);
    refresh(&btn_in_scan);
}

/* ---- Open and closed ---- */

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_coord_t x, lv_coord_t y, lv_coord_t w) {
    lv_obj_t *l = lv_label_create(parent);

    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, TC(text), 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(l, w);
    lv_obj_set_pos(l, x, y);
    lv_label_set_text(l, "");
    return l;
}

static lv_obj_t *make_table(lv_obj_t *parent, const lv_font_t *font, int cols) {
    lv_obj_t *o = lv_table_create(parent);

    lv_obj_remove_style(o, NULL, LV_STATE_ANY | LV_PART_MAIN);
    lv_obj_set_pos(o, LEFT_W, 0);
    lv_obj_set_size(o, APP_FRAME_W - LEFT_W - 2, APP_FRAME_BODY_H - 2);
    lv_obj_set_style_bg_color(o, TC(panel), LV_PART_ITEMS);
    lv_obj_set_style_text_font(o, font, LV_PART_ITEMS);
    lv_obj_set_style_text_color(o, TC(text), LV_PART_ITEMS);
    lv_obj_set_style_pad_ver(o, 4, LV_PART_ITEMS);
    lv_obj_set_style_pad_hor(o, 6, LV_PART_ITEMS);
    lv_obj_set_style_border_width(o, 0, LV_PART_ITEMS);
    lv_table_set_col_cnt(o, (uint16_t)cols);
    return o;
}

static void make_screen(lv_obj_t *parent) {
    static const lv_coord_t widths[COLS] = {148, 88, 72, 84};

    dialog.obj = dialog_init(parent);
    app_frame_create(&frame, dialog.obj);

    lv_obj_t *body = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(body);
    app_frame_body(body);
    lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);

    lbl_state = label(body, &sony_24, 12, 8, LEFT_W - 20);
    lbl_freq  = label(body, &sony_36, 12, 42, LEFT_W - 20);
    lbl_who   = label(body, &sony_28, 12, 88, LEFT_W - 20);
    lbl_info  = label(body, &sony_18, 12, 130, LEFT_W - 26);
    lv_label_set_long_mode(lbl_info, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(lbl_info, TC(text_dim), 0);

    list = make_table(body, &sony_20, COLS);
    for (uint16_t c = 0; c < COLS; c++) lv_table_set_col_width(list, c, widths[c]);
    lv_obj_add_event_cb(list, draw_row, LV_EVENT_DRAW_PART_BEGIN, NULL);
    lv_obj_add_event_cb(list, tap_cb, LV_EVENT_CLICKED, NULL);
    history = make_table(body, &sony_18, 1);
    lv_table_set_col_width(history, 0, APP_FRAME_W - LEFT_W - 6);
    lbl_none = label(body, &sony_20, LEFT_W + 6, 8, APP_FRAME_W - LEFT_W - 14);
    lv_obj_set_style_text_color(lbl_none, TC(text_dim), 0);

    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_obj_add_event_cb(dialog.obj, key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(dialog.obj, click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(dialog.obj, band_cb, EVENT_BAND_UP, NULL);
    lv_obj_add_event_cb(dialog.obj, band_cb, EVENT_BAND_DOWN, NULL);
    voice_focus_quiet(dialog.obj);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);
}

static void construct_cb(lv_obj_t *parent) {
    int64_t   now  = now_ms();
    int32_t   hz   = cparam_i_get(cfg_fg_freq);
    ale_cfg_t cfg;
    int       at;

    make_screen(parent);
    main_screen_lock_ab(true);
    main_screen_lock_mode(true);
    main_screen_lock_band(true);        /* the band keys go through the channels: band_cb */
    band_keep_begin();

    listen_first = on_best = true;
    input_active = cfg_changed = false;
    view         = STATIONS;
    sel[CHANNELS] = 0;
    own_tx_at    = now - 2 * OWN_TX_MS;
    saved_at     = now;
    meter_was    = meter_seq();
    ale_setup_default(&setup);
    ale_setup_read(&setup, SETUP_PATH);
    chans_n = ale_chans_read(CHANS_PATH, chans, ALE_CHANNELS);
    if (!chans_n) chans_n = ale_chans_hflink(band_plan_region(), chans, ALE_CHANNELS);
    keep_tunable();
    at = ale_chans_nearest(chans, chans_n, hz);
    if (at >= 0) {
        hz            = chans[at].hz;
        sel[CHANNELS] = at;
    }
    io_tune(NULL, hz);
    filters(true);

    pthread_mutex_lock(&ear_mux);
    ear_on = ale_ear_open(&ear, now);
    pthread_mutex_unlock(&ear_mux);
    if (ale_lqa_open(&lqa)) ale_lqa_read(&lqa, LQA_PATH);
    if (ear_on) {
        ale_setup_cfg(&setup, params.callsign.x, listen_first, &cfg);
        ale_link_open(&ale, &io, NULL, &cfg, &lqa, hz, now);
        set_channels();
        ale_tx_allow(true);
    } else {
        msg_update_text_fmt("ALE: out of memory");
    }
    alive = true;
    show(STATIONS);
    draw_buttons(true);
    timer = lv_timer_create(tick_cb, TICK_MS, NULL);
}

static void destruct_cb(void) {
    alive = false;
    lv_timer_del(timer);
    if (focus_timer) lv_timer_del(focus_timer);
    timer = focus_timer = NULL;
    if (input_active) textarea_window_close();
    input_active = false;

    ale_link_close(&ale);
    ale_tx_allow(false);
    /* Off the air before the frequency goes back (tx_player unkeys) */
    for (int i = 0; i < 100 && ale_tx_state() == ALE_TX_ON; i++) usleep(20000);
    pthread_mutex_lock(&ear_mux);
    if (ear_on) ale_ear_close(&ear);
    ear_on = false;
    pthread_mutex_unlock(&ear_mux);

    save_lqa(0);
    ale_lqa_close(&lqa);
    stations_n = 0;
    radio_set_scan_mute(false);
    usb();
    filters(false);
    band_keep_end();
    radio_set_digi_cap(false);          /* app_window.c does so for an app with a dial of its own to remember */
    main_screen_lock_ab(false);
    main_screen_lock_mode(false);
    main_screen_lock_band(false);
}
