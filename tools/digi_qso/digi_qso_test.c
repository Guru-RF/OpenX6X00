/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Exercise the real RTTY buttons, macro expansion, SQLite log and ADIF conversion.
 * Stand in for the radio and screen, direct day and activation logs to build/. */
#include <stdarg.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include <unistd.h>

#include "../../src/adif.h"
#include "cw_parse.h"
#include "digi_qso.h"
#include "feld_hell.h"
#include "field/refs.h"
#include "params/params.h"
#include "psk_macro.h"
#include "qth/qth.h"
#include "rtty_macro.h"
#include "rtty_tx.h"

params_t params = {.callsign.x = "DL1EJD", .rtty_center = 1200};
static char message[128];
void msg_update_text_fmt(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);
}

static const char *station_qth(void) { return "JO31JG"; }
#define cparam_i_get(p) 14085330 /* RX VFO in split */
#define radio_digi_cap() (active_app != NULL)
#define param_f_get(p) 4.0f
#define tx_player_power() 2.5f
#define log_power(watts) (watts)
#define radio_tx_freq() 14087330
/* Not on QO-100 (#394): tools/radio_wr12/qo100_test.c has its log lines */
typedef struct { int64_t tx_hz, rx_hz; const char *sat; } radio_qso_t;
#define radio_qso(hz) ((radio_qso_t){.tx_hz = (hz), .sat = ""})
#define radio_sat(s) false
#define psk_tx_get_center() 1451
static enum {
    radio_mode_lsb, radio_mode_lsb_dig, radio_mode_usb, radio_mode_usb_dig, radio_mode_cw
} cur_mode = radio_mode_lsb;
#include "build/rtty_freq.inc"
#define STATE_PATH "build/state"
#define HOME_TILES 1
#define home_index(v) 0
static struct { bool run; } dialog;
static int qsos_total, act_freq;
#define refresh() ((void)0)
#define log_load() ((void)0)
#define qso_file_add field_log_add
#define upload_logs(on) ((void)0)
#define qrz_kick(on) ((void)0)
#define udp_log(q, sta) ((void)0)
static bool activation_log_add(const field_qso_t *q, bool udp);

static bool day_log_add(const field_qso_t *q, const char *me, bool udp) {
    field_station_t sta = {0};
    snprintf(sta.call, sizeof(sta.call), "%s", me);
    snprintf(sta.grid, sizeof(sta.grid), "%s", station_qth());
    return udp && field_log_add("build/day.adi", q, &sta);
}

static const char *active_app;
#define adif_mode() active_app
#define main_screen_digital_app() active_app
#define is_cw() false
#define my_call() params.callsign.x
#define msg_schedule_text_ms(...) ((void)0)
#define olivia_tx_get_center() 1450
#define jtty_tx_get_freq() 900
#define REFS_PATH "build/refs.tsv"
#include "build/day.inc"
#undef refresh
#include "build/digi_qso.inc"

typedef struct buttons_page_t buttons_page_t;
typedef struct button_data_t {
    enum { BTN_TEXT, BTN_TEXT_FN } type;
    const char *label;
    const char *(*label_fn)(void);
    void (*press)(struct button_data_t *), (*hold)(struct button_data_t *);
    buttons_page_t *next, *prev;
    void *disp_btn;
} button_data_t;
struct buttons_page_t { button_data_t *items[5]; };
static buttons_page_t buttons_page_rtty;
extern buttons_page_t rtty_page_send, rtty_page_power, rtty_page_log;
static button_data_t btn_dig_pwr, btn_ext_tune;
static void button_next_page_cb(button_data_t *b) { (void)b; }
static void button_prev_page_cb(button_data_t *b) { (void)b; }
typedef void lv_timer_t;
#define lv_timer_create(cb, ms, data) NULL
#define lv_timer_set_repeat_count(t, n) ((void)0)
#define lv_timer_del(t) ((void)(t))
#define buttons_refresh(b) ((void)(b))
#define main_screen_keys_enable(on) ((void)0)
#define panel_clear() ((void)0)
#define keyboard_ready() true
#define scheduler_put(fn, arg, size) fn(arg)
#define _(s) (s)
#define N_(s) (s)
#define theme_hex(c) 0u
#define RTTY_OFF 0
#define rtty_get_state() 1
#define rtty_preset_now() 0
#define rtty_preset_set(i) ((void)0)
#define rtty_mark_dial() params.rtty_mark.x
#define rtty_mark_dial_set(on) ((void)(params.rtty_mark.x = (on)))
#define rtty_tx_stop() ((void)0)
#define rtty_tx_on() false
/* The front keys that close a text box: tools/rtty_keyboard has them */
typedef enum {
    KEYPAD_GEN, KEYPAD_APP, KEYPAD_KEY, KEYPAD_MSG, KEYPAD_DFN, KEYPAD_DFL, KEYPAD_VM,
    KEYPAD_F1, KEYPAD_F2, KEYPAD_F3, KEYPAD_F4, KEYPAD_F5
} keypad_key_t;
#define buttons_get_cur_page() (&rtty_page_send)
#define dialog_is_run() false
static char sent[600];
static bool rtty_tx_send(const char *s) {
    snprintf(sent, sizeof(sent), "%s", s);
    return true;
}

