// SPDX-License-Identifier: LGPL-2.1-or-later
/* FT8 focus, digital display, logging and browser commands. Inject synthetic
 * decodes and route the real FT8 waveform to a stub in place of the player. */
#include "ft8_window.c"
#include "front_keys.h"
#include "key_bindings.h"
#include "settings_window.h"
#include "dialog_channels.h"
#include "gui_wake.h"
#include "lv_tick_mono.h"
#include "params/db.h"

#include <assert.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sqlite3.h>
#include "cfg/settings_manager_api.h"

static int simulated_tx;
static time_t simulated_time;
static int mono_elapsed;
static bool expire_in_player;
static bool trip_swr;
static bool refuse_tx;
void fixture_swr_trip(void);
bool __wrap_tx_player_stream(tx_fill_fn_t fill, void *data, int32_t hz, float gain, tx_abort_fn_t abort, void *ctx) {
    int16_t block[256];
    if (refuse_tx) return false;
    assert(!abort(ctx) && fill(block, 256, data) == 256);
    if (expire_in_player) {
        mono_elapsed += 300;
        assert(abort(ctx));
        return false;
    }
    simulated_tx++;
    if (trip_swr) {
        fixture_swr_trip();
        return false;
    }
    return true;
}

bool __wrap_dialog_field_day_log(const qso_log_record_t *r) {
    field_qso_t q = adif_field_qso(r);
    field_station_t st = {0};
    return field_log_add("day.adi", &q, &st);
}

void fixture_screen(void);
void fixture_turn_dial(int diff);
bool fixture_fixed_keys(void);

/* The omitted main-screen widgets, saved radio state and physical interfaces.
 * A request to key the radio fails the test. No DSP or socket service starts. */
void __wrap_panel_update_visibility(bool clear) {}
void __wrap_mem_save(uint16_t id) {}
void __wrap_mem_load(uint16_t id) {}
void __wrap_main_screen_lock_mode(bool on) {}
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

enum {
    FT_PAGE = BTN_TRIGGER_HAPPY13,    /* F1 on every page */
    FT_AA_CQ = BTN_TRIGGER_HAPPY14,   /* F2 on page 1 */
    FT_TX_CQ = BTN_TRIGGER_HAPPY15,   /* F3 on page 1 */
    FT_TX_CALL = BTN_TRIGGER_HAPPY20, /* F5 on page 1 */
    FT_VIEW = BTN_TRIGGER_HAPPY14,    /* F2 on page 5 */
};

static void hold_key(int code) {
    input(keys_fd, EV_KEY, code, 1);
    lv_tick_mono_now += 1500;
    step();
    input(keys_fd, EV_KEY, code, 0);
}

static void view_page(void) {
    assert(buttons_get_cur_page() == &page_1);
    hold_key(FT_PAGE);
    assert(buttons_get_cur_page() == &page_5);
}

