/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The actual window, receiver audio adapter, dumphfdl, radar and world map.
 * No hardware, PulseAudio, Internet service or card writes. */
#include "dialog_hfdl.c"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>

uint32_t             lv_tick_mono_now = 1000;
int                  buttons_h        = BUTTONS_H_MAX;
lv_group_t          *keyboard_group;
ParamInt            *cfg_units;
ComputedParamInt    *cfg_fg_freq = (ComputedParamInt *)1, *cfg_cur_mode = (ComputedParamInt *)2;
static int           freq, mode, logged;
static bool          dsp_off;
static radio_state_t state;

radio_state_t radio_get_state(void) {
    return state;
}
void radio_set_rx_dsp_off(bool off) {
    dsp_off = off;
}
void main_screen_set_freq(uint64_t hz) {
    freq = hz;
    mode = radio_mode_lsb; /* a band change loads its mode */
}
void cparam_i_set(ComputedParamInt *p, int32_t v) {
    assert(p == cfg_cur_mode);
    mode = v;
}
int32_t cparam_i_get(const ComputedParamInt *p) {
    return p == cfg_cur_mode ? mode : freq;
}
int32_t param_i_get(const ParamInt *p) {
    return 0;
}
bool station_position(double *lat, double *lon, const char **src) {
    return false;
}
uint16_t radio_change_vol(int16_t v) {
    return 0;
}
void buttons_refresh(button_data_t *b) {
}
void voice_say_clean(const char *text, bool delayed) {
}
void voice_focus_quiet(lv_obj_t *obj) {
}
void msg_update_text_fmt(const char *fmt, ...) {
}
const char *i18n_tr(const char *s) {
    return s;
}
uint32_t theme_hex(theme_color_t c) {
    switch (c) {
        case TC_panel:
            return 0x101820;
        case TC_sel_bg:
            return 0x184868;
        case TC_text_faint:
            return 0x42566c;
        case TC_text_dim:
            return 0x92a6bd;
        case TC_accent:
            return 0x66ccaa;
        case TC_ok:
            return 0x98eeaa;
        default:
            return 0xffffff;
    }
}
void dialog_destruct(void) {
    assert(false);
}
lv_obj_t *dialog_init(lv_obj_t *parent) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, DIALOG_W, DIALOG_H);
    return o;
}
void digi_textlog_end(void) {
}
void digi_textlog_rx(const char *m, uint32_t hz, digi_textlog_sig_t k, int sig, const char *text) {
    assert(!strcmp(m, "HFDL") && hz == 21931000);
    if (!strcmp(text, "\n"))
        logged++;
}
static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *src) {
    lv_disp_flush_ready(d);
}

static void stations(void) {
    int sites = 0, distinct = 0;
    assert(rows == 131 && !hfdl_channel(-1).station && !hfdl_channel(rows).station);
    for (int i = 0; i < rows; i++) {
        hfdl_channel_t c = hfdl_channel(i);
        assert(c.station && *c.station->name && c.hz >= 2900000 && c.hz <= 22000000);
        assert(strstr(lv_table_get_cell_value(table, i, 0), c.station->name));
        assert(atoi(lv_table_get_cell_value(table, i, 1)) * 1000 == c.hz);
        if (!i || hfdl_channel(i - 1).station != c.station)
            sites++;
        bool seen = false;
        for (int j = 0; j < i; j++) {
            hfdl_channel_t prev = hfdl_channel(j);
            if (prev.hz == c.hz) {
                assert(prev.station != c.station);
                seen = true;
            }
        }
        if (!seen)
            distinct++;
    }
    assert(sites == 16 && distinct == 105);
    printf("%d stations, %d rows, %d distinct frequencies\n", sites, rows, distinct);
}

