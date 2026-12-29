// SPDX-License-Identifier: LGPL-2.1-or-later
// Feld Hell keyboard and continuous double printout for the X6100 and X6200.

#include "dialog_hell.h"

#include "app_frame.h"
#include "audio.h"
#include "dsp.h"
#include "feld_hell.h"
#include "gui_events.h"
#include "key_input.h"
#include "msg_box.h"
#include "psk_spec.h"
#include "radio.h"
#include "text_popup.h"
#include "tx_player.h"
#include "widgets/app_waterfall.h"
#include "widgets/tune_marker.h"

#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

_Static_assert(HELL_RX_RATE == AUDIO_CAPTURE_RATE / AUDIO_DECIM, "Feld Hell input rate");
_Static_assert(HELL_TX_RATE == AUDIO_PLAY_RATE, "Feld Hell output rate");

#define TEXT_MAX 64
#define DOT_W 4
#define HALF_H 2
#define LINE_COLS (APP_FRAME_W / DOT_W)
#define LINE_H (2 * HELL_ROWS * HALF_H)
#define TAPE_W (LINE_COLS * DOT_W)
#define LINE_GAP 8
#define TAPE_H (2 * LINE_H + LINE_GAP)
#define WF_H (APP_FRAME_BODY_H - TAPE_H - 8)

static dialog_t dialog;
dialog_t *dialog_hell = &dialog;
static app_frame_t frame;
static lv_obj_t *waterfall, *canvas;
static lv_timer_t *timer;
static bool editing, paused;
static lv_color_t pixels[TAPE_H][TAPE_W];

/* Audio thread writes the paper and the latest waterfall line. The UI
 * takes a snapshot before drawing, so neither callback needs LVGL. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static bool listening, spec_ok, dirty;
static psk_spec_t spec;
static float spectrum[PSK_SPEC_MAXBIN];
static int bins;
static hell_rx_t rx;
typedef uint8_t tape_t[2 * LINE_COLS + 1][HELL_ROWS];
static tape_t tape;

static void print_column(const uint8_t ink[HELL_ROWS], void *ctx) {
    (void)ctx;
    memmove(tape, tape + 1, sizeof(tape) - sizeof(tape[0]));
    memcpy(tape[2 * LINE_COLS], ink, HELL_ROWS);
    dirty = true;
}

static void spec_line(const float *db, int n, void *ctx) {
    (void)ctx;
    memcpy(spectrum, db, n * sizeof(float));
    bins = n;
}

static void audio_cb(unsigned n, float *samples) {
    pthread_mutex_lock(&lock);
    if (listening) {
        hell_rx_audio(&rx, samples, n, print_column, NULL);
        if (spec_ok) psk_spec_process(&spec, samples, n, spec_line, NULL);
    }
    pthread_mutex_unlock(&lock);
}

static void draw_tape(const tape_t paper) {
    /* No start bits. At the seam the top of column c continues into
     * the bottom of c+1, so advance the upper copy by one column. */
    for (int line = 0; line < 2; line++) {
        int top = line * (LINE_H + LINE_GAP);
        for (int r = 0; r < HELL_ROWS; r++) {
            int y = top + (HELL_ROWS - 1 - r) * HALF_H;
            int lower = y + LINE_H / 2;
            for (int c = 0; c <= LINE_COLS; c++) {
                lv_color_t ink = lv_color_mix(TC(text), TC(panel), paper[line * LINE_COLS + c][r]);
                for (int x = 0; x < DOT_W; x++) {
                    if (c < LINE_COLS) pixels[lower][c * DOT_W + x] = ink;
                    if (c > 0) pixels[y][(c - 1) * DOT_W + x] = ink;
                }
            }
            memcpy(pixels[y + 1], pixels[y], sizeof(pixels[y]));
            memcpy(pixels[lower + 1], pixels[lower], sizeof(pixels[lower]));
        }
    }
    lv_obj_invalidate(canvas);
}

/* Only the UI starts and joins the worker. It owns this message until
 * tx_player has drained the audio and released PTT, including on exit. */
static pthread_t worker;
static bool sending, sent;
static atomic_bool stop, done;
static uint16_t columns[TEXT_MAX * HELL_COLS];
static hell_tx_t tx;

static bool abort_tx(void *ctx) {
    (void)ctx;
    return atomic_load(&stop);
}