static void press_view(void) {
    view_page();
    key(FT_VIEW);
    key(FT_PAGE);
    assert(buttons_get_cur_page() == &page_1);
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
    assert(page_1.items[0] == &button_page_1 && page_1.items[1] == &button_aa_cq &&
           page_1.items[2] == &button_tx_cq && page_1.items[3] == &button_show && page_1.items[4] == &button_tx_call);
    assert(page_5.items[0] == &button_page_5 && page_5.items[1] == &button_view &&
           page_5.items[2] == &button_foryou && page_5.items[3] == &button_cq_rows && page_5.items[4] == &button_limit);
    assert(cq_run == CQ_IDLE && !button_aa_cq.mark && !button_tx_cq.mark);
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

static void contact(void) {
    scenario = "FT8 contact";
    strcpy(params.callsign.x, "ON6URE");
    open_ft8();
    cparam_i_set(cfg_fg_freq, 21074000);
    cfg_pwr_set(2.5f);
    set_tx_freq(1235);
    param_i_set(cfg_ft8_hold_freq, 1);
    cell_data_t row = {.cell_type = CELL_RX_TO_ME, .meta = {.call_de = "W1AW", .to_me = true,
        .type = FTX_MSG_TYPE_REPORT, .local_snr = -6, .remote_snr = -9, .freq_hz = 1700}};
    assert(ft8_window_remote(FT8_RC_REPLY, 0, &row));
    slot_info_t slot = {.odd = true};
    simulated_time = 1767395146;
    assert(transmit(&slot, 1, true) && simulated_tx == 1);
    /* The operator has moved the cursor and changed power before the RR73 arrives. */
    set_tx_freq(1800);
    cfg_pwr_set(4);
    simulated_time += 33;
    expect(!transmit(&slot, 4, true) && simulated_tx == 1, "too late to repeat report");
    simulated_time = 0;
    slot.odd = false;
    add_rx_text(-7, "ON6URE W1AW RR73", &slot, 1700, 0);
    step();
    expect(cparam_i_get(cfg_fg_freq) == 21074000, "dial unchanged");
    const char *logs[] = {"ft_log.adi", "day.adi"};
    for (int i = 0; i < 2; i++) {
        char buf[2048] = {0};
        FILE *f = fopen(logs[i], "r");
        assert(f && fread(buf, 1, sizeof(buf)-1, f));
        fclose(f);
        expect(strstr(buf, "<TX_PWR:3>2.5") != NULL, "fractional report power in ADIF");
        expect(strstr(buf, "<BAND:3>15m <FREQ:9>21.075235") != NULL, "TX offset in ADIF to 1 Hz");
    }
    sqlite3 *db;
    sqlite3_stmt *st;
    assert(sqlite3_open("qso_log.db", &db) == SQLITE_OK);
    expect(sqlite3_prepare_v2(db, "SELECT freq, tx_pwr FROM qso_log WHERE remote_callsign='W1AW'", -1, &st, NULL)
           == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW && sqlite3_column_double(st, 0) == 21.075235 &&
           sqlite3_column_double(st, 1) == 2.5, "TX frequency and power in SQLite");
    sqlite3_finalize(st);
    sqlite3_close(db);
    param_i_set(cfg_band_tx_shift, 2000);
    param_i_set(cfg_band_split, 1);
    assert(radio_tx_freq() != cparam_i_get(cfg_fg_freq));
    expect(tx_settings().freq_hz == radio_tx_freq() + 1800, "use the sending VFO in split");
    param_i_set(cfg_band_split, 0);
    param_i_set(cfg_band_tx_shift, 0);
    ft8_window_remote(FT8_RC_STOP, 0, NULL);
    close_ft8();
}

int __real_clock_gettime(clockid_t id, struct timespec *now);
int __wrap_clock_gettime(clockid_t id, struct timespec *now) {
    if (simulated_time && id == CLOCK_REALTIME) {
        *now = (struct timespec){.tv_sec = simulated_time};
        return 0;
    }
    int rc = __real_clock_gettime(id, now);
    if (id == CLOCK_MONOTONIC) now->tv_sec += mono_elapsed;
    return rc;
}

bool fixture_wspr(time_t start);
bool fixture_cluster(void);
bool fixture_wefax(void);

static void check_display(void) {
    scenario = "clock and newest row";
    setenv("TZ", "EST5", 1);
    tzset();
    params.clock_12h.x = true;
    param_i_set(cfg_ft8_foryou, 1);
    simulated_time = 1767395132;   /* 23:05:32 UTC */
    open_ft8();
    slot_info_t slot = {0};
    /* Opening in an even slot, the worker can decode before its first slot change. */
    add_rx_text(-7, "CQ DL1ABC JO01", &slot, 1200, 0);
    step();
    expect(!strcmp(lv_table_get_cell_value(table_view_obj(), 0, 0), "6:05:30 PM"), "first partial slot");
    table_view_reset();
    on_tick(&slot, true, 2, NULL);
    step();
    lv_obj_t *list = table_view_obj();
    lv_obj_t *pin = lv_obj_get_child(dialog.obj, lv_obj_get_index(list) + 1);
    assert(lv_obj_check_type(pin, &lv_table_class));
    expect(strstr(lv_table_get_cell_value(list, 0, 0), "6:05:30 PM") != NULL, "RX slot follows clock");
    add_rx_text(-7, "ON6URE G4ABC JO01", &slot, 1200, 0);
    step();
    expect(!strcmp(lv_table_get_cell_value(list, 0, 0), "6:05:30 PM"), "slot separator follows clock");
    expect(!strcmp(lv_table_get_cell_value(list, 1, 0), "ON6URE G4ABC JO01"), "decode intact");
    expect(!strcmp(lv_table_get_cell_value(pin, 0, 0), "6:05:30 PM ON6URE G4ABC JO01"), "For you follows clock");
    expect(fixture_wspr(simulated_time), "WSPR time");
    expect(fixture_cluster(), "DX cluster time");
    expect(fixture_wefax(), "received chart time");
    setenv("TZ", "JST-9", 1);
    tzset();
    params.clock_12h.x = false;
    simulated_time += 15;
    add_tx_row("G4ABC ON6URE -07");
    step();
    expect(!strcmp(lv_table_get_cell_value(list, 2, 0), "08:05:45"), "TX across local midnight");
    simulated_time = 0;
    setenv("TZ", "UTC0", 1);
    tzset();
    params.clock_12h.x = false;
    for (int i = 0; i < 20; i++) station("T0AAA", 1);
    turn(-7);
    int before = traffic_row();
    station("T0BBB", 2);
    expect(traffic_row() == before, "scrolled-back list stays put");
    view_page();
    hold_key(FT_VIEW);
    expect(lv_obj_get_scroll_bottom(list) <= 1, "newest row visible");
    expect(!board_on && traffic_row() + 1 == lv_table_get_row_cnt(list), "hold View jumps to newest");
    station("T0CCC", 3);
    expect(traffic_row() + 1 == lv_table_get_row_cnt(list), "new decodes followed after jump");
    close_ft8();
}

bool fixture_command(const char *command, const char *arg);
void fixture_status(char *buf, size_t size);
uint32_t fixture_last_id(void);

static void bands(void) {
    scenario = "browser presets";
    open_ft8();
    station("DL1ABC", -4);
    char id[16];
    snprintf(id, sizeof(id), "%u", fixture_last_id());
    int dial = cparam_i_get(cfg_fg_freq);
    lv_event_send(dialog.obj, EVENT_BAND_UP, NULL);
    int up = cparam_i_get(cfg_fg_freq);
    assert(up != dial);
    lv_event_send(dialog.obj, EVENT_BAND_DOWN, NULL);
    assert(cparam_i_get(cfg_fg_freq) == dial);
    expect(!fixture_command("reply", id), "old band reply expired");
    step();
    ft8_window_remote(FT8_RC_STOP, 0, NULL);
    expect(fixture_command("bandup", NULL), "browser band up accepted");
    step();
    expect(cparam_i_get(cfg_fg_freq) == up, "same preset as band key");
    sending = true;
    fixture_command("banddown", NULL);
    step();
    expect(cparam_i_get(cfg_fg_freq) == up, "no band change while sending");
    sending = false;
    expect(fixture_command("banddown", NULL), "browser band down accepted");
    step();
    expect(cparam_i_get(cfg_fg_freq) == dial, "back to original preset");
    close_ft8();
}

static void replies(void) {
    scenario = "browser reply timing and Auto";
    open_ft8();
    slot_info_t rx = {0}, tx = {.odd = true};
    simulated_time = 1767395130;
    on_tick(&rx, true, 0, NULL);
    add_rx_text(-7, "CQ DL1ABC JO01", &rx, 1200, 0);
    step();
    char id[16];
    snprintf(id, sizeof(id), "%u", fixture_last_id());
    simulated_time += 17;   /* 2 s into the opposite slot, inside the waveform player's budget */
    assert(fixture_command("reply", id));
    step();
    ft8_status_t status;
    ft8_window_status(&status);
    expect(status.tx && status.in_ms == 0, "eligible reply due now");
    int before = simulated_tx;
    expect(!transmit(&rx, 2, false), "never in the caller's slot");
    expect(transmit(&tx, 2, false) && simulated_tx == before + 1, "reply reaches player this slot");
    simulated_time += 2;
    expect(!transmit(&tx, 4, false), "late reply waits");
    ft8_window_status(&status);
    expect(status.in_ms == 26000, "late countdown to next correct parity");
    assert(fixture_command("reply", id));
    step();
    expect(!transmit(&tx, 4, false) && simulated_tx == before + 1, "late first attempt cannot reach player");
    ft8_window_status(&status);
    expect(status.in_ms == 26000, "late first attempt remains queued");

    assert(fixture_command("auto", NULL));
    step();
    simulated_time += 11;
    on_tick(&rx, true, 0, NULL);
    add_rx_text(-8, "ON6URE DL1ABC -12", &rx, 1200, 0);
    step();
    snprintf(id, sizeof(id), "%u", fixture_last_id());
    assert(strstr(tx_msg.msg, " R-08"));
    simulated_time += 16;
    assert(transmit(&tx, 1, true));
    simulated_time += 14;
    on_tick(&rx, true, 0, NULL);
    add_rx_text(-9, "ON6URE DL1ABC RR73", &rx, 1200, 0);
    assert(strstr(tx_msg.msg, " 73"));
    /* Tablet still shows the previous report when Auto has already decoded RR73. */
    fixture_command("reply", id);
    step();
    expect(strstr(tx_msg.msg, " 73") && tx_msg.repeats == 1, "stale tap cannot restore repeated R-report");
    simulated_time = 0;
    ft8_window_remote(FT8_RC_AUTO, 0, NULL);
    ft8_window_remote(FT8_RC_STOP, 0, NULL);
    close_ft8();
}

/* One receive slot, then our slot. Run the real encoder and player up to the
 * stub, including the slot boundaries at which the next message is chosen. */
static void send_even_slot(const char *message) {
    slot_info_t rx = {.odd = true}, tx = {0};
    int before = simulated_tx;
    on_slot_end(&rx, NULL);
    expect(!strcmp(tx_msg.msg, message), message);
    expect(!transmit(&rx, 1, true), "never in the caller's slot");
    expect(transmit(&tx, 1, true) && simulated_tx == before + 1, "message reaches player");
    on_slot_end(&tx, NULL);
    simulated_time += cur_proto() == FTX_PROTOCOL_FT8 ? 30 : 15;
    step();
}

/* Check what LVGL actually draws on the RF.Guru theme, including when a
 * different page has just used the same physical key. */
static lv_color_t button_bg(int index) {
    lv_obj_t *screen = lv_scr_act();
    lv_obj_update_layout(screen);
    for (int i = 0; i < lv_obj_get_child_cnt(screen); i++) {
        lv_obj_t *obj = lv_obj_get_child(screen, i);
        if (lv_obj_get_x(obj) == index * BTN_WIDTH + BTN_INSET &&
            lv_obj_get_y(obj) == BOARD_DISP_H - BTN_HEIGHT + BTN_INSET)
            return lv_obj_get_style_bg_color(obj, LV_PART_MAIN);
    }
    assert(false);
    return TC(btn);
}

static int traffic_count(const char *text) {
    lv_obj_t *list = table_view_obj();
    int count = 0;
    for (int i = 0; i < lv_table_get_row_cnt(list); i++)
        if (!strcmp(lv_table_get_cell_value(list, i, 0), text)) count++;
    return count;
}

static void browser_cq(int mode) {
    scenario = mode == FTX_PROTOCOL_FT8 ? "FT8 browser CQ" : "FT4 browser CQ";
    strcpy(params.callsign.x, "ON6URE");
    strcpy(params.qth.x, "jo21cv");
    param_i_set(cfg_ft8_protocol, mode);
    ftx_worker_init(12000, mode);
    open_ft8();
    set_retries(3);
    simulated_time = 1767395160;
    char line[512];
    slot_info_t rx = {.odd = true};

    assert(!fixture_command("cqrun", "0"));
    assert(fixture_command("cq", NULL));
    step();
    fixture_status(line, sizeof(line));
    expect(strstr(line, "\"cqrun\":0") && tx_msg.repeats == 1, "ordinary CQ queues one send");
    assert(fixture_command("cqrun", NULL));
    step();
    expect(cq_run == CQ_IDLE && tx_msg.repeats == 1, "a stale repeat request cannot upgrade one CQ");
    simulated_time++;
    send_even_slot("CQ ON6URE JO21");
    on_slot_end(&rx, NULL);
    expect(!tx_msg.msg[0] && !subject_i_get(cq_enabled), "no second CQ");

    simulated_time--;
    assert(fixture_command("cqrun", NULL));
    step();
    fixture_status(line, sizeof(line));
    expect(strstr(line, "\"cqrun\":1") && cq_run == CQ_REPEAT && tx_msg.repeats == -1 &&
           button_tx_cq.mark && !auto_active(), "browser starts the same repeat as holding F3");
    simulated_time++;
    for (int i = 0; i < 4; i++) send_even_slot("CQ ON6URE JO21");
    assert(fixture_command("stop", NULL));
    step();
    on_slot_end(&rx, NULL);
    fixture_status(line, sizeof(line));
    expect(strstr(line, "\"cqrun\":0") && !subject_i_get(cq_enabled) &&
           !subject_i_get(tx_enabled) && !tx_msg.msg[0], "Stop disarms and stays stopped");
    assert(fixture_command("gatherer", "1"));
    assert(fixture_command("cqrun", NULL));
    step();
    expect(gatherer == GATHER_READY && !subject_i_get(tx_enabled), "repeat cannot start Gatherer");
    assert(fixture_command("gatherer", "0"));
    step();
    key(FT_TX_CQ);
    expect(cq_run == CQ_IDLE && tx_msg.repeats == 1, "tapping F3 still queues one CQ");
    tx_stop();
    simulated_time = 0;
    close_ft8();
    ftx_worker_free();
}

static void single_presses(int mode) {
    scenario = mode == FTX_PROTOCOL_FT8 ? "FT8 single presses" : "FT4 single presses";
    param_i_set(cfg_ft8_protocol, mode);
    ftx_worker_init(12000, mode);
    open_ft8();
    set_retries(3);
    slot_info_t rx = {.odd = true}, tx = {0};
    simulated_time = 1767395160;
    key(FT_AA_CQ);
    expect(cq_run == CQ_IDLE && !tx_msg.msg[0], "a tap on AA CQ also requires TX Call");
    key(FT_TX_CQ);
    expect(tx_msg.repeats == 1 && button_bg(2).full == TC(btn).full, "tap TX CQ queues only one send");
    simulated_time += 4;
    expect(!transmit(&tx, 4, true) && tx_msg.repeats == 1, "a missed slot does not consume the single CQ");
    on_slot_end(&tx, NULL);
    simulated_time += (mode == FTX_PROTOCOL_FT8 ? 30 : 15) - 3;
    send_even_slot("CQ ON6URE JO21");
    on_slot_end(&rx, NULL);
    expect(!subject_i_get(cq_enabled) && !tx_msg.msg[0] && !transmit(&tx, 1, true),
           "no second CQ even with Retries set to three");

    /* A caller can still answer the single CQ. The contact must not rearm it. */
    auto_cb(NULL);
    simulated_time--;
    key(FT_TX_CQ);
    simulated_time++;
    send_even_slot("CQ ON6URE JO21");
    add_rx_text(-8, "ON6URE G4ABC IO91", &rx, 1200, 0);
    send_even_slot("G4ABC ON6URE -08");
    add_rx_text(-7, "ON6URE G4ABC R-10", &rx, 1200, 0);
    send_even_slot("G4ABC ON6URE RR73");
    on_slot_end(&rx, NULL);
    expect(!tx_msg.msg[0] && !subject_i_get(cq_enabled) && traffic_count("Start QSO with G4ABC") == 1 &&
           traffic_count("End QSO with G4ABC") == 1, "caller gets one pair of lines and no further CQ");
    auto_cb(NULL);

    key(FT_AA_CQ);
    on_slot_end(&tx, NULL);
    expect(!tx_msg.msg[0] && button_bg(1).full == TC(btn).full, "AA CQ waits without the auto colour");
    add_rx_text(-12, "CQ W1AW FN31", &rx, 1100, 0);
    add_rx_text(14, "CQ ON6URE JO21", &rx, 1600, 0);
    add_rx_text(-5, "CQ DL1ABC JO01", &rx, 1300, 0);
    add_rx_text(-5, "CQ K1ABC FN31", &rx, 1500, 0);
    send_even_slot("DL1ABC ON6URE JO21");
    add_rx_text(-9, "ON6URE DL1ABC -12", &rx, 1300, 0);
    send_even_slot("DL1ABC ON6URE R-09");
    add_rx_text(-8, "ON6URE DL1ABC RR73", &rx, 1300, 0);
    send_even_slot("DL1ABC ON6URE 73");
    add_rx_text(16, "CQ W1AW FN31", &rx, 1100, 0);
    on_slot_end(&rx, NULL);
    expect(cq_run == CQ_IDLE && !tx_msg.msg[0] && !param_i_get(cfg_ft8_auto) &&
           traffic_count("Start QSO with DL1ABC") == 1 && traffic_count("End QSO with DL1ABC") == 1,
           "tap AA CQ works the strongest station once, then ignores fresh CQs");

    /* A fresh CQ at timeout cannot replace the one station selected by a tap,
     * even if the GUI hasn't yet processed the end of the contact. */
    key(FT_AA_CQ);
    add_rx_text(-8, "CQ F4ABC JN18", &rx, 1100, 0);
    for (int i = 0; i < 3; i++) send_even_slot("F4ABC ON6URE JO21");
    for (int i = 0; i < 3; i++) {
        add_rx_text(16, "CQ W1AW FN31", &rx, 1100, 0);
        on_slot_end(&rx, NULL);
        on_slot_end(&tx, NULL);
    }
    step();
    expect(cq_run == CQ_IDLE && !tx_msg.msg[0] && !strcmp(last_logged, "DL1ABC") &&
           traffic_count("End QSO with F4ABC") == 1, "no second selection on timeout");
    key(BTN_TRIGGER_HAPPY13);
    add_rx_text(12, "CQ F4ABC JN18", &rx, 1100, 0);
    on_slot_end(&rx, NULL);
    expect(cq_run == CQ_ANSWER_ONCE && !tx_msg.msg[0], "a skipped CQ does not use up a tap");
    add_rx_text(-7, "CQ DL1ABC JO01", &rx, 1300, 0);
    on_slot_end(&rx, NULL);
    expect(!strcmp(tx_msg.msg, "DL1ABC ON6URE JO21"), "completed station remains eligible");
    cell_data_t row = {.cell_type = CELL_RX_CQ, .odd = true, .meta = {.call_de = "F4ABC", .type = FTX_MSG_TYPE_CQ,
                                                                    .local_snr = 12, .freq_hz = 1100}};
    list_pressed(&row);
    expect(cq_run == CQ_IDLE && !strcmp(tx_msg.msg, "F4ABC ON6URE JO21") && tx_msg.repeats == 3,
           "manual row press can still answer the skipped station");
    tx_stop();
    close_ft8();
    open_ft8();
    tx_call_cb(NULL);
    key(BTN_TRIGGER_HAPPY13);
    add_rx_text(12, "CQ F4ABC JN18", &rx, 1100, 0);
    on_slot_end(&rx, NULL);
    expect(!strcmp(tx_msg.msg, "F4ABC ON6URE JO21"), "leaving the app clears skipped calls");
    tx_stop();
    simulated_time = 0;
    close_ft8();
    ftx_worker_free();
}

static void repeat_contacts(int mode) {
    scenario = mode == FTX_PROTOCOL_FT8 ? "FT8 TX CQ repeat" : "FT4 TX CQ repeat";
    param_i_set(cfg_ft8_protocol, mode);
    ftx_worker_init(12000, mode);
    open_ft8();
    set_retries(3);
    simulated_time = 1767395160;
    slot_info_t rx = {.odd = true}, tx = {0};
    strcpy(params.ft8_cq_modifier.x, "DX");
    hold_key(FT_TX_CQ);
    expect(cq_run == CQ_REPEAT && subject_i_get(cq_enabled) && !gather_select(true) &&
           button_tx_cq.mark && strstr(tx_cq_label(), "Stop"), "holding F3 starts repeat alone");
    hold_key(FT_AA_CQ);
    expect(cq_run == CQ_REPEAT && !button_aa_cq.mark, "cannot arm AA CQ over TX CQ");
    key(FT_PAGE);
    expect(buttons_get_cur_page() == &page_2 && button_bg(2).full == TC(btn).full, "no highlight on the next page");
    hold_key(FT_PAGE);
    expect(buttons_get_cur_page() == &page_1 && button_bg(2).full == TC(ok_bg).full &&
           button_bg(1).full == TC(btn).full && TC(ok_bg).full != TC(btn_active).full, "TX CQ has its own colour");
    simulated_time++;
    for (int i = 0; i < 4; i++) {
        add_rx_text(10, "CQ W1AW FN31", &rx, 1100, 0);
        send_even_slot("CQ_DX ON6URE JO21");
    }
    /* Auto off: only pressing the caller advances the exchange. */
    add_rx_text(-11, "ON6URE K1ABC FN31", &rx, 1200, 0);
    expect(!param_i_get(cfg_ft8_auto) && !strcmp(tx_msg.msg, "CQ_DX ON6URE JO21"),
           "TX CQ leaves ordinary Auto alone");
    cell_data_t caller = {.cell_type = CELL_RX_TO_ME, .odd = true,
                          .meta = {.to_me = true, .call_de = "K1ABC", .type = FTX_MSG_TYPE_GRID,
                                   .grid = "FN31", .local_snr = -11, .freq_hz = 1200}};
    list_pressed(&caller);
    send_even_slot("K1ABC ON6URE -11");
    add_rx_text(-12, "ON6URE K1ABC R-04", &rx, 1200, 0);
    caller.meta.type = FTX_MSG_TYPE_R_REPORT;
    caller.meta.remote_snr = -4;
    list_pressed(&caller);
    send_even_slot("K1ABC ON6URE RR73");
    send_even_slot("CQ_DX ON6URE JO21");
    expect(traffic_count("Start QSO with K1ABC") == 1 && traffic_count("End QSO with K1ABC") == 1,
           "pressing each reply keeps the repeat and one pair of lines");

    auto_cb(NULL);
    add_rx_text(-8, "ON6URE M0ABC IO91", &rx, 1250, 0);
    send_even_slot("M0ABC ON6URE -08");
    expect(cq_run == CQ_REPEAT && subject_i_get(cq_enabled) && button_tx_cq.mark, "still on during a contact");
    for (int i = 0; i < 2; i++) {
        add_rx_text(-9, "ON6URE M0ABC R-10", &rx, 1250, 0);
        send_even_slot("M0ABC ON6URE RR73");
    }
    add_rx_text(-9, "ON6URE M0ABC 73", &rx, 1250, 0);
    send_even_slot("CQ_DX ON6URE JO21");
    expect(traffic_count("Start QSO with M0ABC") == 1 && traffic_count("End QSO with M0ABC") == 1 &&
           !strcmp(last_logged, "M0ABC"), "one pair of rows even with a repeated sign-off");
    add_rx_text(-7, "ON6URE DL1ABC JO01", &rx, 1300, 0);
    for (int i = 0; i < 3; i++) send_even_slot("DL1ABC ON6URE -07");
    send_even_slot("CQ_DX ON6URE JO21");
    expect(traffic_count("End QSO with DL1ABC") == 1 && !strcmp(last_logged, "M0ABC"), "resume after timeout");
    auto_cb(NULL);
    key(FT_TX_CQ);
    on_slot_end(&rx, NULL);
    expect(cq_run == CQ_IDLE && !tx_msg.msg[0] && !subject_i_get(cq_enabled) &&
           button_bg(2).full == TC(btn).full && !transmit(&tx, 1, true), "single press ends repeat");
    hold_key(FT_TX_CQ);
    key(FT_TX_CALL);
    on_slot_end(&rx, NULL);
    expect(cq_run == CQ_IDLE && !button_tx_cq.mark && !tx_msg.msg[0], "TX Call off cancels repeat");
    simulated_time--;
    hold_key(FT_TX_CQ);
    simulated_time++;
    trip_swr = true;
    assert(transmit(&tx, 1, true));
    trip_swr = false;
    step();
    on_slot_end(&rx, NULL);
    expect(cq_run == CQ_IDLE && !button_tx_cq.mark && !tx_msg.msg[0] &&
           !subject_i_get(tx_enabled) && !subject_i_get(cq_enabled), "high SWR ends repeating TX CQ");
    params.ft8_cq_modifier.x[0] = '\0';
    simulated_time = 0;
    close_ft8();
    ftx_worker_free();
}

static void auto_answer_contacts(int mode) {
    scenario = mode == FTX_PROTOCOL_FT8 ? "FT8 Auto Answer" : "FT4 Auto Answer";
    strcpy(params.callsign.x, "ON6URE");
    strcpy(params.qth.x, "jo21cv");
    param_i_set(cfg_ft8_protocol, mode);
    param_i_set(cfg_ft8_hold_freq, 0);
    ftx_worker_init(12000, mode);
    open_ft8();
    set_retries(3);
    slot_info_t odd = {.odd = true}, even = {0};
    simulated_time = 1767395161; /* one second into an even slot */
    hold_key(FT_AA_CQ);
    expect(cq_run == CQ_IDLE && !subject_i_get(tx_enabled), "cannot arm with TX Call off");
    key(FT_TX_CALL);
    add_rx_text(8, "CQ W1AW FN31", &odd, 1100, 0);
    on_slot_end(&odd, NULL);
    expect(!tx_msg.msg[0] && cq_run == CQ_IDLE, "TX Call alone never selects a CQ");
    hold_key(FT_AA_CQ);
    assert(cq_run == CQ_ANSWER && !subject_i_get(cq_enabled) && !gather_select(true));
    expect(button_aa_cq.mark && strstr(aa_cq_label(), "Stop") && button_bg(1).full == TC(btn_active).full &&
           button_bg(2).full == TC(btn).full, "AA CQ highlighted on F2 only");
    key(FT_TX_CQ);
    expect(cq_run == CQ_ANSWER && !tx_msg.msg[0], "TX CQ cannot start over AA CQ");

    add_rx_text(-18, "CQ W1AW FN31", &odd, 1100, 0);
    add_rx_text(14, "CQ ON6URE JO21", &odd, 1600, 0);
    add_rx_text(13, "W1AW K1ABC -03", &odd, 1300, 0);
    add_rx_text(12, "CQ DX <...> IO91", &odd, 1500, 0);
    add_rx_text(11, "CQ", &odd, 1500, 0);
    add_rx_text(10, "CQ TEST", &odd, 1500, 0);
    add_rx_text(-6, "CQ DX G4ABC IO91", &odd, 1250, 0);
    add_rx_text(-6, "CQ M0ABC IO91", &odd, 1650, 0);
    expect(!tx_msg.msg[0] && !ftx_qso_processor_has_current(qso), "wait for the entire slot");
    send_even_slot("G4ABC ON6URE JO21");
    expect(params.ft8_tx_freq.x == 1250 && tx_msg.repeats == param_i_get(cfg_ft8_max_repeats) - 1,
           "first strongest eligible CQ, manual offset and retries");

    add_rx_text(20, "CQ W1AW FN31", &odd, 1100, 0);
    add_rx_text(-7, "ON6URE G4ABC -12", &odd, 1250, 0);
    send_even_slot("G4ABC ON6URE R-07");
    add_rx_text(-9, "ON6URE G4ABC RR73", &odd, 1250, 0);
    add_rx_text(20, "CQ W1AW FN31", &odd, 1100, 0);
    expect(!strcmp(last_logged, "G4ABC"), "ordinary QSO logging");
    step();
    expect(traffic_count("Start QSO with G4ABC") == 1 && !traffic_count("End QSO with G4ABC"),
           "one start, logging is too early to announce the end");
    on_slot_end(&odd, NULL);
    simulated_time += 3;
    expect(!transmit(&even, 4, true), "late sign-off stays queued");
    on_slot_end(&even, NULL);
    simulated_time += (mode == FTX_PROTOCOL_FT8 ? 30 : 15) - 3;
    step();
    expect(!traffic_count("End QSO with G4ABC"), "no end row for a missed TX slot");
    add_rx_text(20, "CQ W1AW FN31", &odd, 1100, 0);
    send_even_slot("G4ABC ON6URE 73");
    expect(cq_run == CQ_ANSWER && button_aa_cq.mark && traffic_count("End QSO with G4ABC") == 1,
           "sign-off ends the contact and leaves Auto Answer highlighted");

    /* A quiet receive slot after sign-off must never start our own CQ. */
    for (int i = 0; i < 4; i++) {
        on_slot_end(&odd, NULL);
        expect(!tx_msg.msg[0] && !transmit(&even, 1, true), "AA CQ stays silent between contacts");
        on_slot_end(&even, NULL);
    }
    add_rx_text(-9, "CQ M0ABC IO91", &odd, 1250, 0);
    send_even_slot("M0ABC ON6URE JO21");
    add_rx_text(-8, "ON6URE M0ABC -10", &odd, 1250, 0);
    send_even_slot("M0ABC ON6URE R-08");
    add_rx_text(-9, "ON6URE M0ABC RR73", &odd, 1250, 0);
    send_even_slot("M0ABC ON6URE 73");
    expect(traffic_count("Start QSO with M0ABC") == 1 && traffic_count("End QSO with M0ABC") == 1 &&
           !strcmp(last_logged, "M0ABC"), "second remote CQ completed without rearming");
    on_slot_end(&odd, NULL);
    expect(!tx_msg.msg[0] && cq_run == CQ_ANSWER, "listens again after the second sign-off");
    param_i_set(cfg_ft8_hold_freq, 1);
    add_rx_text(-19, "CQ DL1ABC JO01", &even, 1900, 0);
    on_slot_end(&even, NULL);
    expect(tx_odd && !strcmp(tx_msg.msg, "DL1ABC ON6URE JO21") && params.ft8_tx_freq.x == 1250,
           "next CQ on opposite parity, Hold Freq respected");
    simulated_time += mode == FTX_PROTOCOL_FT8 ? 15 : 7; /* odd slot, +1 s FT8 or +0.5 s FT4 */
    int before = simulated_tx;
    trip_swr = true;
    assert(transmit(&odd, 0.5f, true));
    trip_swr = false;
    step();
    expect(simulated_tx == before + 1 && cq_run == CQ_IDLE && !button_aa_cq.mark &&
           !tx_msg.msg[0] && !subject_i_get(tx_enabled), "high SWR disarms and clears the answer");
    add_rx_text(5, "CQ K1ABC FN31", &even, 1400, 0);
    on_slot_end(&even, NULL);
    expect(!tx_msg.msg[0] && !transmit(&odd, 0.5f, true), "no automatic restart after SWR");
    expect(!param_i_get(cfg_ft8_auto), "ordinary Auto preference unchanged");

    /* A station goes quiet. Wait through the normal retry and late-reply slots. */
    simulated_time = 1767395161;
    tx_call_cb(NULL);
    hold_key(FT_AA_CQ);
    add_rx_text(-8, "CQ F4ABC JN18", &odd, 1100, 0);
    for (int i = 0; i < 3; i++) send_even_slot("F4ABC ON6URE JO21");
    on_slot_end(&odd, NULL);
    on_slot_end(&even, NULL);
    expect(!tx_msg.msg[0] && cq_run == CQ_ANSWER, "leave the late-reply slot free");
    add_rx_text(15, "CQ F4ABC JN18", &odd, 1100, 0);
    add_rx_text(-12, "CQ W1AW FN31", &odd, 1100, 0);
    add_rx_text(-9, "CQ K1ABC FN31", &odd, 1500, 0);
    on_slot_end(&odd, NULL);
    step();
    expect(!strcmp(last_logged, "M0ABC") && traffic_count("End QSO with F4ABC") == 1,
           "quiet station exhausted retries without logging");
    expect(!strcmp(tx_msg.msg, "K1ABC ON6URE JO21"), "skip the failed CQ and take the strongest remaining in that slot");
    params.callsign.x[0] = '\0';
    expect(!transmit(&even, 1, true), "lost callsign blocks a queued answer");
    strcpy(params.callsign.x, "ON6URE");
    refuse_tx = true;
    assert(transmit(&even, 1, true));
    refuse_tx = false;
    expect(!transmit(&even, 1, true), "player refusal blocks retries before the GUI tick");
    run_check();
    expect(cq_run == CQ_IDLE && !subject_i_get(tx_enabled) && !tx_msg.msg[0], "player refusal ends Auto Answer");
    lv_event_send(dialog.obj, EVENT_BAND_UP, NULL);
    lv_event_send(dialog.obj, EVENT_BAND_DOWN, NULL);
    tx_call_cb(NULL);
    hold_key(BTN_TRIGGER_HAPPY13);
    add_rx_text(15, "CQ F4ABC JN18", &odd, 1100, 0);
    on_slot_end(&odd, NULL);
    expect(!strcmp(tx_msg.msg, "F4ABC ON6URE JO21"), "changing band clears skipped calls even after returning");
    tx_stop();
    simulated_time = 0;
    param_i_set(cfg_ft8_hold_freq, 0);
    close_ft8();
    ftx_worker_free();
}

static void auto_answer_timeout(int mode) {
    scenario = mode == FTX_PROTOCOL_FT8 ? "FT8 AA timeout" : "FT4 AA timeout";
    param_i_set(cfg_ft8_protocol, mode);
    ftx_worker_init(12000, mode);
    open_ft8();
    set_retries(4);
    simulated_time = 1767395161;
    slot_info_t rx = {.odd = true}, tx = {0};
    tx_call_cb(NULL);
    hold_key(BTN_TRIGGER_HAPPY13);
    add_rx_text(-8, "CQ F4ABC JN18", &rx, 1100, 0);
    for (int i = 0; i < 4; i++) send_even_slot("F4ABC ON6URE JO21");
    /* A reply on the last try starts the report's own retry sequence. */
    add_rx_text(-7, "ON6URE F4ABC -12", &rx, 1100, 0);
    for (int i = 0; i < 4; i++) send_even_slot("F4ABC ON6URE R-07");
    mono_elapsed += 60;
    on_slot_end(&rx, NULL);
    on_slot_end(&tx, NULL);
    on_slot_end(&rx, NULL);
    expect(!tx_msg.msg[0] && cq_run == CQ_ANSWER, "timeout awaiting RR73 leaves AA listening");
    mono_elapsed += 1799;
    add_rx_text(12, "CQ F4ABC JN18", &rx, 1100, 0);
    on_slot_end(&rx, NULL);
    expect(!tx_msg.msg[0], "still skipped 29m59s after timeout");
    mono_elapsed++;
    add_rx_text(12, "CQ F4ABC JN18", &rx, 1100, 0);
    on_slot_end(&rx, NULL);
    expect(!strcmp(tx_msg.msg, "F4ABC ON6URE JO21") && tx_msg.repeats == 4,
           "eligible after 30 minutes without restarting AA or extending the wait on a skip");
    tx_stop();
    simulated_time = 0;
    close_ft8();
    ftx_worker_free();
}

static void auto_answer_controls(void) {
    scenario = "Auto Answer controls";
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT8);
    open_ft8();
    tx_call_cb(NULL);
    params.callsign.x[0] = '\0';
    hold_key(FT_AA_CQ);
    key(FT_TX_CQ);
    expect(cq_run == CQ_IDLE && !tx_msg.msg[0], "missing callsign blocks both controls");
    strcpy(params.callsign.x, "ON6URE");
    hound_cb(NULL);
    hold_key(FT_AA_CQ);
    expect(cq_run == CQ_IDLE, "no automatic Hound");
    hound_cb(NULL);
    slot_info_t rx = {.odd = true};
    hold_key(FT_AA_CQ);
    add_rx_text(8, "CQ K1ABC FN31", &rx, 1200, 0);
    cell_data_t row = {.cell_type = CELL_RX_CQ, .odd = true, .meta = {.call_de = "W1AW", .type = FTX_MSG_TYPE_CQ,
                                                                    .local_snr = -7, .freq_hz = 1300}};
    list_pressed(&row);
    on_slot_end(&rx, NULL);
    expect(cq_run == CQ_IDLE && !strcmp(tx_msg.msg, "W1AW ON6URE JO21"), "manual answer wins and ends selection");
    hold_key(FT_AA_CQ);
    expect(cq_run == CQ_IDLE, "cannot arm over a manual exchange");
    decoder_restart();

    /* Ordinary Auto can start a QSO after the CQ was heard in the same slot. */
    auto_cb(NULL);
    add_rx_text(10, "CQ K1ABC FN31", &rx, 1200, 0);
    on_slot_end(&rx, NULL);
    expect(!tx_msg.msg[0], "ordinary Auto alone ignores CQs");
    hold_key(FT_AA_CQ);
    add_rx_text(10, "CQ K1ABC FN31", &rx, 1200, 0);
    add_rx_text(-15, "ON6URE W1AW FN31", &rx, 1300, 0);
    on_slot_end(&rx, NULL);
    expect(!strcmp(tx_msg.msg, "W1AW ON6URE -15"), "do not replace a QSO started later in the slot");
    tx_stop();
    auto_cb(NULL);
    for (int i = 0; i < 8; i++) {
        if (!subject_i_get(tx_enabled)) tx_call_cb(NULL);
        hold_key(FT_AA_CQ);
        assert(cq_run == CQ_ANSWER);
        on_slot_end(&rx, NULL);
        expect(!tx_msg.msg[0], "AA CQ stays silent before the first contact");
        add_rx_text(-1, "CQ K1ABC FN31", &rx, 1200, 0);
        if (i == 0) key(FT_AA_CQ); /* short press AA CQ */
        if (i == 1) key(FT_TX_CALL);
        if (i == 2) ft8_window_remote(FT8_RC_STOP, 0, NULL);
        if (i == 3) auto_cb(NULL);
        if (i == 4) lv_event_send(dialog.obj, EVENT_BAND_UP, NULL);
        if (i == 5) {
            freq_hold_cb(NULL);
            textarea_window_set("14091");
            assert(freq_typed());
        }
        if (i == 6) hound_cb(NULL);
        if (i == 7) mode_cb(NULL);
        on_slot_end(&rx, NULL);
        expect(cq_run == CQ_IDLE && !button_aa_cq.mark && !subject_i_get(tx_enabled) && !tx_msg.msg[0],
               "cancel before final decode");
        if (hound_on) hound_cb(NULL);
    }
    tx_call_cb(NULL);
    hold_key(FT_AA_CQ);
    assert(cq_run == CQ_ANSWER);
    key(BTN_TRIGGER_HAPPY1); /* GEN */
    for (int i = 0; i < 7; i++) step();
    expect(cq_run == CQ_IDLE && !button_aa_cq.mark && !subject_i_get(tx_enabled), "leaving disarms");
    open_ft8();
    expect(cq_run == CQ_IDLE && !button_aa_cq.mark, "reopens unarmed");
    mode_cb(NULL); /* FT4 -> FT2 */
    tx_call_cb(NULL);
    hold_key(FT_AA_CQ);
    key(FT_AA_CQ);
    hold_key(FT_TX_CQ);
    expect(cq_run == CQ_IDLE && !tx_msg.msg[0], "FT2 excludes AA CQ and repeating TX CQ");
    key(FT_TX_CQ);
    expect(cq_run == CQ_IDLE && !button_tx_cq.mark && tx_msg.repeats == param_i_get(cfg_ft8_max_repeats),
           "FT2 keeps finite CQ retries");
    key(FT_TX_CQ);
    tx_call_off();
    close_ft8();
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT8);
}

