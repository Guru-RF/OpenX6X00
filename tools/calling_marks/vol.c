/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Exercise the main screen's VOL watcher with simulated screen transitions. */
#include "knob_press.h"
#include <assert.h>
#include <stdio.h>

enum { cfg_marker_hold, cfg_knob_press_next, RADIO_RX = 0, RTTY_OFF = 0 };
static bool enabled, next, down, keys, tx, cw, rtty;
static unsigned advances, toggles, prompts;
static int obj;

static bool param_i_get(int id) { return id == cfg_marker_hold ? enabled : next; }
static bool main_screen_has_keys(void) { return keys; }
static int radio_get_state(void) { return tx; }
static bool cw_field_visible(void) { return cw; }
static int rtty_get_state(void) { return rtty; }
static bool keypad_vol_down(void) { return down; }
static void vol_next(void) { ++advances; }
static void vol_toggle(void) { ++toggles; }
static void settings_window_marker(int parent) { assert(parent == obj); ++prompts; }

#include "marker_vol.inc"

int main(void) {
    enabled = keys = true;
    for (int setting = 0; setting < 2; ++setting) {
        next = setting;
        for (int event = 0; event < 8; ++event) {
            advances = toggles = prompts = 0;
            down = true;
            assert(marker_available());
            knob_press_begin(&marker_watch, 100);
            marker_poll(120, true);
            assert(marker_watch.watching && !(advances || toggles || prompts));
            switch (event) {
                case 0: down = false; break;
                case 1: tx = true; break;
                case 2: cw = true; break;
                case 3: rtty = true; break;
                case 4: keys = false; break;
                case 5: enabled = false; break;
                case 6: break;  /* a window takes the keys between polls */
                case 7: break;  /* uninterrupted hold */
            }
            marker_poll(event == 7 ? 500 : 300, event != 6);
            assert(!marker_watch.watching);
            enabled = keys = true;
            tx = cw = rtty = false;
            marker_poll(550, true);
            down = false;
            marker_poll(600, true);
            assert(prompts == (event == 7));
            assert(advances == (event != 7 && next));
            assert(toggles == (event != 7 && !next));
        }
    }
    puts("PASS  VOL short press, interrupted holds, window handoff and marker prompt");
}
