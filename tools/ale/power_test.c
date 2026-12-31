/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The ALE window's filter and both shutdown paths' common handoff. A different
 * mode comes back with the saved dial, so restoring after that is too late. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum { RADIO_RX, RADIO_TX };
enum { radio_mode_usb, radio_mode_cw };
static int state, timer, low, cfg_cur_mode, cfg_cur_filter_low, cfg_cur_filter_high;
static bool alive, paused, saved;

#define LV_MAX(a,b) ((a) > (b) ? (a) : (b))
#define LV_MIN(a,b) ((a) < (b) ? (a) : (b))
#define cparam_i_get(p) (p)
#define cparam_i_set(p, v) ((p) = (v))
#define radio_set_tx_filter(lo, hi) ((void)0)
#define radio_set_rx_dsp_off(on) ((void)0)
#define radio_get_state() state
#define cluster_client_stop() ((void)0)
#define winlink_mode_back() ((void)0)

static void lv_timer_pause(int t) {
    assert(t == timer);
    paused = true;
}

static void band_keep_end(void) {
    assert(cfg_cur_filter_low == low && cfg_cur_filter_high == 2400);
    cfg_cur_mode = radio_mode_cw;
}

static void radio_poweroff(void) {
    assert(cfg_cur_filter_low == low && cfg_cur_filter_high == 2400);
    saved = true;
}

#include "power.inc"

int main(void) {
    cfg_cur_filter_high = 2400;
    for (state = RADIO_RX; state <= RADIO_TX; state++) {
        low = cfg_cur_filter_low = state == RADIO_RX ? 300 : 800;
        alive = true;
        saved = paused = false;
        usb();
        filters(true);
        assert(cfg_cur_filter_low == LV_MIN(low, 600) && cfg_cur_filter_high == 2700);
        power_off();
        assert(saved && paused);
        assert(cfg_cur_mode == (state == RADIO_RX ? radio_mode_cw : radio_mode_usb));
    }
    alive = paused = false;
    cfg_cur_mode = radio_mode_cw;
    dialog_ale_poweroff();
    assert(!paused && cfg_cur_mode == radio_mode_cw);
    puts("ALE restores the SSB filter before the saved dial and power-off");
}