static void gather_contacts(int mode) {
    scenario = mode == FTX_PROTOCOL_FT8 ? "FT8 Gatherer" : "FT4 Gatherer";
    param_i_set(cfg_ft8_protocol, mode);
    ftx_worker_init(12000, mode);
    open_ft8();
    simulated_time = 1767395160; /* select the even slot before FT4's 1 s cutoff */
    slot_info_t rx = {.odd = true};
    char line[512], cq[sizeof(tx_msg.msg)];
    strcpy(params.ft8_cq_modifier.x, "DX");
    assert(!fixture_command("gatherer", "2") && !fixture_command("limit", "3") && !fixture_command("limit", "00"));
    assert(fixture_command("limit", "5") && fixture_command("gatherer", "1"));
    step();
    fixture_status(line, sizeof(line));
    expect(strstr(line, "\"gatherer\":1,\"gathering\":0,\"limit\":5") && !subject_i_get(tx_enabled) &&
           !tx_msg.msg[0], "browser selection alone leaves TX off");
    assert(fixture_command("cq", NULL));
    step();
    simulated_time++;
    assert(!strncmp(tx_msg.msg, "CQ_DX ON6URE", 12));
    strcpy(cq, tx_msg.msg);
    send_even_slot(cq);
    add_rx_text(8, "CQ W1ABC FN31", &rx, 1300, 0);
    send_even_slot(cq);
    mono_elapsed = 120; /* later contacts must not extend the five-minute run */
    time_t now = time(NULL);
    strftime(line, sizeof(line), "DX de T0RX: 14074.0 W1ABC POTA US-1234 %H%MZ", gmtime(&now));
    cluster_client_feed_line(line);
    assert(pota_spotted("W1ABC"));
    add_rx_text(-14, "ON6URE G4ABC IO91", &rx, 1200, 0);
    add_rx_text(8, "ON6URE W1ABC FN31", &rx, 1300, 0);
    send_even_slot("G4ABC ON6URE -14");
    fixture_status(line, sizeof(line));
    expect(strstr(line, "\"gatherer\":1,\"gathering\":1") && strstr(line, "\"qso\":1"), "running during QSO");
    add_rx_text(-12, "ON6URE G4ABC R-10", &rx, 1200, 0);
    expect(!strcmp(last_logged, "G4ABC"), "first caller logged");
    /* A delayed slot did not send the sign-off. It must still be sent. */
    slot_info_t tx = {0};
    on_slot_end(&rx, NULL);
    simulated_time += 3;
    expect(!transmit(&tx, 4, true), "late sign-off stays queued");
    on_slot_end(&tx, NULL);
    simulated_time += (mode == FTX_PROTOCOL_FT8 ? 30 : 15) - 3;
    send_even_slot("G4ABC ON6URE RR73");
    add_rx_text(-12, "ON6URE G4ABC 73", &rx, 1200, 0);
    send_even_slot(cq);

    /* A direct report, then no further reply after our 73. */
    add_rx_text(-5, "ON6URE K1ABC -07", &rx, 1200, 0);
    send_even_slot("K1ABC ON6URE R-05");
    add_rx_text(-6, "ON6URE K1ABC RR73", &rx, 1200, 0);
    expect(!strcmp(last_logged, "K1ABC"), "second caller logged");
    send_even_slot("K1ABC ON6URE 73");
    /* A caller before the next CQ takes that slot. */
    set_retries(3);
    add_rx_text(-11, "ON6URE M0ABC IO91", &rx, 1600, 0);
    for (int i = 0; i < 3; i++) send_even_slot("M0ABC ON6URE -11");
    send_even_slot(cq);
    expect(!strcmp(last_logged, "K1ABC"), "no log for unanswered reports");
    expect(!ft8_window_remote(FT8_RC_LIMIT, 0, NULL), "cannot remove a running limit");
    mono_elapsed = 300;
    expect(!transmit(&tx, 1, true), "deadline enforced before GUI tick");
    heard_timer_cb(NULL);
    on_slot_end(&rx, NULL);
    expect(gatherer == GATHER_OFF && !subject_i_get(cq_enabled) && !subject_i_get(tx_enabled) && !tx_msg.msg[0],
           "limit disarms, no restart");
    mono_elapsed = 0;
    assert(gather_select(true));
    simulated_time--;
    tx_cq_cb(NULL);
    simulated_time++;
    expire_in_player = true;
    assert(transmit(&tx, 1, true));
    expire_in_player = false;
    run_check();
    expect(!gatherer && !tx_msg.msg[0] && !subject_i_get(tx_enabled), "deadline cuts TX in progress");
    mono_elapsed = 0;
    simulated_time = 0;
    params.ft8_cq_modifier.x[0] = '\0';
    close_ft8();
    ftx_worker_free();
}

