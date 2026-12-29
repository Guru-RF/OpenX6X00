/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - screen_main.c's PTT with a headset's mic as it is, and btaudio.cpp's btaudio_mic_source (the Makefile
 *  takes them out into build/ptt.inc and build/mic_source.inc), for the headset test (#526). The radio, LVGL's timer,
 *  the settings and what is drawn are stood in for; the keys come from the real bt_dev.c, the mic from the real audio.c.
 */

#include "headset_fakes.h"

#include "audio.h"
#include "bt_button.h"
#include "bt_dev.h"
#include "gui_events.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

screen_t   scr;
settings_t set = {.safety_s = 180};

/* ---- The radio ---- */

static void radio_set_modem(bool on) {
    if (on && scr.refuses) return;
    if (on && !scr.modem) scr.keyed++;
    if (!on && scr.modem) scr.off_us = clock_us();
    scr.modem = on;
}

static bool radio_get_modem(void) {
    return scr.modem;
}

static bool radio_set_ptt(bool on) {
    scr.ptt = on && !scr.refuses;
    return !on || scr.ptt;
}

static bool radio_get_ptt(void) {
    return scr.ptt;
}

static bool cw_mode(void) {
    return scr.cw;
}

#define radio_set_morse_key(on)             ((void)(on))

/* ---- The main screen's side ---- */

static struct {
    void (*cb)(lv_timer_t *);
} timer;

static lv_timer_t *timer_new(lv_timer_cb_t cb, uint32_t ms) {
    if (ms > 100) {
        fprintf(stderr, "the headset is looked at every %u ms only\n", (unsigned)ms);
        abort();
    }
    timer.cb = cb;
    return (lv_timer_t *)&timer;
}

static void said(const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(scr.said, sizeof(scr.said), fmt, ap);
    va_end(ap);
}

static uint32_t tick_ms(void) {
    return (uint32_t)(clock_us() / 1000);
}

static bool tx_info(void) {
    return false;
}

#define lv_timer_create(cb, ms, user)       timer_new(cb, ms)
#define lv_timer_del(t)                     ((void)(t), (void)(timer.cb = NULL))
#define lv_tick_get()                       tick_ms()
#define lv_tick_elaps(t)                    (tick_ms() - (t))
#define get_time()                          (clock_us() / 1000)
#define msg_update_text_fmt(...)            said(__VA_ARGS__)
#define dialog_msg_voice_ptt_pressed()      ((void)scr.others++)
#define cw_encoder_ptt_pressed()            ((void)0)
#define dialog_field_stop_sotamat()         ((void)0)
#define dialog_ale_ptt_pressed()            ((void)0)
#define vnet_window_open()                  scr.voice_app
#define tx_info_refresh(seen, alc, b, c)    ((void)(alc), (void)(seen), tx_info())
#define btn_banner_update(left, max)        ((void)(left), (void)(max))
#define btn_banner_hide()                   ((void)0)
#define mic_box_show()                      ((void)0)
#define mic_box_hide()                      ((void)0)
#define mv_update()                         ((void)0)
#define mic_auto_after_over()               ((void)mic_was, (void)mic_alc_sum, (void)mic_alc_n)
#define micgain_follow(src)                 ((void)(src))
#define cfg_bt_btn_ptt                      set.button_ptt
#define cfg_bt_btn_ptt_s                    set.safety_s
#define cfg_bt_btn_ffrew                    set.button_ffrew
#define param_i_get(p)                      (p)

/* btaudio-ctl's file, the test's own */
#define MIC_STATE                           RUN_DIR "/btaudio-mic"

#include "mic_source.inc"
#include "ptt.inc"

void mic_state_write(const char *source) {
    FILE *f = fopen(MIC_STATE, "w");

    if (!f) {
        perror(MIC_STATE);
        exit(1);
    }
    if (*source) fprintf(f, "%s\n", source);
    fclose(f);
}

/* ---- The test's way in ---- */

keyed_by_t screen_keyed_by(void) {
    return mic_tx == BT_TX_SIDE ? SIDE : mic_tx == BT_TX_PRESS ? PRESS : mic_tx == BT_TX_HELD ? HELD : NOTHING;
}

bool screen_rewind_hint(void) {
    return mic_rewind;
}

bool screen_side_key(bool down) {
    return side_ptt_key(down ? KEYPAD_PRESS : KEYPAD_RELEASE);
}

void screen_step(void) {
    btn_poll_cb(NULL);
    if (timer.cb) timer.cb(NULL);
}
