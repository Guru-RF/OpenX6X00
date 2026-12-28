// SPDX-License-Identifier: GPL-3.0-only
/* JS8's real button bar, LVGL encoder and transmitter. No radio or sound device. */
#include "js8_window.c"
#include "gui_wake.h"
#include "lv_tick_mono.h"
#include "params/db.h"

#include <assert.h>

static atomic_bool playing, finish_frame, finished;
static int failures;

/* Hold the frame until its simulated end or the audio player's abort check sees Stop TX. */
static bool play(int16_t *samples, unsigned n, int index, int count, void *ctx) {
    assert(samples && n);
    playing = true;
    while (!finish_frame && !tx_abort_check(NULL)) usleep(1000);
    playing = false;
    return finish_frame;
}

static void done(const char *text, bool completed, void *ctx) {
    assert(completed == finish_frame);
    on_tx_done(text, completed, ctx);
    finished = true;
}

static void expect(bool ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", what);
        failures++;
    }
}

static bool f4_is(const char *label) {
    char text[256];
    buttons_page_text(text, sizeof(text));
    return strstr(text, label) != NULL && buttons_get_cur_page()->items[3]->disp_btn;
}

/* Advance JS8's clock to the next slot without waiting a whole period. */
static void step(void) {
    scheduler_work();
    if (tx_status.state == JS8_TX_WAITING)
        js8_set_drift_ms(js8_drift_ms() + tx_status.next_ms - now_wall_ms());
    usleep(1000);
}

static void wait_for_frame(void) {
    expect(f4_is("F4 Stop TX"), "Stop TX while queued");
    while (!playing) step();
    scheduler_work();
    assert(tx_status.state == JS8_TX_KEYING && js8_tx_busy(tx));
    expect(f4_is("F4 Stop TX"), "Stop TX while keying");
}

static void wait_for_idle(void) {
    while (!finished) step();
    finished = false;
    finish_frame = false;
    scheduler_work();
    assert(!playing && !js8_tx_busy(tx) && tx_status.state == JS8_TX_IDLE);
}

static void check_stop(const char *control) {
    expect(js8_tx_stopping(tx), control);
    if (!js8_tx_stopping(tx)) js8_tx_stop(tx); /* clean up a failed case */
    wait_for_idle();
}

static void press_mfk(void) {
    mfk->pressed = true;
    lv_indev_read_timer_cb(mfk->indev_drv.read_timer);
    mfk->pressed = false;
    lv_indev_read_timer_cb(mfk->indev_drv.read_timer);
}

static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels) {
    lv_disp_flush_ready(drv);
}

static void advance_ui(unsigned ms) {
    lv_tick_mono_now += ms;
    lv_timer_handler();
}

static void check_tx_offset(void) {
    buttons_press(4, false); /* Board -> Messages */
    assert(!board_on && !view_stations && !lv_obj_has_flag(table, LV_OBJ_FLAG_HIDDEN));
    rotary_cb(1);
    expect(lv_obj_has_flag(table, LV_OBJ_FLAG_HIDDEN) && lv_obj_is_visible(finder) && lv_obj_is_visible(tx_bar),
           "turning the knob uncovers the waterfall and keeps the TX line");
    expect(params.js8_tx_freq.x == 1501 && ((lv_finder_t *)finder)->value == 1501, "TX band follows the knob");
    advance_ui(750);
    rotary_cb(-1);
    advance_ui(750);
    expect(lv_obj_has_flag(table, LV_OBJ_FLAG_HIDDEN), "second turn extends the time on the waterfall");
    advance_ui(250);
    expect(lv_obj_is_visible(table) && lv_group_get_focused(keyboard_group) == table,
           "messages return with focus a second after the last turn");

    buttons_press(4, false); /* Messages -> Stations */
    rotary_cb(1);
    buttons_press(4, false); /* Stations -> Board during the same turn */
    expect(lv_obj_has_flag(board, LV_OBJ_FLAG_HIDDEN), "changing view leaves the waterfall visible");
    rotary_cb(-1);
    advance_ui(1000);
    expect(!lv_obj_has_flag(board, LV_OBJ_FLAG_HIDDEN) && lv_obj_has_flag(table, LV_OBJ_FLAG_HIDDEN),
           "only the newly selected view returns");
    rotary_cb(1);
    expect(lv_obj_has_flag(board, LV_OBJ_FLAG_HIDDEN), "the board steps aside too");
    advance_ui(1000);
    set_tx_offset(1500);
    expect(lv_obj_is_visible(board), "an offset change without the knob leaves the board visible");
}

