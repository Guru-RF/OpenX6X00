// SPDX-License-Identifier: LGPL-2.1-or-later
// Exercise the real voice windows with a fake session. No helper, audio or radio.
#include "dialog_dv.c"
#include <assert.h>

uint32_t lv_tick_mono_now = 1000;
params_t params;
lv_group_t *keyboard_group;
ParamFloat *cfg_pwr;
static const vnet_app_t *owner, *window;
static const vnet_app_t other = {.name = "SVXConnect"};
static bool connected;
static int joins, releases;

void vnet_window_opened(const vnet_app_t *a) { assert(!window && !a->to_rf && !a->to_net); window = a; }
void vnet_window_closed(const vnet_app_t *a) { assert(window == a); vnet_disconnect(a); window = NULL; }
const vnet_app_t *vnet_current(void) { return owner; }
bool vnet_connect(const vnet_app_t *a) { assert(!owner && a == window); owner = a; joins++; return true; }
void vnet_disconnect(const vnet_app_t *a) { if (owner == a) { owner = NULL; connected = false; } }
void vnet_status(const vnet_app_t *a, vnet_status_t *s) {
    *s = (vnet_status_t){.on = owner == a, .connected = connected};
}
void vnet_set_connected(bool on) { connected = on; }
void vnet_talk_event(vnet_talk_t what, const char *why) { assert(false); }
void vnet_gave_up(void) { assert(false); }
void vnet_notice(const char *text) { assert(false); }
void vnet_send(const char *line) { assert(false); }
float tx_digital_cap(void) { return 7.0f; }

void radio_set_digi_cap(bool on) { assert(!on); releases++; }
float param_f_get(const ParamFloat *p) { return 10; }
void buttons_mark(button_data_t *b, bool on) { b->mark = on; }
void msg_update_text_fmt(const char *fmt, ...) {}
lv_obj_t *dialog_init(lv_obj_t *parent) { return lv_obj_create(parent); }
void dialog_destruct(void) {
    active->destruct_cb();
    lv_obj_del(active->obj);
}
uint16_t radio_change_vol(int16_t v) { return 0; }
const char *i18n_tr(const char *s) { return s; }
uint32_t theme_hex(theme_color_t c) { return 0; }

static void press(int key) {
    button_data_t *b = active->btn_page->items[key - 1];
    assert(b && b->press);
    b->press(b);
}

static void exercise(dialog_t *app, dv_mode_t mode, const char *protocol) {
    int before = joins;
    app->construct_cb(lv_scr_act());
    assert(active == app && page.state == DV_OFF && window->ptt_setup());
    assert(strstr(lv_label_get_text(power), "7.0 W"));
    assert(!app->btn_page->items[2]);
    uint32_t key = LV_KEY_LEFT;
    lv_event_send(app->obj, LV_EVENT_KEY, &key);
    assert(page.mode == (app == dialog_dv ? DV_FUSION : mode));
    key = LV_KEY_RIGHT;
    lv_event_send(app->obj, LV_EVENT_KEY, &key);
    assert(page.mode == (app == dialog_dv ? DV_DSTAR : mode));
    if (app == dialog_dv) {
        press(2);
        press(4);
        press(1);
        assert(page.mode == DV_DSTAR && page.state == DV_OFF);
        if (mode == DV_FUSION) press(2);
    } else {
        assert(!app->btn_page->items[0] && !app->btn_page->items[1]);
    }
    owner = &other;
    press(4);
    assert(page.state == DV_OFF && owner == &other);
    owner = NULL;
    press(4);
    assert(page.state == DV_ARMED && joins == before && !owner);
    owner = &other;
    assert(window->ptt_setup() && owner == &other && joins == before);
    owner = NULL;
    assert(window->ptt_setup() && joins == before + 1 && owner == window);
    assert(!strcmp(window->argv()[1], protocol) && page.mode == mode);
    assert(window->ptt_setup()); // still waiting for the peer
    window->line("ready");
    refresh(NULL);
    assert(page.state == DV_READY && !window->ptt_setup());
    press(5);
    assert(!window && !owner && page.state == DV_OFF && releases == joins);
}

int main(void) {
    lv_init();
    keyboard_group = lv_group_create();
    static lv_disp_draw_buf_t buf;
    static lv_disp_drv_t driver;
    static lv_color_t pixels[800 * 10];
    lv_disp_draw_buf_init(&buf, pixels, NULL, 800 * 10);
    lv_disp_drv_init(&driver);
    driver.hor_res = 800;
    driver.ver_res = 480;
    driver.draw_buf = &buf;
    lv_disp_drv_register(&driver);
    strcpy(params.callsign.x, "TEST1");
    exercise(dialog_dv, DV_DSTAR, "dstar");
    exercise(dialog_allstar, DV_ALLSTAR, "allstar");
    exercise(dialog_echolink, DV_ECHOLINK, "echolink");
    exercise(dialog_dv, DV_FUSION, "ysf");
    puts("PASS: voice windows, function keys, encoder, busy session, first PTT and power cap");
}