static void gather_controls(void) {
    scenario = "Gatherer controls";
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT8);
    open_ft8();
    assert(!gatherer && !param_i_get(cfg_ft8_auto));
    assert(fixture_command("limit", "60"));
    step();
    button_limit.press(NULL);
    expect(!param_i_get(cfg_ft8_gather_min), "limit cycles to Off");
    key(FT_PAGE); /* page 2 */
    input(keys_fd, EV_KEY, BTN_TRIGGER_HAPPY14, 1); /* hold Auto */
    lv_tick_mono_now += 1500;
    step();
    input(keys_fd, EV_KEY, BTN_TRIGGER_HAPPY14, 0);
    expect(gatherer == GATHER_READY && !tx_msg.msg[0], "hold Auto selects without starting");
    for (int i = 0; i < 4; i++) key(FT_PAGE);
    key(FT_TX_CQ); /* TX CQ */
    mono_elapsed = 7200;
    run_check();
    expect(gatherer == GATHER_RUNNING && !gather_deadline, "unlimited");
    assert(fixture_command("stop", NULL));
    step();
    expect(!gatherer && !tx_msg.msg[0] && !subject_i_get(tx_enabled), "Panel STOP");
    mono_elapsed = 0;
    for (int i = 0; i < 5; i++) {
        button_auto.hold(NULL);
        button_tx_cq.press(NULL);
        assert(gatherer == GATHER_RUNNING);
        if (i == 0) button_tx_cq.press(NULL);
        if (i == 1) button_tx_call.press(NULL);
        if (i == 2) button_auto.press(NULL);
        if (i == 3) lv_event_send(dialog.obj, EVENT_BAND_UP, NULL);
        if (i == 4) ft8_window_remote(FT8_RC_MODE, 0, NULL);
        expect(!gatherer && !tx_msg.msg[0] && !subject_i_get(tx_enabled), "operator cancels run");
    }
    close_ft8();
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT8);
    open_ft8();
    hound_cb(NULL);
    expect(!gather_select(true), "no Gatherer with Hound");
    hound_cb(NULL);
    close_ft8();
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT2);
    open_ft8();
    expect(!gather_select(true), "no Gatherer in FT2");
    close_ft8();
    param_i_set(cfg_ft8_protocol, FTX_PROTOCOL_FT8);
}

