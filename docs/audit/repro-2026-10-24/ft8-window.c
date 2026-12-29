/* Audit C05 and C06 (26 October audit), issue #46: what the FT8 window's decoder thread still has in the GUI thread's
 * queue as the window closes, and a QSO saved while the GUI resets the sequence. The window's own types and functions
 * as src/ft8_window.c has them (run.py cuts them out: ft8_window_types.inc, ft8_window_code.inc) on the GUI's real
 * queue (src/scheduler.cpp); the widgets, the list, the logs and the decoder thread are stand-ins, declared by the
 * GUI's own headers. No thread runs: the decoder's steps come in the order each case sets, its last turn from within
 * audio_worker_destroy(), whose join it ends before. ./ft8-window */
#include "adif.h"
#include "cfg/subject_api.h"
#include "dialog_field.h"
#include "ft8/audio_worker.h"
#include "ft8/auto_answer.h"
#include "ft8/decode_list.h"
#include "ft8/ft2.h"
#include "ft8/heard.h"
#include "ft8/slot_diag.h"
#include "ft8_udp.h"
#include "msg_box.h"
#include "params/params.h"
#include "qso_log.h"
#include "qth/qth.h"
#include "radio.h"
#include "remote_server.h"
#include "scheduler.h"
#include "station.h"
#include "util.h"
#include "widgets/app_waterfall.h"
#include "widgets/tune_marker.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ft8_window_types.inc"

#define SAMPLE_RATE 11025
#define NFFT        64

/* The window's state (src/ft8_window.c) */
params_t                params;
static uint32_t         win_gen, tx_gen;
static pthread_mutex_t  qso_mux = PTHREAD_MUTEX_INITIALIZER, save_mux = PTHREAD_MUTEX_INITIALIZER;
static ftx_tx_msg_t     tx_msg;
static atomic_bool      sending;
static bool             decoder_on, rx_held, board_on;
static int              rx_proto, dec_proto = FTX_PROTOCOL_FT8;
static enum { CQ_IDLE, CQ_REPEAT, CQ_ANSWER, CQ_ANSWER_ONCE } cq_run;
static char             board_sel_call[16], last_logged[16];
static time_t           last_logged_at;
static done_qso_t       done_qsos[2];
static int              done_n;
static lv_obj_t         widget, *waterfall = &widget, *finder = &widget;
static lv_timer_t      *diag_timer;
static audio_worker_t  *audio_worker;
static FTxQsoProcessor *qso;
static adif_log         ft8_log;
static double           my_lat, my_lon;
static int32_t          filter_low = 200, filter_high = 3000;
static SubjectInt      *cq_enabled;

/* What came through. A window has its own list, waterfall and cursor: what comes with none open is a stray */
static bool window_open;
static int  list_rows, wf_rows, page_rows, cursors, strays;
static int  blocks;         /* the rows' memory, held */
static int  adif, database, day_log, udp, locked;
static qso_log_record_t saved;

static void came(int *count) {
    if (window_open) (*count)++;
    else strays++;
}

static void *block(size_t n) { blocks++; return calloc(1, n); }
static void  block_free(void *p) { blocks -= p != NULL; free(p); }

/* The list, the tiles and the lane */
static void lane_update(void) {}
static void board_update(void) {}
bool        ft8_worked_has(const char *prefix) { (void)prefix; return true; }
void        ft8_heard_add(const cell_data_t *cd, uint32_t now_ms) { (void)cd; (void)now_ms; }
void        ft8_heard_seen(const char *call) { (void)call; }
void        ft8_heard_logged(const char *call) { (void)call; }
static void worked_add_call(const char *call, void *ud) { (void)call; (void)ud; }
void        table_view_add_msg_cb(void *data) { (void)data; came(&list_rows); }
uint32_t    lv_tick_get(void) { return 0; }

