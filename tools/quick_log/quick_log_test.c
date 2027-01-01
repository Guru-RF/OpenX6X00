/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the quick QSO log's box with the knob and the front keys only, no USB keyboard (#381).
 *  The real cw_field.c and text_popup.c on the PC build's LVGL, the MFK as an LVGL encoder, and the front keys
 *  through screen_main.c's own front_key_cb (front_key_part.c), whose other jobs are counted; the main screen's side
 *  (main_screen_keys_enable, a spectrum object that has the knob) is stood in for.
 *
 *  The cases: the call entered with the knob and saved with the tick closes the box and gives the knob back to the
 *  main screen; the keyboard key closes it unsaved; so does a front key of the buttons under it, which does nothing
 *  more (Log QSO again opened a second box, whose closing left the first one on the screen for good); the other keys
 *  do their work and leave it up; opened twice there is one box. GEN backs out, as the reporter wanted: tapped or
 *  held, also when the knob has already left the box, and the next GEN is GEN again. Another text window, after the
 *  box was closed from outside (also one given the box's old address) or over it, is not the log's: GEN does its own
 *  job and neither it nor Log QSO cancels that window.
 */

#include "lvgl/lvgl.h"
#include "cfg/cfg_api.h"
#include "button_bar.h"
#include "cw_encoder.h"
#include "cw_macro.h"
#include "cw_field.h"
#include "params/params.h"
#include "dialog_cluster.h"
#include "dialog_field.h"
#include "field/flog.h"
#include "front_key_part.h"
#include "gui_styles.h"
#include "key_input.h"
#include "radio.h"
#include "screen_main.h"
#include "text_panel.h"
#include "text_popup.h"
#include "theme.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 800
#define H 480

/* ---- LVGL's memory: malloc and free (lv_conf.h), which the Makefile sends here ---- */

/* A block kept when it is freed, for the next one of an object's size asked for. Left to malloc, whether a window ever
 * gets the memory of the one before it depends on glibc's version and on all the window allocates */
static void *keep;
static bool  kept;

void *__real_malloc(size_t size);
void  __real_free(void *p);
void *__wrap_malloc(size_t size);
void  __wrap_free(void *p);

void *__wrap_malloc(size_t size) {
    void *p = keep;

    if (!kept || size != sizeof(lv_obj_t)) {
        return __real_malloc(size);
    }
    keep = NULL;
    kept = false;
    return p;
}

void __wrap_free(void *p) {
    if (p && p == keep) {
        kept = true;
    } else {
        __real_free(p);
    }
}

/* ---- What cw_field.c and text_popup.c call, stood in for ---- */

lv_color_t  bg_color;
lv_style_t  msg_style, dialog_item_focus_style;
lv_group_t *keyboard_group;

static lv_obj_t *spectrum;      /* what has the knob on the main screen */

static lv_obj_t *hunter;

lv_obj_t *dialog_obj(void) {
    return hunter;
}

/* As screen_main.c's: the spectrum out of the group, or back in it with the knob */
void main_screen_keys_enable(bool on) {
    if (on) {
        lv_group_add_obj(keyboard_group, spectrum);
        lv_group_focus_obj(spectrum);
        lv_group_set_editing(keyboard_group, true);
    } else {
        lv_group_remove_obj(spectrum);
        lv_group_set_editing(keyboard_group, false);
    }
}

bool keyboard_ready() {
    return false;       /* the on-screen keyboard */
}

uint16_t radio_change_vol(int16_t df) {
    (void)df;
    return 0;
}

bool radio_sat(radio_sat_t *s) {    /* not on QO-100 (#394) */
    (void)s;
    return false;
}

uint32_t theme_hex(theme_color_t c) {
    (void)c;
    return 0xffffff;
}

params_t params;
static int mode_param;
ComputedParamInt *cfg_fg_freq, *cfg_cur_mode = (ComputedParamInt *)&mode_param;
static int mode = radio_mode_usb;
static char dx_label[32];
static const char *spot;
static const char *panel_call = "";

void buttons_refresh(button_data_t *button) {
    snprintf(dx_label, sizeof(dx_label), "%s", button->label_fn());
}

int32_t cparam_i_get(const ComputedParamInt *p) {
    return p == cfg_cur_mode ? mode : 14200000;
}

bool dialog_cluster_call_here(int32_t freq_hz, char *call, size_t size, char *ref, size_t ref_size) {
    (void)freq_hz; (void)ref_size;
    if (!spot) return false;
    snprintf(call, size, "%s", spot);
    ref[0] = 0;
    return true;
}

bool panel_shown(void) {
    return *panel_call != 0;
}

const char *panel_last_call(void) {
    return panel_call;
}

void field_log_extra(const char *text, field_qso_t *q) {
    (void)text;
    (void)q;
}

static int  logged;
static char logged_line[256];

bool dialog_field_qso_log_ref(const char *text, const char *their_ref) {
    (void)their_ref;
    logged++;
    snprintf(logged_line, sizeof(logged_line), "%s", text);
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

/* ---- The display and the MFK ---- */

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
    lv_disp_drv_register(&drv);
}

static lv_indev_drv_t mfk_drv;
static int            mfk_turns;
static bool           mfk_down;

static void mfk_read(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    (void)drv;
    data->enc_diff = mfk_turns;
    mfk_turns      = 0;
    data->state    = mfk_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void knob_init(void) {
    lv_indev_drv_init(&mfk_drv);
    mfk_drv.type    = LV_INDEV_TYPE_ENCODER;
    mfk_drv.read_cb = mfk_read;
    lv_indev_set_group(lv_indev_drv_register(&mfk_drv), keyboard_group);
}

static void read_mfk(void) {
    now_ms += 30;
    lv_indev_read_timer_cb(mfk_drv.read_timer);
}

static void turn(int n) {
    for (int i = 0; i < (n < 0 ? -n : n); i++) {
        mfk_turns = n < 0 ? -1 : 1;
        read_mfk();
    }
}

static void press(void) {
    mfk_down = true;
    read_mfk();
    mfk_down = false;
    read_mfk();
}

/* The knob along the on-screen keyboard to the key with this text, then pressed; false: no keyboard has the knob, or
 * it does not get there */
static bool knob_type(const char *txt) {
    lv_obj_t *kbd = lv_group_get_focused(keyboard_group);

    if (!kbd || !lv_obj_check_type(kbd, &lv_keyboard_class)) {
        return false;
    }
    for (int i = 0; i < 60; i++) {
        uint16_t    n = lv_btnmatrix_get_selected_btn(kbd);
        const char *t = n == LV_BTNMATRIX_BTN_NONE ? NULL : lv_btnmatrix_get_btn_text(kbd, n);

        if (t && !strcmp(t, txt)) {
            press();
            return true;
        }
        turn(1);
    }
    return false;
}

/* The main screen did something with a key since `was` */
static bool acted(main_did_t was) {
    return memcmp(&was, &main_did, sizeof(was)) != 0;
}

/* A front key tapped; true: the main screen did something with it */
static bool tap(keypad_key_t key) {
    main_did_t was = main_did;

    front_key_event(key, KEYPAD_PRESS);
    front_key_event(key, KEYPAD_RELEASE);
    return acted(was);
}

/* Held past the long press; true as tap() */
static bool hold(keypad_key_t key) {
    main_did_t was = main_did;

    front_key_event(key, KEYPAD_PRESS);
    front_key_event(key, KEYPAD_LONG);
    front_key_event(key, KEYPAD_LONG_RELEASE);
    return acted(was);
}

/* GEN tapped as with no box: its page, the app under it closed, nothing else */
static bool gen_as_ever(void) {
    main_did_t was = main_did;

    tap(KEYPAD_GEN);
    return main_did.pages == was.pages + 1 && main_did.closed == was.closed + 1 && main_did.actions == was.actions;
}

/* Another text window, as an app opens one: its cancel counted */
static int other_cancels;

static bool other_cancel(void) {
    other_cancels++;
    textarea_window_close();
    return true;
}

/* The window of the text window open now */
static lv_obj_t *window_now(void) {
    return lv_obj_get_parent(lv_obj_get_parent(textarea_window_text()));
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

static int      turned;
static uint32_t base_children;

static void spectrum_key(lv_event_t *e) {
    (void)e;
    turned++;
}

/* Nothing of the box left on the screen, and the knob's turns reach the main screen */
static bool main_screen_back(void) {
    int before = turned;

    turn(1);
    return lv_obj_get_child_cnt(lv_scr_act()) == base_children && !textarea_window_is_open() &&
           lv_group_get_focused(keyboard_group) == spectrum && turned > before;
}

/* The box and its keyboard, once */
static bool one_box(void) {
    return textarea_window_is_open() && lv_obj_get_child_cnt(lv_scr_act()) == base_children + 2;
}

int main(void) {
    display();
    lv_style_init(&msg_style);
    lv_style_init(&dialog_item_focus_style);
    keyboard_group = lv_group_create();
    knob_init();
    spectrum = lv_obj_create(lv_scr_act());
    lv_obj_add_event_cb(spectrum, spectrum_key, LV_EVENT_KEY, NULL);
    main_screen_keys_enable(true);
    base_children = lv_obj_get_child_cnt(lv_scr_act());

    check(tap(KEYPAD_F5) && one_box(), "Log QSO (F5) opens the box and its on-screen keyboard");
    bool typed = knob_type("F") && knob_type("A") && knob_type(LV_SYMBOL_OK);
    check(typed && logged == 1 && !strncmp(logged_line, "FA|", 3), "knob only: \"FA\" and the tick log it (\"%s\")",
          logged_line);
    check(main_screen_back(), "saved: the box gone, the knob on the main screen again");

    tap(KEYPAD_F5);
    typed = knob_type("F") && knob_type(LV_SYMBOL_KEYBOARD);
    check(typed && logged == 1 && main_screen_back(), "knob only: the keyboard key closes it, nothing logged");

    static const struct {
        keypad_key_t key;
        const char  *name;
    } closes[] = {{KEYPAD_F5, "F5 (Log QSO again)"}, {KEYPAD_F1, "F1"},   {KEYPAD_F2, "F2"},   {KEYPAD_F3, "F3"},
                  {KEYPAD_F4, "F4"},                 {KEYPAD_GEN, "GEN"}, {KEYPAD_APP, "APP"}, {KEYPAD_KEY, "KEY"},
                  {KEYPAD_MSG, "MSG"},               {KEYPAD_DFN, "DFN"}, {KEYPAD_DFL, "DFL"}, {KEYPAD_VM, "VM"}},
      stays[] = {{KEYPAD_PTT, "PTT"},           {KEYPAD_BAND_UP, "BAND UP"}, {KEYPAD_BAND_DOWN, "BAND DOWN"},
                 {KEYPAD_MODE_AM, "AM"},        {KEYPAD_MODE_CW, "CW"},      {KEYPAD_MODE_SSB, "SSB"},
                 {KEYPAD_AB, "A/B"},            {KEYPAD_PRE, "PRE"},         {KEYPAD_ATU, "ATU"},
                 {KEYPAD_AGC, "AGC"},           {KEYPAD_FST, "FST"},         {KEYPAD_LOCK, "LOCK"},
                 {KEYPAD_POWER, "POWER"}};

    for (size_t i = 0; i < sizeof(closes) / sizeof(closes[0]); i++) {
        tap(KEYPAD_F5);
        knob_type("F");
        bool did = tap(closes[i].key);

        check(!did && logged == 1 && main_screen_back(), "%s closes the box unsaved and does nothing more",
              closes[i].name);
    }

    tap(KEYPAD_F5);
    for (size_t i = 0; i < sizeof(stays) / sizeof(stays[0]); i++) {
        bool did = tap(stays[i].key);

        check(did && one_box(), "%s: does its work, the box stays up", stays[i].name);
    }
    tap(KEYPAD_F1);

    check(tap(KEYPAD_APP), "no box: APP does its work");

    /* GEN to back out (the reporter's second account): Log QSO, a letter with the knob, GEN */
    tap(KEYPAD_F5);
    knob_type("Q");
    bool did = tap(KEYPAD_GEN);
    check(!did && logged == 1 && main_screen_back(), "GEN backs out: no page, no app closed, nothing logged");
    check(gen_as_ever() && main_screen_back(), "the next GEN is GEN again");

    tap(KEYPAD_F5);
    did = hold(KEYPAD_GEN);
    check(!did && logged == 1 && main_screen_back(), "GEN held: the box closes, no long press action");
    main_did_t before = main_did;
    hold(KEYPAD_GEN);
    check(main_did.actions == before.actions + 1, "the next GEN held does its long press action");

    /* the knob already gone from the box, which is still up: GEN closes it all the same */
    tap(KEYPAD_F5);
    lv_group_add_obj(keyboard_group, spectrum);
    lv_group_focus_obj(spectrum);
    check(one_box() && lv_group_get_focused(keyboard_group) == spectrum && !knob_type("Q"),
          "the knob off the box's keyboard: no key of it can be reached");
    did = tap(KEYPAD_GEN);
    check(!did && logged == 1 && main_screen_back(), "GEN then closes it, the knob on the main screen again");

    /* opened twice with no front key between (CapsLock+L after the box lost the knob) */
    cw_field_log_open();
    cw_field_log_open();
    check(one_box(), "opened twice: one box and one keyboard");
    typed = knob_type("K") && knob_type(LV_SYMBOL_OK);
    check(typed && logged == 2 && main_screen_back(), "its tick logs and nothing stays on the screen");

    /* The decoder panel reports a confirmed call. Exercise the actual button, popup,
     * macro expansion and log handoff. No keyer thread or radio is linked. */
    mode = radio_mode_cw;
    cw_field_dx_decoded("EI5DS");
    check(!strcmp(dx_label, "DX call\nEI5DS"), "decoded station appears on DX call [%s]", dx_label);
    btn_cw_dx.press(&btn_cw_dx);
    check(one_box() && !strcmp(textarea_window_get(), "EI5DS"), "DX call opens with the decoded station");
    textarea_window_type(LV_KEY_BACKSPACE);
    typed = knob_type("Z") && knob_type(LV_SYMBOL_OK);
    check(typed && main_screen_back() && logged == 2 && !strcmp(dx_label, "DX call\nEI5DZ"),
          "saving the correction updates the button without logging [%s]", dx_label);
    cw_field_dx_decoded("DL1ABC");
    check(!strcmp(btn_cw_dx.label_fn(), "DX call\nEI5DZ"), "later decodes leave the edit in place");
    check(!strcmp(cw_macro_expand("{HIS} TU", NULL, NULL), "EI5DZ TU"), "{HIS} uses the correction");
    spot = "K1ABC";
    mode = radio_mode_cwr;
    tap(KEYPAD_F5);
    check(!strcmp(textarea_window_get(), "EI5DZ "), "Log QSO opens with the correction");
    check(knob_type(LV_SYMBOL_OK) && logged == 3 && !strcmp(logged_line, "EI5DZ|||||||"),
          "Log QSO hands off the corrected call [%s]", logged_line);
    btn_cw_dx.press(&btn_cw_dx);
    textarea_window_set("W1AW");
    tap(KEYPAD_GEN);
    check(main_screen_back() && !strcmp(cw_macro_expand("{HIS}", NULL, NULL), "EI5DZ"), "cancel keeps the correction");
    spot = NULL;
    panel_call = "DL1ABC";
    cw_field_log_macro("EI5DZ");
    cw_field_dx_decoded("DL1ABC");
    check(logged == 4 && !strcmp(dx_label, "DX call\n---") && !*cw_macro_expand("{HIS}", NULL, NULL),
          "{LOG} clears the correction without exposing the old decoded call");
    tap(KEYPAD_F5);
    check(!*textarea_window_get(), "Quick Log does not restore the old panel call");
    tap(KEYPAD_GEN);
    panel_call = "";
    spot = "K1ABC";
    btn_cw_dx.hold(&btn_cw_dx);
    check(!strcmp(dx_label, "DX call\nDL1ABC") && !strcmp(cw_macro_expand("{HIS}", NULL, NULL), "DL1ABC"),
          "hold DX call to follow the decoder again");
    cw_field_dx_decoded("");
    check(!strcmp(dx_label, "DX call\n---") && !*cw_macro_expand("{HIS}", NULL, NULL), "no decoded call");
    tap(KEYPAD_F5);
    check(!strcmp(textarea_window_get(), "K1ABC "), "an empty DX call still offers a cluster spot");
    tap(KEYPAD_GEN);
    spot = NULL;
    btn_cw_dx.press(&btn_cw_dx);
    textarea_window_set("ei5ds/p");
    check(knob_type(LV_SYMBOL_OK) && !strcmp(dx_label, "DX call\nEI5DS/P"), "manual entry from empty");
    cw_field_dx_decoded(NULL);
    mode = radio_mode_usb;
    check(!*cw_macro_expand("{HIS}", NULL, NULL), "leaving CW forgets the correction");

    /* In xOTA Hunter both the tick and cancel must return the knob to the list. */
    main_screen_keys_enable(false);
    hunter = lv_obj_create(lv_scr_act());
    lv_group_add_obj(keyboard_group, hunter);
    cw_field_log_open();
    check(lv_group_get_obj_count(keyboard_group) == 1 && lv_group_get_focused(keyboard_group) != hunter,
          "Hunter: only the keyboard has the knob");
    typed = knob_type("F") && knob_type("A") && knob_type(LV_SYMBOL_OK);
    check(typed && !textarea_window_is_open() && lv_group_get_focused(keyboard_group) == hunter &&
          lv_group_get_editing(keyboard_group), "Hunter: save returns to the list");
    cw_field_log_open();
    check(cw_field_log_front_key(KEYPAD_F1) && lv_group_get_focused(keyboard_group) == hunter &&
          lv_group_get_editing(keyboard_group), "Hunter: cancel returns to the list");
    lv_obj_del(hunter);
    hunter = NULL;

    main_screen_keys_enable(true);

    /* another text window after a box that was saved: GEN is not the log's */
    textarea_window_open(NULL, other_cancel);
    check(gen_as_ever() && other_cancels == 0 && textarea_window_is_open(),
          "another text window after it: GEN does its work, the window is not closed as the log box");
    textarea_window_close();

    /* the box's window gone without its OK or cancel (another window's close): the front keys are free again */
    cw_field_log_open();
    textarea_window_close();
    check(gen_as_ever() && gen_as_ever(), "the window gone another way: GEN is not taken");

    /* the same, then another text window before any front key: LVGL can give it the memory the log's box had */
    main_screen_keys_enable(true);
    cw_field_log_open();
    textarea_window_close();

    lv_obj_t *other = textarea_window_open(NULL, other_cancel);
    bool      passed = gen_as_ever();

    check(passed && other_cancels == 0 && textarea_window_is_open(),
          "replaced after an outside close: GEN does its work, the new window stays (%d cancel)", other_cancels);
    textarea_window_close();
    cw_field_log_open();

    lv_obj_t *was = window_now();

    keep = was;     /* its memory for the next window */
    textarea_window_close();
    other  = textarea_window_open(NULL, other_cancel);
    passed = gen_as_ever();
    check(other == was && passed && other_cancels == 0 && textarea_window_is_open(),
          "replaced by a window at the log box's old address (%s): GEN does its work (%d cancel)",
          other == was ? "reached" : "NOT reached", other_cancels);
    cw_field_log_open();    /* nor does opening the log cancel it */
    check(other_cancels == 0, "replaced after an outside close: Log QSO does not cancel the new window");
    textarea_window_close();

    /* another text window over the log's box, which was not closed: the newer one is not the log's either. The last
     * case: nothing closes the box under it any more */
    lv_obj_clean(lv_scr_act());
    spectrum = lv_obj_create(lv_scr_act());
    other_cancels = 0;
    cw_field_log_open();
    textarea_window_open(NULL, other_cancel);
    passed = gen_as_ever();
    check(passed && other_cancels == 0 && textarea_window_is_open(),
          "another window over the log's box: GEN does its work, that window stays (%d cancel)", other_cancels);
    textarea_window_close();

    printf("%s: %d of %d\n",
#ifdef BOARD_X6200
           "X6200",
#else
           "X6100",
#endif
           good, cases);
    return good == cases ? 0 : 1;
}