static void check_info(void) {
    assert(js8_file_write(JS8_TEXTS_PATH, "INFO=OLD\n"));
    load_texts();
    assert(!strcmp(info_text, "OLD"));

    /* A web save followed by Send before the next one-second tick. */
    assert(js8_file_write(JS8_TEXTS_PATH, "INFO=NEW\n"));
    assert(js8_window_remote(REMOTE_JS8_SEND, 0, "K1ABC INFO <MYINFO>"));
    expect(!strcmp(last_tx_text, "K1ABC INFO NEW"), "web Send uses the edited INFO");
    js8_tx_stop(tx);
    wait_for_idle();

    /* A same-size edit with indistinguishable file metadata. */
    hb_tick();
    struct stat st;
    assert(stat(JS8_TEXTS_PATH, &st) == 0);
    FILE *f = fopen(JS8_TEXTS_PATH, "w");
    assert(f && fputs("INFO=NOW\n", f) >= 0 && !fclose(f));
    assert(!utimensat(AT_FDCWD, JS8_TEXTS_PATH, (struct timespec[]){st.st_atim, st.st_mtim}, 0));
    hb_tick();
    expect(!strcmp(info_text, "NOW"), "same-size INFO edit while JS8 stays open");

    assert(js8_file_write(JS8_TEXTS_PATH, "INFO=RIG <MYCALL>\n"));
    js8_rx_msg_t question = {.from = "K1ABC", .to = "N0CALL", .to_me = true, .text = "K1ABC: N0CALL INFO?"};
    handle_incoming(&question);
    expect(!strcmp(offer.text, "K1ABC INFO RIG N0CALL"), "INFO? uses the latest edit with macros filled");
}

static void check_custom_cq(void) {
    assert(js8_window_remote(REMOTE_JS8_SEND, 0, "<MYCALL> CQ CQ CQ DX FN42"));
    expect(!strcmp(tx_preview, "N0CALL: CQ CQ CQ DX FN42"), "web Send preserves the custom CQ after macro expansion");
    js8_tx_stop(tx);
    wait_for_idle();
}

int __wrap_main(void) {
    gui_wake_init();
    scheduler_init();
    lv_init();
    event_init();
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t display;
    static lv_color_t pixels[800 * 8];
    lv_disp_draw_buf_init(&draw, pixels, NULL, 800 * 8);
    lv_disp_drv_init(&display);
    display.draw_buf = &draw;
    display.flush_cb = flush;
    display.hor_res = 800;
    display.ver_res = 480;
    lv_disp_drv_register(&display);
    keyboard_group = lv_group_create();
    mfk = encoder_init("/dev/null");
    assert(mfk && database_init());
    cfg_api_init(NULL);
    styles_load("RF.Guru");
    msg_init(lv_scr_act());
    buttons_init(lv_scr_act());
    dialog.obj = lv_scr_act();
    dialog.run = true;
    strcpy(params.callsign.x, "N0CALL");
    params.js8_tx_freq.x = 1500;
    stations = js8_stations_create();
    qsos = js8_qsos_create();
    autop = js8_auto_create();
    filter_low = 200;
    filter_high = 3000;
    build_waterfall();
    build_tx_bar();
    build_list();
    build_board();
    rebuild_rows();
    js8_tx_cb_t hooks = {.play = play, .on_status = on_tx_status, .on_done = done};
    tx = js8_tx_create(AUDIO_PLAY_RATE, TX_PLAYER_AUDIO_HZ, &hooks);
    assert(tx);

    buttons_load_page(&page_2);
    check_tx_offset();
    assert(f4_is("F4 Send..."));
    buttons_press(3, false);
    assert(composing);
    textarea_window_set("CQ CQ CQ");
    uint32_t enter = LV_KEY_ENTER;
    lv_event_send(textarea_window_text(), LV_EVENT_KEY, &enter);
    assert(!composing && js8_tx_busy(tx));
    wait_for_frame();
    buttons_press(3, false);
    check_stop("F4 stops TX");
    expect(!composing, "F4 did not reopen the composer");
    if (composing) compose_close();
    expect(f4_is("F4 Send..."), "Send returns after stop");

    js8_rx_msg_t heard = {.from = "K1ABC", .text = "CQ", .freq_hz = 1300};
    js8_stations_add(stations, &heard, params.callsign.x, now_wall_ms());
    board_update();
    assert(board_n == 1);
    assert(tx_queue("CQ CQ CQ"));
    wait_for_frame();
    buttons_press(0, true); /* back to page 1 */
    expect(f4_is("F4 Stop TX"), "Stop TX follows a page change");
    press_mfk();
    check_stop("MFK stops TX on the board");
    expect(!conv_root && f4_is("F4 Chat"), "stop leaves the board in place and restores Chat");

    press_mfk();
    assert(conv_root && f4_is("F4 Write...")); /* idle press still opens chat */
    conv_opened_ms = now_mono_ms() - 500;
    assert(tx_queue("K1ABC HELLO"));
    wait_for_frame();
    press_mfk();
    check_stop("MFK stops TX in chat");
    expect(!query_list && f4_is("F4 Write..."), "no Query on release, Write returns");

    conv_close();
    buttons_load_page(&page_2);
    assert(tx_queue("K1ABC SNR?"));
    wait_for_frame();
    buttons_press(0, false);
    expect(f4_is("F4 Stop TX"), "Stop TX on page 3");
    buttons_press(0, false);
    expect(f4_is("F4 Stop TX"), "Stop TX on page 4");
    finish_frame = true;
    wait_for_idle();
    expect(page_4.items[3] == NULL && page_3.items[3] == &btn_ext_tune, "restore pages 3 and 4");
    buttons_load_page(&page_2);
    expect(f4_is("F4 Send..."), "Send returns after normal completion");
    check_info();
    check_custom_cq();
    tx_stop_all();
    printf("JS8 stop: %d failures\n", failures);
    return failures != 0;
}
