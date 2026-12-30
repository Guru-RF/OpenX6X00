// SPDX-License-Identifier: LGPL-2.1-or-later
#include "dialog_dv.h"
#include "dv.h"
#include "events.h"
#include "keyboard.h"
#include "msg_box.h"
#include "radio.h"
#include "styles.h"
#include "tx_player.h"
#include "voice_net.h"

#include <stdio.h>
#include <string.h>

// Only one app window can be open. All three use the same PTT-only session.
static dialog_t *active;
static dv_page_t page;
static lv_obj_t *title, *status, *hint, *power, *target;
static lv_timer_t *timer;
static const vnet_app_t network;

static const struct {
    const char *name;
    char *protocol;
} modes[] = {
    [DV_DSTAR] = {"D-Star", "dstar"},
    [DV_FUSION] = {"Fusion (YSF)", "ysf"},
    [DV_ALLSTAR] = {"AllStarLink", "allstar"},
    [DV_ECHOLINK] = {"EchoLink", "echolink"},
};
static char endpoint[256];
static dv_peer_t peer;

// Display exactly the destination we will use. Re-read on selection and
// before enabling, then keep it fixed for the lifetime of that connection.
static void destination(void) {
    FILE *f = fopen(BOARD_DATA "/digital-voice.conf", "r");
    if (f) {
        while (fgets(endpoint, sizeof(endpoint), f)) {
            if (!strchr(endpoint, '\n') && !feof(f)) break;
            if (!dv_config(&peer, modes[page.mode].protocol, params.callsign.x, endpoint)) continue;
            fclose(f);
            char text[180];
            if (page.mode == DV_ECHOLINK)
                snprintf(text, sizeof(text), "%s   >   EchoLink node %s", peer.call, peer.remote);
            else
                snprintf(text, sizeof(text), "%s   >   %s:%s   %s %c", peer.call, peer.host, peer.port,
                         peer.remote, peer.module ? peer.module : ' ');
            lv_label_set_text(target, text);
            return;
        }
        fclose(f);
    }
    endpoint[0] = 0;
    lv_label_set_text(target, "Check station callsign and /mnt/digital-voice.conf");
}

static char *const *command(void) {
    static char *args[] = {"/usr/sbin/x6100-dv", NULL, peer.call, endpoint, NULL};
    args[1] = modes[page.mode].protocol;
    return args;
}

static void event_line(char *line) {
    if (!strcmp(line, "ready")) vnet_set_connected(true);
    else if (!strcmp(line, "talk")) vnet_talk_event(VNET_TALK_ON, NULL);
    else if (!strcmp(line, "listen")) vnet_talk_event(VNET_TALK_OFF, NULL);
    else if (!strncmp(line, "error ", 6)) {
        vnet_set_connected(false);
        vnet_gave_up();
        vnet_notice(line + 6);
    }
}

static void talk(bool start, bool bt, bool link) {
    if (!link && !bt) vnet_send(start ? "press" : "release");
}

static bool setup(void) {
    if (dv_join(&page)) {
        if (vnet_current()) {
            msg_update_text_fmt("Voice session busy");
            page.state = DV_ARMED;
        } else if (!vnet_connect(&network)) {
            msg_update_text_fmt("Network voice helper unavailable");
            page.state = DV_OFF;
        }
        return true;
    }
    return page.state != DV_READY;
}

/* The voice apps are mutually exclusive. Share SVXConnect's audio stream and
 * hand mic, with neither direction of the Simplex repeater configured. */
static const vnet_app_t network = {
    .name = "Network voice", .net = "DV", .user = AUDIO_USER_SVX, .not_yet = "Connecting",
    .argv = command, .line = event_line, .talk = talk, .ptt_setup = setup,
};

static void choose(button_data_t *b);
static void toggle(button_data_t *b);
static void back(button_data_t *b) {
    (void)b;
    dialog_destruct();
}

static button_data_t dstar = {.type = BTN_TEXT, .label = "D-Star", .press = choose, .ctrl = DV_DSTAR};
static button_data_t fusion = {.type = BTN_TEXT, .label = "Fusion", .press = choose, .ctrl = DV_FUSION};
static button_data_t on_off = {.type = BTN_TEXT, .label = "On / Off", .press = toggle};
static button_data_t exit_btn = {.type = BTN_TEXT, .label = "Back", .press = back};
static buttons_page_t digital = {{&dstar, &fusion, NULL, &on_off, &exit_btn}};
static buttons_page_t analog = {{NULL, NULL, NULL, &on_off, &exit_btn}};

