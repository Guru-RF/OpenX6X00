// SPDX-License-Identifier: LGPL-2.1-or-later
/* FT8 focus across view changes, editor return and dialog close/open (#447).
 * The decoder's input here is synthetic CQ rows. Only its UI job runs. */
#include "ft8_window.c"
#include "front_keys.h"
#include "gui_wake.h"
#include "lv_tick_mono.h"
#include "params/db.h"

#include <assert.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>

void fixture_screen(void);

/* The omitted main-screen widgets, saved radio state and physical interfaces.
 * A request to key the radio fails the test. No DSP or socket service starts. */
void __wrap_panel_update_visibility(bool clear) {}
void __wrap_radio_set_digi_cap(bool on) {}
void __wrap_mem_save(uint16_t id) {}
void __wrap_mem_load(uint16_t id) {}
void __wrap_knobs_display(bool on) {}
void __wrap_main_screen_lock_mode(bool on) {}
void __wrap_main_screen_lock_freq(bool on) {}
void __wrap_ft8_udp_init(void) {}
void __wrap_radio_set_modem(bool tx) { assert(!tx); }
bool __wrap_radio_set_ptt(bool tx) { assert(!tx); return true; }
void __wrap_radio_set_pwr(float power) {}
float __wrap_tx_player_base_gain_offset(void) { return 0; }
audio_worker_t *__wrap_audio_worker_create(int rate, ftx_protocol_t protocol, int32_t lo, int32_t hi,
                                           const audio_worker_cb_t *callbacks) { return NULL; }

static int vol_fd, mfk_fd, keys_fd;
static int failures, spectrum_keys;
static const char *scenario;

static void expect(bool ok, const char *meaning) {
    if (!ok) {
        fprintf(stderr, "FAIL %s: %s\n", scenario, meaning);
        failures++;
    }
}

static void step(void) {
    lv_tick_mono_now += 20;
    event_obj_check();
    scheduler_work();
    lv_timer_handler();
}

static int fifo(const char *name) {
    assert(mkfifo(name, 0600) == 0);
    int fd = open(name, O_RDWR | O_NONBLOCK);
    assert(fd >= 0);
    return fd;
}

static void input(int fd, uint16_t type, uint16_t code, int value) {
    struct input_event packet[] = {{.type = type, .code = code, .value = value}, {.type = EV_SYN, .code = SYN_REPORT}};
    int pending;
    assert(write(fd, packet, sizeof(packet)) == sizeof(packet));
    assert(gui_wake_wait(0) == WAKE_INPUT);
    gui_wake_read_input();
    step();
    /* MFK press deliberately ends a keypad read before its SYN_REPORT. */
    step();
    assert(ioctl(fd, FIONREAD, &pending) == 0 && pending == 0);
}

static void key(int code) {
    input(keys_fd, EV_KEY, code, 1);
    /* Give the independent encoder indev a read with the button still down. */
    step();
    input(keys_fd, EV_KEY, code, 0);
}

static void volume(int change) {
    int before = param_i_get(cfg_volume);
    input(vol_fd, EV_REL, REL_Y, -change);
    expect(param_i_get(cfg_volume) == before + change, "VOL applied its exact delta");
}

static void turn(int detents) {
    input(mfk_fd, EV_REL, REL_Z, -detents);
}

static void expect_list_focus(void) {
    expect(lv_group_get_focused(keyboard_group) == table_view_obj(), "FT8 list owns knob input");
    expect(lv_group_get_editing(keyboard_group), "MFK in edit mode");
    expect(!main_screen_has_keys(), "main screen inactive");
}

static int traffic_row(void) {
    uint16_t row, col;
    lv_table_get_selected_cell(table_view_obj(), &row, &col);
    return row;
}

static void station(const char *call, int snr) {
    cell_data_t cq = {.cell_type = CELL_RX_CQ, .flag = -1};
    snprintf(cq.meta.call_de, sizeof(cq.meta.call_de), "%s", call);
    snprintf(cq.text, sizeof(cq.text), "12:00:00 CQ %s AA00", call);
    cq.meta.local_snr = snr;
    assert(row_post(&cq));
    step();
}