static void swr_stops_gatherer(void) {
    scenario = "SWR during a Gatherer run";
    open_ft8();
    simulated_time = 1767395146; /* one second into an odd slot */
    assert(gather_select(true));
    tx_cq_cb(NULL);
    slot_info_t slot = {.odd = tx_odd}, rx = {.odd = !tx_odd};
    assert(gatherer == GATHER_RUNNING);
    trip_swr = true;
    transmit(&slot, 1, true);
    trip_swr = false;
    step();
    expect(gatherer == GATHER_OFF && !subject_i_get(tx_enabled) && !subject_i_get(cq_enabled), "the run ends");
    on_slot_end(&rx, NULL);
    expect(!tx_msg.msg[0], "its CQ is not queued again");
    simulated_time = 0;
    close_ft8();
}

static void typed_call(void) {
    scenario = "hold TX Call without a decode";
    strcpy(params.callsign.x, "ON6URE");
    strcpy(params.qth.x, "jo21cv");
    param_i_set(cfg_ft8_hold_freq, 0);
    open_ft8();
    set_tx_freq(1375);
    hound_cb(NULL);
    hold_key(FT_TX_CALL);
    expect(!kb_open && !subject_i_get(tx_enabled), "Hound still requires a Fox");
    hound_cb(NULL);
    hold_key(FT_TX_CALL);
    assert(kb_open && textarea_window_on_screen_keys());
    textarea_window_set("W1AW");
    textarea_window_cancel();
    expect_list_focus();
    expect(!kb_open && !subject_i_get(tx_enabled) && !tx_msg.msg[0], "cancel leaves TX off");

    hold_key(FT_TX_CALL);
    const char *bad[] = {"", "W1AW -12", "W1!AW", "PA/DL1ABC/123", "on6ure"};
    for (size_t i = 0; i < ARRAY_SIZE(bad); i++) {
        textarea_window_set(bad[i]);
        lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
        assert(kb_open && !tx_msg.msg[0] && !subject_i_get(tx_enabled) && !ftx_qso_processor_has_current(qso));
    }
    textarea_window_set("dl1abc");
    simulated_time = 1767395135; /* five seconds into an even slot */
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    step();
    expect_list_focus();
    expect(!kb_open && subject_i_get(tx_enabled) && !subject_i_get(cq_enabled), "accepted call arms TX");
    expect(!strcmp(tx_msg.msg, "DL1ABC ON6URE JO21") && tx_msg.repeats == param_i_get(cfg_ft8_max_repeats),
           "CQ answer and configured retries");
    ftx_message_t msg;
    char decoded[FTX_MAX_MESSAGE_LENGTH];
    expect(ftx_encode_text(&msg, NULL, tx_msg.msg) == FTX_MESSAGE_RC_OK &&
           ftx_message_get_type(&msg) == FTX_MESSAGE_TYPE_STANDARD &&
           ftx_message_decode(&msg, NULL, decoded) == FTX_MESSAGE_RC_OK && !strcmp(decoded, tx_msg.msg),
           "standard directed FT8 message decodes as queued");
    expect(params.ft8_tx_freq.x == 1375 && tx_odd, "keeps TX offset and takes the next slot");
    slot_info_t slot = {.odd = true};
    simulated_time += 11;
    int before = simulated_tx;
    expect(transmit(&slot, 1, true) && simulated_tx == before + 1, "directed call reaches the waveform player");
    key(FT_TX_CALL);
    expect(!subject_i_get(tx_enabled) && !kb_open, "short press still stops TX");

    key(FT_TX_CQ); /* TX CQ */
    assert(subject_i_get(cq_enabled));
    hold_key(FT_TX_CALL);
    textarea_window_set("W1AW");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    expect(!subject_i_get(cq_enabled) && !strcmp(tx_msg.msg, "W1AW ON6URE JO21"), "typed call replaces CQ");
    simulated_time = 0;
    ft8_window_remote(FT8_RC_STOP, 0, NULL);
    close_ft8();
}