static bool (*accept_text)(void), (*cancel_text)(void);
static const char *typed;
#define textarea_window_is_open() (accept_text != NULL)
#define textarea_window_on_screen_keys() false
#define textarea_window_set(s) (typed = (s))
#define textarea_window_get() typed
#define textarea_window_cancel() ((void)(cancel_text && cancel_text()))
#define textarea_window_type(c) ((void)0)
#define lv_textarea_set_max_length(t, n) ((void)0)
#define lv_textarea_set_accepted_chars(t, s) ((void)0)
static void textarea_window_open_w_label(bool (*ok)(void), bool (*cancel)(void), const char *label) {
    (void)label;
    accept_text = ok;
    cancel_text = cancel;
    typed = "";
}

#include "build/rtty_send.inc"

static bool input_active, psk63;
static bool dialog_psk_is_63(void) { return psk63; }
static button_data_t psk_p6;
#define btn_p6 psk_p6
#define btn_log psk_log
#define page_6 psk_page_6
#include "build/psk.inc"
#undef page_6
#undef btn_log
#undef btn_p6

#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "  line %d: %s\n", __LINE__, #cond); return false; } } while (0)

static const char *receive(const char *s) {
    const char *spot = NULL;
    while (*s) {
        const char *de = digi_qso_feed_rx(*s++);
        if (de) spot = de;
    }
    return spot;
}

static bool pickup(void) {
    digi_qso_clear();
    CHECK(!receive("CQ TEST 9A7B 9A7B "));
    CHECK(!strcmp(digi_qso_dx(), "9A7B"));
    CHECK(!strcmp(rtty_page_send.items[3]->label_fn(), "DX call\n9A7B"));
    CHECK(rtty_macro_add("Answer", "<CALL> DE <MYCALL> K") == 0);
    CHECK(rtty_send_macro(1) && !strcmp(sent, "9A7B DE DL1EJD K"));
    digi_qso_clear();
    CHECK(!receive("dl1ejd 599 5NN 73 JO31JG ") && !*digi_qso_dx());
    CHECK(!receive("k1abc/p") && !*digi_qso_dx());
    CHECK(!receive("\r") && !strcmp(digi_qso_dx(), "K1ABC/P"));
    digi_qso_set_dx("ON6URE");
    receive("W1AW W1AW ");
    CHECK(!strcmp(digi_qso_dx(), "ON6URE"));
    CHECK(receive("de G4ABC ") && !strcmp(digi_qso_dx(), "G4ABC"));
    digi_qso_clear();
    digi_qso_toggle_autograb();
    CHECK(!receive("9A7B 9A7B ") && receive("DE K1ABC ") && !*digi_qso_dx());
    digi_qso_toggle_autograb();
    return true;
}

static bool report(void) {
    digi_qso_clear();
    CHECK(digi_qso_change_rst_sent(-1) == 8 && !strcmp(digi_qso_rst_sent(), "589"));
    CHECK(digi_qso_change_rst_rcvd(1) == 1 && !strcmp(digi_qso_rst_rcvd(), "519"));
    digi_qso_clear();
    button_data_t *b = rtty_page_send.items[4];
    b->press(b);
    CHECK(accept_text && !strcmp(typed, "599"));
    typed = "69";
    CHECK(!accept_text() && !strcmp(digi_qso_rst_sent(), "599"));
    typed = "699";
    CHECK(!accept_text() && !strcmp(digi_qso_rst_sent(), "599"));
    typed = "509";
    CHECK(!accept_text() && !strcmp(digi_qso_rst_sent(), "599"));
    typed = "579";
    CHECK(accept_text());
    accept_text = NULL;
    CHECK(!strcmp(b->label_fn(), "RST snt\n579"));
    CHECK(rtty_macro_add("Report", "UR RST <RST> <RSTR>") >= 0);
    CHECK(rtty_send_macro(rtty_macros_count()) && !strcmp(sent, "UR RST 579 599"));
    b->press(b);
    typed = "459";
    CHECK(cancel_text() && !strcmp(digi_qso_rst_sent(), "579"));
    accept_text = NULL;
    b->hold(b);
    CHECK(!strcmp(digi_qso_rst_sent(), "599"));
    return true;
}

