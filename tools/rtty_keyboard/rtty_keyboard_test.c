/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the ways out of RTTY's text boxes (#498): Send..., DX call, RST and the macro editor. The
 *  report: an X6100 without a USB keyboard, Send... opened and nothing to send. The on-screen keyboard stayed over the
 *  F buttons, its Enter key did nothing, APP opened the app grid over it, and after that the knob reached no key.
 *
 *  The real rtty_send.c and text_popup.c on the PC build's LVGL, the MFK as an LVGL encoder, the front keys through
 *  screen_main.c's own front_key_cb and close_apps (main_part.c). What is transmitted, logged and shown is caught here.
 *
 *  The cases: with nothing typed Enter, the tick and the keyboard key each close the line, pressed short or held, and
 *  so does the hand mic's F-INP; nothing is sent and the five buttons are free: uncovered, and the next F key works.
 *  With a text Enter, the tick and F-INP send it, once, and the keyboard key leaves it unsent. The same on a USB
 *  keyboard: Enter, Esc, the MFK held. A front key of the buttons under the on-screen keyboard closes the box as Esc
 *  does and does nothing more; PTT, band and mode work with the box up; Stop TX still stops a transmission. With a USB
 *  keyboard nothing is over the buttons: they work and the line typed stays. RTTY closed under the box takes the box
 *  with it; a window that was over it leaves the knob on the keys. The RST, DX call, macro and Log QSO buttons do their
 *  work as before, a report that is not one refused once a press.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "lvgl/lvgl.h"
#include "main_part.h"

#include "button_bar.h"
#include "cfg/cfg_api.h"
#include "dialog_field.h"
#include "app_window.h"
#include "digi_qso.h"
#include "gui_styles.h"
#include "i18n.h"
#include "key_input.h"
#include "msg_box.h"
#include "panel.h"
#include "qso_log.h"
#include "radio.h"
#include "rtty.h"
#include "rtty_macro.h"
#include "rtty_send.h"
#include "scheduler.h"
#include "station.h"
#include "text_popup.h"
#include "theme.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define W 800
#define H 480

#define SHORT_MS 60
#define HELD_MS  700    /* longer than LVGL's long press (400 ms) */

/* ---- What the GUI's files call, stood in for ---- */

lv_color_t  bg_color;
lv_style_t  msg_style, dialog_item_focus_style;
lv_group_t *keyboard_group;

static bool usb;    /* a USB keyboard is plugged in: no on-screen one opens */

bool keyboard_ready() {
    return usb;
}

uint16_t radio_change_vol(int16_t df) {
    (void)df;
    return 0;
}

radio_qso_t radio_qso(int32_t tx_hz) {  /* not on QO-100 (#394) */
    return (radio_qso_t){.tx_hz = tx_hz, .sat = ""};
}

uint32_t theme_hex(theme_color_t c) {
    (void)c;
    return 0xffffff;
}

const char *i18n_tr(const char *s) {
    return s;
}

static int  messages;
static char message[128];

void msg_update_text_fmt(const char *fmt, ...) {
    va_list ap;

    messages++;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);
}

bool scheduler_put(scheduler_fn_t fn, void *arg, size_t arg_size) {
    (void)arg_size;
    fn(arg);
    return true;
}

void panel_clear(void) {
}

button_data_t btn_dig_pwr, btn_ext_tune;

void buttons_refresh(button_data_t *b) {
    (void)b;
}

/* The transmitter: what it was given, and whether it is on the air */
static int  sent, stops;
static char sent_text[256];
static bool on_air;

uint32_t rtty_log_freq(void) { return 14088000; }

bool rtty_tx_send(const char *text) {
    sent++;
    snprintf(sent_text, sizeof(sent_text), "%s", text);
    return true;
}

void rtty_tx_stop(void) {
    stops++;
    on_air = false;
}

bool rtty_tx_on(void) {
    return on_air;
}

int rtty_preset_now(void) {
    return 0;
}

void rtty_preset_set(int preset) {
    (void)preset;
}

bool rtty_mark_dial(void) {
    return false;
}

void rtty_mark_dial_set(bool on) {
    (void)on;
}