static void typed_call_ends_run(void) {
    scenario = "typed call during a Gatherer run";
    open_ft8();
    simulated_time = 1767395160;
    assert(gather_select(true));
    tx_cq_cb(NULL);
    assert(gatherer == GATHER_RUNNING);
    hold_key(FT_TX_CALL);
    textarea_window_set("HELLO");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    expect(gatherer == GATHER_RUNNING, "a refused call leaves the run alone");
    textarea_window_set("W1AW");
    lv_event_send(textarea_window_text(), LV_EVENT_READY, NULL);
    step();
    expect(gatherer == GATHER_OFF && !subject_i_get(cq_enabled) && subject_i_get(tx_enabled) &&
           !strcmp(tx_msg.msg, "W1AW ON6URE JO21"), "typed call ends the run and is queued");
    qso_lock();
    tx_msg.msg[0] = '\0'; /* its retries are over */
    qso_unlock();
    slot_info_t rx = {.odd = !tx_odd};
    on_slot_end(&rx, NULL);
    expect(!tx_msg.msg[0], "no CQ by itself afterwards");
    simulated_time = 0;
    ft8_window_remote(FT8_RC_STOP, 0, NULL);
    close_ft8();
}

static void swr_stop(bool cq) {
    scenario = cq ? "SWR during TX CQ" : "SWR during TX Call";
    open_ft8();
    simulated_time = 1767395146; /* one second into an odd slot */
    slot_info_t slot = {.odd = true};
    cell_data_t row = {.cell_type = CELL_RX_CQ, .meta = {.call_de = "DL1ABC", .type = FTX_MSG_TYPE_CQ,
                                                        .local_snr = -7, .freq_hz = 1200}};
    ft8_rc_t command = cq ? FT8_RC_CQ : FT8_RC_REPLY;
    assert(ft8_window_remote(command, 0, &row));
    fixture_swr_trip(); /* An unrelated trip while waiting for our slot must leave the selection alone. */
    int before = simulated_tx, repeats = tx_msg.repeats;
    assert((cq ? repeats == 1 : repeats > 1) && subject_i_get(tx_enabled) && subject_i_get(cq_enabled) == cq);
    trip_swr = true;
    transmit(&slot, 1, true);
    trip_swr = false;
    step();
    assert(simulated_tx == before + 1);
    ft8_status_t status;
    ft8_window_status(&status);
    expect(!status.tx && !status.cq && !status.sending && !status.next[0], "both off and queue cleared");
    expect(tx_msg.repeats == repeats, "aborted transmission did not consume a repeat");
    simulated_time += 30;
    expect(!transmit(&slot, 1, true) && simulated_tx == before + 1, "no retry next slot");

    /* Even a fresh Auto reply needs the operator to re-enable TX. */
    assert(ft8_window_remote(FT8_RC_AUTO, 0, NULL));
    slot_info_t rx = {0};
    simulated_time += 15;
    add_rx_text(-7, "ON6URE DL1ABC -12", &rx, 1200, 0);
    step();
    simulated_time += 15;
    expect(tx_msg.msg[0] && !transmit(&slot, 1, true), "Auto cannot restart TX");
    assert(ft8_window_remote(cq ? FT8_RC_CQ : FT8_RC_TXCALL, 0, NULL));
    expect(transmit(&slot, 1, true) && simulated_tx == before + 2, "operator can start again");
    simulated_time = 0;
    ft8_window_remote(FT8_RC_AUTO, 0, NULL);
    ft8_window_remote(FT8_RC_STOP, 0, NULL);
    close_ft8();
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
    press_view();
    assert(!board_on);
    expect_list_focus();
    close_ft8();
}