static button_data_t *find_button(const char *label) {
    buttons_page_t *p = &rtty_page_send;
    for (int i = 0; i < 8 && p && p != &buttons_page_rtty; i++, p = p->items[0]->next) {
        for (int j = 1; j < 5; j++) {
            button_data_t *b = p->items[j];
            if (!b) continue;
            const char *s = b->type == BTN_TEXT_FN ? b->label_fn() : b->label;
            if (s && !strncmp(s, label, strlen(label))) return b;
        }
    }
    return NULL;
}

static int rows(void) {
    sqlite3 *db;
    sqlite3_stmt *st;
    if (sqlite3_open("build/qso_log.db", &db) != SQLITE_OK ||
        sqlite3_prepare_v2(db, "SELECT count(*) FROM qso_log", -1, &st, NULL) != SQLITE_OK ||
        sqlite3_step(st) != SQLITE_ROW) abort();
    int n = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    sqlite3_close(db);
    return n;
}

static bool logging(void) {
    digi_qso_clear();
    button_data_t *log = find_button("Log QSO");
    CHECK(log && log->press);
    CHECK(find_button("DX call") && find_button("RST snt"));
    log->press(log);
    CHECK(rows() == 0 && access("build/day.adi", F_OK) != 0 && strstr(message, "DX"));
    digi_qso_set_dx("   ");
    log->press(log);
    CHECK(rows() == 0 && access("build/day.adi", F_OK) != 0);
    digi_qso_set_dx("g4abc/p");
    params.callsign.x[0] = 0;
    log->press(log);
    CHECK(rows() == 0 && access("build/day.adi", F_OK) != 0);
    strcpy(params.callsign.x, "DL1EJD");
    digi_qso_change_rst_sent(-1);
    digi_qso_change_rst_sent(-1);
    button_data_t *rx = find_button("RST rcv");
    CHECK(rx && rx->press);
    rx->press(rx);
    CHECK(accept_text);
    typed = "459";
    CHECK(accept_text());
    accept_text = NULL;
    log->press(log);
    CHECK(rows() == 1);
    CHECK(qso_log_search_worked("G4ABC", MODE_RTTY, BAND_20M) == SEARCH_WORKED_SAME_MODE);
    qso_log_record_t *r = NULL;
    int skipped;
    CHECK(adif_read("build/day.adi", &r, &skipped) == 1);
    CHECK(!strcmp(r->remote_call, "G4ABC/P") && !strcmp(r->local_call, "DL1EJD"));
    CHECK(r->tx_pwr == 2.5f);
    CHECK(r->mode == MODE_RTTY && r->rsts == 579 && r->rstr == 459);
    CHECK(r->freq_mhz == 14086130 / 1e6 && !strcmp(r->local_grid, "JO31JG"));
    free(r);
    return true;
}

static bool psk_logging(void) {
    button_data_t *log = psk_page_6.items[4];
    CHECK(log && log->press && !strcmp(log->label, "Log QSO"));
    st.active = true;
    strcpy(st.log, "build/activation.adi");
    digi_qso_clear();
    int before = rows();
    log->press(log);
    CHECK(rows() == before && access("build/activation.adi", F_OK) != 0);
    digi_qso_set_dx("ON6URE");
    input_active = true;
    log->press(log);
    CHECK(rows() == before);
    input_active = false;
    log->press(log);
    psk63 = true;
    digi_qso_set_dx("W1AW");
    log->press(log);
    CHECK(rows() == before + 2);
    qso_log_record_t *r = NULL;
    int skipped;
    CHECK(adif_read("build/activation.adi", &r, &skipped) == 2);
    CHECK(r[0].freq_mhz == 14.088781 && r[1].freq_mhz == 14.088781);
    CHECK(!strcmp(adif_field_qso(&r[0]).mode, "PSK31") && !strcmp(r[0].remote_call, "ON6URE"));
    CHECK(!strcmp(adif_field_qso(&r[1]).mode, "PSK63") && !strcmp(r[1].remote_call, "W1AW"));
    CHECK(qso_log_search_worked("ON6URE", r[0].mode, BAND_20M) == SEARCH_WORKED_SAME_MODE);
    CHECK(qso_log_search_worked("W1AW", r[1].mode, BAND_20M) == SEARCH_WORKED_SAME_MODE);
    free(r);
    return true;
}

