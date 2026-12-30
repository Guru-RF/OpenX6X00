// SPDX-License-Identifier: LGPL-2.1-or-later
// Compile the actual C encoder, acceleration, spot handling and plan_mode
// callbacks. Stand in for the display, input devices and radio state.
#include "src/band_plan.h"
#include "src/cfg/settings_manager_api.h"
#include "src/radio_types.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>

extern int32_t test_get(int field);
extern void test_set(int field, int32_t value);
enum { cfg_fg_freq, cfg_cur_mode, cfg_mode_freq_step, cfg_mode_from_plan };
#define cparam_i_get test_get
#define cparam_i_set test_set
#define param_i_get test_get
#define cfg_spot_snap_hold 4
#define cfg_spot_snap_slow 5
#define cfg_freq_accel_onset 6

static bool freq_lock, band_lock, mode_lock, ab_lock, on_air, app, walkie, ptt, lost, captured;
static int state, rtty, dx;
enum { RADIO_RX = 0, RTTY_OFF = 0, FREQ_ACCEL_LITE = 1, FREQ_ACCEL_STRONG = 2 };
static struct { struct { int x; } freq_accel; } params;
#define LV_MIN(a,b) fminf(a,b)
#define subject_i_get(x) (x)
#define main_screen_mode_locked() mode_lock
#define radio_get_state() state
#define radio_get_ptt() ptt
#define radio_no_data() lost
#define dialog_cb_knob(h,d) captured
#define dialog_is_run() app
#define dialog_rotary(d) ((void)0)
#define sdr_ui_turn(diff) false
#define walkie_on() walkie
#define sdr_ui_turn(diff) false   /* no web receiver open */
#define rtty_get_state() rtty
#define voice_say_freq(hz) ((void)0)
typedef struct { int64_t down; } radio_sat_t;
static bool radio_sat(radio_sat_t *s) { s->down = 0; return false; }    /* QO-100 off */
typedef struct { int16_t diff; uint16_t dt; } rotary_data_t;
typedef rotary_data_t lv_event_t;
#define lv_event_get_param(e) (e)
static int32_t align_int(int32_t hz, int32_t step) { return hz - hz % step; }
static bool spot_marks_crossed(int32_t a, int32_t b, int32_t *out) {
    *out = dx;
    return (a < dx && dx <= b) || (b <= dx && dx < a);
}

static bool editing_hz;
static int32_t marker_turn;
static bool settings_window_marker_dial(int32_t detents) {
    if (!editing_hz) return false;
    marker_turn = detents;
    return true;
}

#include "tuning.inc"

void encoder(int16_t diff, uint16_t dt, char flag, int32_t spot) {
    editing_hz = flag == 'e';
    marker_turn = 0;
    freq_lock = flag == 'f';
    band_lock = flag == 'b';
    mode_lock = flag == 'm';
    ab_lock = flag == 'v';
    app = flag == 'a';
    captured = flag == 'c';
    walkie = flag == 'w';
    state = flag == 't';
    rtty = flag == 'r';
    on_air = flag == 'o';
    ptt = flag == 'p';
    lost = flag == 'l';
    params.freq_accel.x = flag == 'x' ? FREQ_ACCEL_STRONG : 0;
    dx = spot;
    if (flag == 'h') knob_turn(diff, dt, false);
    else if (flag == 'k') freq_shift(diff, dt, false);
    else {
        rotary_data_t *event = malloc(sizeof(*event));
        assert(event);
        *event = (rotary_data_t){diff, dt};
        main_knob_cb(event);
        assert(marker_turn == (editing_hz ? diff : 0));
    }
}