static void capture(void) {
    FILE *f = fopen("riverhead.s16", "rb");
    assert(f);
    int16_t pcm[512];
    float   samples[512];
    size_t  n, total = 0;
    while ((n = fread(pcm, sizeof(*pcm), 512, f))) {
        for (size_t i = 0; i < n; i++)
            samples[i] = pcm[i] / 32768.0f;
        /* Replay faster than real time. Retry when the decoder catches up. */
        for (size_t i = 0; i < n;) {
            i += hfdl_feed(samples + i, n - i);
            if (i < n) {
                tick(NULL);
                assert(active == 27);
                usleep(10000);
            }
        }
        total += n;
    }
    assert(feof(f) && total == 18 * HFDL_RATE);
    fclose(f);
    for (int i = 0; i < 500 && data.frames < 3; i++) {
        usleep(10000);
        tick(NULL);
    }
    assert(data.frames == 3 && data.messages == 2 && logged == 2 && data.count == 1);
    assert(strstr(data.log[0], "IB0124") && strstr(data.log[0], "0LV211842SH/"));
    assert(strstr(data.log[1], "AV4820") && strstr(data.log[1], "[Q0]"));
    assert(!strcmp(data.tracks[0].name, "AVA244"));
    assert(fabs(data.tracks[0].lat - 4.696321) < .00001 && fabs(data.tracks[0].lon + 74.129704) < .00001);
    printf("%u frames, %u ACARS, %d aircraft plotted\n", data.frames, data.messages, data.count);
}

static void views(void) {
    lv_refr_now(NULL);
    assert(view == SPLIT && !strcmp(map_label(), "Full radar"));
    assert(lv_obj_get_width(plot) == APP_FRAME_BODY_H && !lv_obj_has_flag(history, LV_OBJ_FLAG_HIDDEN));
    map_btn.press(&map_btn);
    lv_refr_now(NULL);
    assert(view == FULL && !strcmp(map_label(), "World map"));
    assert(lv_obj_get_width(plot) == BOARD_DISP_W && lv_obj_get_height(plot) == BOARD_DISP_H &&
           lv_obj_has_flag(history, LV_OBJ_FLAG_HIDDEN));
    assert(!lv_obj_has_flag(world_btn, LV_OBJ_FLAG_HIDDEN));
    lv_event_send(world_btn, LV_EVENT_CLICKED, NULL);
    lv_refr_now(NULL);
    assert(view == WORLD && !strcmp(map_label(), "Split radar"));
    assert(lv_obj_has_flag(plot, LV_OBJ_FLAG_HIDDEN) && lv_obj_has_flag(history, LV_OBJ_FLAG_HIDDEN));
    assert(world && !lv_obj_has_flag(world, LV_OBJ_FLAG_HIDDEN));

    /* Check the actual canvas at the position decoded from riverhead.s16. */
    const lv_img_dsc_t *img    = lv_canvas_get_img(world);
    const lv_color_t   *pixels = (const lv_color_t *)img->data;
    map_view_t          v      = map_geo_world(img->header.w, img->header.h, 0);
    double              x, y;
    map_geo_project(&v, data.tracks[0].lat, data.tracks[0].lon, &x, &y);
    assert(pixels[(int)y * v.w + (int)x].full == TC(accent).full);
    map_btn.press(&map_btn);
    assert(view == SPLIT && !lv_obj_has_flag(history, LV_OBJ_FLAG_HIDDEN));
    lv_event_send(plot, LV_EVENT_CLICKED, NULL);
    assert(view == FULL);
    lv_event_send(plot, LV_EVENT_CLICKED, NULL);
    assert(view == SPLIT);

    /* F4 also reaches the world map while the soft keys are covered. */
    map_btn.press(&map_btn);
    map_btn.press(&map_btn);
    assert(view == WORLD);
    /* A position-only report beyond the standard FT8 extent must still be visible. */
    decoded("{\"hfdl\":{\"freq\":21931000,\"lpdu\":{\"err\":false,\"hfnpdu\":{\"err\":false,"
            "\"flight_id\":\"TEST01\",\"pos\":{\"lat\":85,\"lon\":0}}}}}");
    assert(data.count == 2 && data.messages == 2);
    status();
    pixels = (const lv_color_t *)lv_canvas_get_img(world)->data;
    assert(pixels[((v.h - 1) * 5 / 180) * v.w + (v.w - 1) / 2].full == TC(accent).full);
    data.tracks[0].seen -= HFDL_TTL;
    data.tracks[1].seen -= HFDL_TTL;
    tick(NULL);
    assert(!data.count);
    for (int i = 0; i < v.w * v.h; i++)
        assert(pixels[i].full != TC(accent).full);
    enter();
    assert(view == SPLIT);
    puts("split and full radar, AVA244 at its decoded world map position OK");
}