/* The log */
float log_power(float watts) { return watts; }
float tx_player_power(void) { return 2.5f; }

ComputedParamInt *cfg_fg_freq;

int32_t cparam_i_get(const ComputedParamInt *p) {
    (void)p;
    return 14087330;
}

const char *station_qth(void) {
    return "JO31JG";
}

static int  logged;
static char logged_line[64];

qso_log_record_t qso_log_record_create(const char *local_call, const char *remote_call, time_t qso_time,
                                       qso_log_mode_t mode, int rsts, int rstr, uint64_t freq_hz, const char *name,
                                       const char *qth, const char *local_grid, const char *remote_grid) {
    (void)local_call; (void)qso_time; (void)freq_hz; (void)name; (void)qth; (void)local_grid; (void)remote_grid;
    snprintf(logged_line, sizeof(logged_line), "%s %d %d%s", remote_call, rsts, rstr, mode == MODE_RTTY ? "" : " ?");
    return (qso_log_record_t){0};
}

int qso_log_record_save(qso_log_record_t qso) {
    (void)qso;
    logged++;
    return 1;
}

bool dialog_field_day_log(const qso_log_record_t *r) {
    (void)r;
    return true;
}

/* LVGL's clock, moved on by the test */
static uint32_t now_ms = 1000;

uint32_t lv_tick_get(void) {
    return now_ms;
}

uint32_t lv_tick_elaps(uint32_t prev_tick) {
    return now_ms - prev_tick;
}

/* The GUI's loop for ms: LVGL's timers, which read the knob and the keyboard, give the main screen its keys back and
 * open the macro editor's second box */
static void wait_ms(int ms) {
    for (int t = 0; t < ms; t += 10) {
        now_ms += 10;
        lv_timer_handler();
    }
}

/* ---- The display, the MFK and a USB keyboard ---- */

static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *px) {
    (void)a;
    (void)px;
    lv_disp_flush_ready(d);
}

static void display(void) {
    static lv_disp_draw_buf_t draw_buf;
    static lv_disp_drv_t      drv;
    static lv_color_t         px[W * H];

    lv_init();
    lv_disp_draw_buf_init(&draw_buf, px, NULL, W * H);
    lv_disp_drv_init(&drv);
    drv.hor_res  = W;
    drv.ver_res  = H;
    drv.flush_cb = flush;
    drv.draw_buf = &draw_buf;
    lv_timer_pause(lv_disp_drv_register(&drv)->refr_timer);     /* nothing here looks at the picture */
}

static lv_indev_drv_t mfk_drv, usb_drv;
static int            mfk_turns;
static bool           mfk_down, usb_down;
static uint32_t       usb_key;

