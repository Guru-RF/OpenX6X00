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

static dv_page_t page;
static lv_obj_t *title, *status, *hint, *power, *target;
static lv_timer_t *timer;
static const char *names[] = {"D-Star", "AllStarLink", "Fusion (YSF)"};
static const vnet_app_t network;

static char *modes[] = {"dstar", "allstar", "ysf"};
static char endpoint[256];
static dv_peer_t peer;

// Display exactly the destination we will use. Re-read on selection and
// before enabling, then keep it fixed for the lifetime of that connection.
static void destination(void) {
    FILE *f = fopen(BOARD_DATA "/digital-voice.conf", "r");
    if (f) {
        while (fgets(endpoint, sizeof(endpoint), f)) {
            if (!strchr(endpoint, '\n') && !feof(f)) break;
            if (!dv_config(&peer, modes[page.mode], params.callsign.x, endpoint)) continue;
            fclose(f);
            char text[180];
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
    args[1] = modes[page.mode];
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
            msg_update_text_fmt("Digital voice helper unavailable");
            page.state = DV_OFF;
        }
        return true;
    }
    return page.state != DV_READY;
}

/* SVXConnect and DV are mutually exclusive. Share its audio stream and
 * hand mic, with neither direction of the Simplex repeater configured. */
static const vnet_app_t network = {
    .name = "Digital voice", .net = "DV", .user = AUDIO_USER_SVX, .not_yet = "Connecting",
    .argv = command, .line = event_line, .talk = talk, .ptt_setup = setup,
};

static void choose(button_data_t *b);
static void toggle(button_data_t *b);
static void back(button_data_t *b) {
    (void)b;
    dialog_destruct();
}

static button_data_t controls[] = {
    {.type = BTN_TEXT, .label = "D-Star", .press = choose, .ctrl = DV_DSTAR},
    {.type = BTN_TEXT, .label = "AllStarLink", .press = choose, .ctrl = DV_ALLSTAR},
    {.type = BTN_TEXT, .label = "Fusion", .press = choose, .ctrl = DV_FUSION},
    {.type = BTN_TEXT, .label = "On / Off", .press = toggle},
    {.type = BTN_TEXT, .label = "Back", .press = back},
};
static buttons_page_t bar = {{controls, controls + 1, controls + 2, controls + 3, controls + 4}};

static void refresh(lv_timer_t *t) {
    (void)t;
    vnet_status_t s;
    vnet_status(&network, &s);
    if (page.state >= DV_JOINING) page.state = !s.on ? DV_OFF : s.connected ? DV_READY : DV_JOINING;

    for (int i = 0; i < DV_COUNT; i++) {
        bool selected = page.mode == (dv_mode_t)i;
        if (controls[i].mark != selected) buttons_mark(&controls[i], selected);
    }
    if (controls[3].mark != (page.state != DV_OFF)) buttons_mark(&controls[3], page.state != DV_OFF);
    lv_label_set_text(title, names[page.mode]);
    lv_label_set_text(status, page.state == DV_OFF ? "Off" : page.state == DV_ARMED ? "On" :
                      page.state == DV_JOINING ? "Connecting" : s.talking ? "Talking" : "Listening");
    lv_label_set_text(hint, page.state == DV_OFF ? "Choose a mode, then press On / Off" :
                      page.state == DV_ARMED ? "Press PTT once to connect" :
                      page.state == DV_JOINING ? "Waiting for a reply" :
                      "Hold the radio PTT to talk into the hand mic");
    char text[80];
    snprintf(text, sizeof(text), "Network only     |     TX power %.1f W (7 W max)", tx_digital_power(param_f_get(cfg_pwr)));
    lv_label_set_text(power, text);
}

static void choose(button_data_t *b) {
    if (page.mode == (dv_mode_t)b->ctrl) return;
    vnet_disconnect(&network);
    dv_select(&page, b->ctrl);
    destination();
    refresh(NULL);
}

static void toggle(button_data_t *b) {
    (void)b;
    if (page.state == DV_OFF) {
        destination();
        if (!endpoint[0]) {
            msg_update_text_fmt("Set up %s first", names[page.mode]);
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
        case LV_KEY_LEFT: choose(&controls[(page.mode + DV_COUNT - 1) % DV_COUNT]); break;
        case LV_KEY_RIGHT: choose(&controls[(page.mode + 1) % DV_COUNT]); break;
        case KEY_VOL_LEFT_EDIT: case KEY_VOL_LEFT_SELECT: radio_change_vol(-1); break;
        case KEY_VOL_RIGHT_EDIT: case KEY_VOL_RIGHT_SELECT: radio_change_vol(1); break;
    }
}

static lv_obj_t *label(int y, const lv_font_t *font, lv_color_t color) {
    lv_obj_t *l = lv_label_create(dialog_dv->obj);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    return l;
}

static void construct_cb(lv_obj_t *parent) {
    dv_select(&page, DV_DSTAR);
    vnet_window_opened(&network);
    lv_obj_t *box = dialog_dv->obj = dialog_init(parent);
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
    lv_group_remove_obj(dialog_dv->obj);
    radio_set_digi_cap(false);
}

static dialog_t window = {.construct_cb = construct_cb, .destruct_cb = destruct_cb, .btn_page = &bar};
dialog_t *dialog_dv = &window;