static bool selected(const char *call) {
    return board_sel >= 0 && board_sel < board_n && !strcmp(board_st[board_sel]->cd.meta.call_de, call);
}

static void open_ft8(void) {
    main_screen_start_app(ACTION_APP_FT8);
    assert(dialog_type_is_run(dialog_ft8) && buttons_get_cur_page() == &page_1);
    tx_call_off();
    assert(!param_i_get(cfg_ft8_auto) && !subject_i_get(cq_enabled));
}

static void close_ft8(void) {
    assert(!sending && !subject_i_get(tx_enabled) && !tx_msg.msg[0]);
    key(BTN_TRIGGER_HAPPY1); /* GEN */
    for (int i = 0; i < 7; i++) step(); /* delayed spectrum focus */
    assert(!dialog_is_run() && main_screen_has_keys());
}

static void traffic(void) {
    assert(!board_on);
    expect_list_focus();
    station("T0AAA", 1);
    station("T0BBB", 2);
    station("T0CCC", 3);
    turn(-4); /* reach the top regardless of the initial cursor */
    expect(traffic_row() == 0, "Traffic stops at its first row");
    turn(2);
    expect(traffic_row() == 2, "two clockwise detents advance two rows");
    turn(-1);
    expect(traffic_row() == 1, "one reverse detent returns one row");
    volume(2);
    volume(-1);
}

static void reopen_tiles(void) {
    scenario = "reopened Tiles";
    open_ft8();
    assert(board_on && board_n == 0);
    expect_list_focus();
    volume(-2);
    turn(2);
    key(BTN_TRIGGER_HAPPY27); /* no station: MFK has nothing to choose */
    expect(board_sel == -1 && buttons_get_cur_page() == &page_1, "empty Tiles stays on the page");
    station("T0AAA", 3);
    station("T0BBB", 2);
    station("T0CCC", 1);
    int row = traffic_row();
    turn(1);
    expect(selected("T0AAA"), "first turn selects the first heard tile");
    turn(-1);
    expect(selected("T0CCC"), "reverse wraps to the last tile");
    turn(2);
    expect(selected("T0BBB"), "two forward detents wrap to the middle tile");
    expect(traffic_row() == row, "tile navigation leaves the Traffic cursor alone");

    /* Refresh only AAA before the heard-station TTL. BBB and CCC then expire. */
    lv_tick_mono_now += FT8_HEARD_KEEP_MS - 1000;
    station("T0AAA", 3);
    lv_tick_mono_now += 2000;
    step();
    assert(board_n == 1 && board_sel == -1);
    key(BTN_TRIGGER_HAPPY27);
    expect(selected("T0AAA"), "first press after expiry selects the remaining station");
    expect(!subject_i_get(tx_enabled) && !tx_msg.msg[0], "no reply queued for the vanished station");
    key(BTN_TRIGGER_HAPPY20); /* View */
    assert(!board_on);
    expect_list_focus();
    close_ft8();
}

static void editor(void) {
    scenario = "before Tiles editor";
    open_ft8(); /* new visit in Traffic, independent of the Tiles reopen */
    traffic();
    key(BTN_TRIGGER_HAPPY20);
    assert(board_on);
    expect_list_focus();
    turn(2); /* CCC then BBB */
    assert(selected("T0BBB"));
    /* Preserve selection by station when a new decode changes tile order. */
    station("T0AAA", 10);
    expect(selected("T0BBB"), "selection follows the station after reordering");

    for (int i = 0; i < 3; i++) key(BTN_TRIGGER_HAPPY13);
    assert(buttons_get_cur_page() == &page_4 && page_4.items[1] == &button_cq_mod);
    key(BTN_TRIGGER_HAPPY14); /* CQ Modifier text editor */
    lv_obj_t *kbd = lv_group_get_focused(keyboard_group);
    assert(kb_open && kbd && lv_obj_check_type(kbd, &lv_keyboard_class));
    uint16_t button = lv_keyboard_get_selected_btn(kbd);
    turn(1);
    expect(lv_keyboard_get_selected_btn(kbd) != button && selected("T0BBB"), "only the keyboard cursor moves");
    volume(1);
    lv_event_send(kbd, LV_EVENT_CANCEL, NULL);
    assert(!kb_open);
    for (int i = 0; i < 2; i++) key(BTN_TRIGGER_HAPPY13);
    assert(buttons_get_cur_page() == &page_1 && board_on);

    scenario = "cancelled Tiles editor";
    expect_list_focus();
    expect(selected("T0BBB"), "cancel preserves the selected station");
    volume(2);
    turn(-1);
    expect(selected("T0CCC"), "MFK resumes from the preserved selection");
    key(BTN_TRIGGER_HAPPY20);
    assert(!board_on);
    expect_list_focus();
    close_ft8();
}