static void mfk_read(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    (void)drv;
    data->enc_diff = mfk_turns;
    mfk_turns      = 0;
    data->state    = mfk_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void usb_read(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    (void)drv;
    data->key   = usb_key;
    data->state = usb_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void inputs(void) {
    lv_indev_drv_init(&usb_drv);
    usb_drv.type    = LV_INDEV_TYPE_KEYPAD;
    usb_drv.read_cb = usb_read;
    lv_indev_set_group(lv_indev_drv_register(&usb_drv), keyboard_group);
    lv_indev_drv_init(&mfk_drv);
    mfk_drv.type    = LV_INDEV_TYPE_ENCODER;
    mfk_drv.read_cb = mfk_read;
    lv_indev_set_group(lv_indev_drv_register(&mfk_drv), keyboard_group);
}

static void turn(int n) {
    for (int i = 0; i < (n < 0 ? -n : n); i++) {
        mfk_turns = n < 0 ? -1 : 1;
        while (mfk_turns) {
            wait_ms(10);
        }
    }
}

static void press(int ms) {
    mfk_down = true;
    wait_ms(ms);
    mfk_down = false;
    wait_ms(60);
}

static void usb_tap(uint32_t key) {
    usb_key  = key;
    usb_down = true;
    wait_ms(60);
    usb_down = false;
    wait_ms(60);
}

/* The on-screen keyboard, when it has the knob */
static lv_obj_t *osk(void) {
    lv_obj_t *f = lv_group_get_focused(keyboard_group);

    return f && lv_obj_check_type(f, &lv_keyboard_class) ? f : NULL;
}

/* The knob to the on-screen key with this text, the shorter way round, and pressed for ms; false: the knob is not on
 * the keys, or there is no such key */
static bool knob(const char *txt, int ms) {
    lv_obj_t *k = osk();
    int       n = k ? ((lv_btnmatrix_t *)k)->btn_cnt : 0;

    for (int i = 0; i < n; i++) {
        if (!strcmp(lv_btnmatrix_get_btn_text(k, i), txt)) {
            int d = i - lv_btnmatrix_get_selected_btn(k);

            turn(d > n / 2 ? d - n : d < -n / 2 ? d + n : d);
            press(ms);
            return true;
        }
    }
    return false;
}

static bool knob_text(const char *txt) {
    for (; *txt; txt++) {
        if (!knob((char[]){*txt, 0}, SHORT_MS)) {
            return false;
        }
    }
    return true;
}

/* The hand mic's F-INP (the H-22's red F-INP/ENT), as mic_keys.c sends it: a key to the focused object */
static void mic_finp(void) {
    uint32_t key = HKEY_FINP;

    lv_event_send(lv_group_get_focused(keyboard_group), LV_EVENT_KEY, &key);
}

static bool acted(main_did_t was) {
    return memcmp(&was, &main_did, sizeof(was)) != 0;
}

/* A front key tapped, or held past the long press; true: the main screen did something with it */
static bool tap(keypad_key_t key) {
    main_did_t was = main_did;

    main_front_key(key, KEYPAD_PRESS);
    main_front_key(key, KEYPAD_RELEASE);
    return acted(was);
}

static bool hold(keypad_key_t key) {
    main_did_t was = main_did;

    main_front_key(key, KEYPAD_PRESS);
    main_front_key(key, KEYPAD_LONG);
    main_front_key(key, KEYPAD_LONG_RELEASE);
    return acted(was);
}

/* ---- The cases ---- */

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

static uint32_t base_children;

/* RTTY open on page 2 and nothing else on the screen, whatever the case before left there */
static void fresh(bool keyboard) {
    on_air = false;
    dialog_destruct();
    wait_ms(200);                   /* the macro editor's second box, if it was on its way */
    textarea_window_cancel();
    wait_ms(200);
    usb = keyboard;
    digi_qso_clear();
    main_rtty_open();
    sent = stops = messages = logged = main_knob_presses = 0;
    sent_text[0] = message[0] = logged_line[0] = 0;
}

/* ... with the line to send open, by F2 (Send...) */
static void line_open(bool keyboard) {
    fresh(keyboard);
    tap(KEYPAD_F2);
}

/* A box and its on-screen keyboard up, once, with the knob on the keys and the five buttons under them */
static bool box_up(void) {
    return textarea_window_is_open() && lv_obj_get_child_cnt(lv_scr_act()) == base_children + 2 && osk() &&
           main_covered() == 5;
}

/* No box, and nothing of it left on the screen or over the buttons */
static bool box_gone(void) {
    return !textarea_window_is_open() && lv_obj_get_child_cnt(lv_scr_act()) == base_children && main_covered() == 0;
}

/* The box gone and the buttons free: F4 on page 2 opens the DX call at once and, that closed, the knob is the main
 * screen's again, which got nothing of the press that closed the box */
static bool buttons_free(void) {
    bool gone = box_gone(), works;

    tap(KEYPAD_F4);
    works = gone && textarea_window_is_open();
    textarea_window_cancel();
    wait_ms(200);
    return works && box_gone() && main_has_knob(turn) && main_knob_presses == 0;
}

static const char *state(void) {
    static char text[160];

    snprintf(text, sizeof(text), "%s, %d of 5 buttons covered, sent %d", textarea_window_is_open() ? "OPEN" : "closed",
             main_covered(), sent);
    return text;
}

static void nothing_typed(void) {
    static const struct {
        const char *key, *name;
    } keys[] = {{LV_SYMBOL_NEW_LINE, "Enter"}, {LV_SYMBOL_OK, "the tick"}, {LV_SYMBOL_KEYBOARD, "the keyboard key"}};

    line_open(false);
    check(box_up(), "Send... (F2) opens the line, its on-screen keyboard over the five buttons");

    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        for (int held = 0; held < 2; held++) {
            line_open(false);

            bool at   = knob(keys[i].key, held ? HELD_MS : SHORT_MS);
            char s[160];

            snprintf(s, sizeof(s), "%s", state());
            check(at && sent == 0 && buttons_free(), "nothing typed, %s%s: closed, nothing sent, the buttons free (%s)",
                  keys[i].name, held ? " held" : "", s);
        }
    }

    line_open(false);
    knob(LV_SYMBOL_NEW_LINE, SHORT_MS);
    wait_ms(200);
    check(box_gone() && main_has_knob(turn), "nothing typed, Enter: the knob is the main screen's again");

    line_open(false);
    mic_finp();
    check(sent == 0 && buttons_free(), "nothing typed, the hand mic's F-INP: closed, nothing sent, the buttons free");
}

static void text_typed(void) {
    static const struct {
        const char *key, *name;
        int         sends;
    } keys[] = {{LV_SYMBOL_NEW_LINE, "Enter", 1}, {LV_SYMBOL_OK, "the tick", 1},
                {LV_SYMBOL_KEYBOARD, "the keyboard key", 0}};

    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        line_open(false);

        bool at = knob_text("CQ") && knob(keys[i].key, SHORT_MS);

        check(at && sent == keys[i].sends && !strcmp(sent_text, sent ? "CQ" : "") && buttons_free(),
              "\"CQ\", %s: %s, the buttons free (sent %d: \"%s\")", keys[i].name,
              keys[i].sends ? "sent once and closed" : "closed, nothing sent", sent, sent_text);
    }
    line_open(false);
    knob_text("CQ");
    mic_finp();
    check(sent == 1 && !strcmp(sent_text, "CQ") && buttons_free(),
          "\"CQ\", the hand mic's F-INP: sent once and closed");
}

