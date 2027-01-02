/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 *
 *  The main screen: spectrum, waterfall and the bars around them, and what the front keys,
 *  the hand mic, the knobs and a USB keyboard do on it. The apps open over it.
 */

#include "screen_main.h"
#include "sdr.h"
#include "sdr_ui.h"
#include "board.h"
#include "voice.h"
#include "voice_focus.h"
#include "ft8_udp.h"
#include "channel_list.h"

#include "field_maps.h"
#include "ft8/ft2.h"
#include "gui_styles.h"
#include "theme.h"
#include "spectrum_view.h"
#include "waterfall_view.h"
#include "util.h"
#include "radio.h"
#include "qo100.h"
#include "gui_events.h"
#include "msg_box.h"
#include "msg_note.h"
#include "clock.h"
#include "board.h"
#include "cw_tune_view.h"
#include "info_bar.h"
#include "smeter.h"
#include "tx_meters.h"
#include "voice_eq.h"
#include "mfk_control.h"
#include "vol_control.h"
#include "main.h"
#include "text_panel.h"
#include "rtty.h"
#include "rtty_send.h"
#include "screen_shot.h"
#include "screen_rec.h"
#include "key_input.h"
#include "mic_keys.h"
#include "mic_updown.h"
#include "app_window.h"
#include "band_keep.h"
#include "settings_window.h"
#include "freq_entry.h"
#include "cw_messages.h"
#include "cw_encoder.h"
#include "charger_step.h"
#include "dial_lock.h"
#include "key_bindings.h"
#include "dialog_cw_kbd.h"
#include "dialog_cw_console.h"
#include "winlink.h"
#include "winlink_mail.h"
#include "voice_messages.h"
#include "audio.h"
#include "btaudio.h"
#include "bt_dev.h"
#include "bt_button.h"
#include "bt_micgain.h"
#include "swrscan_window.h"
#include "ft8_window.h"
#include "gps_window.h"
#include "dialog_field.h"
#include "dialog_bands.h"
#include "dialog_propagation.h"
#include "dialog_scan.h"
#include "dialog_iradio.h"
#include "dialog_aero.h"
#include "dialog_cb.h"
#include "ops_room.h"
#include "dialog_snake.h"
#include "qth_entry.h"
#include "recorder_window.h"
#include "wifi_window.h"
#include "dialog_psk.h"
#include "dialog_hell.h"
#include "dialog_olivia.h"
#include "dialog_jtty.h"
#include "dialog_ale.h"
#include "app_sstv.h"
#include "dialog_cluster.h"
#include "cluster/client.h"
#include "dialog_modes.h"
#include "dialog_cw_trainer.h"
#include "dialog_mic_shy.h"
#include "dialog_wspr.h"
#include "dialog_channels.h"
#include "channels.h"
#include "broadcast_db.h"         /* SWL panel */
#include "navtex_window.h"
#include "dialog_freedv.h"
#include "wefax_window.h"
#include "dialog_js8.h"
#include "freq_strip.h"
#include "main_call.h"
#include "lcd_panel.h"
#include "freq_scale.h"
#include "spot_marks.h"
#include "band_plan.h"
#include "cw_field.h"
#include "cluster_column.h"
#include "ext_tune.h"
#include "screen_light.h"
#include "button_bar.h"
#include "recorder.h"
#include "cfg/cfg_api.h"
#include "cfg/scope_zoom.h"
#include "walkie.h"
#include "cfg/memory.h"
#include "knob_info.h"
#include "knob_press.h"
#include "front_keys.h"
#include "radio_controls.h"
#include "apps_menu.h"
#include "dialog_birdie.h"
#include "dialog_flights.h"
#include "dialog_hfdl.h"
#include "dialog_zello.h"
#include "dialog_meteo.h"
#include "dialog_swl.h"
#include "dialog_svx.h"
#include "dialog_dv.h"
#include "dialog_dmr.h"
#include "voice_net.h"
#include "first_start.h"
#include "control_owner.h"
#include "kbd_hyper.h"
#include "kbd_ptt.h"
#include "audio.h"
#include "btaudio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include <time.h>

static lv_obj_t     *obj;                   /* the screen */
static lv_obj_t     *spectrum;              /* also the target of the keys and the MFK press */
static lv_timer_t   *keys_timer;            /* pending return of the MFK to the spectrum */
static lv_obj_t     *waterfall;
static lv_obj_t     *meter;
static lv_obj_t     *tx_info;

static uint16_t     spectrum_height;        /* Settings > Display > Spectrum height, 76 by default */
static uint16_t     freq_height = 36;       /* the frequency scale under the spectrum, 0 in deck themes */
static lv_coord_t   wf_y;                   /* waterfall top */

/* The waterfall over the whole screen (#302): a key given "WF full screen on/off" in Settings > Keys, or a touch held
 * on the waterfall (a pointer: the PC build's mouse), and the same again goes back. The waterfall and what lies on it
 * (the band plan, the scale's lines, the spots, the cluster column: wf_block_n children of the screen in a row, from
 * build()) come in front of all the rest, from the top of the screen to the bottom; the rest stays as it is
 * underneath and goes on unseen, so nothing of it has to be put back. Over it a tag with the frequency and the mode,
 * red with TX before them and a red frame around the screen while the radio transmits (the TX panel comes over it by
 * itself). The knob, PTT and the keys work as before, VOL and the MFK say their value on the message line; F1-F5 and
 * a tap of a key of the buttons (GEN APP KEY MSG DFN DFL, VM) go back to the normal screen, as does any app, window
 * or Settings opening. Not kept over a restart, never over an app or in walkie mode */
static bool         wf_full;
static uint32_t     wf_block_n;
static lv_obj_t   **wf_block;               /* while full: those children, in their order */
static uint32_t     wf_block_at;            /* and the place the first one had among the screen's children */
static lv_obj_t    *wf_tag_box, *wf_tag;
static bool         on_air;                 /* rx_tx_cb(): the radio transmits */

/* The decoder's text over the whole screen (#352): the panel of the CW decoder and of RTTY (text_panel.cpp), which
 * otherwise has the lower part of the screen over the waterfall. The same key as the full-screen waterfall, held DFL
 * out of the box: with the text on the screen it goes on from the waterfall to the text, and from the text back (in
 * RTTY, where the waterfall is never full screen, straight to the text). A plain backdrop comes in front of all the
 * rest, the panel over it from under a top line to the bottom, and over them the waterfall's tag with the frequency
 * and the mode, at the top right here: red with TX before them, and the red frame around the screen, while the radio
 * transmits (the paddle, RTTY's macros from a keyboard). CW's speed keeps its place over the panel, RTTY's scope its
 * corner. Left as the waterfall's: F1-F5, a tap of a key of the buttons, the key again, an app or a window opening;
 * and when the text goes (the decoder off, another mode, RTTY closed) or a line is typed to send */
#define TEXT_FULL_TOP   44      /* the top line: the tag, CW's speed */

static bool         text_full;
static lv_obj_t    *text_full_bg;

static void wf_full_set(bool on);
static void text_full_set(bool on);
static void wf_tag_update(void);

/* What an open app keeps the keys from changing. The frequency lock is a subject: the scale
 * greys out with it. It is on while either holds it: the user's lock (LOCK, SPCH, Scroll Lock, the Panel's LOCK,
 * a key given Frequency lock in Settings > Keys), shown by LOCK in the frequency strip, or an open app's hold, which
 * ends with the app and leaves the user's lock as it was. The user's lock is kept across a restart, an app's hold
 * never (dial_lock.h, #342) */
static SubjectInt   *freq_lock;
static dial_lock_t  dial;
static bool         band_lock, mode_lock, ab_lock;
static press_action_t last_app;     /* the app opened last: a digital one while radio_digi_cap() */

static lv_timer_t *timer_once(lv_timer_cb_t cb, uint32_t ms) {
    lv_timer_t *t = lv_timer_create(cb, ms, NULL);

    lv_timer_set_repeat_count(t, 1);
    return t;
}

static bool cw_mode(void) {
    radio_mode_t mode = cparam_i_get(cfg_cur_mode);

    return mode == radio_mode_cw || mode == radio_mode_cwr;
}

/* The scale and the frequency strip follow the subject */
static void freq_lock_update(void) {
    subject_i_set(freq_lock, dial_lock_on(&dial));
    freq_strip_set_lock(dial.user);
}

/* A band, mode or VFO change can bring back a different user lock. */
static void on_dial_lock(Subject *subj, void *data) {
    dial.user = cparam_i_get(cfg_dial_lock);
    freq_lock_update();
}

static void set_user_lock(bool lock) {
    cparam_i_set(cfg_dial_lock, lock);
}

static bool toggle_freq_lock(void) {
    set_user_lock(!dial.user);
    return dial.user;
}

static void say_lock(bool on) {
    msg_update_text_fmt("%s", on ? "Dial locked" : "Dial unlocked");
}

/* LOCK held: the base board restart, a way out when the base stops answering (#57), only once LOCK has been held
 * LOCK_RESET_S seconds more after its long press, counted down on the screen; let go before and nothing happens
 * (#114: on battery the restart switches the radio off, and a 1 s hold caught people who wanted to lock) */
#define LOCK_RESET_S 4

static lv_timer_t   *lock_reset_timer;
static int          lock_reset_left;

static void lock_reset_say(void) {
    msg_update_text_fmt("Keep holding LOCK to restart: %i s", lock_reset_left);   /* fits the box whole */
}

static void lock_reset_tick(lv_timer_t *t) {
    if (--lock_reset_left > 0) {
        lock_reset_say();
        return;
    }
    lv_timer_del(t);
    lock_reset_timer = NULL;
    radio_bb_reset();
    exit(1);
}

static void lock_reset_start(void) {
    if (!lock_reset_timer) {
        lock_reset_left = LOCK_RESET_S;
        lock_reset_say();
        lock_reset_timer = lv_timer_create(lock_reset_tick, 1000, NULL);
    }
}

static void lock_reset_stop(void) {
    if (lock_reset_timer) {
        lv_timer_del(lock_reset_timer);
        lock_reset_timer = NULL;
        msg_update_text_fmt("LOCK let go: no restart");
    }
}

/* Pop-up with one line of text (the name of the channel FIL/GENE tuned, WEFAX app messages),
 * gone 1 s after the last call */
static lv_obj_t     *note_box;
static lv_obj_t     *note_text;
static lv_timer_t   *note_timer;

static void note_timeout_cb(lv_timer_t *t) {
    if (note_box) {
        lv_obj_del(note_box);
        note_box = note_text = NULL;
    }
    note_timer = NULL;      /* one shot: LVGL deletes it */
}