static bool panel(void) {
    /* The radio restarted and the Field Ops screen has not been opened yet. */
    memset(&st, 0, sizeof(st));
    FILE *f = fopen(STATE_PATH, "w");
    CHECK(f);
    fputs("prog=P\nactive=1\nstart=123\nlog=build/activation.adi\nref=P\tBE-1234\tPark\t51\t4\t0\t0\n", f);
    fclose(f);
    active_app = "PSK31";
    CHECK(!dialog_field_qso_log("@122:P:BE-1234|ON4ABC|59|57|Jan"));
    CHECK(!dialog_field_qso_log("@|ON4ABC|59|57|Jan"));
    time_t before = time(NULL);
    CHECK(dialog_field_qso_log("@123:P:BE-1234|ON4ABC|59|57|Jan"));
    st.active = false;
    CHECK(!dialog_field_qso_log("@123:P:BE-1234|ON4ABC|59|57|Jan"));
    field_qso_t last;
    CHECK(field_log_read(st.log, &last, 1) == 3 && !strcmp(last.call, "ON4ABC"));
    CHECK(last.freq_hz == 14088781 && !strcmp(last.mode, "PSK31") && last.t >= before && last.t <= time(NULL));
    char line[1024] = "";
    f = fopen("build/activation.adi", "r");
    CHECK(f);
    while (fgets(line, sizeof(line), f) && !strstr(line, "ON4ABC")) {}
    CHECK(strstr(line, "<MY_POTA_REF:7>BE-1234"));
    fclose(f);
    puts("#41 Panel activation PASS");
    return true;
}

static bool manual(void) {
    active_app = "Olivia";
    CHECK(dialog_field_qso_log_ref("W2ABC", NULL));
    active_app = "JTTY";
    CHECK(dialog_field_qso_log_ref("G5ABC", NULL));
    qso_log_record_t *r = NULL;
    int skipped;
    params.ft8_tx_freq.x = 1357;
    active_app = "FT4";
    CHECK(dialog_field_qso_log_ref("W4ABC", NULL));
    active_app = "FT2";
    CHECK(dialog_field_qso_log_ref("W5ABC", NULL));
    CHECK(adif_read("build/day.adi", &r, &skipped) == 5);
    CHECK(r[3].freq_mhz == 14.088687 && r[4].freq_mhz == 14.088687);
    CHECK(r[1].freq_mhz == 14.088780 && r[2].freq_mhz == 14.088230);
    free(r);
    return true;
}

/* RTTY's logged frequency (#495): the middle of mark and space, the centre off the dial on the sideband's side; with
 * the dial on the mark (the Dial button) the dial's. Where the tones then are: tools/rtty_tx */
static bool frequency(void) {
    static const struct { int mode; uint32_t middle; } modes[] = {
        {radio_mode_lsb, 14086130}, {radio_mode_lsb_dig, 14086130},
        {radio_mode_usb, 14088530}, {radio_mode_usb_dig, 14088530},
    };
    button_data_t *dial = find_button("Dial:"), *log = find_button("Log QSO");
    CHECK(dial && dial->press && log && !strcmp(dial->label_fn(), "Dial:\nCarrier"));
    for (int i = 0; i < 4; i++) {
        cur_mode = modes[i].mode;
        CHECK(rtty_log_freq() == modes[i].middle && rtty_signal_freq(14085330) == modes[i].middle - 2000);
        dial->press(dial);
        CHECK(!strcmp(dial->label_fn(), "Dial:\nMark"));
        CHECK(rtty_log_freq() == 14087330 && rtty_signal_freq(14085330) == 14085330);
        dial->press(dial);
        CHECK(!strcmp(dial->label_fn(), "Dial:\nCarrier") && rtty_log_freq() == modes[i].middle);
    }
    /* A saved QSO, in USB: the middle, then the mark */
    st.active = false;
    qso_log_record_t *r = NULL;
    int skipped, before = adif_read("build/day.adi", &r, &skipped);
    free(r);
    digi_qso_set_dx("K1ABC");
    log->press(log);
    dial->press(dial);
    digi_qso_set_dx("K2ABC");
    log->press(log);
    dial->press(dial);
    CHECK(adif_read("build/day.adi", &r, &skipped) == before + 2);
    CHECK(r[before].freq_mhz == 14088530 / 1e6 && !strcmp(r[before].remote_call, "K1ABC"));
    CHECK(r[before + 1].freq_mhz == 14087330 / 1e6 && !strcmp(r[before + 1].remote_call, "K2ABC"));
    free(r);
    cur_mode = radio_mode_lsb;
    return true;
}

int main(void) {
    if (!qso_log_init()) return 2;
    bool a = pickup(), b = report(), c = logging(), d = psk_logging(), e = manual(), f = frequency();
    printf("#489 DX pickup %s\n#490 RST %s\n#491 RTTY Log QSO %s\n#491 PSK Log QSO %s\n#495 RTTY frequency %s\n",
           a ? "PASS" : "FAIL", b ? "PASS" : "FAIL", c ? "PASS" : "FAIL", d ? "PASS" : "FAIL",
           f ? "PASS" : "FAIL");
    return !(a && b && c && d && e && f && panel());
}
