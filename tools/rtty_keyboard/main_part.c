/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the main screen's side for the RTTY keyboard test (#498): screen_main.c's front_key_cb, page_key,
 *  close_apps and main_screen_keys_enable as they are (the Makefile takes them out into main_screen.inc). The buttons
 *  are RTTY's own pages (rtty_send.c), pressed as button_bar.cpp does it. A window over the main screen (the app grid,
 *  CHANNELS) takes the knob and gives it back as app_window.c does. The other jobs a key does are counted (main_did):
 *  the buttons shown, nothing full screen, speech off.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "main_part.h"

#include "app_window.h"
#include "apps_menu.h"
#include "button_bar.h"
#include "cw_field.h"
#include "key_input.h"
#include "msg_box.h"
#include "params/params.h"
#include "rtty.h"
#include "rtty_send.h"
#include "screen_main.h"

#define BAR_H 62    /* the buttons' height at the bottom of the screen */

main_did_t main_did;
params_t   params = {.callsign.x = "DL1EJD", .icon_menus.x = true};

static lv_obj_t *obj, *spectrum, *bar[BUTTONS];

/* ---- The buttons: RTTY's pages, and one page for every other group ---- */

static buttons_page_t  other_page;
static buttons_page_t *page_now = &other_page;

buttons_group_t buttons_group_gen = {&other_page, NULL}, buttons_group_app = {&other_page, NULL},
                buttons_group_key = {&other_page, NULL}, buttons_group_dfn = {&other_page, NULL},
                buttons_group_dfl = {&other_page, NULL}, buttons_group_vm = {&other_page, NULL};

/* RTTY's first page: its page button, F1, is what the test uses of it */
static button_data_t btn_rtty_p1 = {.press = button_next_page_cb, .hold = button_prev_page_cb, .next = &rtty_page_send,
                                    .prev = &rtty_page_log};
buttons_page_t       buttons_page_rtty = {{&btn_rtty_p1}};

buttons_page_t *buttons_get_cur_page() {
    return page_now;
}

void buttons_load_page(buttons_page_t *page) {
    page_now = page;
}

void button_next_page_cb(button_data_t *b) {
    page_now = b->next;
}

void button_prev_page_cb(button_data_t *b) {
    page_now = b->prev;
}

void buttons_load_page_group(buttons_group_t group) {
    main_did.pages++;
    page_now = group[0];
}

bool buttons_group_shown(buttons_group_t group) {
    (void)group;
    return false;
}

void buttons_press(uint8_t n, bool hold) {
    button_data_t *b = page_now->items[n];

    main_did.buttons++;
    if (b && (hold ? b->hold : b->press)) {
        (hold ? b->hold : b->press)(b);
    }
}

/* ---- RTTY, open or not ---- */

static rtty_state_t rtty_state = RTTY_OFF;

rtty_state_t rtty_get_state() {
    return rtty_state;
}

void rtty_set_state(rtty_state_t state) {
    rtty_state = state;
}

/* ---- A window over the main screen ---- */

static dialog_t  grid, channels, *running;
dialog_t        *dialog_apps = &grid;

bool dialog_is_run() {
    return running != NULL;
}

bool dialog_type_is_run(dialog_t *which) {
    return running == which;
}

void dialog_construct(dialog_t *d, lv_obj_t *parent) {
    main_did.windows++;
    running = d;
    main_screen_keys_enable(false);
    d->obj = lv_obj_create(parent);
    lv_obj_set_pos(d->obj, 2, 48);
    lv_obj_set_size(d->obj, 796, 364);
    lv_group_add_obj(keyboard_group, d->obj);
    lv_group_focus_obj(d->obj);
    lv_group_set_editing(keyboard_group, true);
}

void dialog_destruct() {
    if (running) {
        lv_obj_del(running->obj);
        running = NULL;
        main_screen_keys_enable(true);
    }
}

/* ---- The main screen's other jobs ---- */

static bool wf_full, text_full, mode_lock;

static void other(void) {
    main_did.others++;
}

/* The Log QSO box (#381) is not up: tools/quick_log has it */
bool cw_field_log_front_key(keypad_key_t key) {
    (void)key;
    return false;
}