static void usb_keyboard(void) {
    line_open(true);
    usb_tap(LV_KEY_ENTER);
    check(sent == 0 && buttons_free(), "USB keyboard, nothing typed, Enter: closed, nothing sent, the buttons free");

    line_open(true);
    usb_tap('C');
    usb_tap('Q');
    usb_tap(LV_KEY_ENTER);
    check(sent == 1 && !strcmp(sent_text, "CQ") && buttons_free(),
          "USB keyboard, \"CQ\", Enter: sent once (%d: \"%s\")", sent, sent_text);

    line_open(true);
    usb_tap('C');
    usb_tap(LV_KEY_ESC);
    check(sent == 0 && buttons_free(), "USB keyboard, \"C\", Esc: closed, nothing sent, the buttons free");

    line_open(true);
    usb_tap('C');
    press(HELD_MS);
    check(sent == 0 && buttons_free(), "USB keyboard, \"C\", the MFK held: closed, nothing sent, the buttons free");

    fresh(true);
    rtty_send_key('q');
    check(textarea_window_is_open() && !strcmp(textarea_window_get(), "q"),
          "USB keyboard: a letter on the main screen opens the line with it in");

    bool       uncovered = main_covered() == 0;
    main_did_t was       = main_did;

    tap(KEYPAD_F1);
    check(uncovered && main_did.buttons == was.buttons + 1 && textarea_window_is_open() &&
              !strcmp(textarea_window_get(), "q"),
          "USB keyboard, no button covered: F1 is the next page, the line typed stays");
    on_air = true;
    tap(KEYPAD_F5);
    check(stops == 1 && textarea_window_is_open(),
          "USB keyboard, on the air: F5 (Stop TX on page 3) stops, the line stays");
    tap(KEYPAD_GEN);
    wait_ms(200);
    check(sent == 0 && !main_rtty_is_open() && box_gone() && main_has_knob(turn),
          "USB keyboard: GEN closes RTTY, and the line with it");
}