static void refresh(lv_timer_t *t) {
    (void)t;
    vnet_status_t s;
    vnet_status(&network, &s);
    if (page.state >= DV_JOINING) page.state = !s.on ? DV_OFF : s.connected ? DV_READY : DV_JOINING;

    if (active == dialog_dv) {
        if (dstar.mark != (page.mode == DV_DSTAR)) buttons_mark(&dstar, page.mode == DV_DSTAR);
        if (fusion.mark != (page.mode == DV_FUSION)) buttons_mark(&fusion, page.mode == DV_FUSION);
    }
    if (on_off.mark != (page.state != DV_OFF)) buttons_mark(&on_off, page.state != DV_OFF);
    lv_label_set_text(title, modes[page.mode].name);
    lv_label_set_text(status, page.state == DV_OFF ? "Off" : page.state == DV_ARMED ? "On" :
                      page.state == DV_JOINING ? "Connecting" : s.talking ? "Talking" : "Listening");
    const char *off_hint = active == dialog_dv ? "Choose D-Star or Fusion, then press On / Off" : "Press On / Off";
    lv_label_set_text(hint, page.state == DV_OFF ? off_hint :
                      page.state == DV_ARMED ? "Press PTT once to connect" :
                      page.state == DV_JOINING ? "Waiting for a reply" :
                      "Hold the radio PTT to talk into the hand mic");
    char text[80];
    snprintf(text, sizeof(text), "Network only     |     TX power %.1f W (%g W cap)",
             tx_digital_power(param_f_get(cfg_pwr)), tx_digital_cap());
    lv_label_set_text(power, text);
}

static void choose(button_data_t *b) {
    if (active != dialog_dv || page.mode == (dv_mode_t)b->ctrl) return;
    vnet_disconnect(&network);
    dv_select(&page, b->ctrl);
    destination();
    refresh(NULL);
}

static void toggle(button_data_t *b) {
    (void)b;
    if (page.state == DV_OFF) {
        if (vnet_current()) {
            msg_update_text_fmt("Voice session busy");
            return;
        }
        destination();
        if (!endpoint[0]) {
            msg_update_text_fmt("Set up %s first", modes[page.mode].name);
            return;
        }
    }
    dv_toggle(&page);
    if (page.state == DV_OFF) vnet_disconnect(&network);
    refresh(NULL);
}

static void key_cb(lv_event_t *e) {
    switch (*(uint32_t *)lv_event_get_param(e)) {
        case LV_KEY_ESC: dialog_destruct(); break;
        case LV_KEY_LEFT:
        case LV_KEY_RIGHT:
            if (active == dialog_dv) choose(page.mode == DV_DSTAR ? &fusion : &dstar);
            break;
        case KEY_VOL_LEFT_EDIT: case KEY_VOL_LEFT_SELECT: radio_change_vol(-1); break;
        case KEY_VOL_RIGHT_EDIT: case KEY_VOL_RIGHT_SELECT: radio_change_vol(1); break;
    }
}

static lv_obj_t *label(int y, const lv_font_t *font, lv_color_t color) {
    lv_obj_t *l = lv_label_create(active->obj);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    return l;
}

static void open_app(lv_obj_t *parent, dialog_t *app, dv_mode_t mode) {
    active = app;
    dv_select(&page, mode);
    vnet_window_opened(&network);
    lv_obj_t *box = active->obj = dialog_init(parent);
    title = label(24, &sony_30, TC(text_head));
    status = label(78, &sony_30, TC(accent));
    hint = label(134, &sony_22, TC(text));
    power = label(192, &sony_20, TC(text_dim));
    target = label(232, &sony_20, TC(text_dim));
    lv_obj_set_width(target, 750);
    lv_obj_set_style_text_align(target, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(target, LV_LABEL_LONG_DOT);
    destination();
    lv_obj_add_event_cb(box, key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(keyboard_group, box);
    lv_group_focus_obj(box);
    lv_group_set_editing(keyboard_group, true);
    timer = lv_timer_create(refresh, 250, NULL);
    refresh(NULL);
}

static void destruct_cb(void) {
    dv_leave(&page);
    vnet_window_closed(&network);
    lv_timer_del(timer);
    lv_group_remove_obj(active->obj);
    radio_set_digi_cap(false);
}

static void open_dv(lv_obj_t *parent)       { open_app(parent, dialog_dv, DV_DSTAR); }
static void open_allstar(lv_obj_t *parent)  { open_app(parent, dialog_allstar, DV_ALLSTAR); }
static void open_echolink(lv_obj_t *parent) { open_app(parent, dialog_echolink, DV_ECHOLINK); }

static dialog_t dv = {.construct_cb = open_dv, .destruct_cb = destruct_cb, .btn_page = &digital};
static dialog_t allstar = {.construct_cb = open_allstar, .destruct_cb = destruct_cb, .btn_page = &analog};
static dialog_t echolink = {.construct_cb = open_echolink, .destruct_cb = destruct_cb, .btn_page = &analog};
dialog_t *dialog_dv = &dv;
dialog_t *dialog_allstar = &allstar;
dialog_t *dialog_echolink = &echolink;