static void editor(void) {
    scenario = "before Tiles editor";
    open_ft8(); /* new visit in Traffic, independent of the Tiles reopen */
    traffic();
    press_view();
    assert(board_on);
    expect_list_focus();
    turn(2); /* CCC then BBB */
    assert(selected("T0BBB"));
    /* Preserve selection by station when a new decode changes tile order. */
    station("T0AAA", 10);
    expect(selected("T0BBB"), "selection follows the station after reordering");

    for (int i = 0; i < 3; i++) key(FT_PAGE);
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
    for (int i = 0; i < 2; i++) key(FT_PAGE);
    assert(buttons_get_cur_page() == &page_1 && board_on);

    scenario = "cancelled Tiles editor";
    expect_list_focus();
    expect(selected("T0BBB"), "cancel preserves the selected station");
    volume(2);
    turn(-1);
    expect(selected("T0CCC"), "MFK resumes from the preserved selection");
    press_view();
    assert(!board_on);
    expect_list_focus();
    close_ft8();
}

/* The page keys can open the CQ editor while the frequency picker is still underneath. */
static void editor_over_picker(void) {
    scenario = "cancel over frequency picker";
    open_ft8();
    press_view();
    key(FT_PAGE);
    key(FT_PAGE);
    assert(board_on && buttons_get_cur_page() == &page_3);
    key(BTN_TRIGGER_HAPPY15); /* Freq */
    assert(freq_list && lv_obj_get_parent(lv_group_get_focused(keyboard_group)) == freq_list);
    key(FT_PAGE);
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

static void power_ring(void) {
    scenario = "digital power ring";
    int inner_fd = fifo("inner");
    rotary_t *inner = rotary_init("inner");
    assert(inner);
    mfk_rings_inner(inner->fd);
    gui_wake_add_fd(inner->fd);
    inner->mfk_step = true;
    inner->left[0] = KEY_MFK_PREV;
    inner->right[0] = KEY_MFK_NEXT;

    cfg_pwr_set(8);
    open_ft8();
    input(inner_fd, EV_REL, REL_Z, -1);
    expect(param_f_get(cfg_pwr) == 8 && tx_player_power() == 7, "up at the cap preserves a higher setting");
    input(inner_fd, EV_REL, REL_Z, 1);
    expect(lroundf(tx_player_power() * 10) == 69, "one click down starts at the app cap");
    input(inner_fd, EV_REL, REL_Z, 24);
    expect(tx_player_power() == 4.5f, "a fast turn counts every click on page one");
    lv_obj_t *line = lv_obj_get_child(lv_layer_top(), -1);
    assert(line && lv_obj_check_type(line, &lv_label_class));
    lv_obj_update_layout(line);
    expect(lv_obj_is_visible(line) && strstr(lv_label_get_text(line), "4.5 W") &&
           lv_obj_get_x(line) < 20 && lv_obj_get_y(line) > 350, "power on the lower-left knob line");
    expect_list_focus();
    volume(1);
    key(FT_PAGE);
    key(FT_PAGE);
    assert(buttons_get_cur_page() == &page_3);
    expect(strstr(btn_dig_pwr.label_fn(), "4.5 W"), "Power button follows the setting");
    key(BTN_TRIGGER_HAPPY20);
#ifdef BOARD_X6200
    expect(tx_player_power() == 4.5f, "Power is read-only");
#else
    expect(tx_player_power() == 5, "single-ring radio retains the Power steps");
#endif
    param_i_set(cfg_mfk_rings, 1);
    turn(-80);
    expect(tx_player_power() == BOARD_PWR_MIN, "Swapped outer ring stops at 0.1 W");
    cfg_pwr_max_set(5);
    turn(80);
    expect(tx_player_power() == 5, "battery limit");
    cfg_pwr_max_set(BOARD_PWR_MAX);
    cfg_pwr_xvtr_set(1.5f, true);
    turn(1);
    expect(tx_player_power() == 1.5f, "transverter limit");
    cfg_pwr_xvtr_set(0, false);
    lv_tick_mono_now += 2100;
    step();
    expect(!lv_obj_is_visible(line), "readout clears after the turn");
    turn(80);
    expect(param_f_get(cfg_pwr) == 7 && lv_obj_is_visible(line), "show 7 W without wrapping");
    param_i_set(cfg_mfk_rings, 0);
    close_ft8();
    expect(!lv_obj_is_visible(line), "power line gone on exit");
    int before = spectrum_keys;
    input(inner_fd, EV_REL, REL_Z, 1);
    expect(spectrum_keys == before + 1 && param_f_get(cfg_pwr) == 7, "control ring back to the spectrum");
}

static void count_spectrum_key(lv_event_t *event) { spectrum_keys++; }
static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels) { lv_disp_flush_ready(drv); }

