/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - screen_main.c's front_key_cb, page_key and their key table as they are (the Makefile takes them out
 *  into build/front_key_cb.inc), for the quick log test (#381). The jobs a key does on the main screen are stood in
 *  for and counted (main_did): the main screen as it is with no app, its buttons shown, nothing full screen.
 */

#include "front_key_part.h"
#include "cw_field.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

main_did_t main_did;

/* ---- The main screen's side, stood in for ---- */

typedef struct buttons_page_t buttons_page_t;

static buttons_page_t *buttons_group_gen[1], *buttons_group_app[1], *buttons_group_key[1], *buttons_group_dfn[1],
    *buttons_group_dfl[1], *buttons_group_vm[1];

static struct {
    uint8_t long_gen, long_app, long_key, long_dfn, long_dfl, long_msg, long_fst;
    struct {
        bool x;
    } icon_menus;
} params = {.long_gen = 1, .long_app = 2, .long_key = 3, .long_dfn = 4, .long_dfl = 5, .long_msg = 6, .long_fst = 7};

static bool wf_full, text_full, mode_lock;
static int  dialog_apps;

static void other(void) {
    main_did.others++;
}

static void buttons_load_page_group(buttons_page_t **group) {
    (void)group;
    main_did.pages++;
}

static void close_apps(void) {
    main_did.closed++;
}

static void main_screen_action(int action) {
    (void)action;
    main_did.actions++;
}

/* The button under F5 is Log QSO (the CW key page the reporter was on) */
static void buttons_press(int n, bool hold) {
    main_did.buttons++;
    if (n == 4 && !hold) {
        cw_field_log_open();
    }
}

#define wf_full_set(on)           ((void)(on))
#define text_full_set(on)         ((void)(on))
#define main_screen_buttons_wake() false
#define buttons_group_shown(g)    ((void)(g), false)
#define dialog_type_is_run(d)     ((void)(d), false)
#define dialog_is_run()           false
#define dialog_destruct()         other()
#define dialog_construct(d, o)    ((void)(d), other())
#define msg_key()                 other()
#define mode_key(k, h)            ((void)(k), (void)(h), other())
#define voice_say_text_fmt(...)   ((void)0)
#define voice_auto_active()       false
#define voice_is_on()             false
#define VOICE_ALWAYS              1
#define say_screen()              other()
#define band_step(up)             ((void)(up), other())
#define tiny_on_off(name, v)      ((void)(name), (void)(v), other())
#define toggle_cparam(p)          0
#define toggle_param(p)           ((void)0)
#define toggle_atu()              0
#define radio_start_atu()         other()
#define main_screen_agc_next()    other()
#define main_screen_toggle_split() other()
#define spectrum_clear()          ((void)0)
#define tiny_vfo()                other()
#define step_freq_step(up)        ((void)(up), other())
#define ab_key(tap, hold)         ((void)(tap), (void)(hold), other())
#define param_i_get(p)            0
#define backlight_switch()        other()
#define msg_update_text_fmt(...)  ((void)0)
#define cluster_client_stop()     ((void)0)
#define radio_get_state()         0
#define RADIO_RX                  0
#define band_keep_end()           ((void)0)
#define winlink_mode_back()       ((void)0)
#define radio_poweroff()          other()
#define say_lock(v)               ((void)(v), other())
#define toggle_freq_lock()        0
#define lock_reset_start()        ((void)0)
#define lock_reset_stop()         ((void)0)
#define rtty_send_front_key(key)  ((void)(key), false)     /* none of RTTY's boxes up: tools/rtty_keyboard has them */
#define vnet_ptt_key(state)       false
#define side_ptt_key(state)       ((void)(state), other())

#define buttons_home_custom() false
#define rtty_get_state() 0
#define RTTY_OFF 0
#define main_screen_close_app() close_apps()
#define assigned_press(ev) false    /* factory key assignments */
#include "front_key_cb.inc"

/* ---- The test's way in ---- */

void front_key_event(keypad_key_t key, keypad_state_t state) {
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