static void front_keys(void) {
    static const struct {
        keypad_key_t key;
        const char  *name;
    } closes[] = {{KEYPAD_F2, "F2 (Send... again)"}, {KEYPAD_F1, "F1"},   {KEYPAD_F3, "F3 (Stop TX)"},
                  {KEYPAD_F4, "F4"},                 {KEYPAD_F5, "F5"},   {KEYPAD_GEN, "GEN"},
                  {KEYPAD_APP, "APP"},               {KEYPAD_KEY, "KEY"}, {KEYPAD_MSG, "MSG"},
                  {KEYPAD_DFN, "DFN"},               {KEYPAD_DFL, "DFL"}, {KEYPAD_VM, "VM"}},
      stays[] = {{KEYPAD_PTT, "PTT"},     {KEYPAD_BAND_UP, "BAND UP"}, {KEYPAD_BAND_DOWN, "BAND DOWN"},
                 {KEYPAD_MODE_AM, "AM"},  {KEYPAD_MODE_CW, "CW"},      {KEYPAD_MODE_SSB, "SSB"},
                 {KEYPAD_AB, "A/B"},      {KEYPAD_PRE, "PRE"},         {KEYPAD_ATU, "ATU"},
                 {KEYPAD_AGC, "AGC"},     {KEYPAD_FST, "FST"},         {KEYPAD_LOCK, "LOCK"},
                 {KEYPAD_POWER, "POWER"}};

    for (size_t i = 0; i < sizeof(closes) / sizeof(closes[0]); i++) {
        line_open(false);
        knob_text("CQ");

        bool did = tap(closes[i].key);

        check(!did && sent == 0 && main_rtty_is_open() && buttons_free(),
              "%s: the line closed unsent, the key does nothing more, RTTY stays, the buttons free", closes[i].name);
    }
    line_open(false);
    check(!hold(KEYPAD_GEN) && main_rtty_is_open() && buttons_free(), "GEN held: the same, no long press action");
    check(hold(KEYPAD_GEN), "the next GEN held does its long press action");

    line_open(false);
    knob_text("CQ");
    for (size_t i = 0; i < sizeof(stays) / sizeof(stays[0]); i++) {
        check(tap(stays[i].key) && box_up() && !strcmp(textarea_window_get(), "CQ"),
              "%s: does its work, the line stays", stays[i].name);
    }

    /* Stop TX, with the line open for the next words while the last ones go out */
    line_open(false);
    knob_text("CQ");
    on_air = true;
    tap(KEYPAD_F3);
    check(stops == 1 && !on_air && box_up() && !strcmp(textarea_window_get(), "CQ"),
          "on the air, F3 (Stop TX): the transmission stops at once, the line stays (%d stops)", stops);
    fresh(false);
    tap(KEYPAD_F1);     /* page 3, a macro in the editor: Stop TX is F5 */
    hold(KEYPAD_F2);
    on_air = true;
    tap(KEYPAD_F5);
    check(stops == 1 && box_up(), "on the air, page 3's F5 (Stop TX), a macro's box up: the same");
    on_air = true;
    tap(KEYPAD_F3);
    check(stops == 1 && sent == 0 && box_gone(), "on the air, a macro's button there: the box closed, nothing sent");
}