/* The waterfall, the marker over it, the browser's FT8 page */
void        lv_waterfall_add_data(lv_obj_t *obj, float *data, uint16_t cnt) { (void)obj; (void)data; (void)cnt; came(&wf_rows); }
void        lv_finder_set_cursor(lv_obj_t *obj, int16_t value) { (void)obj; (void)value; came(&cursors); }
void        lv_finder_clear_cursor(lv_obj_t *obj) { (void)obj; if (!window_open) strays++; }
static void set_tx_freq(int32_t hz) { (void)hz; if (!window_open) strays++; }
void        remote_server_app_wf(const float *db, unsigned n, int lo, int hi) { (void)db; (void)n; (void)lo; (void)hi; came(&page_rows); }
void        remote_server_ft8_clear(void) {}
int         remote_server_panel_clients(void) { return 0; }
int32_t     subject_i_get(SubjectInt *s) { (void)s; return 0; }
void        subject_i_set(SubjectInt *s, int32_t v) { (void)s; (void)v; }

/* The logs, slow on a card: the GUI resets the sequence meanwhile, once its lock is free */
static char *candidate;     /* the call of the QSO the sequence holds */

void adif_add_qso(adif_log l, qso_log_record_t q) {
    (void)l;
    saved = q;
    adif++;
    if (pthread_mutex_trylock(&qso_mux)) {
        locked++;
        return;
    }
    free(candidate);
    candidate = NULL;
    pthread_mutex_unlock(&qso_mux);
}

int  qso_log_record_save(qso_log_record_t q) { (void)q; database++; return 0; }
bool dialog_field_day_log(const qso_log_record_t *r) { (void)r; day_log++; return true; }

void ft8_udp_log_qso(time_t when, const char *call, const char *grid, uint64_t hz, const char *mode, int sent, int rcvd,
                     float watts, const char *me, const char *my_grid) {
    (void)when; (void)call; (void)grid; (void)hz; (void)mode; (void)sent; (void)rcvd; (void)watts; (void)me; (void)my_grid;
    udp++;
}

qso_log_record_t qso_log_record_create(const char *me, const char *call, time_t t, qso_log_mode_t mode, int rsts, int rstr,
                                       uint64_t hz, const char *name, const char *qth, const char *my_grid,
                                       const char *grid) {
    qso_log_record_t r = {.time = t, .mode = mode, .rsts = rsts, .rstr = rstr, .freq_mhz = hz / 1e6};

    (void)me; (void)name; (void)qth; (void)my_grid;
    snprintf(r.remote_call, sizeof(r.remote_call), "%s", call);
    snprintf(r.remote_grid, sizeof(r.remote_grid), "%s", grid);
    return r;
}

char *util_canonize_callsign(const char *call, bool strip) { (void)strip; return strcpy(block(strlen(call) + 1), call); }
void  msg_schedule_long_text_fmt(const char *fmt, ...) { (void)fmt; }
void  qth_str_to_pos(const char *qth, double *lat, double *lon) { (void)qth; *lat = *lon = 0; }
double qth_pos_dist(const double a, const double b, const double c, const double d) { return a + b + c + d; }
bool  decode_list_miles(void) { return false; }
const char *station_qth(void) { return "JO20"; }

typedef struct { qso_log_mode_t log_mode; } proto_info_t;
static const proto_info_t *proto_of(int p) { static const proto_info_t ft8 = {MODE_FT8}; (void)p; return &ft8; }
static int     cur_proto(void) { return FTX_PROTOCOL_FT8; }
static int64_t clock_ns(clockid_t id) { (void)id; return 0; }
static ftx_tx_settings_t tx_settings(void) { return (ftx_tx_settings_t){0}; }
static void run_off(void) {}
static void run_end_locked(void) {}
static void run_refresh(void) {}
void        ft8_aa_completed(const char *call) { (void)call; }
static void qso_lock(void), qso_unlock(void);
static void diag_line(const char *text, void *ctx) { (void)text; (void)ctx; }

/* The decoder's thread: its last turn, whatever the window asks meanwhile, ends before its join does */
static void (*last_turn)(void);
void audio_worker_stop(audio_worker_t *w) { (void)w; }
void audio_worker_destroy(audio_worker_t *w) { (void)w; if (last_turn) last_turn(); last_turn = NULL; }
void audio_worker_diag_wf(bool taken) { (void)taken; }
void audio_worker_diag_wait(int64_t ns, bool dropped) { (void)ns; (void)dropped; }
bool audio_worker_diag_on(void) { return false; }
void ft8_slot_diag_close(struct audio_worker_s *w, int pan, void (*line)(const char *, void *), void *ctx) {
    (void)w; (void)pan; (void)line; (void)ctx;
}
void ftx_qso_processor_delete(FTxQsoProcessor *p) { (void)p; }
void radio_set_modem(bool tx) { (void)tx; }