static void *send_message(void *arg) {
    /* As in PSK, play at the wanted audio frequency with no VFO shift. */
    sent = !abort_tx(NULL) && tx_player_stream(hell_tx_fill, arg, TX_PLAYER_AUDIO_HZ,
                                               tx_player_base_gain_offset(), abort_tx, NULL);
    atomic_store(&done, true);
    return NULL;
}

static void status(void) {
    lv_label_set_text(frame.head_right, sending ? "TX" : paused ? "RX   Hold" : "RX");
    if (!sending) lv_label_set_text(frame.status, "Center the signal in the band. MFK tunes in 10 Hz steps.");
}

static bool send_text(void) {
    const char *text = textarea_window_get();
    if (!text || text[strspn(text, " ")] == 0) return true;

    if (sending || tx_player_busy()) {
        msg_update_text_fmt("TX busy");
        return false;
    }
    size_t count = hell_encode(text, columns, sizeof(columns) / sizeof(*columns));
    if (!count) return false;
    tx = (hell_tx_t){.columns = columns, .count = count};
    atomic_store(&stop, false);
    atomic_store(&done, false);
    pthread_mutex_lock(&lock);
    listening = false;
    pthread_mutex_unlock(&lock);
    main_screen_lock_freq(true);
    sending = pthread_create(&worker, NULL, send_message, &tx) == 0;
    if (!sending) {
        main_screen_lock_freq(false);
        pthread_mutex_lock(&lock);
        listening = true;
        pthread_mutex_unlock(&lock);
        msg_update_text_fmt("Cannot start TX");
        return false;
    }
    lv_label_set_text(frame.status, text);
    status();
    return true;
}

static void focus(void) {
    lv_group_add_obj(keyboard_group, canvas);
    lv_group_focus_obj(canvas);
    lv_group_set_editing(keyboard_group, true);
}

static void refresh(lv_timer_t *t) {
    (void)t;
    if (editing && !textarea_window_is_open()) {
        editing = false;
        focus();
    }
    if (sending && atomic_load(&done)) {
        pthread_join(worker, NULL);
        sending = false;
        main_screen_lock_freq(false);
        pthread_mutex_lock(&lock);
        rx = (hell_rx_t){0};
        if (spec_ok) psk_spec_reset(&spec);
        listening = true;
        pthread_mutex_unlock(&lock);
        if (!sent) msg_update_text_fmt("TX stopped");
        status();
    }

    tape_t paper;
    float db[PSK_SPEC_MAXBIN];
    pthread_mutex_lock(&lock);
    bool redraw = dirty && !paused;
    if (redraw) {
        memcpy(paper, tape, sizeof(tape));
        dirty = false;
    }
    int n = bins;
    if (n) memcpy(db, spectrum, n * sizeof(float));
    bins = 0;
    pthread_mutex_unlock(&lock);
    if (redraw) draw_tape(paper);
    if (n) lv_waterfall_add_data(waterfall, db, n);
}