static void closed_under_it(void) {
    /* the report: Send..., then APP to get away from it */
    line_open(false);
    tap(KEYPAD_APP);
    check(box_gone() && !dialog_is_run(), "Send..., APP: the line goes, no app grid over it (%s)", state());
    tap(KEYPAD_APP);
    check(dialog_is_run() && !main_rtty_is_open(), "APP again: the app grid, RTTY closed");
    tap(KEYPAD_APP);
    wait_ms(200);
    check(box_gone() && main_has_knob(turn), "the app grid closed: no keyboard behind it, the knob on the main screen");

    line_open(false);
    main_screen_close_app();    /* as the web pages and the walkie screen do it */
    wait_ms(200);

    bool gone = box_gone();

    check(gone && main_has_knob(turn), "RTTY closed from elsewhere: the line goes with it (%s)", state());
    main_rtty_open();
    tap(KEYPAD_F2);
    check(gone && box_up(), "RTTY opened again: Send... opens a new line");

    line_open(false);
    main_mic_fil();
    wait_ms(200);
    check(box_gone() && main_has_knob(turn), "RTTY closed by the hand mic's FIL: the line goes with it (%s)", state());

    /* a window RTTY stays open under: CHANNELS, by the hand mic's V/M */
    line_open(false);
    knob_text("CQ");
    main_mic_vm();
    wait_ms(200);
    dialog_destruct();
    wait_ms(200);
    check(osk() && !strcmp(textarea_window_get(), "CQ"),
          "a window over the line closed: the knob is on the keys again");
    check(knob(LV_SYMBOL_KEYBOARD, SHORT_MS) && sent == 0 && buttons_free(), "and the keyboard key closes the line");

    /* the keyboard's bottom row over that window's buttons: a front key takes the line away, not the window */
    line_open(false);
    main_mic_vm();

    bool covered = main_covered() == 5, did = tap(KEYPAD_GEN);

    wait_ms(200);
    check(covered && !did && !textarea_window_is_open() && main_covered() == 0 && dialog_is_run() &&
              lv_group_get_obj_count(keyboard_group) == 1,
          "a window over the line, GEN: the line goes, the window stays and keeps the knob (%s)", state());
    dialog_destruct();
    wait_ms(200);
    check(box_gone() && main_rtty_is_open() && main_has_knob(turn), "that window closed: the knob on the main screen");
}

/* The tick as LVGL's keyboard sends it, with no time passing: the macro editor is then between its two boxes */
static void tick_at_once(void) {
    lv_obj_t *k = osk();

    for (uint16_t i = 0; k && i < ((lv_btnmatrix_t *)k)->btn_cnt; i++) {
        if (!strcmp(lv_btnmatrix_get_btn_text(k, i), LV_SYMBOL_OK)) {
            lv_btnmatrix_set_selected_btn(k, i);
            lv_event_send(k, LV_EVENT_VALUE_CHANGED, NULL);
            return;
        }
    }
}

/* The macro editor on page 3: a macro's button held, its name, its text */
static void macros(void) {
    fresh(false);
    tap(KEYPAD_F1);
    hold(KEYPAD_F2);
    check(box_up() && !strcmp(textarea_window_get(), rtty_macro_get(0)->name), "a macro held: the box with its name");
    knob("X", SHORT_MS);

    bool at = knob(LV_SYMBOL_NEW_LINE, SHORT_MS);

    wait_ms(200);
    check(at && box_up() && !strcmp(textarea_window_get(), rtty_macro_get(0)->text), "Enter: the box with its text");
    knob("Z", SHORT_MS);
    at = knob(LV_SYMBOL_NEW_LINE, SHORT_MS);
    check(at && box_gone() && !strcmp(rtty_macro_get(0)->name, "CQX") && strchr(rtty_macro_get(0)->text, 'Z') &&
              !strcmp(message, "Macro saved"),
          "Enter: saved (\"%s\", %s)", rtty_macro_get(0)->name, message);

    /* left with a front key: in the name's box, in the text's, and in the 50 ms between the two */
    static const char *const where[] = {"in the name's box", "in the text's box", "between its two boxes"};
    char                     name[RTTY_MACRO_NAME_LEN], text[RTTY_MACRO_TEXT_LEN];

    snprintf(name, sizeof(name), "%s", rtty_macro_get(0)->name);
    snprintf(text, sizeof(text), "%s", rtty_macro_get(0)->text);
    for (int i = 0; i < 3; i++) {
        fresh(false);
        tap(KEYPAD_F1);
        hold(KEYPAD_F2);
        knob("Y", SHORT_MS);
        if (i == 1) {
            knob(LV_SYMBOL_OK, SHORT_MS);
            wait_ms(200);
            knob("Y", SHORT_MS);
        } else if (i == 2) {
            tick_at_once();
        }

        bool there = textarea_window_is_open() == (i < 2), did = tap(KEYPAD_F1);

        wait_ms(200);
        check(there && !did && box_gone() && main_has_knob(turn) && !strcmp(name, rtty_macro_get(0)->name) &&
                  !strcmp(text, rtty_macro_get(0)->text),
              "the editor left by a front key %s: nothing kept, no box comes up after it (%s)", where[i], state());
    }
}