#undef VOICE_ALWAYS
#undef RADIO_RX
#undef MEM_BACKUP_ID
#define wf_full_set(on)            ((void)(on))
#define text_full_set(on)          ((void)(on))
#define freq_strip_set_app(name)   ((void)(name))
#define app_mem_save(name)         ((void)(name))
#define mem_load(id)               ((void)(id))
#define MEM_BACKUP_ID              0
#define radio_set_digi_cap(on)     ((void)(on))
#define panel_update_visibility(on) ((void)(on))
#define main_screen_buttons_wake() false
#define main_screen_action(a)      ((void)(a), (void)main_did.actions++)
#define msg_key()                  other()
#define mode_key(k, h)             ((void)(k), (void)(h), other())
#define voice_say_text_fmt(...)    ((void)0)
#define voice_auto_active()        false
#define voice_is_on()              false
#define VOICE_ALWAYS               1
#define say_screen()               other()
#define band_step(up)              ((void)(up), other())
#define tiny_on_off(name, v)       ((void)(name), (void)(v), other())
#define toggle_cparam(p)           0
#define toggle_param(p)            ((void)0)
#define toggle_atu()               0
#define radio_start_atu()          other()
#define main_screen_agc_next()     other()
#define spectrum_clear()           ((void)0)
#define tiny_vfo()                 other()
#define step_freq_step(up)         ((void)(up), other())
#define ab_key(tap, hold)          ((void)(tap), (void)(hold), other())
#define param_i_get(p)             0
#define backlight_switch()         other()
#define cluster_client_stop()      ((void)0)
#define radio_get_state()          0
#define RADIO_RX                   0
#define band_keep_end()            ((void)0)
#define radio_poweroff()           other()
#define say_lock(v)                ((void)(v), other())
#define toggle_freq_lock()         0
#define lock_reset_start()         ((void)0)
#define lock_reset_stop()          ((void)0)
#define vnet_ptt_key(state)        false
#define side_ptt_key(state)        ((void)(state), other())
#define main_screen_toggle_split() other()
#define marker_poll(now, hold)     ((void)(now), (void)(hold))     /* a hold of VOL for a marker: tools/calling_marks */

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"     /* the GUI is built without -Wextra */
static void winlink_mode_back(void) {}
#define buttons_home_custom() false
#define buttons_load_home() buttons_load_page_group(buttons_group_gen)
#define assigned_press(ev) false    /* factory key assignments */
#include "main_screen.inc"
#pragma GCC diagnostic pop

/* ---- The test's way in ---- */

static int turned;
int        main_knob_presses;

static void spectrum_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_KEY) {
        turned++;
    } else {
        main_knob_presses++;
    }
}

void main_init(void) {
    obj      = lv_scr_act();
    spectrum = lv_obj_create(obj);
    lv_obj_set_size(spectrum, 800, 200);
    lv_obj_add_event_cb(spectrum, spectrum_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(spectrum, spectrum_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(spectrum, spectrum_cb, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_event_cb(spectrum, spectrum_cb, LV_EVENT_CLICKED, NULL);
    for (int i = 0; i < BUTTONS; i++) {
        bar[i] = lv_obj_create(obj);
        lv_obj_remove_style_all(bar[i]);
        lv_obj_set_pos(bar[i], i * BTN_WIDTH, BOARD_DISP_H - BAR_H);
        lv_obj_set_size(bar[i], BTN_WIDTH, BAR_H);
    }
    main_screen_keys_enable(true);
}

void main_rtty_open(void) {
    rtty_send_open();
    buttons_load_page(&buttons_page_rtty);
    rtty_set_state(RTTY_RX);
    buttons_press(0, false);
}

bool main_rtty_is_open(void) {
    return rtty_state != RTTY_OFF;
}

void main_front_key(keypad_key_t key, keypad_state_t state) {
    static lv_obj_t *target;
    static uint32_t  code;
    event_keypad_t   ev = {.key = key, .state = state};

    if (!target) {
        code   = lv_event_register_id();
        target = lv_obj_create(NULL);       /* a screen of its own: not among the shown screen's objects */
        lv_obj_add_event_cb(target, front_key_cb, code, NULL);
    }
    lv_event_send(target, code, &ev);
}

void main_mic_fil(void) {
    page_key(KEYPAD_DFL, true, false, true);
}

void main_mic_vm(void) {
    dialog_construct(&channels, obj);
}

int main_covered(void) {
    int n = 0;

    lv_obj_update_layout(obj);
    for (int i = 0; i < BUTTONS; i++) {
        lv_point_t p = {bar[i]->coords.x1 + BTN_WIDTH / 2, bar[i]->coords.y1 + BAR_H / 2};

        n += lv_indev_search_obj(obj, &p) != bar[i];
    }
    return n;
}

bool main_has_knob(void (*turn)(int)) {
    int was = turned;

    turn(1);
    return lv_group_get_focused(keyboard_group) == spectrum && turned == was + 1;
}