static void reports(void) {
    static hfdl_data_t d;
    const char        *report = "{\"hfdl\":{\"freq\":3455000,\"lpdu\":{\"err\":false,\"hfnpdu\":{\"err\":false,"
                                "\"acars\":{\"err\":false,\"flight\":\"TEST01\",\"crc_ok\":true,\"msg_text\":\"A\\nB\","
                                "\"arinc622\":{\"crc_ok\":true,\"adsc\":{\"err\":false,\"tags\":["
                                "{\"basic_report\":{\"lat\":50,\"lon\":4}}]}}}}}}}";
    assert(!hfdl_parse(&d, 3456000, report, 100)); /* old frequency */
    assert(hfdl_parse(&d, 3455000, report, 100));
    assert(d.count == 1 && d.messages == 1 && strstr(d.log[0], "A B"));
    assert(hfdl_parse(&d, 3455000,
                      "{\"hfdl\":{\"freq\":3455000,\"lpdu\":{\"err\":false,\"hfnpdu\":{\"err\":false,"
                      "\"flight_id\":\"TEST01\",\"pos\":{\"lat\":51,\"lon\":5}}}}}",
                      101));
    assert(d.count == 1 && d.tracks[0].lat == 51 && d.tracks[0].seen == 101);
    assert(hfdl_parse(&d, 3455000,
                      "{\"hfdl\":{\"freq\":3455000,\"lpdu\":{\"err\":false,\"hfnpdu\":{\"err\":false,"
                      "\"flight_id\":\"TEST01\",\"pos\":{\"lat\":91,\"lon\":5},"
                      "\"acars\":{\"err\":false,\"crc_ok\":false,\"msg_text\":\"bad\"}}}}}",
                      102));
    assert(d.messages == 1 && d.tracks[0].seen == 101);
    for (int i = 1; i <= HFDL_HISTORY; i++)
        assert(hfdl_parse(&d, 3455000, report, 100 + i));
    assert(d.messages == HFDL_HISTORY + 1 && strstr(d.log[0], "00:02:44Z"));
    puts("ADS-C, position updates, invalid coordinates, bad CRC and log rollover OK");
}

int main(void) {
    static lv_color_t         pixels[800 * 480];
    static lv_disp_draw_buf_t buf;
    static lv_disp_drv_t      drv;
    lv_init();
    keyboard_group = lv_group_create();
    lv_disp_draw_buf_init(&buf, pixels, NULL, 800 * 480);
    lv_disp_drv_init(&drv);
    drv.hor_res  = 800;
    drv.ver_res  = 480;
    drv.draw_buf = &buf;
    drv.flush_cb = flush;
    lv_disp_drv_register(&drv);
    lv_obj_set_style_bg_color(lv_scr_act(), TC(panel), 0);
    construct_cb(lv_scr_act());
    stations();
    state = RADIO_TX;
    step(53);
    tune_cb(NULL);
    assert(!freq && active < 0);
    state = RADIO_RX;
    tune_cb(NULL);
    assert(freq == 3455000 && mode == radio_mode_usb && dsp_off && active == 53);
    stations_cb(NULL);
    step(-26);
    tune_cb(NULL);
    assert(freq == 21931000 && mode == radio_mode_usb && active == 27 && view == SPLIT);
    printf("2 USB tunes, 1 TX refusal\n");
    capture();
    views();
    log_cb(NULL);
    assert(strstr(lv_table_get_cell_value(history, 1, 0), "IB0124"));
    freq++;
    tick(NULL);
    assert(active < 0 && !dsp_off);
    assert(!hfdl_parse(&data, freq, "malformed", 0));
    map_cb(NULL);
    assert(view == SPLIT);
    map_cb(NULL);
    assert(view == FULL);
    destruct_cb();
    lv_obj_del(dialog.obj);
    reports();
    assert(!hfdl_start("/no/such/dumphfdl", 3455000));
    puts("split, full, log, retune, expiry and missing decoder OK");
}