void channel_overlay_show(const char *text) {
    if (!note_box) {
        note_box = lv_obj_create(obj);
        lv_obj_set_size(note_box, 700, 70);
        lv_obj_align(note_box, LV_ALIGN_TOP_MID, 0, 75);
        lv_obj_set_style_bg_color(note_box, TC(bg), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(note_box, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(note_box, 2, LV_PART_MAIN);
        lv_obj_set_style_border_color(note_box, TC(text_mute), LV_PART_MAIN);
        lv_obj_set_style_radius(note_box, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_all(note_box, 0, LV_PART_MAIN);
        lv_obj_clear_flag(note_box, LV_OBJ_FLAG_SCROLLABLE);

        note_text = lv_label_create(note_box);
        lv_obj_set_width(note_text, 510);
        lv_label_set_long_mode(note_text, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(note_text, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(note_text, TC(text), 0);
        lv_obj_set_style_text_font(note_text, &sony_38, 0);
        lv_obj_center(note_text);
    }
    lv_label_set_text(note_text, text && *text ? text : "CHANNEL");
    lv_obj_move_foreground(note_box);

    /* A key pressed again while it shows: the same box, the second starts over */
    if (note_timer) {
        lv_timer_reset(note_timer);
    } else {
        note_timer = timer_once(note_timeout_cb, 1000);
    }
}

/* SWL panel of the hand mic GENE key: the broadcasts on air within 2 kHz of the VFO. GENE again
 * while it shows steps through them, NW saves the one shown as a channel */
#define SWL_TOLERANCE_HZ    2000

static struct {
    lv_obj_t            *panel;     /* NULL when not shown */
    lv_obj_t            *count_lbl;
    lv_obj_t            *name_lbl;
    lv_obj_t            *info_lbl;
    lv_timer_t          *timer;
    broadcast_match_t   found[BROADCAST_MAX_MATCHES];
    size_t              n;
    size_t              cur;
    int32_t             freq;       /* where the lookup was made */
} swl;

static void swl_timeout_cb(lv_timer_t *t) {
    if (swl.panel) {
        lv_obj_del(swl.panel);
        swl.panel = swl.count_lbl = swl.name_lbl = swl.info_lbl = NULL;
    }
    swl.timer = NULL;
    swl.n = swl.cur = 0;
}

static lv_obj_t *swl_label(lv_coord_t x, lv_coord_t y, lv_coord_t w, const lv_font_t *font) {
    lv_obj_t *l = lv_label_create(swl.panel);

    if (w) {
        lv_obj_set_width(l, w);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_obj_set_pos(l, x, y);
    lv_obj_set_style_text_color(l, TC(text), 0);
    lv_obj_set_style_text_font(l, font, 0);
    return l;
}

/* The three lines of the panel; the panel is made the first time, styled as the RTTY one */
static void swl_text(const char *count, const char *name, const char *info) {
    if (!swl.panel) {
        swl.panel = lv_label_create(obj);
        lv_label_set_text(swl.panel, "");
        lv_obj_add_style(swl.panel, &panel_style, 0);
        lv_obj_add_flag(swl.panel, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        lv_obj_clear_flag(swl.panel, LV_OBJ_FLAG_SCROLLABLE);

        swl.count_lbl = swl_label(8, 2, 0, &sony_28);
        swl.name_lbl = swl_label(20, 4, 735, &sony_38);
        lv_label_set_long_mode(swl.name_lbl, LV_LABEL_LONG_DOT);
        swl.info_lbl = swl_label(10, 48, 755, &sony_28);
        lv_label_set_long_mode(swl.info_lbl, LV_LABEL_LONG_WRAP);
    }
    lv_label_set_text(swl.count_lbl, count);
    lv_label_set_text(swl.name_lbl, name);
    lv_label_set_text(swl.info_lbl, info);
}

static void swl_show_current(void) {
    char count[16] = "";
    char info[256];

    if (swl.n == 0) {
        snprintf(info, sizeof(info), "\n%.3f kHz", swl.freq / 1000.0);
        swl_text("", "NO STATION SCHEDULED", info);
    } else {
        const broadcast_match_t *b = &swl.found[swl.cur];

        if (swl.n > 1) {
            snprintf(count, sizeof(count), "%u/%u", (unsigned)swl.cur + 1, (unsigned)swl.n);
        }
        snprintf(info, sizeof(info), "%.3f kHz     %02d:%02d-%02d:%02d UTC\n"
                 "Language: %s     Target: %s\nITU: %s     Days: %s",
                 b->freq_khz, b->start_minute / 60, b->start_minute % 60, b->stop_minute / 60, b->stop_minute % 60,
                 b->language[0] ? b->language : "-", b->target[0] ? b->target : "-",
                 b->itu[0] ? b->itu : "-", b->days[0] ? b->days : "Daily");
        swl_text(count, b->station, info);
    }
    lv_obj_move_foreground(swl.panel);
}

/* Close the panel ms after now, or after the time it already had */
static void swl_close_in(uint32_t ms) {
    if (swl.timer) {
        lv_timer_reset(swl.timer);
    } else {
        swl.timer = timer_once(swl_timeout_cb, ms);
    }
}

static void swl_gene(void) {
    if (!swl.panel) {
        swl.freq = cparam_i_get(cfg_fg_freq);
        swl.n = broadcast_db_find_matches(swl.freq, SWL_TOLERANCE_HZ, swl.found, BROADCAST_MAX_MATCHES);
        swl.cur = 0;
        swl_show_current();
    } else if (swl.n > 1) {
        swl.cur = (swl.cur + 1) % swl.n;    /* the list of the first press, not a new lookup */
        swl_show_current();
    }
    swl_close_in(2000);
}

static void swl_save_failed(const char *why) {
    if (swl.panel) {
        swl_text("", "SAVE ERROR", why);
    } else {
        channel_overlay_show("Channel save error");
    }
}

/* NW: a new channel at the current settings, named after the station shown (or, with no panel,
 * the first one on air here) */
static void swl_save_channel(void) {
    const char          *name = NULL;
    broadcast_match_t   first[BROADCAST_MAX_MATCHES];
    char                station[sizeof(first[0].station)];

    if (swl.panel) {
        if (swl.n > 0) name = swl.found[swl.cur].station;
    } else if (broadcast_db_find_matches(cparam_i_get(cfg_fg_freq), SWL_TOLERANCE_HZ, first,
                                         BROADCAST_MAX_MATCHES) > 0) {
        name = first[0].station;
    }
    if (name) {
        name = strcpy(station, name);
    }

    /* From the file: the list is empty until something loads it */
    const char *why = !channels_load()        ? "Unable to load channels" :
                      !channels_add_current() ? "Unable to add channel" : NULL;

    /* The channel is already written without a name: take it out again */
    if (!why && name && channels_count() > 0 && !channels_set_name(channels_count() - 1, name)) {
        channels_delete(channels_count() - 1);
        why = "Unable to set channel name";
    }
    if (why) {
        swl_save_failed(why);
    } else if (swl.panel) {
        swl_text("", "CHANNEL SAVED", name ? name : "");
        swl_close_in(1000);
        lv_obj_move_foreground(swl.panel);
    } else {
        char text[96];

        snprintf(text, sizeof(text), name && *name ? "Saved channel %s" : "Saved channel", name);
        channel_overlay_show(text);
    }
}

/* Memories 1-9 are the hand mic's (long press on a digit); the backup one keeps the radio
 * as it was while an app moves it, and says nothing */
void mem_load(uint16_t id) {
    bool loaded = cfg_memory_load(id);

    if (!loaded) {
        msg_update_text_fmt("Nothing to load for memory %i", id);
    }
    if (id != MEM_BACKUP_ID) {
        msg_update_text_fmt("Loaded from memory %i", id);   /* even when empty: it covers the line above */
    }
}

void mem_save(uint16_t id) {
    cfg_memory_save(id);
    if (id <= MEM_HKEY_MAX_ID) {
        msg_update_text_fmt("Saved in memory %i", id);
    }
}

/* AGC key and the MFK "AGC" button: Off, Slow, Fast, Auto and round, the order of radio_agc_t */
void main_screen_agc_next() {
    cparam_i_set(cfg_cur_agc, (cparam_i_get(cfg_cur_agc) + 1) % 4);
    voice_say_text_fmt("AGC %s", info_params_agc());
    if (params.mag_info.x) {
        msg_tiny_set_text_fmt("AGC: %s", info_params_agc());
    }
}

/* The small note in the middle of the screen, when Settings asks for it; said in any case */
static void tiny_on_off(const char *what, bool on) {
    voice_say_text_fmt("%s %s", what, on ? "on" : "off");
    if (params.mag_info.x) {
        msg_tiny_set_text_fmt("%s: %s", what, on ? "On" : "Off");
    }
}

/* Spoken feedback: the mode as it is said ("U S B digital") */
static void voice_mode_now(char *out, size_t size) {
    voice_mode_text(channels_mode_name(cparam_i_get(cfg_cur_mode)), out, size);
}

static void say_band(void);

/* What is said after it there: ", uplink 2400.245 on VFO A", or ", no TX" where the radio may not; "" elsewhere */
static const char *uplink_text(char *out, size_t size) {
    radio_sat_t s;
    char        f[32];

    out[0] = '\0';
    if (radio_sat(&s) && s.tx_ok) {
        voice_freq_text(s.up, f, sizeof(f));
        snprintf(out, size, ", uplink %s on VFO %c", f, s.tx_b ? 'B' : 'A');
    } else if (radio_sat(NULL)) {
        snprintf(out, size, ", no TX");
    }
    return out;
}

/* The power key's tap with speech on: the open window's text, or on the main screen where the radio is ("14.074, U S B,
 * VFO A, 20 meters, 10:42, battery 80 percent"). A blind operator has no use for the screen off/on it does otherwise */
static void say_screen(void) {
    lv_obj_t *win = dialog_obj();

    char keys[300], tail[320] = "";

    buttons_page_text(keys, sizeof(keys));
    if (keys[0]) snprintf(tail, sizeof(tail), "F-keys: %s", keys);
    if (win) {
        voice_focus_read_full(NULL, win, tail);
        return;
    }

    char        f[32], m[32], t[16], bat[48] = "", band[32] = "", up[64];
    const char *l = info_params_vfo_label_get();
    const char *bn = radio_sat(NULL) ? NULL : ft8_udp_band_name(cparam_i_get(cfg_fg_freq));
    time_t      now = time(NULL);
    struct tm   tm;
    float       ext, volts;
    uint8_t     cap;
    bool        charge;

    voice_freq_text(radio_shown_hz(cparam_i_get(cfg_fg_freq)), f, sizeof(f));
    voice_mode_text(channels_mode_name(cparam_i_get(cfg_cur_mode)), m, sizeof(m));
    localtime_r(&now, &tm);
    clock_hm(&tm, t, sizeof(t));
    clock_power_get(&ext, &volts, &cap, &charge);
    if (volts > 0.0f) {
        snprintf(bat, sizeof(bat), ", battery %u percent%s", (unsigned)cap, charge ? ", charging" : "");
    }
    if (bn && bn[0]) {
        size_t n = strlen(bn);

        if (bn[n - 1] == 'm') snprintf(band, sizeof(band), ", %.*s meters", (int)(n - 1), bn);
    } else if (radio_sat(NULL)) {
        snprintf(band, sizeof(band), ", " QO100_NAME);
    }
    char ipt[80], addr[96] = "";

    voice_ip_text(ipt, sizeof(ipt));
    if (ipt[0]) snprintf(addr, sizeof(addr), ", WiFi address %s", ipt);
    voice_say_text_fmt("%s, %s, %s%s%s%s, %s%s%s%s%s%s", f, m, strncmp(l, "SPL-", 4) == 0 ? "Split " : "VFO ", l + 4,
                       band, uplink_text(up, sizeof(up)), t, bat, subject_i_get(freq_lock) ? ", dial locked" : "", addr,
                       tail[0] ? ". " : "", tail);
}

/* "VFO-B" said "VFO B, 14.074", "SPL-A" "Split A, ..." */
static void say_vfo(void) {
    char        vfo[32], f[32], up[64];
    const char *l = info_params_vfo_label_get();

    if (strncmp(l, "SPL-", 4) == 0) {
        snprintf(vfo, sizeof(vfo), "Split %s", l + 4);
    } else if (strncmp(l, "VFO-", 4) == 0) {
        snprintf(vfo, sizeof(vfo), "VFO %s", l + 4);
    } else {
        snprintf(vfo, sizeof(vfo), "%s", l);
    }
    voice_freq_text(radio_shown_hz(cparam_i_get(cfg_fg_freq)), f, sizeof(f));
    voice_say_text_fmt("%s, %s%s", vfo, f, uplink_text(up, sizeof(up)));
}

static void tiny_vfo(void) {
    say_vfo();
    if (params.mag_info.x) {
        msg_tiny_set_text_fmt("%s", info_params_vfo_label_get());
    }
}

/* The big message for the toggles a key can be given (long press actions) */
static void say_state(const char *what, const char *state) {
    msg_update_text_fmt("#%06x %s: %s", theme_hex(TC_text), what, state);
}

/* Settings > General > CONTROLS > Charger to its next state, Off, On, Shadow and round, as that row does it: the
 * setting, and the base told at once (charger_step.h, #276) */
_Static_assert(ACTION_CHARGER == 24, "the actions' values are in users' settings: appended, never renumbered");
_Static_assert(RADIO_CHARGER_OFF == CHARGER_STEP_OFF && RADIO_CHARGER_ON == CHARGER_STEP_ON &&
               RADIO_CHARGER_SHADOW == CHARGER_STEP_SHADOW, "charger_step.h steps radio_charger_t's states");

static void charger_step(void) {
    int next = charger_step_next(params.charger.x);

    params_uint8_set(&params.charger, next);
    radio_set_charger(charger_step_charges(next));
    say_state("Charger", charger_step_name(next));
}

static bool toggle_atu(void) {
    bool on = !param_i_get(cfg_atu_enabled);

    param_i_set(cfg_atu_enabled, on);
    return on;
}

static void step_freq_step(bool up) {
    char st[16];

    msg_update_text_fmt("Freq step: %s", cfg_freq_step_text(cfg_mode_change_freq_step(up), st, sizeof(st)));
}

static bool toggle_param(ParamInt *p) {
    bool on = !param_i_get(p);

    param_i_set(p, on);
    return on;
}

void main_screen_toggle_split(void) {
    toggle_param(cfg_band_split);
    spectrum_clear();
    tiny_vfo();
}

static bool toggle_cparam(ComputedParamInt *p) {
    bool on = !cparam_i_get(p);

    cparam_i_set(p, on);
    return on;
}

/* Band up/down, unless an app holds the band; the app hears of it anyway */
/* Spoken feedback: "20 meters, 14.074, U S B", the band the radio is on now */
static void say_band(void) {
        const char *band = radio_sat(NULL) ? QO100_NAME : ft8_udp_band_name(cparam_i_get(cfg_fg_freq));
        char        f[32], m[32], b[32];

        voice_freq_text(radio_shown_hz(cparam_i_get(cfg_fg_freq)), f, sizeof(f));
        voice_mode_now(m, sizeof(m));
        b[0] = '\0';
        if (band && band[0]) {
            size_t n = strlen(band);

            if (band[n - 1] == 'm' && n < sizeof(b)) {
                snprintf(b, sizeof(b), "%.*s meters, ", (int)(n - 1), band);
            } else {
                snprintf(b, sizeof(b), "%s, ", band);
            }
        }
        voice_say_text_fmt("%s%s, %s", b, f, m);
}

static void band_step(bool up) {
    if (!band_lock) {
        if (cfg_band_key(up, band_plan_builtin_type)) say_band();
        else msg_update_text_fmt("No bands available. Check Band group");
    } else {
        voice_say_text_fmt("Band locked by the app");
    }
    dialog_send(up ? EVENT_BAND_UP : EVENT_BAND_DOWN, NULL);
}

/* Shown in the frequency strip while the app is open */
static const char *app_name(press_action_t a) {
    switch (a) {
        case ACTION_APP_RTTY:       return "RTTY";
        case ACTION_APP_FT8:        return ftx_protocol_name(param_i_get(cfg_ft8_protocol));
        case ACTION_APP_SWRSCAN:    return "SWR Scan";
        case ACTION_APP_GPS:        return "GPS";
        case ACTION_APP_SETTINGS:   return "Settings";
        case ACTION_APP_RECORDER:   return "Recorder";
        case ACTION_APP_WIFI:       return "WiFi";
        case ACTION_APP_WEFAX:      return "WeFax";
        case ACTION_APP_NAVTEX:     return "NavTex";
        case ACTION_APP_JS8:        return "JS8";
        case ACTION_APP_SSTV:       return "SSTV";
        case ACTION_APP_CLUSTER:    return "Cluster";
        case ACTION_APP_XOTA:       return "xOTA Hunter";
        case ACTION_APP_CWTRAINER:  return "CW Trainer";
        case ACTION_APP_MIC_SHY:    return "Mic Shy";
        case ACTION_APP_WSPR:       return "WSPR";
        case ACTION_APP_CW_KBD:     return "CW Keyboard";
        case ACTION_APP_CW_CONSOLE: return "CW Console";
        case ACTION_APP_FIELD:      return "Field Ops";
        case ACTION_APP_BANDS:      return "Bands";
        case ACTION_APP_SNAKE:      return "Snake";
        case ACTION_APP_PSK:        return dialog_psk_is_63() ? "PSK63" : "PSK31";
        case ACTION_APP_OLIVIA:     return dialog_olivia_is_contestia() ? "Contestia" : "Olivia";
        case ACTION_APP_JTTY:       return "JTTY";
        case ACTION_APP_HELL:       return "Feld Hell";
        case ACTION_APP_ALE:        return "ALE";
        case ACTION_APP_DV:         return "D-Star/Fusion";
        case ACTION_APP_ALLSTAR:    return "AllStarLink";
        case ACTION_APP_ECHOLINK:   return "EchoLink";
        case ACTION_APP_CHANNELS:   return "Channels";
        case ACTION_APP_BIRDIE:     return "Birdie Cal";
        case ACTION_APP_PROPAGATION: return "Propagation";
        case ACTION_APP_SCAN:       return "Scanner";
        case ACTION_APP_FREEDV:     return "RADE";
        case ACTION_APP_FIRST_START: return "First start";
        case ACTION_APP_IRADIO:     return "Internet radio";
        case ACTION_APP_ZELLO:      return "Zello";
        case ACTION_APP_SVX:        return "SVXConnect";
        case ACTION_APP_DMR:        return "DMR";
        case ACTION_APP_HFDL:       return "HFDL";
        case ACTION_APP_FLIGHTS:    return "Flights";
        case ACTION_APP_AERO:       return "HF Air Band";
        case ACTION_APP_CB:         return "CB";
        case ACTION_APP_SWL:        return "SWL list";
        case ACTION_APP_METEO:      return "Weather";
        case ACTION_APP_MAIL:       return "Mail";
        default:                   return NULL;    /* Modes menu: a menu, not an app */
    }
}

/* Whatever app is open goes: its window, RTTY (the radio back as it was before it), the
 * digital audio path, the panel */
static void close_apps(void) {
    wf_full_set(false);     /* an app coming, the buttons asked for, a new theme: the normal screen */
    text_full_set(false);
    dialog_destruct();
    freq_strip_set_app(NULL);
    if (rtty_get_state() != RTTY_OFF) {
        app_mem_save("RTTY");
        mem_load(MEM_BACKUP_ID);
    }
    rtty_send_close();      /* its text box is no window of dialog_destruct()'s: it stayed over the buttons (#498) */
    rtty_set_state(RTTY_OFF);
    radio_set_digi_cap(false);
    panel_update_visibility(false);
}

/* As the GEN key: the app closes, the GEN buttons come back */
void main_screen_close_app(void) {
    close_apps();
    if (buttons_home_custom()) buttons_load_home();
    else buttons_load_page_group(buttons_group_gen);
}

void main_screen_open_dialog(dialog_t *d) {
    close_apps();
    dialog_construct(d, obj);
}

static void start_app(press_action_t app_action, int32_t rtty_freq, int32_t rtty_mode) {
    main_screen_buttons_wake();     /* the app's buttons seen, also when it is opened from afar */

    /* Modes again closes its menu. */
    if (app_action == ACTION_APP_MODES && dialog_type_is_run(dialog_modes)) {
        dialog_destruct();
        return;
    }
    /* RADE's speech can't go to the speaker (the base plays no app audio there while it receives): it needs Bluetooth
     * headphones or a TCI client, the browser's Panel and Remote pages too */
    if (app_action == ACTION_APP_FREEDV && !dialog_freedv_can_open()) {
        msg_schedule_long_text_fmt("RADE needs headphones, TCI or the browser");
        return;
    }
    close_apps();
    last_app = app_action;      /* before the cap goes on: main_screen_digital_app reads the two together */

    /* Remember each digital app across visits. app_mem_load follows the current-dial setting. */
    switch (app_action) {
        case ACTION_APP_FT8: case ACTION_APP_JS8: case ACTION_APP_WSPR: case ACTION_APP_SSTV:
        case ACTION_APP_WEFAX: case ACTION_APP_NAVTEX: case ACTION_APP_FREEDV:
            dialog_app_memory(app_name(app_action));
            radio_set_digi_cap(true);
            break;
        case ACTION_APP_PSK:    /* one memory for PSK31 and PSK63 */
            dialog_app_memory("PSK");
            radio_set_digi_cap(true);
            break;
        case ACTION_APP_OLIVIA:
            dialog_app_memory("Olivia");
            radio_set_digi_cap(true);
            break;
        case ACTION_APP_JTTY:
            dialog_app_memory("JTTY");
            radio_set_digi_cap(true);
            break;
        case ACTION_APP_HELL:
            dialog_app_memory("Hell");
            radio_set_digi_cap(true);
            break;
        case ACTION_APP_RTTY:
        case ACTION_APP_DV:
        case ACTION_APP_ALLSTAR:
        case ACTION_APP_ECHOLINK:
        case ACTION_APP_ALE:    /* it goes to the channel of its list nearest to the dial */
            radio_set_digi_cap(true);
            break;
        default:
            break;
    }

    /* Every app but RTTY is a window of its own */
    static const struct {
        press_action_t  app;
        dialog_t        **window;
    } windows[] = {
        {ACTION_APP_SETTINGS, &dialog_settings},
        {ACTION_APP_MODES, &dialog_modes},
        {ACTION_APP_SWRSCAN, &dialog_swrscan},
        {ACTION_APP_FT8, &dialog_ft8},
        {ACTION_APP_GPS, &dialog_gps},
        {ACTION_APP_RECORDER, &dialog_recorder},
        {ACTION_APP_WIFI, &dialog_wifi},
        {ACTION_APP_SSTV, &dialog_sstv},
        {ACTION_APP_CLUSTER, &dialog_cluster},
        {ACTION_APP_XOTA, &dialog_xota},
        {ACTION_APP_CWTRAINER, &dialog_cw_trainer},
        {ACTION_APP_MIC_SHY, &dialog_mic_shy},
        {ACTION_APP_WSPR, &dialog_wspr},
        {ACTION_APP_CW_KBD, &dialog_cw_kbd},
        {ACTION_APP_CW_CONSOLE, &dialog_cw_console},
        {ACTION_APP_FIELD, &dialog_field},
        {ACTION_APP_BANDS, &dialog_bands},
        {ACTION_APP_SNAKE, &dialog_snake},
        {ACTION_APP_PSK, &dialog_psk},
        {ACTION_APP_OLIVIA, &dialog_olivia},
        {ACTION_APP_JTTY, &dialog_jtty},
        {ACTION_APP_HELL, &dialog_hell},
        {ACTION_APP_ALE, &dialog_ale},
        {ACTION_APP_DV, &dialog_dv},
        {ACTION_APP_ALLSTAR, &dialog_allstar},
        {ACTION_APP_ECHOLINK, &dialog_echolink},
        {ACTION_APP_WEFAX, &dialog_wefax},
        {ACTION_APP_NAVTEX, &dialog_navtex},
        {ACTION_APP_JS8, &dialog_js8},
        {ACTION_APP_CHANNELS, &dialog_channels},
        {ACTION_APP_BIRDIE, &dialog_birdie},
        {ACTION_APP_PROPAGATION, &dialog_propagation},
        {ACTION_APP_SCAN, &dialog_scan},
        {ACTION_APP_FREEDV, &dialog_freedv},
        {ACTION_APP_FIRST_START, &dialog_first_start},
        {ACTION_APP_IRADIO, &dialog_iradio},
        {ACTION_APP_ZELLO, &dialog_zello},
        {ACTION_APP_SVX, &dialog_svx},
        {ACTION_APP_DMR, &dialog_dmr},
        {ACTION_APP_HFDL, &dialog_hfdl},
        {ACTION_APP_FLIGHTS, &dialog_flights},
        {ACTION_APP_AERO, &dialog_aero},
        {ACTION_APP_CB, &dialog_cb},
        {ACTION_APP_SWL, &dialog_swl},
        {ACTION_APP_METEO, &dialog_meteo},
        {ACTION_APP_MAIL, &dialog_winlink_mail},
    };

    if (app_action == ACTION_APP_RTTY) {
        mem_save(MEM_BACKUP_ID);
        if (rtty_freq || app_mem_load("RTTY", &rtty_freq, &rtty_mode)) {
            main_screen_set_freq(rtty_freq);
            cparam_i_set(cfg_cur_mode, rtty_mode);
        }
        rtty_send_open();       /* its macros, as the web configurator left them */
        buttons_load_page(&buttons_page_rtty);
        rtty_set_state(RTTY_RX);
        panel_update_visibility(true);
    }
    /* Spoken feedback: the app's name, said with the first thing its window focuses (voice_focus.c) */
    const char *name = app_name(app_action);

    if (name && name[0]) {
        voice_focus_hint(name);
    }
    for (size_t i = 0; i < sizeof(windows) / sizeof(windows[0]); i++) {
        if (windows[i].app == app_action) {
            dialog_construct(*windows[i].window, obj);
            break;
        }
    }
    freq_strip_set_app(app_name(app_action));
}

void main_screen_start_app(press_action_t app_action) {
    start_app(app_action, 0, 0);
}

void main_screen_start_rtty_at(int32_t freq, int32_t mode) {
    app_mem_set("RTTY", freq, mode);
    start_app(ACTION_APP_RTTY, freq, mode);
}

static void wf_full_toggle(bool say);

/* What a key was given in Settings */
void main_screen_action(press_action_t action) {
    switch (action) {
        case ACTION_NONE:
            if (voice_auto_active()) voice_say_text_fmt("No action set");
            break;
        case ACTION_RX_SDR:
            if (dialog_type_is_run(dialog_apps)) {
                dialog_destruct();
            } else if (!main_screen_has_keys()) {
                /* The shortcut can be tapped during the 100 ms before the
                 * spectrum regains focus. Leave another window's keys alone. */
                if (!keys_timer || lv_group_get_focused(keyboard_group) || dialog_is_run() || walkie_on()) break;
            }
            sdr_ui_show();
            break;
        case ACTION_SCREENSHOT:     screenshot_take(); break;
        case ACTION_RECORDER:       recorder_set_on(!recorder_is_on()); break;
        case ACTION_SCREEN_REC:     screen_rec_toggle(); break;
        case ACTION_MUTE:           radio_change_mute(); break;
        case ACTION_STEP_UP:        step_freq_step(true); break;
        case ACTION_STEP_DOWN:      step_freq_step(false); break;
        case ACTION_ATU_TUNE:       radio_start_atu(); break;   /* as a long press of the ATU key */
        case ACTION_EXT_TUNE:       ext_tune_toggle(); break;   /* an external tuner's: started, or stopped */
        case ACTION_FREQ_LOCK:      say_lock(toggle_freq_lock()); break;
        case ACTION_CHARGER:        charger_step(); break;
        case ACTION_VOICE_MODE:     voice_change_mode(); break;

        case ACTION_NR_TOGGLE:      say_state("NR", toggle_param(cfg_nr) ? "On" : "Off"); break;
        case ACTION_NB_TOGGLE:      say_state("NB", toggle_param(cfg_nb) ? "On" : "Off"); break;
        case ACTION_ATT_TOGGLE:     say_state("ATT", toggle_cparam(cfg_cur_att) ? "On" : "Off"); break;
        case ACTION_PRE_TOGGLE:     say_state("PRE", toggle_cparam(cfg_cur_pre) ? "On" : "Off"); break;
        case ACTION_ATU_TOGGLE:     say_state("ATU", toggle_atu() ? "On" : "Off"); break;
        case ACTION_WF_MODE:        say_state("Waterfall", toggle_param(cfg_wf_mode) ? "Fixed" : "Centered"); break;
        case ACTION_WF_3D:          say_state("Waterfall 3D", toggle_param(cfg_wf_3d) ? "On" : "Off"); break;
        case ACTION_WF_FULL:        wf_full_toggle(true); break;
        case ACTION_CW_DECODER:     say_state("CW decoder", toggle_param(cfg_cw_decoder) ? "On" : "Off"); break;
        case ACTION_CW_ZAP:         controls_cw_zap(NULL); break;   /* in CW and CW-R, as the button */
        /* The X6100 mic's GENE and NW on any key: the X6200's mic has neither (#155) */
        case ACTION_SWL_PANEL:      swl_gene(); break;
        case ACTION_SWL_SAVE:       swl_save_channel(); break;

        case ACTION_APP_QTH:        dialog_construct(dialog_qth, obj); break;

        /* Not keys: the callsign is in Settings, Snake has its own hidden press */
        case ACTION_APP_CALLSIGN:
        case ACTION_APP_SNAKE:
            break;

        default:
            /* Voice mode and battery info were removed but may still be stored: nothing */
            if ((action >= ACTION_APP_RTTY && action <= ACTION_APP_CHANNELS) || action == ACTION_APP_PROPAGATION ||
                action == ACTION_APP_SCAN || action == ACTION_APP_IRADIO || action == ACTION_APP_ZELLO ||
                action == ACTION_APP_FLIGHTS || action == ACTION_APP_AERO || action == ACTION_APP_CB ||
                action == ACTION_APP_METEO || action == ACTION_APP_MAIL || action == ACTION_APP_HFDL ||
                action == ACTION_APP_XOTA || action == ACTION_APP_CW_CONSOLE || action == ACTION_APP_SWL ||
                action == ACTION_APP_HELL || action == ACTION_APP_ALE || action == ACTION_APP_DV ||
                action == ACTION_APP_MIC_SHY || action == ACTION_APP_ALLSTAR || action == ACTION_APP_ECHOLINK ||
                action == ACTION_APP_FREEDV || action == ACTION_APP_SVX || action == ACTION_APP_DMR) {
                main_screen_start_app(action);
            }
            break;
    }
}

/* MSG opens the message dialog; pressed again it turns the page, like the other keys */
static void msg_dialog_open(dialog_t *dialog) {
    if (dialog_type_is_run(dialog)) {
        buttons_page_t *page = buttons_get_cur_page();

        if (page && page->items[0] && page->items[0]->press == button_next_page_cb) {
            buttons_press(0, false);
        }
        return;
    }
    close_apps();
    panel_hide();
    dialog_construct(dialog, obj);
}

/* CW messages in CW, voice messages in the voice modes, nothing in the digital ones */
static void msg_key(void) {
    radio_mode_t mode = cparam_i_get(cfg_cur_mode);

    if (cw_mode()) {
        msg_dialog_open(dialog_msg_cw);
    } else if (mode == radio_mode_lsb || mode == radio_mode_usb || mode == radio_mode_am || mode == radio_mode_nfm ||
               mode == radio_mode_sam || mode == radio_mode_wfm) {
        msg_dialog_open(dialog_msg_voice);
    } else {
        msg_tiny_set_text_fmt("Not used in this mode");
    }
}

/* SSB key: a press swaps LSB and USB, a long press turns DIG on or off; from any other
 * mode it goes to LSB */
static radio_mode_t ssb_key_mode(radio_mode_t mode, bool hold) {
    bool lower = mode == radio_mode_lsb || mode == radio_mode_lsb_dig;
    bool dig   = mode == radio_mode_lsb_dig || mode == radio_mode_usb_dig;

    if (!lower && mode != radio_mode_usb && mode != radio_mode_usb_dig) {
        return radio_mode_lsb;
    }
    if (hold) {
        dig = !dig;
    } else {
        lower = !lower;
    }
    if (lower) {
        return dig ? radio_mode_lsb_dig : radio_mode_lsb;
    }
    return dig ? radio_mode_usb_dig : radio_mode_usb;
}

/* The AM key: AM and NFM, with SAM and WFM between them on a base that has them (the X6200) */
static radio_mode_t am_key_mode(radio_mode_t mode) {
    bool more = (radio_caps() & HW_CAP_SAM_WFM) != 0;

    switch (mode) {
        case radio_mode_am:     return more ? radio_mode_sam : radio_mode_nfm;
        case radio_mode_sam:    return radio_mode_nfm;
        case radio_mode_nfm:    return more ? radio_mode_wfm : radio_mode_am;
        default:                return radio_mode_am;
    }
}

/* The three mode keys, pressed or held: AM/(SAM)/NFM/(WFM), CW/CW-R, SSB as above */
static void mode_key(keypad_key_t key, bool hold) {
    radio_mode_t mode = cparam_i_get(cfg_cur_mode);

    if (key == KEYPAD_MODE_AM) {
        mode = am_key_mode(mode);
    } else if (key == KEYPAD_MODE_CW) {
        mode = mode == radio_mode_cw ? radio_mode_cwr : radio_mode_cw;
    } else {
        mode = ssb_key_mode(mode, hold);
    }
    cparam_i_set(cfg_cur_mode, mode);

    char m[32];

    voice_mode_now(m, sizeof(m));
    voice_say_text_fmt("%s", m);
}

/* The keys over the buttons: their pages, or the action given to the long press. The hand
 * mic FIL is the DFL key */
static const struct {
    keypad_key_t    key;
    buttons_page_t  **pages;
    uint8_t         *hold_action;
} page_keys[] = {
    {KEYPAD_GEN, buttons_group_gen, &params.long_gen},
    {KEYPAD_APP, buttons_group_app, &params.long_app},
    {KEYPAD_KEY, buttons_group_key, &params.long_key},
    {KEYPAD_DFN, buttons_group_dfn, &params.long_dfn},
    {KEYPAD_DFL, buttons_group_dfl, &params.long_dfl},
};

/* The group of buttons a key's tap steps through: GEN APP KEY DFN DFL (page_keys) and VM; NULL for the others */
static buttons_page_t **key_group(keypad_key_t key) {
    if (key == KEYPAD_VM) {
        return buttons_group_vm;
    }
    for (size_t i = 0; i < sizeof(page_keys) / sizeof(page_keys[0]); i++) {
        if (page_keys[i].key == key) {
            return page_keys[i].pages;
        }
    }
    return NULL;
}

/* step false: the tap brought hidden buttons back over its own group's page, which stays (front_key_cb). The APP
 * grid still opens: it is the tap's own job, not a page */
static bool page_key(keypad_key_t key, bool tap, bool hold, bool step) {
    for (size_t i = 0; i < sizeof(page_keys) / sizeof(page_keys[0]); i++) {
        if (page_keys[i].key != key) {
            continue;
        }
        if (tap && key == KEYPAD_GEN && buttons_home_custom() && (dialog_is_run() || rtty_get_state() != RTTY_OFF)) {
            main_screen_close_app();
        } else if (tap && key == KEYPAD_APP && params.icon_menus.x) {
            /* The APP grid: APP again closes it, the button pages stay as they are */
            if (dialog_type_is_run(dialog_apps)) {
                dialog_destruct();
            } else {
                close_apps();
                if (step) {
                    buttons_load_page_group(page_keys[i].pages);
                }
                dialog_construct(dialog_apps, obj);
            }
        } else if (tap) {
            close_apps();
            if (step) {
                buttons_load_page_group(page_keys[i].pages);
            }
        } else if (hold) {
            main_screen_action(*page_keys[i].hold_action);
        }
        return true;
    }
    return false;
}

static void mic_ptt_end(void);

/* PTT: in CW it keys the carrier too. False: the press refused where the radio may not transmit (radio_set_ptt) */
static bool ptt_key(keypad_state_t state) {
    bool ok = true;

    if (state == KEYPAD_RELEASE || state == KEYPAD_LONG_RELEASE) {
        mic_ptt_end();      /* the headset's TX too, whichever way it is let go; not at KEYPAD_LONG, the key held on */
    }
    if (state == KEYPAD_PRESS) {
        dialog_msg_voice_ptt_pressed();
        cw_encoder_ptt_pressed();   /* a beacon or QRSS lets go of the key first */
        dialog_ale_ptt_pressed();   /* and an ALE call of the radio */
        ok = radio_set_ptt(true);
        if (cw_mode()) {
            radio_set_morse_key(true);
        }
    } else if (state == KEYPAD_RELEASE || state == KEYPAD_LONG_RELEASE) {
        if (cw_mode()) {
            radio_set_morse_key(false);
        }
        radio_set_ptt(false);
    }
    return ok;
}

/* The PTT key on the radio's side with a hands-free headset on a Bluetooth dongle (btaudio-ctl, F4OLI 24/11/2026):
 * the headset's mic on the air, through the modem as an app's audio; the screen says "TX: MIC BT". The hand mic's PTT
 * keys the base with the hand mic as before, and CW keys as before. Let go at the release, or when the headset goes
 * away (its link down, BlueZ: bt_dev_link_lost; its mic's stream ended or its source suspended, PulseAudio:
 * audio_mic_bt_lost) or the modem is let go another way (the SWR protection, the band's end): mic_timer */
#define MIC_TICK_MS 100

#define MIC_ALC_FROM_MS 1000     /* the ALC readings of the over's first second left out: the PA and the ALC settle */

static bt_tx_t     mic_tx;          /* what has it on the air (bt_button.h): a button's has a safety stop and a banner */
static bt_tx_t     mic_was;         /* the over that just ended, for its log line */
static bt_button_t mic_button;      /* the headset's own buttons (btn_poll_cb) */
static bool        mic_rewind;      /* fast forward keyed it through its switch: rewind lets go (the banner) */
static lv_timer_t *mic_timer;
static uint32_t    mic_start;
static uint8_t     mic_alc_seen;
static float       mic_alc_sum;
static int         mic_alc_n;

/* Each over in /tmp/mic_over.log: its ALC and the voice's level after the gain, side by side, to set the meter's
 * green against the ALC on the air (audio.h); the GUI's own log is buffered */
#define MIC_OVER_LOG     "/tmp/mic_over.log"
#define MIC_OVER_LOG_MAX 32768

static void mic_over_log(int32_t gain_before) {
    struct stat st;
    float       now;
    time_t      t = time(NULL);
    struct tm   tm;
    FILE       *f = fopen(MIC_OVER_LOG, (stat(MIC_OVER_LOG, &st) == 0 && st.st_size > MIC_OVER_LOG_MAX) ? "w" : "a");

    if (!f) return;
    audio_mic_bt_meter(NULL, NULL, &now);
    localtime_r(&t, &tm);
    fprintf(f, "%02d:%02d:%02d %s ALC %.1f (%d) voice %.1f dBFS gain %+d -> %+.1f dB%s\n", tm.tm_hour, tm.tm_min,
            tm.tm_sec, mic_was == BT_TX_SIDE ? "side" : "button", mic_alc_n ? mic_alc_sum / mic_alc_n : 0.0f, mic_alc_n,
            audio_mic_bt_voice_db(), (int)gain_before, now, param_i_get(cfg_bt_mic_agc) ? " auto" : "");
    fclose(f);
}

/* After an over, Settings > Bluetooth > MIC (TX)'s auto: the mic gain towards an ALC of 2-3 and the EQ towards the
 * voice, for the next over (voice_eq.h); a word on the screen when either moved */
static void mic_auto_after_over(void) {
    char    what[64] = "";
    int32_t gain = param_i_get(cfg_bt_mic_gain);

    /* The auto gain follows the voice on the air (audio.c): where it ended is the next over's start, kept for this
     * headset (bt_micgain.h) like a gain set by hand */
    if (param_i_get(cfg_bt_mic_agc)) {
        float   now;
        int32_t g;

        audio_mic_bt_meter(NULL, NULL, &now);
        g = LV_CLAMP(-20, (int32_t)lrintf(now), 20);
        if (g != gain) {
            param_i_set(cfg_bt_mic_gain, g);
            snprintf(what, sizeof(what), "gain %+d dB", (int)g);
        }
    }
    micgain_keep();
    mic_over_log(gain);
    if (param_i_get(cfg_bt_mic_eq) == VEQ_AUTO) {
        int db[VEQ_BANDS] = {(int)param_i_get(cfg_bt_mic_eq_bass), (int)param_i_get(cfg_bt_mic_eq_mid),
                             (int)param_i_get(cfg_bt_mic_eq_treble)};
        int overs = param_i_get(cfg_bt_mic_eq_overs);

        if (audio_mic_bt_learn(db, &overs)) {
            param_i_set(cfg_bt_mic_eq_bass, db[VEQ_BASS]);
            param_i_set(cfg_bt_mic_eq_mid, db[VEQ_MID]);
            param_i_set(cfg_bt_mic_eq_treble, db[VEQ_TREBLE]);
            snprintf(what + strlen(what), sizeof(what) - strlen(what), "%sEQ %+d/%+d/%+d dB", *what ? ", " : "",
                     db[VEQ_BASS], db[VEQ_MID], db[VEQ_TREBLE]);
        }
        param_i_set(cfg_bt_mic_eq_overs, overs);
    }
    LV_LOG_USER("Mic over: ALC %.1f from %d readings%s%s", mic_alc_n ? mic_alc_sum / mic_alc_n : 0.0f, mic_alc_n,
                *what ? ", " : "", what);
    if (*what) {
        msg_update_text_fmt("Mic auto: %s", what);
    }
}

/* The mic's meter on the air (F4OLI's mock-up of 13/12/2026): grey too weak, green good, red too strong, the level
 * of what goes to the radio (audio_mic_bt_meter), a yellow mark at its top of the last 2 s, the gain at its right.
 * In the button's banner, or alone in a strip under the TX panel for the side PTT key: never over the panel's PWR,
 * SWR and ALC */
#define MV_H 14

typedef struct {
    lv_obj_t  *bar, *lvl, *peak, *gain;
    lv_coord_t w;
} mic_meter_t;

static mic_meter_t mv;
static lv_obj_t   *mic_box;     /* the side PTT key's strip */

static lv_coord_t mv_x(float db) {
    float f = (db - MIC_METER_MIN_DB) / -MIC_METER_MIN_DB;

    return (lv_coord_t)(LV_CLAMP(0.0f, f, 1.0f) * mv.w);
}

static lv_obj_t *mv_rect(lv_obj_t *parent, lv_coord_t x, lv_coord_t w, lv_color_t c, lv_opa_t opa) {
    lv_obj_t *o = lv_obj_create(parent);

    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, 0);
    lv_obj_set_size(o, w, MV_H);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

/* The meter at x, y in parent, w wide, its gain's label right-aligned at gain_right */
static void mv_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t gain_right) {
    mv.w = w;

    lv_coord_t lo = mv_x(MIC_GOOD_LOW_DB), hi = mv_x(MIC_GOOD_HIGH_DB);

    mv.bar = mv_rect(parent, x, w, TC(chip), LV_OPA_COVER);
    lv_obj_set_y(mv.bar, y);
    lv_obj_set_style_radius(mv.bar, 3, 0);
    lv_obj_set_style_clip_corner(mv.bar, true, 0);
    mv_rect(mv.bar, lo, hi - lo, TC(ok_bg), LV_OPA_COVER);
    mv_rect(mv.bar, hi, w - hi, TC(err_bg), LV_OPA_COVER);
    mv.lvl = mv_rect(mv.bar, 0, 0, TC(ok), LV_OPA_COVER);
    lv_obj_set_height(mv.lvl, MV_H - 6);
    lv_obj_set_y(mv.lvl, 3);
    mv.peak = mv_rect(mv.bar, 0, 3, TC(warn), LV_OPA_COVER);

    mv.gain = lv_label_create(parent);
    lv_obj_set_style_text_font(mv.gain, &sony_20, 0);
    lv_obj_set_style_text_color(mv.gain, TC(text), 0);
    lv_label_set_text(mv.gain, "");
    lv_obj_align(mv.gain, LV_ALIGN_TOP_RIGHT, -gain_right, y - 4);
}

static void mv_update(void) {
    float lvl, peak, gain;

    if (!mv.bar) return;
    audio_mic_bt_meter(&lvl, &peak, &gain);
    lv_obj_set_width(mv.lvl, mv_x(lvl));
    /* Red on the voice's mean, as the green was set against the ALC: a loud syllable 10-15 dB over it is no fault */
    lv_obj_set_style_bg_color(mv.lvl, audio_mic_bt_mean_db() > MIC_GOOD_HIGH_DB ? TC(err) : TC(ok), 0);
    lv_obj_set_x(mv.peak, LV_MAX(0, mv_x(peak) - 2));
    lv_label_set_text_fmt(mv.gain, param_i_get(cfg_bt_mic_agc) ? "%+d dB auto" : "%+d dB", (int)lrintf(gain));
}

static void mic_box_hide(void) {
    if (mic_box) {
        lv_obj_del(mic_box);
        mic_box = NULL;
        memset(&mv, 0, sizeof(mv));
    }
}

static void mic_box_show(void) {
    lv_obj_t *l;

    if (mic_box) return;
    mic_box = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(mic_box);
    lv_obj_set_size(mic_box, 500, 44);
    lv_obj_set_pos(mic_box, (BOARD_DISP_W - 500) / 2, tx_info_bottom() + 4);
    lv_obj_set_style_bg_color(mic_box, TC(popup), 0);
    lv_obj_set_style_bg_opa(mic_box, 240, 0);
    lv_obj_set_style_border_color(mic_box, TC(info), 0);
    lv_obj_set_style_border_width(mic_box, 2, 0);
    lv_obj_set_style_radius(mic_box, theme_shape.radius_popup, 0);
    lv_obj_clear_flag(mic_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    l = lv_label_create(mic_box);
    lv_obj_set_style_text_font(l, &sony_20, 0);
    lv_obj_set_style_text_color(l, TC(info), 0);
    lv_label_set_text(l, "MIC");
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 14, 0);
    mv_create(mic_box, 70, 15, 500 - 70 - 14 - 110 - 10, 14);     /* its gain in the last 110 px: "+10 dB auto" */
    mv_update();
}

/* The banner while a button of the headset has the radio on the air: what keyed it, how to stop it and when the safety
 * stop comes, its bar running down (Settings > Bluetooth > BUTTON PTT, F4OLI's mock-up of 13/12/2026) */
static lv_obj_t *btn_box, *btn_hint, *btn_bar;

static void btn_banner_hide(void) {
    if (btn_box) {
        lv_obj_del(btn_box);
        btn_box = btn_hint = btn_bar = NULL;
        memset(&mv, 0, sizeof(mv));
    }
}

static void btn_banner_update(uint32_t left_ms, uint32_t max_ms) {
    if (!btn_box) {
        lv_obj_t *title;

        btn_box = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(btn_box);
        /* Under the TX panel (tx_meters.c), never over it: its PWR, SWR and ALC stay in sight (F4OLI's photo of
         * 13/12/2026, the ALC row was hidden). Between it and the buttons */
        lv_obj_set_size(btn_box, 500, 88);
        lv_obj_set_pos(btn_box, (BOARD_DISP_W - 500) / 2, tx_info_bottom() + 4);
        lv_obj_set_style_bg_color(btn_box, TC(tx_box), 0);
        lv_obj_set_style_bg_opa(btn_box, 240, 0);
        lv_obj_set_style_border_color(btn_box, TC(tx), 0);
        lv_obj_set_style_border_width(btn_box, 2, 0);
        lv_obj_set_style_radius(btn_box, theme_shape.radius_popup, 0);
        lv_obj_clear_flag(btn_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        title = lv_label_create(btn_box);
        lv_obj_set_style_text_font(title, &sony_22, 0);
        lv_obj_set_style_text_color(title, TC(tx), 0);
        lv_label_set_text(title, "TX - headset button");
        lv_obj_align(title, LV_ALIGN_TOP_LEFT, 12, 4);
        lv_obj_update_layout(title);

        /* The meter after the title, its gain in the last 110 px ("+10 dB auto") */
        lv_coord_t mx = 12 + lv_obj_get_width(title) + 12;

        mv_create(btn_box, mx, 15, 500 - mx - 12 - 110 - 8, 12);

        btn_hint = lv_label_create(btn_box);
        lv_obj_set_style_text_font(btn_hint, &sony_20, 0);
        lv_obj_set_style_text_color(btn_hint, TC(text), 0);
        lv_obj_align(btn_hint, LV_ALIGN_TOP_MID, 0, 38);

        btn_bar = lv_bar_create(btn_box);
        lv_obj_set_size(btn_bar, 460, 6);
        lv_obj_align(btn_bar, LV_ALIGN_BOTTOM_MID, 0, -8);
        lv_obj_set_style_bg_color(btn_bar, TC(tx_bg), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn_bar, LV_OPA_50, LV_PART_MAIN);
        lv_obj_set_style_bg_color(btn_bar, TC(tx), LV_PART_INDICATOR);
        lv_bar_set_range(btn_bar, 0, 1000);
    }
    lv_label_set_text_fmt(btn_hint, mic_tx != BT_TX_HELD ? "press again to stop - safety stop in %u:%02u" :
                                    mic_rewind           ? "rewind to stop - safety stop in %u:%02u" :
                                                           "let go to stop - safety stop in %u:%02u",
                          (unsigned)(left_ms / 60000), (unsigned)(left_ms / 1000 % 60));
    lv_bar_set_value(btn_bar, max_ms ? (int32_t)((uint64_t)left_ms * 1000 / max_ms) : 0, LV_ANIM_OFF);
}

static void mic_ptt_end(void) {
    if (mic_tx == BT_TX_OFF) {
        return;
    }
    mic_was = mic_tx;
    mic_tx  = BT_TX_OFF;
    btn_banner_hide();
    mic_box_hide();
    radio_set_modem(false);
    audio_mic_bt_end();
    if (mic_timer) {
        lv_timer_del(mic_timer);
        mic_timer = NULL;
    }
    mic_auto_after_over();
}

/* The TX let go for another reason than the headset's button: its keys from before that key nothing after it, nor does
 * a PTT button still down; the next press does (btn_poll_cb) */
static void mic_ptt_cut(void) {
    bt_key_event_t ev[BT_KEYS_MAX];
    bool           lost;

    mic_ptt_end();
    bt_dev_keys_take(ev, BT_KEYS_MAX, &lost);
    bt_button_cut(&mic_button, (int64_t)get_time() * 1000);
}

static void mic_tick_cb(lv_timer_t *t) {
    uint32_t max_ms = (uint32_t)param_i_get(cfg_bt_btn_ptt_s) * 1000;
    uint32_t on_ms  = lv_tick_elaps(mic_start);
    float    alc;

    /* The ALC while the voice is on: the pauses' readings (the ALC at rest) would take the gain up */
    if (tx_info_refresh(&mic_alc_seen, &alc, NULL, NULL) && lv_tick_elaps(mic_start) > MIC_ALC_FROM_MS
        && audio_mic_bt_voice()) {
        mic_alc_sum += alc;
        mic_alc_n++;
    }
    switch (bt_mic_step(audio_mic_bt_lost() || bt_dev_link_lost(), radio_get_modem(), mic_tx, on_ms, max_ms)) {
        case BT_MIC_GONE:
            mic_ptt_cut();
            msg_update_text_fmt("PTT off: the headset is gone");
            return;
        case BT_MIC_LET_GO:
            mic_ptt_cut();
            return;
        case BT_MIC_SAFETY:
            mic_ptt_cut();
            if (max_ms % 60000) {
                msg_update_text_fmt("PTT off: %u s safety stop", (unsigned)(max_ms / 1000));
            } else {
                msg_update_text_fmt("PTT off: %u min safety stop", (unsigned)(max_ms / 60000));
            }
            return;
        case BT_MIC_ON:
            break;
    }
    if (mic_tx == BT_TX_SIDE) {
        mic_box_show();
    } else {
        btn_banner_update(max_ms - on_ms, max_ms);
    }
    mv_update();
}

/* The headset's mic on the air through the modem; src: its PulseAudio source (btaudio_mic_source). False where it
 * could not: an app already on the air (FT8, a voice message: its TX, not cut short), the mic busy, or the radio may
 * not transmit here */
static bool mic_ptt_begin(const char *src, bt_tx_t by) {
    if (mic_tx != BT_TX_OFF || radio_get_modem()) {
        return false;
    }
    micgain_follow(src);        /* this headset's gain, before its mic is opened with it */
    bt_dev_link_watch(src);     /* its link from now on: down, the TX lets go (mic_tick_cb) */
    if (!audio_mic_bt_begin(src)) {
        msg_update_text_fmt("Headset mic busy");
        return false;
    }
    radio_set_modem(true);
    if (!radio_get_modem()) {       /* refused where the radio may not transmit */
        audio_mic_bt_end();
        return false;
    }
    mic_tx      = by;
    mic_start   = lv_tick_get();
    mic_alc_sum = 0.0f;
    mic_alc_n   = 0;
    tx_info_refresh(&mic_alc_seen, NULL, NULL, NULL);   /* the readings from now on */
    mic_timer = lv_timer_create(mic_tick_cb, MIC_TICK_MS, NULL);
    msg_update_text_fmt("TX: MIC BT");
    return true;
}

static bool side_ptt_key(keypad_state_t state) {
    char src[128];

    if (state == KEYPAD_PRESS) dialog_field_stop_sotamat();
    if (state != KEYPAD_PRESS || cw_mode() || !btaudio_mic_source(src, sizeof(src))) {
        return ptt_key(state);
    }
    dialog_msg_voice_ptt_pressed();
    cw_encoder_ptt_pressed();
    dialog_ale_ptt_pressed();
    return mic_ptt_begin(src, BT_TX_SIDE);
}

/* The headset's own buttons (bt_dev_keys_take), each what bt_button.h says: a press of its call button keys its mic, the
 * next one lets it go, a speaker-microphone's PTT button keys it while it is held; with Settings > Bluetooth > BUTTON
 * PTT's switches play/pause is as the call button, and fast forward keys until rewind. The safety stop (mic_tick_cb)
 * lets go by itself. Only with a hands-free mic: a headset on A2DP has none, and its button is play/pause. Not while
 * the headset says that it is muted, nor with an internet voice app open (vnet_ptt_key); a TX is let go always */
#define BTN_POLL_MS 100

static void btn_poll_cb(lv_timer_t *t) {
    bt_key_event_t ev[BT_KEYS_MAX];
    bool           lost;
    int            n = bt_dev_keys_take(ev, BT_KEYS_MAX, &lost);
    int            presses;
    char           src[128], headset[18] = "";
    bt_tx_t        by           = BT_TX_PRESS;
    bool           ffrew        = param_i_get(cfg_bt_btn_ffrew);
    bool           until_rewind = false;        /* fast forward keyed it: the banner says how it ends */

    bt_dev_ffrew_set(ffrew);    /* the music link that brings them, kept open by the agent's thread (bt_dev.c) */
    if (n == 0 && !lost) {
        return;
    }
    if (!bt_dev_mic(headset, sizeof(headset))) {
        headset[0] = '\0';
    }
    switch (bt_button_step(&mic_button, ev, n, lost, mic_tx, param_i_get(cfg_bt_btn_ptt), ffrew, headset, &presses)) {
        case BT_BUTTON_STOP:
            mic_ptt_end();  /* also a TX the side key started: the button lets go whatever keyed it */
            return;
        case BT_BUTTON_UNSURE:
            msg_update_text_fmt("Button PTT: %d presses at once, not keyed", presses);
            return;
        case BT_BUTTON_KEY_HELD:
            by = BT_TX_HELD;
            break;
        case BT_BUTTON_KEY_FFWD:
            by           = BT_TX_HELD;
            until_rewind = true;
            break;
        case BT_BUTTON_KEY:
            break;
        case BT_BUTTON_NONE:
            return;
    }
    dialog_field_stop_sotamat();
    dialog_ale_ptt_pressed();   /* an ALE call of the radio's own gives way to it */
    if (radio_get_ptt() || radio_get_modem()) {
        return;     /* on the air already another way */
    }
    if (vnet_window_open()) {       /* the PTT key talks there and never keys the radio: nor does the headset's */
        msg_update_text_fmt("Button PTT: a voice app is open, use the PTT key");
        return;
    }
    if (cw_mode()) {
        msg_update_text_fmt("Button PTT: not in CW");
        return;
    }
    if (!btaudio_mic_source(src, sizeof(src))) {
        msg_update_text_fmt("Button PTT: no hands-free mic, see Settings > Bluetooth");
        return;
    }
    if (audio_mic_bt_muted(src)) {
        msg_update_text_fmt("Button PTT: the headset's mic is muted");
        return;
    }
    dialog_msg_voice_ptt_pressed();
    cw_encoder_ptt_pressed();
    mic_rewind = until_rewind;
    if (mic_ptt_begin(src, by)) {
        uint32_t max_ms = (uint32_t)param_i_get(cfg_bt_btn_ptt_s) * 1000;

        btn_banner_update(max_ms, max_ms);
    }
}

/* A/B, the front key and the H-22's: VFO A/B; long: this VFO copied to the other one. Not while an app holds the
 * VFOs */
static void ab_key(bool tap, bool hold) {
    if (ab_lock) {
        if ((tap || hold) && voice_auto_active()) voice_say_text_fmt("VFO locked by the app");
        return;
    }
    if (tap) {
        radio_toggle_vfo();
        spectrum_clear();
        tiny_vfo();
    } else if (hold) {
        bool on_a = param_i_get(cfg_band_current_vfo) == RADIO_VFO_A;

        cfg_band_vfo_copy();
        voice_msg_hold(true);
        msg_update_text_fmt("Clone VFO %s", on_a ? "A->B" : "B->A");
        voice_msg_hold(false);
        voice_say_text_fmt("VFO %s copied to %s", on_a ? "A" : "B", on_a ? "B" : "A");
    }
}

/* Settings > Display > Hide buttons (#128): on the main screen the five buttons and the knob lines over them hide
 * after 3, 5 or 10 s without a key, the waterfall seen down to the bottom. A key brings them back and does what it
 * does, but for F1-F5, whose press only brings them back: a button not seen is never pressed. A group key (GEN APP KEY
 * DFN DFL VM) over a page of its own group only brings them back too, the page that was hidden is the one seen: up to
 * v0.3.12 KEY on KEY 1:2 showed KEY 2:2, a page not looked for. Over another group's page it shows its own group, as
 * before, and its long press does its action. The main knob tunes with them hidden; VOL and the MFK too, their value
 * on the message line (as with Knob info off; on the knob lines with Keep knob lines on, knob_info.cpp), and while the
 * buttons show a turn or a press of them counts as a key.
 * Never over an app (its window, RTTY) or in walkie mode */
static const uint32_t hide_ms[] = {0, 3000, 5000, 10000};   /* the setting: Off, 3 s, 5 s, 10 s */

static lv_timer_t   *hide_timer;
static keypad_key_t woke_key;       /* the F key whose press brought them back: the rest of it does nothing */
static keypad_key_t woke_group;     /* the group key whose press brought them back over its group: its tap no page */

static void hide_arm(void);

static void hide_cb(lv_timer_t *t) {
    hide_timer = NULL;      /* one shot: LVGL deletes it */
    if (dialog_is_run() || rtty_get_state() != RTTY_OFF || walkie_on()) {
        hide_arm();         /* the app's buttons stay: counted again, for when it closes */
        return;
    }
    /* A full-screen view may have hidden them already. Leave an ongoing VOL press alone. */
    if (!buttons_hidden() && !keypad_vol_down()) {
        vol_return_to_volume();
    }
    buttons_hide(true);
}

/* The time from now; none with the setting off */
static void hide_arm(void) {
    int32_t i = param_i_get(cfg_buttons_hide);

    if (hide_timer) {
        lv_timer_del(hide_timer);
        hide_timer = NULL;
    }
    if (i > 0 && i < (int32_t)(sizeof(hide_ms) / sizeof(hide_ms[0]))) {
        hide_timer = timer_once(hide_cb, hide_ms[i]);
    }
}

/* In walkie mode they are never hidden (buttons_vertical()): counted only, for the main screen after it */
bool main_screen_buttons_wake(void) {
    bool was = buttons_hidden();

    if (wf_full || text_full) {
        return false;       /* under the full-screen waterfall or text: they come back when it goes (wf_full_set()) */
    }

    buttons_hide(false);
    hide_arm();
    return was;
}

/* VOL and the MFK: hidden the buttons stay so, shown they stay a while longer */
static void buttons_keep(void) {
    if (!buttons_hidden()) {
        hide_arm();
    }
}

/* Changed in Settings or on the web Display page: shown again (Off), counted from now */
static void on_buttons_hide_change(Subject *subj, void *user_data) {
    main_screen_buttons_wake();
}

/* BAND normally acts immediately and repeats. A replacement gets just the
 * first press, even if it opens an app which then owns BAND. Keep the native
 * steps for an app that already owns the keys when the press starts. */
static bool assigned_press(const event_keypad_t *ev) {
    static bool band_override[2];
    bool band = ev->key == KEYPAD_BAND_UP || ev->key == KEYPAD_BAND_DOWN;
    bool *taken = &band_override[ev->key == KEYPAD_BAND_UP];

    if (band) {
        if (ev->state != KEYPAD_PRESS) return *taken;
        *taken = false;
        if (band_lock) return false;
    } else if (ev->state != KEYPAD_RELEASE || (ev->key >= KEYPAD_F1 && ev->key <= KEYPAD_F5)) {
        return false;   /* holds and page buttons have their own handlers */
    }
    const key_action_t *a = key_override(ev->key);
    if (!a || walkie_on()) return false;
    if (band) *taken = true;
    main_screen_action(a->action);
    return true;
}

static void power_off(void) {
    cluster_client_stop();
    dialog_ale_poweroff();     /* restore the SSB filter while still in USB */
    if (radio_get_state() == RADIO_RX) {
        band_keep_end();       /* restore the saved dials only off the air */
        winlink_mode_back();
    }
    radio_poweroff();
}

/* Front keys. Most act on the release (a press) or on the long press, not both; BAND UP and DOWN on the press */
static void front_key_cb(lv_event_t *e) {
    event_keypad_t *ev   = lv_event_get_param(e);
    bool            tap  = ev->state == KEYPAD_RELEASE;
    bool            hold = ev->state == KEYPAD_LONG;
    bool            woke;
    bool            step;

    if (sdr_ui_open() && ev->key != KEYPAD_POWER && ev->key != KEYPAD_LOCK &&
        !(ev->key == KEYPAD_PTT && !sdr_selected())) return;

    /* The full-screen waterfall (#302): F1-F5 bring the normal screen back on the press, which does nothing more,
     * as with the buttons hidden; a key of the buttons on its tap, as its long press may be the one that goes back
     * (over a page of its own group that page stays, as with the buttons hidden). The other keys do their work
     * under it */
    bool full = wf_full || text_full;       /* the decoder's text full screen (#352): left the same way */

    if (full && ev->state == KEYPAD_PRESS && ev->key >= KEYPAD_F1 && ev->key <= KEYPAD_F5) {
        wf_full_set(false);
        text_full_set(false);
        woke_key = ev->key;
    } else if (full && tap && (key_group(ev->key) || ev->key == KEYPAD_MSG)) {
        if (key_group(ev->key) && buttons_group_shown(key_group(ev->key))) {
            woke_group = ev->key;
        }
        wf_full_set(false);
        text_full_set(false);
    }
    woke = main_screen_buttons_wake();
    if (woke && ev->state == KEYPAD_PRESS && ev->key >= KEYPAD_F1 && ev->key <= KEYPAD_F5) {
        woke_key = ev->key;
    }
    /* The Log QSO box up, or the on-screen keyboard of one of RTTY's boxes: a key of the buttons under it only closes
     * it. Acting, it opened a second box or took the knob from this one, and the box stayed until a power off (#381,
     * #498) */
    if (ev->state == KEYPAD_PRESS && (cw_field_log_front_key(ev->key) || rtty_send_front_key(ev->key))) {
        woke_key = ev->key;     /* the rest of this press does nothing */
    }
    if (woke_key != KEYPAD_UNKNOWN && ev->key == woke_key) {
        if (ev->state == KEYPAD_RELEASE || ev->state == KEYPAD_LONG_RELEASE) {
            woke_key = KEYPAD_UNKNOWN;
        }
        return;
    }
    /* Looked at on the press, which brings them back: by its release, the tap, they show already */
    if (woke && ev->state == KEYPAD_PRESS && key_group(ev->key) && buttons_group_shown(key_group(ev->key))) {
        woke_group = ev->key;
    }
    step = ev->key != woke_group;
    if (!step && (ev->state == KEYPAD_RELEASE || ev->state == KEYPAD_LONG_RELEASE)) {
        woke_group = KEYPAD_UNKNOWN;
    }
    if (page_key(ev->key, tap, hold, step) || assigned_press(ev)) {
        return;
    }
    switch (ev->key) {
        case KEYPAD_F1: case KEYPAD_F2: case KEYPAD_F3: case KEYPAD_F4: case KEYPAD_F5:
            if (tap || hold) {
                buttons_press(ev->key - KEYPAD_F1, hold);
            }
            break;

        case KEYPAD_MSG:
            if (tap) {
                msg_key();
            } else if (hold) {
                main_screen_action(params.long_msg);
            }
            break;

        case KEYPAD_MODE_AM: case KEYPAD_MODE_CW: case KEYPAD_MODE_SSB:
            if (!mode_lock && (tap || hold)) {
                mode_key(ev->key, hold);
            } else if (tap || hold) {
                voice_say_text_fmt("Mode locked by the app");
            }
            break;

        /* On the press, as the stock firmware does, and again and again while held (front_keys.c). On the release
         * they came late, and a press held past the long press time did nothing (#233). An app that holds the
         * band (band_lock) gets each step too */
        case KEYPAD_BAND_UP: case KEYPAD_BAND_DOWN:
            if (ev->state == KEYPAD_PRESS || ev->state == KEYPAD_REPEAT) {
                band_step(ev->key == KEYPAD_BAND_UP);
            }
            break;

        case KEYPAD_PRE:    /* long: the attenuator */
            if (tap) {
                tiny_on_off("Pre", toggle_cparam(cfg_cur_pre));
            } else if (hold) {
                tiny_on_off("Att", toggle_cparam(cfg_cur_att));
            }
            break;

        case KEYPAD_AGC:    /* long: split */
            if (tap) {
                main_screen_agc_next();
            } else if (hold) {
                main_screen_toggle_split();
            }
            break;

        case KEYPAD_FST:    /* long: what Settings > Keys gives it, the step back down unless changed */
            if (tap) {
                step_freq_step(true);
            } else if (hold) {
                main_screen_action(params.long_fst);
            }
            break;

        case KEYPAD_ATU:    /* long: a tuning cycle */
            if (tap) {
                tiny_on_off("ATU", toggle_atu());
            } else if (hold) {
                radio_start_atu();
            }
            break;

        case KEYPAD_AB:
            ab_key(tap, hold);
            break;

        case KEYPAD_POWER:  /* a press: the screen off/on; with speech always on, the screen read aloud instead */
            if (tap) {
                /* Speech always: the screen read aloud, a blind operator has no use for the screen off/on. Off, and
                 * speech only while the screen is dark: the screen off/on as ever */
                if (voice_is_on() && param_i_get(cfg_voice_mode) == VOICE_ALWAYS) {
                    say_screen();
                } else {
                    backlight_switch();
                }
            } else if (hold) {
                msg_update_text_fmt("Power off");
                power_off();
            }
            break;

        case KEYPAD_LOCK:   /* held on past its long press: the base board reset and a restart of the GUI */
            if (tap) {
                say_lock(toggle_freq_lock());
            } else if (hold) {
                lock_reset_start();
            } else if (ev->state == KEYPAD_LONG_RELEASE) {
                lock_reset_stop();
            }
            break;

        case KEYPAD_PTT:
            /* With a voice app open the key talks there (locally in Mic Shy) and never keys the
             * radio; a release goes where its press went, so the radio's own press is let go even if the app opened
             * meanwhile (voice_ptt.h). Else the radio's, a headset's mic with it when one is on (side_ptt_key) */
            if (!vnet_ptt_key(ev->state)) {
                side_ptt_key(ev->state);
            }
            break;

        case KEYPAD_VM:
            if (tap && step && !dialog_is_run()) {
                buttons_load_page_group(buttons_group_vm);
            } else if (tap && dialog_is_run()) {
                voice_say_text_fmt("V M, not used here");
            }
            break;

        default:
            LV_LOG_WARN("Unsuported key: %u", ev->key);
            if (tap && voice_auto_active()) voice_say_text_fmt("Not used");
            break;
    }
}

/* The H-22's VOL+ and VOL-: the RX volume a step a press, as in Xiegu's app, and on by itself while the key is held
 * (the X6200's goes to 100). Its message as the VOL knob's. A keyboard's volume keys step it the same way
 * (main_screen_media_vol, key_input.c) */
#define MIC_VOL_DELAY_MS    400     /* held this long, the steps repeat */
#define MIC_VOL_REPEAT_MS   100

static lv_timer_t *mic_vol_timer;
static hkey_t      mic_vol_key;

static void rx_vol_step(int16_t df) {
    uint16_t vol = radio_change_vol(df);

    if (sdr_ui_open() || !knobs_visible() || vol_get_ctrl() != CTRL_VOL) {
        msg_update_text_fmt("Volume: %i", vol);
    }
}

static void mic_vol_step(void) {
    rx_vol_step(mic_vol_key == HKEY_VOL_UP ? +1 : -1);
}

void main_screen_media_vol(int dir) {
    rx_vol_step(dir > 0 ? +1 : -1);
}

static void mic_vol_stop(void) {
    if (mic_vol_timer) {
        lv_timer_del(mic_vol_timer);
        mic_vol_timer = NULL;
    }
}

/* Asks mic_keys.c whether the key is still down: its release goes to the screen in front, which may be another
 * one by then (walkie mode) */
static void mic_vol_repeat_cb(lv_timer_t *t) {
    if (!hkey_down(mic_vol_key)) {
        mic_vol_stop();
        return;
    }
    mic_vol_step();
    lv_timer_set_period(t, MIC_VOL_REPEAT_MS);
}

static void knob_turn(int16_t diff, uint16_t dt, bool main_dial);     /* the main knob turned (below) */

/* Hand mic keys */
static void mic_key_cb(lv_event_t *e) {
    event_hkey_t   *ev   = lv_event_get_param(e);
    bool            tap  = ev->state == HKEY_RELEASE;
    bool            hold = ev->state == HKEY_LONG;
    bool            updown = ev->key == HKEY_UP || ev->key == HKEY_DOWN;
    bool            tune   = updown && param_i_get(cfg_mic_updown) == MIC_UPDOWN_TUNE;

    if (sdr_ui_open()) return;
    /* A key: the buttons back (Hide buttons). Not UP/DOWN on Tune, the main knob's detents, which leave them as the
     * knob does; held, the band, they come back */
    if (!tune || hold) {
        main_screen_buttons_wake();
    }
    switch (ev->key) {
        /* The band printed on the key; digits only in F-INP (dialog_freq.c). Long: memory 1-9 */
        case HKEY_0: case HKEY_1: case HKEY_2: case HKEY_3: case HKEY_4:
        case HKEY_5: case HKEY_6: case HKEY_7: case HKEY_8: case HKEY_9:
        case HKEY_DOT: {
            /* The dot (index 10) and 0 are 50 and 144 MHz on the X6100 mic (#429), 28 and 50 MHz on the H-22.
             * Only 1 and 2 share digit codes, the same bands on both mics (#145). */
            static const int16_t x6100_m[11] = {2, 160, 80, 40, 30, 20, 17, 15, 12, 10, 6};
            static const int16_t h22_m[11]   = {6, 160, 80, 60, 40, 30, 20, 17, 15, 12, 10};
            int                  digit       = ev->key == HKEY_DOT ? 10 : ev->key - HKEY_0;

            if (tap && !band_lock) {
                controls_set_band_m(ev->h22 ? h22_m[digit] : x6100_m[digit]);
                say_band();
            } else if (tap) {
                voice_say_text_fmt("Band locked by the app");
            } else if (hold && digit > 0 && digit < 10) {
                mem_load(digit);
            }
            break;
        }

        case HKEY_SPCH:
            if (tap) {
                say_lock(toggle_freq_lock());
            }
            break;

        case HKEY_TUNER:    /* as the ATU key, without the note */
            if (tap) {
                voice_say_text_fmt("ATU %s", toggle_atu() ? "on" : "off");
            } else if (hold) {
                radio_start_atu();
            }
            break;

        case HKEY_XFC:     /* VFO A/B, not while an app holds the VFOs (as ab_key()) */
            if (tap && !ab_lock) {
                radio_toggle_vfo();
                spectrum_clear();
                say_vfo();
            }
            break;

        /* Hand mic UP/DOWN (Settings > Keys > HAND MIC KEYS > Hand mic UP/DOWN, mic_updown.h): on Channels the channel
         * before/after the last one tuned, its name shown; on Tune a detent of the main knob, up/down, by the knob's
         * own path: its step, LOCK, an app's hold, an app's own use of the knob (#300). Long press: band up/down */
        case HKEY_UP:
        case HKEY_DOWN: {
            mic_ud_t ud = mic_updown(param_i_get(cfg_mic_updown), ev->key == HKEY_UP, tap, hold);

            if (ud.what == MIC_UD_BAND) {
                band_step(ud.dir > 0);
            } else if (ud.what == MIC_UD_TUNE) {
                knob_turn(ud.dir, 0, false);
            } else if (ud.what == MIC_UD_CHANNEL && dialog_channels_recall_relative(ud.dir)) {
                char f[32];

                channel_overlay_show(dialog_channels_last_recalled_name());
                voice_freq_text(radio_shown_hz(cparam_i_get(cfg_fg_freq)), f, sizeof(f));
                voice_say_text_fmt("Channel %s, %s", dialog_channels_last_recalled_name(), f);
            } else if (ud.what == MIC_UD_CHANNEL) {
                voice_say_text_fmt("No channels");
            }
            break;
        }

        /* Hand mic V/M: the CHANNELS window, not over an app that has the screen */
        case HKEY_VM: {
            bool app_open = dialog_wefax->run || dialog_navtex->run || dialog_freedv->run || dialog_sstv->run || dialog_js8->run ||
                            dialog_psk->run || dialog_olivia->run || dialog_jtty->run || dialog_hell->run || dialog_ale->run;

            if (!app_open && tap) dialog_construct(dialog_channels, obj);
            break;
        }

        case HKEY_FIL:
            page_key(KEYPAD_DFL, tap, hold, true);
            break;

        /* Hand mic MODE: press steps LSB, USB, CW, CW-R, AM, NFM (and SAM, WFM where the base has
         * them); long press is the SSB key's long press (DIG on/off) */
        case HKEY_MODE:
            if (!mode_lock && tap) {
                static const radio_mode_t order[] = {radio_mode_lsb, radio_mode_usb, radio_mode_cw,
                                                     radio_mode_cwr, radio_mode_am,  radio_mode_nfm,
                                                     radio_mode_sam, radio_mode_wfm};
                size_t n_order = radio_caps() & HW_CAP_SAM_WFM ? 8 : 6;
                radio_mode_t mode = cparam_i_get(cfg_cur_mode);
                size_t       i    = 0;

                if (mode == radio_mode_lsb_dig || mode == radio_mode_usb_dig) {
                    mode = mode == radio_mode_lsb_dig ? radio_mode_lsb : radio_mode_usb;
                }
                while (i < n_order && order[i] != mode) {
                    i++;
                }
                cparam_i_set(cfg_cur_mode, order[(i + 1) % n_order]);

                char m[32];

                voice_mode_now(m, sizeof(m));
                voice_say_text_fmt("%s", m);
            } else if (!mode_lock && hold) {
                mode_key(KEYPAD_MODE_SSB, true);
            }
            break;

        case HKEY_NW:       /* hand mic: save the station shown (or the first one here) as a channel */
        case HKEY_GENE:     /* hand mic: the SWL panel; again: the next station */
            if (tap && ev->key == HKEY_GENE) {
                swl_gene();
            } else if (tap) {
                swl_save_channel();
            }
            break;

        /* F1, F2 and the H-22's F3: the actions given to them in Settings, pressed and held */
        case HKEY_F1:
        case HKEY_F2:
        case HKEY_F3: {
            bool f1 = ev->key == HKEY_F1, f2 = ev->key == HKEY_F2;

            if (tap) {
                main_screen_action(f1 ? params.press_f1 : f2 ? params.press_f2 : params.press_f3);
            } else if (hold) {
                main_screen_action(f1 ? params.long_f1 : f2 ? params.long_f2 : params.long_f3);
            }
            break;
        }

        /* The H-22's own keys */
        case HKEY_VOL_UP:
        case HKEY_VOL_DOWN:
            if (ev->state == HKEY_PRESS) {
                mic_vol_stop();
                mic_vol_key   = ev->key;
                mic_vol_step();
                mic_vol_timer = lv_timer_create(mic_vol_repeat_cb, MIC_VOL_DELAY_MS, NULL);
            } else if (!hold) {
                mic_vol_stop();     /* let go */
            }
            break;

        case HKEY_AB:       /* as the front A/B key (Xiegu's app takes it for XFC, which here swaps the VFOs) */
            ab_key(tap, hold);
            break;

        case HKEY_BAND_UP:  /* as the BAND keys, on the press; Xiegu's app knows them, no base was seen sending them */
        case HKEY_BAND_DOWN:
            if (ev->state == HKEY_PRESS) {
                band_step(ev->key == HKEY_BAND_UP);
            }
            break;

        default:
            LV_LOG_WARN("Unsuported key: %u", ev->key);
            if (tap && voice_auto_active()) voice_say_text_fmt("Not used");
            break;
    }
}

/* TX and RX to the widgets that change with them, and to the open app. Any TX, whatever keyed it, ends the
 * screensaver: never on the air unseen */
static void rx_tx_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);

    backlight_tx(code == EVENT_RADIO_TX);
    field_maps_tx(code == EVENT_RADIO_TX);     /* no map download while on the air */
    on_air = code == EVENT_RADIO_TX;
    wf_tag_update();
    lv_event_send(meter, code, NULL);
    lv_event_send(tx_info, code, NULL);
    lv_event_send(spectrum, code, NULL);
    dialog_send(code, NULL);
}

/* The frequency jumped (a memory, an app): the old spectrum would be a wrong picture */
static void screen_update_cb(lv_event_t *e) {
    spectrum_clear();
}

/* Main knob acceleration from the time per detent (ms, 0: none): grows
 * smoothly with the speed, x2 at dt = k (Lite) or 2k (Strong), then half
 * as steep as upstream's 2^(k / dt), up to x6 (Lite) or x15 (Strong);
 * the onset setting moves k (upstream ae2af22 uses 20 and 40) */
static uint16_t freq_accel(uint16_t dt) {
    float k = 5.0f + 5.0f * param_i_get(cfg_freq_accel_onset);

    if (dt == 0) {
        return 1;
    }
    if (params.freq_accel.x == FREQ_ACCEL_LITE) {
        return LV_MIN(exp2f(0.5f + k / (2.0f * dt)), 6.0f);
    }
    if (params.freq_accel.x == FREQ_ACCEL_STRONG) {
        return LV_MIN(exp2f(0.5f + k / dt), 15.0f);
    }
    return 1;
}

/* Cluster spots on the waterfall: turning slowly (at most spot_snap_slow
 * detents per 33 ms), the VFO stops on a spot it passes and stays there for
 * spot_snap_hold more detents, a light magnetic click (hold 0: off). Turning
 * fast goes straight past. Settings → Display → MAIN SCREEN. Not in CW: the
 * segment is thick with spots and a CW signal is tuned by ear, so the knob
 * kept sticking (ZAP and the app's tap centre a signal instead). */
static int32_t snap_hz;
static int     snap_hold;

static bool receiving(void) {
    return !on_air && radio_get_state() == RADIO_RX && !radio_get_ptt();
}

/* diff steps of the tuning step, dt ms per detent (0: a key, no acceleration) */
static void plan_mode(int32_t old, int32_t freq);

static void freq_shift(int16_t diff, uint16_t dt, bool main_dial) {
    if (subject_i_get(freq_lock)) {
        return;
    }

    int32_t old  = cparam_i_get(cfg_fg_freq);
    int32_t spot;
    int     hold = cw_mode() ? 0 : param_i_get(cfg_spot_snap_hold);

    if (dialog_cb_knob(old, diff)) return;     /* the CB app open with Knob on channels: a channel a detent */
    if (dialog_rotary_only()) return;          /* the app's own use of the knob only (the NAVTEX map's zoom) */
    bool    slow = hold > 0 && (dt == 0 || dt * param_i_get(cfg_spot_snap_slow) >= 33);

    if (slow && snap_hold > 0 && old == snap_hz) {
        snap_hold--;
        return;
    }
    snap_hold = 0;

    /* Above 5 kHz no acceleration: 100 kHz turned fast on Strong was 1.5 MHz a detent (#234) */
    int32_t step = param_i_get(cfg_mode_freq_step);
    int64_t df   = (int64_t)diff * step * (step > 5000 ? 1 : freq_accel(dt));
    if (!df || df < -INT32_MAX || df > INT32_MAX || old + df > INT32_MAX || old + df < INT32_MIN) return;
    /* On QO-100 (#394) round as the screen shows it: an RX IF set for the LNB's error is no round number. The band plan
     * at the IF is not the satellite's */
    radio_sat_t sat;
    bool        on_sat = radio_sat(&sat);
    int32_t     odd    = on_sat ? (int32_t)((sat.down - old) % df) : 0;

    int32_t freq = align_int((int32_t)(old + odd + df), abs((int32_t)df)) - odd;
    bool    snap = slow && spot_marks_crossed(old, freq, &spot);
    if (snap) freq = spot;

    /* Only the physical main dial in ordinary receive. A mic or keyboard
     * step can have the same timing. Apps and their own knobs keep control. */
    bool rx = receiving();
    bool filtered = main_dial && !dialog_is_run() && !walkie_on() && rtty_get_state() == RTTY_OFF &&
                    rx && !radio_no_data() && !on_sat &&
                    cfg_main_dial(old, freq, step, !band_lock && !mode_lock && !ab_lock, band_plan_dial_span);
    if (!filtered) {
        if (rx) {
            cfg_dial_set(freq);
        } else {
            cparam_i_set(cfg_fg_freq, freq);    /* Cursor too: the base takes the IF shift and the frequency one after
                                                 * the other, and would transmit a step off in between */
        }
        if (!on_sat) plan_mode(old, freq);
    }
    if (snap && (!filtered || cparam_i_get(cfg_fg_freq) == spot)) {
        snap_hz   = spot;
        snap_hold = hold;
    }
    voice_say_freq(radio_shown_hz(cparam_i_get(cfg_fg_freq)));     /* spoken once the knob rests (voice.cpp) */
}

/* Settings > General > Mode from band plan: the knob turned into another segment of the band plan
 * sets its mode, CW in a CW segment, the band's sideband in a phone segment. SSB and CW only: the
 * digital modes, AM and FM, and a mode an app holds, stay as they are */
static void plan_mode(int32_t old, int32_t freq) {
    int from = band_plan_type(old), to = band_plan_type(freq);

    if (!param_i_get(cfg_mode_from_plan) || to < 0 || to == from || main_screen_mode_locked()) return;

    int32_t mode = cparam_i_get(cfg_cur_mode);
    bool    ssb  = mode == radio_mode_lsb || mode == radio_mode_usb;
    bool    cw   = mode == radio_mode_cw || mode == radio_mode_cwr;

    if (to == BP_CW && ssb) {
        cparam_i_set(cfg_cur_mode, radio_mode_cw);
    } else if (to == BP_ALL && cw) {
        cparam_i_set(cfg_cur_mode, cfg_default_mode(freq));
    }
}

/* diff detents of the main knob, dt ms each (0: a key, one step a detent): the frequency, and the open app's own use
 * of the knob (FT8's TX offset). The hand mic's UP/DOWN on Tune come here too */
static void knob_turn(int16_t diff, uint16_t dt, bool main_dial) {
    if (sdr_ui_turn(diff)) return;
    freq_shift(diff, dt, main_dial);
    dialog_rotary(diff);
}

static void main_knob_cb(lv_event_t *e) {
    rotary_data_t *turn = lv_event_get_param(e);
    if (settings_window_marker_dial(turn->diff)) {
        free(turn);
        return;
    }

    knob_turn(turn->diff, turn->dt, true);
    free(turn);     /* rotary.c allocates one per event */
}

/* VOL's press with Knob press: next control off, its long one with it on: turning changes the value, or chooses
 * what VOL controls */
static void vol_toggle(void) {
    bool edit = vol->state != VOL_STATE_EDIT;

    vol->state = edit ? VOL_STATE_EDIT : VOL_STATE_SELECT;
    knobs_set_vol_state(edit);
    vol_update(0);
    vol_say_state();
}

/* The MFK's, as VOL's */
static void mfk_toggle(void) {
    bool edit = mfk_state != MFK_STATE_EDIT;

    mfk_state = edit ? MFK_STATE_EDIT : MFK_STATE_SELECT;
    knobs_set_mfk_state(edit);
    mfk_update(0);
    mfk_say_state();
}

/* Knob press: next control (#282), as the stock firmware does it: a short press takes the knob's next control
 * (round the list) ready to change, the knob line and the button's mark on it at once; a long one does what a
 * press does with it off. A press is told short or long by watching the knob until it is let go or held
 * (knob_press.h): the encoder's own LONG_PRESSED is not sent for VOL, nor for a click (Field Ops) */
static knob_press_watch_t vol_watch, mfk_watch;
static lv_timer_t        *knob_press_timer;

static void vol_next(void) {
    if (vol->state != VOL_STATE_EDIT) {
        vol->state = VOL_STATE_EDIT;
        knobs_set_vol_state(true);
    }
    vol_change_ctrl(+1);
}

static void mfk_next(void) {
    if (mfk_state != MFK_STATE_EDIT) {
        mfk_state = MFK_STATE_EDIT;
        knobs_set_mfk_state(true);
    }
    mfk_change_ctrl(+1);
}

/* Held on the cluster column: tune to the spot, the knob left as it was, as the long press does with it off (a
 * press, then the long press tuned and pressed again) */
static void mfk_held(void) {
    if (mfk_ctrl == CTRL_CLUSTER) {
        cluster_column_tune();
    } else {
        mfk_toggle();
    }
}

/* A short physical VOL press keeps its ordinary action. Only a hold
 * started on the receiving main screen can create a marker. Keyboard
 * Escape and the apps' own VOL actions never enter this watch. */
static knob_press_watch_t marker_watch;

static bool marker_available(void) {
    return param_i_get(cfg_marker_hold) && main_screen_has_keys() && radio_get_state() == RADIO_RX &&
           !cw_field_visible() && rtty_get_state() == RTTY_OFF;
}

static void marker_poll(uint32_t now, bool allow_hold) {
    if (!marker_watch.watching) return;
    // Losing the receiving screen ends the hold as a short press. Consume
    // it once here so the release cannot act on a newly opened window.
    bool down = allow_hold && marker_available() && keypad_vol_down();
    switch (knob_press_look(&marker_watch, now, down)) {
        case KNOB_PRESS_SHORT:
            if (param_i_get(cfg_knob_press_next)) vol_next();
            else vol_toggle();
            break;
        case KNOB_PRESS_HELD:
            settings_window_marker(obj);
            break;
        default: break;
    }
}

static void knob_press_cb(lv_timer_t *t) {
    uint32_t now = lv_tick_get();

    switch (knob_press_look(&vol_watch, now, keypad_vol_down())) {
        case KNOB_PRESS_SHORT:  vol_next(); break;
        case KNOB_PRESS_HELD:   vol_toggle(); break;
        default:                break;
    }
    switch (knob_press_look(&mfk_watch, now, mfk && mfk->pressed)) {
        case KNOB_PRESS_SHORT:  mfk_next(); break;
        case KNOB_PRESS_HELD:   mfk_held(); break;
        default:                break;
    }
    marker_poll(now, true);
    if (!vol_watch.watching && !mfk_watch.watching && !marker_watch.watching) {
        lv_timer_pause(t);
    }
}

/* A press to watch, and the first look at once: one with no knob down behind it (a keyboard's key, a click that
 * comes at the release) is short there and then */
static void knob_press_watch(knob_press_watch_t *w) {
    knob_press_begin(w, lv_tick_get());
    if (knob_press_timer) {
        lv_timer_resume(knob_press_timer);
    } else {
        knob_press_timer = lv_timer_create(knob_press_cb, 20, NULL);
    }
    knob_press_cb(knob_press_timer);
}

static bool knob_press_next(void) {
    return param_i_get(cfg_knob_press_next);
}

/* VOL press: turning changes the value, or chooses what VOL controls; with Knob press: next control the next
 * control, or that when held */
void main_screen_vol_press(void) {
    if (walkie_on()) return;    /* the volume, always */

    if (knob_press_next()) {
        knob_press_watch(&vol_watch);
    } else {
        vol_toggle();
    }
}

/* MFK as on the main screen: dir -1 / +1 turns it, 0 is the press */
void main_screen_mfk(int dir) {
    if (dir) {
        if (mfk_state == MFK_STATE_EDIT)
            mfk_update(dir);
        else
            mfk_change_ctrl(dir);
        return;
    }
    if (knob_press_next()) {
        knob_press_watch(&mfk_watch);
    } else {
        mfk_toggle();
    }
}

/* Keys sent to the spectrum (it has the keyboard when no app does): the VOL knob, and a USB
 * keyboard with - = to tune, _ + for the step, [ ] { } for VOL, the arrows for the MFK */
static void spectrum_key_cb(lv_event_t *e) {
    uint32_t key = *(uint32_t *)lv_event_get_param(e);

    if (sdr_ui_open()) return;
    voice_trace("spectrum key %u", key);
    bool from_vol = key == KEY_VOL_PRESS;
    if (from_vol) {
        key = LV_KEY_ESC;   /* on the main screen VOL press does what ESC does */
    }
    /* Hide buttons: the knobs and the keyboard's keys for them leave the buttons hidden, VOL and the MFK keep
     * them while shown; any other key brings them back. A keyboard's Enter (the MFK press) comes here before
     * spectrum_pressed_cb() */
    switch (key) {
        case '-': case '=':
            break;
        case '[': case ']': case '{': case '}': case LV_KEY_LEFT: case LV_KEY_RIGHT: case LV_KEY_ESC: case LV_KEY_ENTER:
        case KEY_VOL_LEFT_EDIT: case KEY_VOL_RIGHT_EDIT: case KEY_VOL_LEFT_SELECT: case KEY_VOL_RIGHT_SELECT:
        case KEY_MFK_PREV: case KEY_MFK_NEXT:
            buttons_keep();
            break;
        default:
            main_screen_buttons_wake();
            break;
    }
    if (cw_field_key(key) || rtty_send_key(key)) {
        if (cw_field_visible()) {
            wf_full_set(false);     /* the line being typed is under the full-screen waterfall */
        }
        text_full_set(false);       /* or under the text: CW's line, RTTY's window */
        return;
    }
    switch (key) {
        case '-':                   freq_shift(-1, 0, false); break;
        case '=':                   freq_shift(+1, 0, false); break;
        case '_':                   step_freq_step(false); break;
        case '+':                   step_freq_step(true); break;
        case '[':  case KEY_VOL_LEFT_EDIT:      vol_update(-1); break;
        case ']':  case KEY_VOL_RIGHT_EDIT:     vol_update(+1); break;
        case KEY_MFK_PREV:                      mfk_change_ctrl(-1); break;
        case KEY_MFK_NEXT:                      mfk_change_ctrl(+1); break;
        case '{':  case KEY_VOL_LEFT_SELECT:    vol_change_ctrl(-1); break;
        case '}':  case KEY_VOL_RIGHT_SELECT:   vol_change_ctrl(+1); break;
        case LV_KEY_LEFT:           main_screen_mfk(-1); break;
        case LV_KEY_RIGHT:          main_screen_mfk(+1); break;
        case KEYBOARD_SCRL_LOCK:    say_lock(toggle_freq_lock()); break;

        case KEYBOARD_PRINT:
        case KEYBOARD_PRINT_SCR:
            screenshot_take();
            break;

        case LV_KEY_ESC:
            if (from_vol && marker_available()) {
                if (!marker_watch.watching) knob_press_watch(&marker_watch);
            } else if (!dialog_is_run()) {
                main_screen_vol_press();
            }
            break;

        case 'f':
        case HKEY_FINP:     /* the frequency typed in */
            if (!subject_i_get(freq_lock)) {
                dialog_construct(dialog_freq, obj);
            }
            break;

        default:
            break;
    }
}

/* MFK press (the spectrum is pressed): edit or choose */
static void spectrum_pressed_cb(lv_event_t *e) {
    if (sdr_ui_open()) return;
    lv_indev_t *indev = lv_indev_get_act();

    /* The keyboard Enter that sent the CW field line */
    if (indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_KEYPAD && cw_field_visible()) return;
    if (dialog_cluster_alert_press()) return;
    buttons_keep();
    main_screen_mfk(0);
}

/* Long MFK press: with the Cluster item active, tune to the highlighted spot.
 * The press already toggled the MFK state; toggle it back to keep browsing.
 * With Knob press: next control the press is watched instead (mfk_held()) */
static void spectrum_long_pressed_cb(lv_event_t *e) {
    if (sdr_ui_open()) return;
    if (knob_press_next()) return;
    if (mfk_ctrl == CTRL_CLUSTER) {
        cluster_column_tune();
        spectrum_pressed_cb(e);
    }
}

static void keys_enable_cb(lv_timer_t *t) {
    keys_timer = NULL;
    lv_group_add_obj(keyboard_group, spectrum);
    lv_group_set_editing(keyboard_group, true);
}

/* The keys to the spectrum, or not (a dialog takes them) */
void main_screen_keys_enable(bool value) {
    if (value) {
        if (!keys_timer) {
            keys_timer = timer_once(keys_enable_cb, 100);
        }
        return;
    }
    if (keys_timer) {
        lv_timer_del(keys_timer);
        keys_timer = NULL;
    }
    marker_poll(lv_tick_get(), false);
    lv_group_remove_obj(spectrum);
    lv_group_set_editing(keyboard_group, false);
}

/* No app, dialog, list or text box took the keyboard, and the main screen is the one shown: the walkie screen leaves
 * the spectrum focused, and a window opened from there (Settings, the frequency box, the quick log) went unseen */
bool main_screen_has_keys(void) {
    return !sdr_ui_open() && spectrum && lv_group_get_focused(keyboard_group) == spectrum && !dialog_is_run() && !walkie_on();
}

/* CapsLock+Space (kbd_ptt.h): PTT on the way the PTT key keys it (ptt_key: its refusals, the hold outside the bands,
 * the SWR protection, the stuck TX watch all as for it), off at the next one. A key at the radio as the PTT key is:
 * control is the operator's (control_owner.h), so a browser or TCI client neither keys nor takes control meanwhile.
 * While on the toggle is looked at every KBD_PTT_TICK_MS */
#define KBD_PTT_TICK_MS 100

static kbd_ptt_t   kbd_ptt;
static lv_timer_t *kbd_ptt_timer;
static bool        kbd_ptt_carrier;     /* keyed in CW: the carrier's key went down with the PTT */

/* The toggle off. The carrier's key it put down goes up whatever happened since: a mode changed, or CAT's or TCI's
 * PTT off, leave it down, and in CW the base would stay on the air */
static void kbd_ptt_off(void) {
    if (kbd_ptt_timer) {
        lv_timer_del(kbd_ptt_timer);
        kbd_ptt_timer = NULL;
    }
    if (kbd_ptt_carrier) {
        kbd_ptt_carrier = false;
        radio_set_morse_key(false);
    }
}

static void kbd_ptt_let_go(const char *why) {
    ptt_key(KEYPAD_RELEASE);
    kbd_ptt_off();
    msg_update_text_fmt("%s", why);
}

static void kbd_ptt_tick_cb(lv_timer_t *t) {
    backlight_tick();   /* on the air with no key held: the screen stays lit, TX in view */
    switch (kbd_ptt_tick(&kbd_ptt, radio_get_ptt(), radio_get_state() != RADIO_RX, radio_no_data(), get_time())) {
        case KBD_PTT_ENDED:     /* let go another way, which says why (the SWR, outside the bands), or not (the PTT
                                 * key, CAT, TCI): after it, that the next chord keys and does not let go */
            kbd_ptt_off();
            msg_schedule_text_fmt("PTT off: CapsLock+Space for on");
            break;
        case KBD_PTT_LET_GO:
            kbd_ptt_let_go("PTT off: not on the air");
            break;
        case KBD_PTT_NO_DATA:
            kbd_ptt_let_go("PTT off: no data from the base");
            break;
        case KBD_PTT_TIME_UP:
            kbd_ptt_let_go("PTT off: three minutes on the air");
            break;
        default:
            break;
    }
}

/* On only where the main screen has the keyboard; off from anywhere, so that no window opened meanwhile keeps the
 * radio on the air */
static void kbd_ptt_chord_run(void) {
    if (!kbd_ptt_chord(&kbd_ptt, radio_get_ptt())) {
        ctl_local_input();
        kbd_ptt_let_go("PTT off");
        return;
    }
    kbd_ptt_off();      /* on with the PTT gone since: its carrier's key up, the next key is a new one */
    if (!main_screen_has_keys()) {
        return;
    }
    ctl_local_input();

    bool ok = ptt_key(KEYPAD_PRESS);

    kbd_ptt_keyed(&kbd_ptt, ok, get_time());
    if (ok) {
        kbd_ptt_carrier = cw_mode();
        kbd_ptt_timer   = lv_timer_create(kbd_ptt_tick_cb, KBD_PTT_TICK_MS, NULL);
        msg_update_text_fmt("PTT on: CapsLock+Space for off");
    }
}

void main_screen_keyboard_gone(void) {
    if (kbd_ptt_gone(&kbd_ptt, radio_get_ptt())) {
        kbd_ptt_let_go("PTT off: keyboard gone");
    }
    kbd_ptt_off();
}

/* CapsLock and a key (key_input.c, kbd_hyper.c's table): what each chord does, and where. The main screen's act only
 * while it has the keyboard, where they bring hidden buttons back as a key does; in an app, a dialog or a text box
 * they do nothing. The screenshot is taken everywhere, as a long press given it is; PTT goes off everywhere; 1-8 are
 * CW Console's messages or JTTY's macros while that app has the keyboard, 1-6 RTTY's on the main screen in RTTY */
void main_screen_chord(int action) {
    bool here = main_screen_has_keys();

    if (here) {
        main_screen_buttons_wake();
    }
    switch ((kbd_hyper_action_t)action) {
        case HYPER_SCREENSHOT:
            screenshot_take();
            return;
        case HYPER_PTT:
            kbd_ptt_chord_run();
            return;
        default:
            break;
    }
    if (action >= HYPER_KEY_1 && action <= HYPER_KEY_8) {
        int n = action - HYPER_KEY_1 + 1;

        if (dialog_cw_console_message(n) || dialog_jtty_macro(n)) return;
        if (here && !rtty_send_macro(n) && n <= 5) {
            cw_field_message(n);    /* in CW, where the CW line keys */
        }
        return;
    }
    if (!here) {
        return;
    }
    switch ((kbd_hyper_action_t)action) {
        case HYPER_LOG_QSO:         /* in CW the line typed is the QSO, else the box of the Log QSO button */
            if (!cw_field_log_line()) {
                cw_field_log_open();
            }
            break;
        case HYPER_LOCK:            say_lock(toggle_freq_lock()); break;
        case HYPER_SETTINGS:        dialog_construct(dialog_settings, obj); break;
        case HYPER_BAND_UP:         band_step(true); break;
        case HYPER_BAND_DOWN:       band_step(false); break;
        case HYPER_FREQ:            /* as f, also in CW where f goes into the CW line */
            if (!subject_i_get(freq_lock)) {
                dialog_construct(dialog_freq, obj);
            }
            break;
        default:
            break;
    }
}

/* An app's hold */
void main_screen_lock_freq(bool lock) {
    dial.app = lock;
    freq_lock_update();
}

/* The user's lock (the Panel's LOCK) */
void main_screen_user_lock_freq(bool lock) {
    set_user_lock(lock);
}

bool main_screen_freq_user_locked(void) {
    return dial.user;
}

bool main_screen_freq_app_locked(void) {
    return dial.app;
}

void main_screen_lock_band(bool lock) {
    band_lock = lock;
}

void main_screen_lock_mode(bool lock) {
    mode_lock = lock;
    info_lock_mode(lock);
}

void main_screen_lock_ab(bool lock) {
    ab_lock = lock;
}

bool main_screen_freq_locked() {
    return subject_i_get(freq_lock);
}

bool main_screen_band_locked() {
    return band_lock;
}

bool main_screen_mode_locked() {
    return mode_lock;
}

const char *main_screen_digital_app(void) {
    return radio_digi_cap() ? app_name(last_app) : NULL;
}

press_action_t main_screen_digital_app_action(void) {
    return radio_digi_cap() ? last_app : ACTION_NONE;
}

/* A jump, not a turn of the knob: the spectrum starts again */
void main_screen_set_freq(uint64_t freq) {
    cparam_i_set(cfg_fg_freq, freq);
    event_send(lv_scr_act(), EVENT_SCREEN_UPDATE, NULL);
}

/* The frequency on the screen: the TX one of a split while transmitting */
static int32_t shown_freq(void) {
    if (param_i_get(cfg_band_split) && radio_get_state() == RADIO_TX) {
        return cparam_i_get(cfg_bg_freq);
    }
    return cparam_i_get(cfg_fg_freq);
}

/* The same as the operator reads it: on QO-100 (#394) the satellite's, the uplink while transmitting */
static int64_t shown_hz(void) {
    radio_sat_t s;

    if (!radio_sat(&s)) return shown_freq();
    return radio_get_state() == RADIO_TX ? s.up : s.down;
}

/* Settings > Display > big frequency: the new frequency in the middle of the screen */
static void on_freq_change(Subject *subj, void *user_data) {
    int64_t f = shown_hz();
    char    text[24];

    if (!params.mag_freq.x) {
        return;
    }
    if (f < 100000000) {
        msg_tiny_set_text_fmt("%s", qo100_text(f, freq_strip_dot(), text, sizeof(text)));
    } else {
        msg_tiny_set_text_fmt("%i.%03i", (int)(f / 1000000), (int)(f / 1000 % 1000));    /* VHF and up: no Hz */
    }
}

/* The span of the waterfall changed: the scale, the spots and the band plan follow. The
 * scale is greyed while the frequency is locked */
static void on_span_change(Subject *subj, void *user_data) {
    int32_t  zoom  = waterfall_zoom(param_i_get(cfg_mode_zoom), params.waterfall_zoom.x);
    int32_t  half  = zoom_span_hz(zoom) / 2;
    uint32_t color = theme_hex(subject_i_get(freq_lock) ? TC_text_soft : TC_text);

    /* On QO-100 (#394) the scale has the downlink. The IF's band is not the satellite's: neither its plan nor its spots */
    radio_sat_t sat;
    bool        on_sat = radio_sat(&sat);
    int32_t     dial   = on_sat ? cparam_i_get(cfg_fg_freq) : shown_freq();

    /* The waterfall is centred on the VFO minus the IF shift */
    /* Fixed waterfall mode: the centre stays put while the VFO moves */
    int32_t center = dial - param_i_get(cfg_band_if_shift) - waterfall_view_shift();

    freq_scale_set_offset(on_sat ? sat.down - dial : 0);
    freq_scale_update(center, half, color);
    spot_marks_own_only(on_sat);
    spot_marks_update(center, half);
    if (param_i_get(cfg_channel_marks)) lv_obj_invalidate(spectrum);
    band_plan_update(on_sat ? 0 : center, on_sat ? 0 : half);
}

/* A big IF shift would put the VFO off a zoomed waterfall: zoom out until it is within
 * 40 kHz of the zoomed span. With Cursor a zoom in is kept: the LO goes under the line (#243) */
static void on_if_shift_zoom(Subject *subj, void *user_data) {
    if (subj == (Subject *)cfg_mode_zoom && receiving()) {
        cfg_cursor_fit();
    }

    uint32_t shift = abs(param_i_get(cfg_band_if_shift));
    uint32_t zoom  = param_i_get(cfg_mode_zoom);
    uint32_t fit   = zoom;

    while (!zoom_wide(fit) && fit > 1 && shift * fit >= 40000) {
        fit >>= 1;
    }
    if (fit != zoom) {
        param_i_set(cfg_mode_zoom, fit);
    }
}

/* With or without the spectrum, the band plan is a strip at the top of the
 * waterfall and the cluster spots go on the waterfall itself, a short line at
 * its top (across the strip) and the call under it; the waterfall stays where it
 * is (a band of their own for the tags was a tall grey bar that took its room). */
#define SPOT_LINE_H 8

static void on_custom_marks_change(Subject *subj, void *user_data) {
    /* A new label can cover a held DX spot at the same frequency. */
    snap_hold = 0;
    spot_marks_refresh();
}

static void on_channel_marks_change(Subject *subj, void *user_data) {
    on_custom_marks_change(subj, user_data);
    lv_obj_invalidate(spectrum);
}

static void channels_changed(void) {
    freq_strip_channels_changed();
    if (param_i_get(cfg_channel_marks)) on_channel_marks_change(NULL, NULL);
}

static void on_cluster_spots_wf_change(Subject *subj, void *user_data) {
    /* Release a held DX spot when its label is replaced. Reference marks
     * never enter the list of frequencies that attract the tuning dial. */
    if (param_i_get(cfg_call_marks)) snap_hold = 0;

    lv_coord_t y = wf_y;

    lv_coord_t strip = param_i_get(cfg_band_plan) ? BAND_PLAN_H : 0;

    lv_obj_set_y(waterfall, y);
    freq_scale_lines_set_y(y);
    band_plan_set_y(y);
    cw_tune_set_floor(param_i_get(cfg_spectrum_show) ? -1 : y + strip + 4);   /* no spectrum to sit on */
    /* The cluster column starts under the band plan strip, not over it */
    y += strip;
    cluster_column_layout(y);
    spot_marks_layout(y - strip, y + SPOT_LINE_H);
}

/* Another band: the band list may have changed on the web page since (a band added, renamed, moved) */
static void on_band_id_change(Subject *subj, void *user_data) {
    band_plan_reload();
    band_plan_refresh();
}

/* Off a band the radio cannot use any more, to the one below (else the one above): the WR12 switched off, or at the
 * start a radio left on 2 m before its transverters were off by default, a radio left on 4 m. The band counts as
 * well as the frequency: on 4 m the start clamp puts the VFO on 55.000 MHz, which can be tuned */
static void band_usable_check(void *arg) {
    if (cfg_is_valid_hw_freq(cparam_i_get(cfg_fg_freq)) && cfg_band_usable()) {
        return;
    }
    LV_LOG_USER("%i Hz cannot be tuned: another band", cparam_i_get(cfg_fg_freq));
    cfg_band_load_next(false);
    if (!cfg_is_valid_hw_freq(cparam_i_get(cfg_fg_freq)) || !cfg_band_usable()) {
        cfg_band_load_next(true);
    }
}

/* Settings > General > WR12 on HOST (the X6200, also on the web Display page): the bands above 55 MHz come or go,
 * the band keys and the band plan strip follow */
static void on_wr12_change(Subject *subj, void *user_data) {
    band_usable_check(NULL);
    band_plan_reload();
    band_plan_refresh();
}

static void on_band_plan_change(Subject *subj, void *user_data) {
    band_plan_refresh();
    on_cluster_spots_wf_change(NULL, NULL);
}

/* Settings > General > Band plan (also on the web Display page): another region or US licence class */
static void on_band_region_change(Subject *subj, void *user_data) {
    band_plan_reload();
    band_plan_refresh();
    spot_marks_refresh();
}

static void on_cluster_column_change(Subject *subj, void *user_data) {
    if (!param_i_get(cfg_cluster_column)) {
        mfk_cluster_gone();
    }
    cluster_column_refresh();
    spot_marks_refresh();
}


/* Under the frequency strip. Spectrum off: it shrinks under the top bars,
 * invisible but still the key target, and the waterfall takes its place.
 * Returns the y under it (the frequency scale) */
static lv_coord_t spectrum_layout(void) {
    lv_coord_t y = 0;

    if (theme_amber) {   /* Amber Trey: a strip in the display, always (lcd_panel.c) */
        lv_obj_remove_local_style_prop(spectrum, LV_STYLE_OPA, 0);
        spectrum_height = LCD_PLUS_STRIP_H;
        lv_obj_set_y(spectrum, LCD_PLUS_STRIP_Y);
        lv_obj_set_height(spectrum, spectrum_height);
        return LCD_PLUS_STRIP_Y + spectrum_height;
    }
    if (param_i_get(cfg_spectrum_show)) {
        y = FREQ_STRIP_Y + FREQ_STRIP_H + METER_ROW_H;     /* VISION: under the S-meter's row */
        spectrum_height = param_i_get(cfg_spectrum_height);
        lv_obj_remove_local_style_prop(spectrum, LV_STYLE_OPA, 0);
    } else {
        spectrum_height = FREQ_STRIP_Y + FREQ_STRIP_H + METER_ROW_H;
        lv_obj_set_style_opa(spectrum, LV_OPA_TRANSP, 0);
    }
    lv_obj_set_y(spectrum, y);
    lv_obj_set_height(spectrum, spectrum_height);
    return y + spectrum_height;
}

/* Spectrum on/off or its height (Settings, the remote), the full-screen waterfall on or off: what is under the
 * spectrum moves, live. Full screen: the waterfall from the top of the screen, the spectrum as when it is off (no
 * trace drawn, nor put on the primary plane, where the waterfall now is) */
static void on_spectrum_layout_change(Subject *subj, void *user_data) {
    lv_coord_t y = 0;

    if (wf_full) {
        lv_obj_set_style_opa(spectrum, LV_OPA_TRANSP, 0);
    } else {
        y = spectrum_layout();
        freq_scale_set_y(theme_shape.deck ? y - spectrum_height : y);   /* deck: the edges in the spectrum */
        y += freq_height;
    }
    if (y == wf_y) {
        return;     /* the height of a spectrum that is off */
    }
    wf_y = y;
    waterfall_set_height(BOARD_DISP_H - y);
    on_cluster_spots_wf_change(NULL, NULL);     /* waterfall, its lines, band plan, spots, cluster column */
    if (!wf_full) {
        panel_keep_below(wf_y - 8);
    }
}

/* The tag over the full-screen waterfall: the frequency and the mode; on the air TX before them on the TX colours,
 * and a frame of the TX colour around the screen, as the walkie screen's */
static void wf_tag_update(void) {
    char text[24];

    if (!wf_full && !text_full) {
        return;
    }
    lv_label_set_text_fmt(wf_tag, "%s%s %s", on_air ? "TX " : "",
                          qo100_text(shown_hz(), freq_strip_dot(), text, sizeof(text)), info_params_mode_label_get());
    lv_obj_set_style_bg_color(wf_tag, on_air ? TC(tx_bg) : TC(chip), 0);
    lv_obj_set_style_border_color(wf_tag, on_air ? TC(tx) : TC(bar_border), 0);
    lv_obj_set_style_border_width(wf_tag_box, on_air ? 4 : 0, 0);
}

static void on_wf_tag_change(Subject *subj, void *user_data) {
    wf_tag_update();
}

/* Made hidden, over all the rest (build()) */
static void wf_tag_init(void) {
    wf_tag_box = lv_obj_create(obj);
    lv_obj_remove_style_all(wf_tag_box);
    lv_obj_set_size(wf_tag_box, BOARD_DISP_W, BOARD_DISP_H);
    lv_obj_clear_flag(wf_tag_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);     /* a touch: the waterfall's */
    lv_obj_add_flag(wf_tag_box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_border_color(wf_tag_box, TC(tx), 0);

    /* In the bottom left corner, on the oldest rows, over the 3D waterfall's labels */
    wf_tag = lv_label_create(wf_tag_box);
    lv_obj_set_style_text_font(wf_tag, &sony_26, 0);
    lv_obj_set_style_text_color(wf_tag, TC(text), 0);
    lv_obj_set_style_bg_opa(wf_tag, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(wf_tag, LV_MAX(theme_shape.border, 1), 0);
    lv_obj_set_style_radius(wf_tag, LV_MIN(theme_shape.radius, 6), 0);
    lv_obj_set_style_pad_hor(wf_tag, 10, 0);
    lv_obj_set_style_pad_ver(wf_tag, 3, 0);
    lv_label_set_text(wf_tag, "");
    lv_obj_align(wf_tag, LV_ALIGN_BOTTOM_LEFT, 8, -28);

    /* What the decoder's text lies on when it has the whole screen (text_full_set()) */
    text_full_bg = lv_obj_create(obj);
    lv_obj_remove_style_all(text_full_bg);
    lv_obj_set_size(text_full_bg, BOARD_DISP_W, BOARD_DISP_H);
    lv_obj_set_style_bg_color(text_full_bg, TC(bg), 0);
    lv_obj_set_style_bg_opa(text_full_bg, LV_OPA_COVER, 0);
    lv_obj_clear_flag(text_full_bg, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(text_full_bg, LV_OBJ_FLAG_HIDDEN);
}

/* The full-screen waterfall on or off (see wf_full) */
static void wf_full_set(bool on) {
    if (on == wf_full || !waterfall) {
        return;
    }
    if (on) {
        text_full_set(false);   /* one or the other */
        wf_block = malloc(wf_block_n * sizeof(*wf_block));
        if (!wf_block) {
            return;
        }
        wf_block_at = lv_obj_get_index(waterfall);
        for (uint32_t i = 0; i < wf_block_n; i++) {
            wf_block[i] = lv_obj_get_child(obj, wf_block_at + i);
        }
        for (uint32_t i = 0; i < wf_block_n; i++) {
            lv_obj_move_foreground(wf_block[i]);
        }
        lv_obj_move_foreground(wf_tag_box);
        lv_obj_clear_flag(wf_tag_box, LV_OBJ_FLAG_HIDDEN);
        buttons_hide(true);     /* as Hide buttons has them: the 3D waterfall to the bottom, the knobs' values said */
        knobs_cover(true);
        wf_full = true;
    } else {
        wf_full = false;
        /* Back where they were, the first one first: nothing under them was made or deleted meanwhile (the widgets
         * of build()), what came over them since (a note, the SWL panel) stays over them */
        for (uint32_t i = 0; i < wf_block_n; i++) {
            lv_obj_move_to_index(wf_block[i], wf_block_at + i);
        }
        free(wf_block);
        wf_block = NULL;
        lv_obj_add_flag(wf_tag_box, LV_OBJ_FLAG_HIDDEN);
        knobs_cover(false);
        main_screen_buttons_wake();     /* shown, and Hide buttons counted from now */
    }
    on_spectrum_layout_change(NULL, NULL);
    wf_tag_update();
}

static void on_wf_show_change(Subject *subj, void *user_data) {
    bool show = param_i_get(cfg_wf_show);

    if (!show) {
        wf_full_set(false);     /* switched off from the web while full screen */
    }
    waterfall_set_visible(show);
}

/* The decoder's text over the whole screen, or back (see text_full). Only while its panel is on the screen */
static void text_full_set(bool on) {
    if (on == text_full || !text_full_bg || (on && !panel_shown())) {
        return;
    }
    if (on) {
        wf_full_set(false);     /* one or the other */
        lv_obj_move_foreground(text_full_bg);
        lv_obj_clear_flag(text_full_bg, LV_OBJ_FLAG_HIDDEN);
        text_full = true;
        panel_set_full(true, TEXT_FULL_TOP, BOARD_DISP_H - TEXT_FULL_TOP - TOP_BAR_MARGIN);
        lv_obj_move_foreground(wf_tag_box);
        lv_obj_clear_flag(wf_tag_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(wf_tag, LV_ALIGN_TOP_RIGHT, -8, 4);
        buttons_hide(true);     /* as under the full-screen waterfall */
        knobs_cover(true);
    } else {
        text_full = false;
        panel_set_full(false, 0, 0);
        panel_keep_below(wf_y - 8);
        lv_obj_add_flag(text_full_bg, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(wf_tag_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(wf_tag, LV_ALIGN_BOTTOM_LEFT, 8, -28);     /* where the waterfall has it */
        knobs_cover(false);
        main_screen_buttons_wake();
    }
    wf_tag_update();
}

void main_screen_wf_full_end(void) {
    wf_full_set(false);
    text_full_set(false);
}

void main_screen_text_full_end(void) {
    text_full_set(false);
}

/* The key given it (say: a word when it cannot), or a touch held on the waterfall. Going back is always allowed.
 * With the decoder's text on the screen (CW's decoder, RTTY) the key goes on to the text over the whole screen
 * before it goes back (#352): the waterfall, the text, the normal screen; in RTTY, where the waterfall is never
 * full screen, the text and back */
static void wf_full_toggle(bool say) {
    bool app = dialog_is_run() || walkie_on();

    if (text_full) {
        text_full_set(false);
        return;
    }
    if (wf_full) {
        wf_full_set(false);
        if (!app) {
            text_full_set(true);    /* nothing without the panel */
        }
        return;
    }
    if (!app && !param_i_get(cfg_wf_show)) {
        text_full_set(true);    /* skip the waterfall, still allow full-screen decoder text */
        return;
    }
    if (!app && rtty_get_state() != RTTY_OFF && panel_shown()) {
        text_full_set(true);
        return;
    }
    if (app || rtty_get_state() != RTTY_OFF) {
        if (say && !walkie_on()) {
            msg_update_text_fmt("Full screen: not over an app");
        }
        return;
    }
    wf_full_set(true);
}

/* A touch (the PC build's mouse) held on the waterfall, where no other touch does anything. The knobs' long presses
 * go to the spectrum (spectrum_long_pressed_cb()) */
static void wf_long_pressed_cb(lv_event_t *e) {
    lv_indev_t *indev = lv_indev_get_act();

    if (indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
        wf_full_toggle(false);
    }
}

static void channels_poll_cb(lv_timer_t *t) {
    dialog_channels_poll();
}

static void build(void);

lv_obj_t * main_screen() {
    broadcast_db_init();      /* SWL list for the GENE key, copied to /mnt the first time */
    sdr_load();
    channels_load();    /* creates channels.json with the defaults when missing */
    lv_timer_create(channels_poll_cb, 2000, NULL);
    lv_timer_create(btn_poll_cb, BTN_POLL_MS, NULL);     /* the headset's buttons, Settings > Bluetooth > BUTTON PTT */

    /* The user's lock as the radio was switched off with it (#342): LOCK in the frequency strip from the start */
    dial_lock_start(&dial, cparam_i_get(cfg_dial_lock));
    subject_subscribe((Subject *)cfg_dial_lock, on_dial_lock, NULL);
    freq_lock = subject_i_create(dial_lock_on(&dial));
    freq_strip_set_lock(dial.user);
    obj = lv_obj_create(NULL);

    /* The input devices and the radio send their events to the screen */
    lv_obj_add_event_cb(obj, main_knob_cb, EVENT_ROTARY, NULL);
    lv_obj_add_event_cb(obj, front_key_cb, EVENT_KEYPAD, NULL);
    lv_obj_add_event_cb(obj, mic_key_cb, EVENT_HKEY, NULL);
    lv_obj_add_event_cb(obj, rx_tx_cb, EVENT_RADIO_TX, NULL);
    lv_obj_add_event_cb(obj, rx_tx_cb, EVENT_RADIO_RX, NULL);
    lv_obj_add_event_cb(obj, screen_update_cb, EVENT_SCREEN_UPDATE, NULL);
    ops_room_init(obj);

    lv_obj_add_style(obj, &background_style, LV_PART_MAIN);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);

    /* On the top layer, over dialogs and the other top-layer items (Dyuldin, upstream da454b48) */
    msg_init(lv_layer_top());
    msg_tiny_init(lv_layer_top());

    main_call_init();   /* the callsign the layouts show (#292) */
    build();
    channels_on_change(channels_changed);
    buttons_load_home();
    lv_async_call(band_usable_check, NULL);     /* once the radio runs */
    return obj;
}

/* The widgets: at start, and again on a theme change (main_screen_set_theme()) */
static void build(void) {
    lv_coord_t y;

    spectrum = spectrum_init(obj);
    main_screen_keys_enable(true);

    lv_obj_add_event_cb(spectrum, spectrum_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(spectrum, spectrum_pressed_cb, LV_EVENT_PRESSED, NULL);
    /* Not scrollable: LVGL then sends LONG_PRESSED for the MFK button (it was a no-op before) */
    lv_obj_clear_flag(spectrum, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(spectrum, spectrum_long_pressed_cb, LV_EVENT_LONG_PRESSED, NULL);
    spectrum_min_max_reset();

    freq_height = theme_shape.deck ? 0 : 36;   /* deck: the edge frequencies go in the spectrum's top corners */
    y = spectrum_layout();
    freq_scale_init(obj, theme_shape.deck ? y - spectrum_height : y);

    /* Cluster spots: tags under the frequency labels, lines at the bottom of
     * the spectrum, or at the top of the waterfall when it is off */
    lv_coord_t spot_tag_y = y + 36;

    y += freq_height;
    wf_y = y;
    wf_block_n = lv_obj_get_child_cnt(obj);     /* the waterfall and what lies on it: the children from here on */
    waterfall = waterfall_init(obj);
    lv_obj_add_event_cb(waterfall, wf_long_pressed_cb, LV_EVENT_LONG_PRESSED, NULL);
    waterfall_min_max_reset();
    lv_obj_set_y(waterfall, y);
    waterfall_set_height(BOARD_DISP_H - y);
    band_plan_init(obj, y);   /* the top of the waterfall */
    freq_scale_lines_init(obj, y, BOARD_DISP_H - y);
    spot_marks_init(obj, y, spot_tag_y);   /* laid out by on_cluster_spots_wf_change() */
    cluster_column_init(obj, wf_y);
    wf_block_n = lv_obj_get_child_cnt(obj) - wf_block_n;
    subject_subscribe_delayed_and_notify((Subject*)cfg_cluster_spots_wf, on_cluster_spots_wf_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_call_marks, on_cluster_spots_wf_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_channel_marks, on_channel_marks_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_custom_marks, on_custom_marks_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_marker_list, on_custom_marks_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_band_plan, on_band_plan_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_band_region, on_band_region_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_band_id, on_band_id_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_wr12, on_wr12_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_cluster_column, on_cluster_column_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_spectrum_show, on_spectrum_layout_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_spectrum_height, on_spectrum_layout_change, NULL);
    subject_subscribe_delayed_and_notify((Subject*)cfg_wf_show, on_wf_show_change, NULL);

    cw_field_init(obj);
    knobs_init(obj);
    buttons_init(obj);
    panel_init(obj);
    panel_keep_below(wf_y - 8);   /* as with the 76 px spectrum: on the scale's bottom edge */
    info_init(obj);
    clock_init(obj);    /* deck: over the info rows */
    freq_strip_init(obj);
    meter = meter_init(obj);    /* deck: on the frequency panel */
    /* Amber Trey: the display over everything above the buttons, the spectrum strip and its edge
     * frequencies over it */
    if (theme_amber) {
        lcd_panel_init(obj, 480 - BUTTONS_H);
        lv_obj_set_style_border_width(spectrum, 1, 0);
        lv_obj_set_style_border_color(spectrum, TC(text), 0);
        lv_obj_move_foreground(spectrum);
        freq_scale_foreground();
        lcd_panel_set_strip(spectrum);
    }
    tx_info = tx_info_init(obj);

    /* Holo: an accent line between the top bar and the frequency strip */
    if (theme_shape.rule) {
        lv_obj_t *rule = lv_obj_create(obj);
        lv_obj_remove_style_all(rule);
        lv_obj_set_pos(rule, 0, TOP_BAR_HEIGHT - TOP_BAR_MARGIN);
        lv_obj_set_size(rule, BOARD_DISP_W, TOP_BAR_MARGIN);
        lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(rule, TC(accent), 0);
    }

    cw_tune_init(obj);
    wf_tag_init();
    subject_subscribe_delayed((Subject*)cfg_fg_freq, on_wf_tag_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_bg_freq, on_wf_tag_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_band_split, on_wf_tag_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_cur_mode, on_wf_tag_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_freq_one_dot, on_wf_tag_change, NULL);     /* 14.074000 (#344) */
    subject_subscribe_delayed((Subject*)cfg_qo100, on_wf_tag_change, NULL);     /* the satellite's (#394) */
    subject_subscribe_delayed((Subject*)cfg_qo100_rx_if, on_wf_tag_change, NULL);

    /* The order counts: these run in it when several change at once */
    subject_subscribe_delayed((Subject*)freq_lock, on_freq_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_band_split, on_freq_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_fg_freq, on_freq_change, NULL);

    subject_subscribe_delayed((Subject*)freq_lock, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_fg_freq, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_band_if_shift, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_wf_mode, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_wf_cursor, on_span_change, NULL);
    subject_subscribe_delayed_and_notify((Subject*)cfg_mode_zoom, on_span_change, NULL);
    /* Fixed mode: these move the view on too (waterfall_view_shift(): Jump at Passband edge, #10) */
    subject_subscribe_delayed((Subject*)cfg_wf_fixed_jump, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_wf_fixed_after, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_cur_filter_low, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_cur_filter_high, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_cur_mode, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_key_tone, on_span_change, NULL);
    subject_subscribe_delayed((Subject*)cfg_qo100, on_span_change, NULL);   /* the scale's frequencies (#394) */
    subject_subscribe_delayed((Subject*)cfg_qo100_rx_if, on_span_change, NULL);

    subject_subscribe_delayed_and_notify((Subject*)cfg_bg_freq, on_freq_change, NULL);

    subject_subscribe_delayed((Subject*)cfg_band_if_shift, on_if_shift_zoom, NULL);
    subject_subscribe_delayed((Subject*)cfg_mode_zoom, on_if_shift_zoom, NULL);

    sdr_ui_init(obj);

    /* the new buttons counted from now (a theme change) */
    subject_subscribe_delayed_and_notify((Subject*)cfg_buttons_hide, on_buttons_hide_change, NULL);
}

/* A theme change, live: the open app closes, the main screen is built again with the new
 * theme; the radio and the settings stay as they are. The modules keep their subscriptions,
 * timers and threads (subject_no_duplicates()): they find the new widgets through the same
 * pointers. Not in walkie mode (the buttons are on its screen) */
void main_screen_set_theme(const char *name) {
    close_apps();
    buttons_page_t *page = buttons_get_cur_page();
    buttons_unload_page();
    /* The overlays go with the widgets: closed as their timers would */
    if (note_timer) {
        lv_timer_del(note_timer);
        note_timeout_cb(NULL);
    }
    if (swl.timer) {
        lv_timer_del(swl.timer);
        swl_timeout_cb(NULL);
    }
    lv_async_call_cancel((lv_async_cb_t)lv_obj_invalidate, spectrum);   /* spectrum.c update_dnf() */
    lv_obj_clean(obj);
    walkie_drop();

    styles_load(name);
    subject_no_duplicates(true);
    build();
    subject_no_duplicates(false);
    buttons_load_page(page ? page : &buttons_page_vol_1);
    lv_obj_report_style_change(NULL);   /* what is left: the messages, the top layer */
    event_obj_drop_deleted();           /* what the threads queued for the old widgets */
}

void main_screen_notify_rx_tx(bool tx) {
    event_send(obj, tx ? EVENT_RADIO_TX : EVENT_RADIO_RX, NULL);
}

/* Low battery: the radio off 30 s later unless the battery is back by then. The warning of it comes apart
 * (main_screen_warn_low_power): with it, or after the TX that sagged the battery */
static lv_timer_t *power_off_timer;

static void power_off_cb(lv_timer_t *t) {
    power_off_timer = NULL;     /* one shot: LVGL deletes it */
    msg_update_text_fmt("Power off");
    radio_set_charger(true);
    power_off();
}

void main_screen_notify_low_power(bool is_low) {
    if (!is_low) {
        if (power_off_timer) {
            lv_timer_del(power_off_timer);
            power_off_timer = NULL;
        }
    } else if (!power_off_timer) {
        power_off_timer = timer_once(power_off_cb, 30000);
    }
}

void main_screen_warn_low_power(void) {
    if (!power_off_timer) {
        return;     /* called off meanwhile */
    }
    /* What is left of the 30 s: a TX may have held the warning back (bat_watch.h) */
    uint32_t gone = lv_tick_elaps(power_off_timer->last_run), all = power_off_timer->period;
    int      left = gone < all ? (all - gone + 500) / 1000 : 0;

    backlight_notice();     /* the warning seen, not under the screensaver */
#ifdef BOARD_BAT_EXT_MIN
    /* On a supply too low to hold the battery up (board.h): the radio is plugged in, say why */
    float   ext, bat;
    uint8_t cap;
    bool    chg;

    clock_power_get(&ext, &bat, &cap, &chg);
    if (ext >= 3.0f) {
        msg_schedule_long_text_fmt("Low battery, DC IN under %d V! Turning off in %ds.", BOARD_BAT_EXT_MIN / 10, left);
        return;
    }
#endif
    msg_schedule_long_text_fmt("Low battery! Turning off in %ds.", left);
}
