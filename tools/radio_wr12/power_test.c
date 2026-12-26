/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * TX power through radio.c's supply readings and setting observer, on both boards.
 */

#include <assert.h>
#include <stdio.h>

#include "fakes.h"
#include "radio.h"

#ifdef BOARD_X6200
#define EXTERNAL_W 8.0f
#else
#define EXTERNAL_W 10.0f
#endif

/* One supply reading every 400 ms, long enough for bat_supply_reading to accept the change. */
static void supply_for(uint8_t vext, int ms) {
    supply = (supply_t){.vbat = 83, .vext = vext, .batcap = 80, .charging = vext > 0};
    for (int t = 0; t < ms; t += 400) {
        base_reading();
        clock_add(400);
        gui_run();
    }
}

static void power_is(float cap, float pwr) {
    assert(cfg_pwr_max_get() == cap);
    assert(param_f_get(cfg_pwr) == pwr);
    assert(base.pwr == pwr);
}

int main(void) {
    const char *reduced = "TX power 5 W on battery";

    fake_cfg_init();
    radio_init();
    radio_start();
    gui_run();
    supply_for(135, 22000);
    cfg_pwr_set(10.0f);
    power_is(EXTERNAL_W, EXTERNAL_W);

    said_clear();
    supply_for(0, 6000);
    power_is(5.0f, 5.0f);
    assert(said(reduced));
    cfg_pwr_set(10.0f);
    power_is(5.0f, 5.0f);
    supply_for(135, 6000);
    power_is(EXTERNAL_W, 5.0f);

    set_i(cfg_bat_10w, 1);
    cfg_pwr_set(10.0f);
    power_is(EXTERNAL_W, EXTERNAL_W);
    said_clear();
    supply_for(0, 6000);
    power_is(10.0f, EXTERNAL_W);
    assert(!said(reduced));
    cfg_pwr_set(10.0f);
    power_is(10.0f, 10.0f);
    supply_for(135, 6000);
    power_is(EXTERNAL_W, EXTERNAL_W);
    assert(!said(reduced));

    supply_for(0, 6000);
    cfg_pwr_set(10.0f);
    set_i(cfg_bat_10w, 0);
    power_is(5.0f, 5.0f);
    assert(said(reduced));

    /* PWR need not move for an independent TUNE to need capping. */
    set_i(cfg_bat_10w, 1);
    power_is(10.0f, 5.0f);
    radio_set_tune(10.0f, 15000);
    radio_set_pwr(10.0f);
    assert(base.pwr == 10.0f);
    supply_for(135, 6000);
    assert(base.pwr == EXTERNAL_W);
    supply_for(0, 6000);
    said_clear();
    set_i(cfg_bat_10w, 0);
    power_is(5.0f, 5.0f);
    assert(!said(reduced));
    radio_set_tune(0.0f, 0);

    /* An app with its own power, including a request in flight as the limit drops. */
    set_i(cfg_bat_10w, 1);
    radio_set_pwr(7.0f);
    assert(base.pwr == 7.0f);
    set_i(cfg_bat_10w, 0);
    power_is(5.0f, 5.0f);
    radio_set_pwr(7.0f);
    power_is(5.0f, 5.0f);
    assert(!fake_errors);
    puts("Battery and external TX power OK");
    return 0;
}