static void text_press(button_data_t *b) {
    (void)b;
    if (sending || editing || textarea_window_is_open()) return;
    editing = true;
    lv_group_remove_obj(canvas);
    textarea_window_open_w_label(send_text, NULL, "Send  ");
    lv_textarea_set_max_length(textarea_window_text(), TEXT_MAX);
    lv_textarea_set_accepted_chars(textarea_window_text(),
                                  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 +-?/");
}

static void stop_press(button_data_t *b) {
    (void)b;
    if (sending) atomic_store(&stop, true);
}

static void hold_press(button_data_t *b) {
    paused = !paused;
    buttons_mark(b, paused);
    status();
}

static void clear_press(button_data_t *b) {
    (void)b;
    pthread_mutex_lock(&lock);
    memset(tape, 0, sizeof(tape));
    pthread_mutex_unlock(&lock);
    lv_canvas_fill_bg(canvas, TC(panel), LV_OPA_COVER);
}

static void exit_press(button_data_t *b) {
    (void)b;
    main_screen_close_app();
}

static button_data_t text_btn = {.type = BTN_TEXT, .label = "Free\nText", .press = text_press};
static button_data_t stop_btn = {.type = BTN_TEXT, .label = "Stop\nTX", .press = stop_press};
static button_data_t hold_btn = {.type = BTN_TEXT, .label = "Hold\nPrint", .press = hold_press};
static button_data_t clear_btn = {.type = BTN_TEXT, .label = "Clear", .press = clear_press};
static button_data_t exit_btn = {.type = BTN_TEXT, .label = "Exit", .press = exit_press};
static buttons_page_t page = {{&text_btn, &stop_btn, &hold_btn, &clear_btn, &exit_btn}};

static void key_cb(lv_event_t *e) {
    uint32_t key = *(uint32_t *)lv_event_get_param(e);
    switch (key) {
        case LV_KEY_ESC: dialog_destruct(); break;
        case LV_KEY_LEFT:
        case LV_KEY_RIGHT:
            if (!sending && !main_screen_freq_locked())
                cparam_i_set(cfg_fg_freq, cparam_i_get(cfg_fg_freq) + (key == LV_KEY_LEFT ? -10 : 10));
            break;
        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT: radio_change_vol(-1); break;
        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT: radio_change_vol(1); break;
    }
}

static void construct_cb(lv_obj_t *parent) {
    cparam_i_set(cfg_cur_mode, radio_mode_usb_dig);
    main_screen_lock_mode(true);
    main_screen_lock_ab(true);
    main_screen_lock_band(true);
    dsp_set_waterfall_enabled(false);
    dsp_set_spectrum_enabled(false);

    dialog.obj = dialog_init(parent);
    app_frame_create(&frame, dialog.obj);
    lv_label_set_text_fmt(frame.head_left, "Feld Hell    122.5 Bd    %d Hz", HELL_TONE_HZ);
    paused = hold_btn.mark = false;
    buttons_load_page(&page);
    status();

    waterfall = lv_waterfall_create(dialog.obj);
    lv_obj_add_style(waterfall, &waterfall_style, 0);
    lv_obj_set_pos(waterfall, APP_FRAME_X, APP_FRAME_BODY_Y);
    lv_waterfall_set_palette(waterfall, (lv_color_t *)wf_palette, 256);
    lv_waterfall_set_size(waterfall, TAPE_W, WF_H);
    lv_waterfall_set_min(waterfall, -3);
    lv_waterfall_set_max(waterfall, 25);
    lv_obj_t *finder = lv_finder_create(waterfall);
    lv_obj_remove_style_all(finder);
    lv_obj_set_size(finder, TAPE_W, WF_H);
    lv_obj_set_style_border_width(finder, 1, LV_PART_INDICATOR);
    lv_finder_set_range(finder, 200, 2800);
    lv_finder_set_width(finder, 300);
    lv_finder_set_value(finder, HELL_TONE_HZ - 150);

    canvas = lv_canvas_create(dialog.obj);
    lv_canvas_set_buffer(canvas, pixels, TAPE_W, TAPE_H, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(canvas, APP_FRAME_X, APP_FRAME_BODY_Y + WF_H + 8);
    lv_canvas_fill_bg(canvas, TC(panel), LV_OPA_COVER);
    lv_obj_add_event_cb(canvas, key_cb, LV_EVENT_KEY, NULL);
    focus();

    pthread_mutex_lock(&lock);
    rx = (hell_rx_t){0};
    spec_ok = psk_spec_init(&spec, HELL_RX_RATE) == 0;
    memset(tape, 0, sizeof(tape));
    bins = 0;
    listening = true;
    pthread_mutex_unlock(&lock);
    timer = lv_timer_create(refresh, 50, NULL);
}

static void destruct_cb(void) {
    lv_timer_del(timer);
    if (editing) textarea_window_close();
    else lv_group_remove_obj(canvas);
    editing = false;
    if (sending) {
        atomic_store(&stop, true);
        pthread_join(worker, NULL);
        sending = false;
        main_screen_lock_freq(false);
    }
    pthread_mutex_lock(&lock);
    listening = false;
    if (spec_ok) psk_spec_free(&spec);
    pthread_mutex_unlock(&lock);

    dsp_set_waterfall_enabled(true);
    dsp_set_spectrum_enabled(true);
    main_screen_lock_mode(false);
    main_screen_lock_ab(false);
    main_screen_lock_band(false);
}

static dialog_t dialog = {
    .construct_cb = construct_cb,
    .destruct_cb = destruct_cb,
    .audio_cb = audio_cb,
    .restore_radio = true,
};
