// SPDX-License-Identifier: GPL-3.0-only
/* Included by the screen keys harness. Simulated broadcast band and host time. */
#include "rds_clock.h"

static bool muted, no_time, unsupported;
static int measured, steps, no_clock_reads, winner_reads;
static uint32_t first_clock;
static const time_t minute = 1798761600;

void __wrap_radio_set_scan_mute(bool on) { muted = on; }
uint32_t __wrap_meter_seq(void) { return lv_tick_get() / 100; }

float __wrap_meter_get_db(void) {
    int32_t freq = cparam_i_get(cfg_fg_freq);
    assert(cparam_i_get(cfg_cur_mode) == radio_mode_wfm);
    assert(freq == 88000000 + 100000 * measured);
    measured++;
    assert(muted);
    switch (freq) {
        case 88000000:  return -72;  /* weaker clock */
        case 95200000:  return -36;  /* strongest, name only */
        case 101300000: return -51;  /* strongest with time */
        default:        return -110;
    }
}

bool radio_rds_report(rds_report_t *r) {
    int32_t freq = cparam_i_get(cfg_fg_freq);
    *r = (rds_report_t){0};
    if (unsupported) return false;
    if (freq == 95200000) {
        *r = (rds_report_t){.groups = ++no_clock_reads, .name = "No time"};
    } else if (freq == 88000000 || freq == 101300000) {
        r->groups = 100;
        if (no_time) return true;
        if (freq == 101300000 && ++winner_reads < 55) return true;
        if (!first_clock) first_clock = lv_tick_get();
        uint32_t elapsed = lv_tick_elaps(first_clock);
        r->received = 1 + elapsed / 60000;
        r->utc = minute + 60 * (r->received - 1);
        r->age_ms = elapsed % 60000;
        strcpy(r->name, freq == 88000000 ? "Weak" : "Winner");
    }
    return true;
}

int rds_test_gettime(clockid_t id, struct timespec *ts) {
    uint32_t ms = lv_tick_elaps(first_clock);
    ts->tv_sec = ms / 1000 + (id == CLOCK_REALTIME ? minute - 10 : 0);
    ts->tv_nsec = (ms % 1000) * 1000000;
    return 0;
}

clock_by_t __wrap_clock_sync_keeper(int *err) { return CLOCK_BY_NONE; }

bool __wrap_clock_sync_step(double seconds, clock_by_t by, const char *name) {
    assert(by == CLOCK_BY_STATION && !strcmp(name, "FM RDS Winner"));
    assert(fabs(seconds - 10) < 0.001);
    assert(lv_tick_elaps(first_clock) >= 60000);
    steps++;
    return true;
}

static void rds_press(void) {
    measured = no_clock_reads = winner_reads = first_clock = 0;
    turn(-1);
    assert(lv_obj_check_type(focused(), &lv_btn_class));
    lv_obj_t *caption = lv_obj_get_child(focused(), 0);
    assert(!strcmp(lv_label_get_text(caption), "Set time with RDS"));
    assert(lv_obj_get_width(caption) <= lv_obj_get_content_width(focused()));
    press();
}

static void rds_tick(unsigned ms) {
    lv_tick_mono_now += ms;
    lv_timer_handler();
}

static void restored(void) {
    assert(cparam_i_get(cfg_fg_freq) == 7100000);
    assert(cparam_i_get(cfg_cur_mode) == radio_mode_lsb);
    assert(!muted);
}

static void rds_test(void) {
    /* Allow VHF dial values on the host's HF-only settings manager. */
    param_i_set(cfg_transverter_0_from, 88000000);
    param_i_set(cfg_transverter_0_to, 108000000);
    param_i_set(cfg_transverter_0_shift, 80000000);
    config.source = GPS_FIX_GPSD;
    cparam_i_set(cfg_fg_freq, 7100000);
    cparam_i_set(cfg_cur_mode, radio_mode_lsb);

    dialog_construct(dialog_gps, obj);
    rds_press();
    for (int i = 0; i < 400 && !first_clock; i++)
        rds_tick(1000);
    assert(measured == 200 && no_clock_reads >= 60);
    assert(first_clock && !muted && cparam_i_get(cfg_fg_freq) == 101300000);
    for (int i = 0; i < 59; i++)
        rds_tick(1000);
    assert(!steps);
    rds_tick(1000);
    assert(steps == 1);
    dialog_destruct();
    restored();

    no_time = true;
    dialog_construct(dialog_gps, obj);
    rds_press();
    for (int i = 0; i < 1000 && muted; i++)
        rds_tick(1000);
    assert(measured == 200 && steps == 1);
    restored();    /* still open */
    dialog_destruct();

    dialog_construct(dialog_gps, obj);
    rds_press();
    assert(muted);
    buttons_press(2, false);   /* Stop search */
    restored();
    buttons_press(0, false);   /* Back to Clock, retry and leave mid-search */
    rds_press();
    assert(muted);
    dialog_destruct();
    restored();

    unsupported = true;
    dialog_construct(dialog_gps, obj);
    rds_press();
    restored();
    dialog_destruct();

    /* Manual Listen still stays on the station. A search from there returns to it. */
    unsupported = false;
    cparam_i_set(cfg_fg_freq, 95200000);
    cparam_i_set(cfg_cur_mode, radio_mode_wfm);
    dialog_construct(dialog_gps, obj);
    buttons_press(2, false);
    rds_tick(1000);
    assert(!muted && cparam_i_get(cfg_fg_freq) == 95200000);
    buttons_press(0, false);
    rds_press();
    assert(muted && cparam_i_get(cfg_fg_freq) == 88000000);
    dialog_destruct();
    assert(!muted && cparam_i_get(cfg_fg_freq) == 95200000);
    assert(cparam_i_get(cfg_cur_mode) == radio_mode_wfm);
}