/* The page keys can open the CQ editor while the frequency picker is still underneath. */
static void editor_over_picker(void) {
    scenario = "cancel over frequency picker";
    open_ft8();
    key(BTN_TRIGGER_HAPPY20);
    key(BTN_TRIGGER_HAPPY13);
    key(BTN_TRIGGER_HAPPY13);
    assert(board_on && buttons_get_cur_page() == &page_3);
    key(BTN_TRIGGER_HAPPY15); /* Freq */
    assert(freq_list && lv_obj_get_parent(lv_group_get_focused(keyboard_group)) == freq_list);
    key(BTN_TRIGGER_HAPPY13);
    assert(buttons_get_cur_page() == &page_4);
    key(BTN_TRIGGER_HAPPY14);
    lv_obj_t *kbd = lv_group_get_focused(keyboard_group);
    assert(kb_open && kbd && lv_obj_check_type(kbd, &lv_keyboard_class));
    lv_event_send(kbd, LV_EVENT_CANCEL, NULL);
    assert(!kb_open && freq_list);
    lv_obj_t *before = lv_group_get_focused(keyboard_group);
    expect(before && lv_obj_get_parent(before) == freq_list, "picker retains input after editor closes");
    turn(-1);
    lv_obj_t *after = lv_group_get_focused(keyboard_group);
    if (after == before) {
        turn(1); /* before may be the first preset */
        after = lv_group_get_focused(keyboard_group);
    }
    expect(after && after != before && lv_obj_get_parent(after) == freq_list, "MFK moves between presets");
    close_ft8();
}

static void count_spectrum_key(lv_event_t *event) { spectrum_keys++; }
static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels) { lv_disp_flush_ready(drv); }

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
    lv_group_set_wrap(keyboard_group, false);
    assert(database_init());
    cfg_api_init(NULL);
    param_i_set(cfg_ft8_auto, 0);
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT8);
    param_i_set(cfg_volume, 30);
    styles_load("RF.Guru");
    vol_fd = fifo("vol");
    mfk_fd = fifo("mfk");
    keys_fd = fifo("keys");
    vol = rotary_init("vol");
    mfk = encoder_init("mfk");
    keypad_t *pad = keypad_init("keys");
    assert(vol && mfk && pad);
    vol->left[VOL_STATE_EDIT] = KEY_VOL_LEFT_EDIT;
    vol->right[VOL_STATE_EDIT] = KEY_VOL_RIGHT_EDIT;
    vol->state = VOL_STATE_EDIT;
    gui_wake_add_fd(vol->fd);
    gui_wake_add_fd(mfk->fd);
    gui_wake_add_fd(pad->fd);
    fixture_screen();
    for (int i = 0; i < 7; i++) step();
    assert(main_screen_has_keys());
    lv_obj_add_event_cb(lv_group_get_focused(keyboard_group), count_spectrum_key, LV_EVENT_KEY, NULL);

    scenario = "fresh Traffic";
    open_ft8();
    traffic();
    key(BTN_TRIGGER_HAPPY20);
    assert(board_on);
    close_ft8();
    reopen_tiles();
    editor();
    editor_over_picker();

    scenario = "main screen after close";
    expect(spectrum_keys == 0, "no FT8 turns delivered to main screen");
    input(vol_fd, EV_REL, REL_Y, -1);
    turn(1);
    expect(spectrum_keys == 2, "both turns reach the restored spectrum");
    printf("FT8 focus regression: %d failed expectations\n", failures);
    return failures != 0;
}