/* LVGL's timers and log, the GUI loop's wake-up */
void lv_timer_del(lv_timer_t *t) { (void)t; }
void _lv_log_add(lv_log_level_t level, const char *file, int line, const char *func, const char *fmt, ...) {
    (void)level; (void)file; (void)line; (void)func; (void)fmt;
}
void gui_wake(void) {}

#define calloc(n, size) block((n) * (size))
#define malloc(n)       block(n)
#define free(p)         block_free(p)
#define usleep(us)      ((void)(us))
#include "ft8_window_code.inc"
#undef calloc
#undef malloc
#undef free

/* ---- the cases ---- */

static void open_window(void) {
    static int decoder, sequence;

    window_open  = decoder_on = true;
    audio_worker = (audio_worker_t *)&decoder;
    qso          = (FTxQsoProcessor *)&sequence;
    list_rows = wf_rows = page_rows = cursors = 0;
}

static void close_window(void) {
    decoder_stop();
    window_open = false;
}

/* The GUI loop until its queue is empty (32 jobs a turn) */
static void gui_run(void) {
    for (int i = 0; i < 4; i++) scheduler_work();
}

/* A decode with its answer, and a row of the spectrum: a job each for the list, the cursor and the waterfall */
static void a_decode(void) {
    static const float psd[NFFT];
    cell_data_t row = {.cell_type = CELL_RX_CQ};
    ui_job_t    ui  = {.cursor = true, .txfreq = true, .tx_gen = tx_gen};

    row_post(&row);
    ui_post(&ui);
    on_psd(psd, NFFT, 0, NULL, NULL);
}

/* A decode that completes a QSO: the sequence holds its call until the GUI resets it */
static void a_qso(void) {
    candidate = strdup("DL1ABC");
    qso_lock();
    qso_completed(candidate, "JO31", -7, -12, false, (ftx_tx_settings_t){.freq_hz = 14075500, .watts = 5});
    qso_unlock();
}

static void nothing(void *arg) { (void)arg; }

static void came_through(const char *what) {
    printf("%s: list=%d waterfall=%d page=%d cursor=%d, into a closed window=%d, memory held=%d\n", what, list_rows, wf_rows,
           page_rows, cursors, strays, blocks);
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);

    open_window();
    a_decode();
    gui_run();
    came_through("open");

    open_window();
    a_decode();
    last_turn = a_decode;
    close_window();
    list_rows = wf_rows = page_rows = cursors = 0;
    gui_run();
    came_through("closed with jobs queued, more from the decoder's last turn");

    open_window();
    a_decode();
    last_turn = a_decode;
    close_window();
    open_window();
    gui_run();
    came_through("closed and opened again before the GUI ran them");
    a_decode();
    gui_run();
    came_through("the new window's own");

    open_window();
    int filled = 0;
    while (scheduler_put_noargs(nothing)) filled++;
    cell_data_t row = {.cell_type = CELL_RX_CQ};
    bool        taken = row_post(&row);
    on_psd((const float[NFFT]){0}, NFFT, 0, NULL, NULL);
    printf("the queue full (%d jobs): the row taken=%d, memory held=%d\n", filled, taken, blocks);
    close_window();
    gui_run();

    open_window();
    a_qso();
    printf("a QSO completed, the sequence reset while it is logged: ADIF=%d database=%d UDP=%d, the sequence locked "
           "meanwhile=%d, %s %s sent %d rcvd %d on %.4f MHz\n", adif, database, udp, locked, saved.remote_call,
           saved.remote_grid, saved.rsts, saved.rstr, saved.freq_mhz);
    gui_run();
    printf("the day's log, from the GUI: %d\n", day_log);

    adif = database = udp = day_log = strays = 0;
    last_turn = a_qso;
    close_window();
    gui_run();
    printf("a QSO from the decoder's last turn, the window closed: ADIF=%d database=%d UDP=%d day's log=%d, into a closed "
           "window=%d\n", adif, database, udp, day_log, strays);
    return 0;
}
