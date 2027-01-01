// SPDX-License-Identifier: LGPL-2.1-or-later
#include "dialog_wspr.c"
#include "gps_network.h"
#include <assert.h>

/* Inject a decoded station and capture the request without contacting WSPRnet. */
static char posted[512];

int __wrap_wspr_decode_iq(float *i, float *q, unsigned n, uint32_t hz, wspr_spot_t *out, int max) {
    out[0] = (wspr_spot_t){.call = "K1ABC", .loc = "FN42", .freq_hz = hz + 1500};
    return 1;
}

int __wrap_wsprnet_post(const char *call, const char *grid, uint32_t hz, time_t cycle, const wspr_spot_t *spots, int n) {
    assert(n == 1);
    wsprnet_path(posted, sizeof(posted), call, grid, hz, cycle, spots);
    return 1;
}

static void spot(time_t cycle) {
    decode_job_t *job = calloc(1, sizeof(*job));
    strcpy(job->call, "PD1EG/P");
    job->dial_hz = 14095600;
    job->cycle = cycle;
    posted[0] = 0;
    decode_thread(job);
}

static void check_qth(time_t start) {
    params_str_t saved = params.qth;
    int upload = param_i_get(cfg_wspr_upload);
    beacon_t tx = {.dbm = 37};
    strcpy(my_call, "PD1EG/P");
    param_i_set(cfg_wspr_upload, 1);
    assert(station_qth_save("JO76br"));
    spot(start);
    assert(strstr(posted, "&rgrid=JO76br&"));
    prepare_tx(&tx, true);
    assert(tx.samples && !strcmp(tx.grid, "JO76br"));

    /* Save after the locator beacon has been synthesised but before it plays. */
    assert(station_qth_save("JO22"));
    prepare_tx(&tx, true);
    uint8_t symbols[WSPR_SYMBOLS];
    uint32_t n;
    assert(wspr_encode_locator("PD1EG/P", "JO22", 37, symbols));
    int16_t *home = wspr_synth(symbols, TX_PLAYER_AUDIO_HZ, AUDIO_PLAY_RATE, &n);
    assert(tx.samples && home && tx.n == n && !memcmp(tx.samples, home, n * sizeof(*home)));
    free(home);
    free(tx.samples);

    spot(start + CYCLE_S);
    assert(strstr(posted, "&rgrid=JO22&") && !strstr(posted, "JO76"));
    assert(strstr(posted, "&tgrid=FN42&"));
    assert(gps_report(GPS_FIX_GPSD, &(gps_reading_t){.lat = 57.06, .lon = 14.12}));
    spot(start + 2 * CYCLE_S);
    assert(strstr(posted, "&rgrid=JO77bb&"));
    gps_report(GPS_FIX_GPSD, NULL);
    spot(start + 3 * CYCLE_S);
    assert(strstr(posted, "&rgrid=JO22&"));
    assert(station_qth_save("JO"));
    spot(start + 4 * CYCLE_S);
    assert(!posted[0]);
    param_i_set(cfg_wspr_upload, upload);
    params.qth = saved;
    my_call[0] = 0;
    puts("PASS: WSPR prepared beacon and next spot follow saved QTH, GPS and fallback");
}

bool fixture_wspr(time_t start) {
    check_qth(start);
    table = lv_table_create(lv_scr_act());
    lv_table_set_col_cnt(table, 10);
    lv_obj_set_height(table, 80);
    rows_n = 20;
    rows[0].cycle = start;
    table_fill();
    bool ok = !strcmp(lv_table_get_cell_value(table, 1, 0), "6:05 PM");
    lv_obj_update_layout(table);
    lv_obj_scroll_to_y(table, 180, LV_ANIM_OFF);
    assert(lv_obj_get_scroll_y(table) > 0);
    lv_obj_add_event_cb(table, key_cb, LV_EVENT_CLICKED, NULL);
    uint32_t key = LV_KEY_ENTER;
    lv_event_send(table, LV_EVENT_CLICKED, &key);
    if (lv_obj_get_scroll_y(table)) {
        fprintf(stderr, "FAIL WSPR newest spot\n");
        ok = false;
    }
    lv_obj_del(table);
    table = NULL;
    return ok;
}