/* Exercise the same physical dispatcher and page buttons with assignments in place. */
static void assigned_keys(void) {
    scenario = "assigned keys";
    const keypad_key_t top[] = {KEYPAD_FST, KEYPAD_ATU, KEYPAD_AB, KEYPAD_BAND_UP, KEYPAD_BAND_DOWN,
                                KEYPAD_MODE_AM, KEYPAD_MODE_CW, KEYPAD_MODE_SSB};
    const int32_t hz = cparam_i_get(cfg_fg_freq);
    const int32_t mode = cparam_i_get(cfg_cur_mode);

    assert(!key_override(KEYPAD_POWER) && !key_override(KEYPAD_PTT));
    assert(!key_assign(key_by_name("tap_power"), ACTION_FREQ_LOCK));
    assert(!key_assign(key_by_name("tap_ptt"), ACTION_FREQ_LOCK));
    assert(!key_assign(key_by_name("tap_fst"), ACTION_APP_SNAKE));
    assert(!key_assign(key_by_name("press_f1"), ACTION_APP_FT8));
    for (size_t i = 0; i < key_binding_count; i++)
        assert(key_assign(&key_bindings[i], ACTION_FREQ_LOCK));
    assert(fixture_fixed_keys());
    settings_keys_refresh();
    buttons_load_home();
    buttons_page_t *home = buttons_get_cur_page();
    for (int i = 0; i < 5; i++) {
        assert(!strcmp(home->items[i]->label, "Dial lock"));
        keypad_button(KEYPAD_F1 + i, 1);
        keypad_button(KEYPAD_F1 + i, 0);
        assert(main_screen_freq_user_locked());
        main_screen_user_lock_freq(false);
    }
    for (size_t i = 0; i < sizeof(top) / sizeof(*top); i++) {
        keypad_button(top[i], 1);
        if (top[i] == KEYPAD_BAND_UP || top[i] == KEYPAD_BAND_DOWN) {
            assert(main_screen_freq_user_locked());
            for (int j = 0; j < 30; j++) step();  /* first repeat must not toggle again */
        }
        keypad_button(top[i], 0);
        assert(main_screen_freq_user_locked());
        assert(cparam_i_get(cfg_fg_freq) == hz && cparam_i_get(cfg_cur_mode) == mode);
        main_screen_user_lock_freq(false);
    }
    key(BTN_TRIGGER_HAPPY1);
    assert(buttons_get_cur_page() == &buttons_page_vol_1);  /* GEN despite a reassigned F1 */
    buttons_load_home();
    assert(key_assign(key_by_name("main_f1"), ACTION_APP_FT8));
    settings_keys_refresh();
    assert(!strcmp(home->items[0]->label, "FT8"));
    key(BTN_TRIGGER_HAPPY13);
    assert(dialog_type_is_run(dialog_ft8) && buttons_get_cur_page() == &page_1);
    main_screen_user_lock_freq(true);
    int before = params.ft8_tx_freq.x;
    int dial = cparam_i_get(cfg_fg_freq);
    fixture_turn_dial(1);
    expect(params.ft8_tx_freq.x == before + 1 && cparam_i_get(cfg_fg_freq) == dial, "locked FT8 TX offset");
    traffic();     /* the MFK still picks a station while locked */
    settings_keys_refresh();
    key(BTN_TRIGGER_HAPPY20);
    assert(board_on && main_screen_freq_user_locked());  /* FT8 F5, not our toggle */
    key(BTN_TRIGGER_HAPPY20);
    assert(!board_on);
    assert(!dialog_channels_recall_relative(1));
    close_ft8();
    assert(buttons_get_cur_page() == home);
    assert(main_screen_freq_user_locked() && !main_screen_freq_app_locked());
    assert(dialog_channels_recall_relative(1) && main_screen_freq_user_locked());
    assert(cparam_i_get(cfg_fg_freq) != dial);
    dial = cparam_i_get(cfg_fg_freq);
    fixture_turn_dial(1);
    assert(cparam_i_get(cfg_fg_freq) == dial);
    main_screen_user_lock_freq(false);
    settings_keys_reset();
    for (size_t i = 0; i < key_binding_count; i++)
        assert(*key_bindings[i].value == key_bindings[i].initial);
    for (int i = 0; i < 5; i++) assert(home->items[i] == buttons_page_vol_1.items[i]);
    assert(params.long_fst == ACTION_STEP_DOWN && params.press_f1 == ACTION_STEP_UP);
    assert(!key_override(KEYPAD_FST) && !key_override(KEYPAD_BAND_UP));
}

int __wrap_main(int argc, char **argv) {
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
    key_defaults(false);
    fixture_screen();
    for (int i = 0; i < 7; i++) step();
    assert(main_screen_has_keys());
    lv_obj_add_event_cb(lv_group_get_focused(keyboard_group), count_spectrum_key, LV_EVENT_KEY, NULL);

    assert(qso_log_init());
    if (argc == 2 && !strcmp(argv[1], "cq")) {
        browser_cq(FTX_PROTOCOL_FT8);
        browser_cq(FTX_PROTOCOL_FT4);
        repeat_contacts(FTX_PROTOCOL_FT8);
        repeat_contacts(FTX_PROTOCOL_FT4);
        printf("FT8/FT4 browser CQ: %d failed expectations\n", failures);
        return failures != 0;
    }
    ftx_worker_init(12000, FTX_PROTOCOL_FT8);
    contact();
    check_display();
    bands();
    replies();
    typed_call();
    typed_call_ends_run();
    swr_stop(true);
    swr_stop(false);
    swr_stops_gatherer();
    ftx_worker_free();
    assert(param_i_get(cfg_ft8_gather_min) == 15);
    gather_contacts(FTX_PROTOCOL_FT8);
    gather_contacts(FTX_PROTOCOL_FT4);
    gather_controls();
    browser_cq(FTX_PROTOCOL_FT8);
    browser_cq(FTX_PROTOCOL_FT4);
    single_presses(FTX_PROTOCOL_FT8);
    single_presses(FTX_PROTOCOL_FT4);
    repeat_contacts(FTX_PROTOCOL_FT8);
    repeat_contacts(FTX_PROTOCOL_FT4);
    auto_answer_contacts(FTX_PROTOCOL_FT8);
    auto_answer_contacts(FTX_PROTOCOL_FT4);
    auto_answer_timeout(FTX_PROTOCOL_FT8);
    auto_answer_timeout(FTX_PROTOCOL_FT4);
    auto_answer_controls();
    assigned_keys();
    scenario = "fresh Traffic";
    open_ft8();
    traffic();
    press_view();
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
    power_ring();
    printf("FT8 focus regression: %d failed expectations\n", failures);
    return failures != 0;
}