static void qso(void) {
    /* a report that is not one: refused once a press, the box stays, the knob on its keys */
    static const char *const ok[] = {LV_SYMBOL_NEW_LINE, LV_SYMBOL_OK};

    for (int i = 0; i < 2; i++) {
        fresh(false);
        tap(KEYPAD_F5);
        knob(LV_SYMBOL_BACKSPACE, SHORT_MS);    /* 599 to 59 */

        bool at = knob(ok[i], i ? SHORT_MS : HELD_MS);

        check(at && messages == 1 && !strcmp(message, "RST: 1-5, 1-9, 1-9") && box_up() &&
                  !strcmp(digi_qso_rst_sent(), "599"),
              "RST snt, \"59\", %s: refused once, the box stays (%d times)", i ? "the tick" : "Enter held", messages);
    }
    fresh(true);
    tap(KEYPAD_F5);
    usb_tap(LV_KEY_BACKSPACE);
    usb_tap(LV_KEY_ENTER);
    check(messages == 1 && textarea_window_is_open(), "USB keyboard, RST snt, \"59\", Enter: refused once (%d times)",
          messages);
    usb_tap('7');
    usb_tap(LV_KEY_ENTER);
    check(!strcmp(digi_qso_rst_sent(), "597") && box_gone(), "then 7 and Enter: RST snt %s", digi_qso_rst_sent());

    fresh(false);
    tap(KEYPAD_F5);
    knob(LV_SYMBOL_BACKSPACE, SHORT_MS);
    knob("1#", SHORT_MS);

    bool at = knob("7", SHORT_MS) && knob(LV_SYMBOL_OK, SHORT_MS);

    check(at && !strcmp(digi_qso_rst_sent(), "597") && buttons_free(),
          "the knob: backspace, 1#, 7, the tick: RST snt %s", digi_qso_rst_sent());

    /* the DX call typed, and the one decoded while the line to send is open */
    fresh(false);
    tap(KEYPAD_F4);
    at = knob_text("GW") && knob("1#", SHORT_MS) && knob("4", SHORT_MS) && knob("abc", SHORT_MS) && knob_text("a") &&
         knob(LV_SYMBOL_NEW_LINE, SHORT_MS);
    check(at && !strcmp(digi_qso_dx(), "GW4A") && sent == 0 && box_gone(), "DX call typed, Enter: %s", digi_qso_dx());

    line_open(false);
    for (const char *c = "CQ TEST 9A7B 9A7B "; *c; c++) {
        rtty_send_rx(*c);
    }
    check(!strcmp(digi_qso_dx(), "9A7B") && box_up() && !*textarea_window_get(),
          "decoded while the line is open: DX call %s, the line as it was", digi_qso_dx());

    /* Log QSO on page 7: not with a box up, at once when it is closed */
    knob(LV_SYMBOL_KEYBOARD, SHORT_MS);
    hold(KEYPAD_F1);        /* page 2 back to 1, 1 back to 7 */
    hold(KEYPAD_F1);
    tap(KEYPAD_F5);
    check(logged == 1 && !strcmp(logged_line, "9A7B 599 599"), "the line closed, Log QSO (page 7): logged %s",
          logged_line);
}

int main(void) {
    unlink(BOARD_DATA "/rtty_macros.txt");      /* RTTY writes its starter set */
    display();
    lv_style_init(&msg_style);
    lv_style_init(&dialog_item_focus_style);
    keyboard_group = lv_group_create();
    lv_group_set_wrap(keyboard_group, false);       /* as key_input.c */
    inputs();
    main_init();
    wait_ms(200);
    base_children = lv_obj_get_child_cnt(lv_scr_act());

    nothing_typed();
    text_typed();
    usb_keyboard();
    front_keys();
    closed_under_it();
    macros();
    qso();

    printf("%s: %d of %d\n",
#ifdef BOARD_X6200
           "X6200",
#else
           "X6100",
#endif
           good, cases);
    return good == cases ? 0 : 1;
}
