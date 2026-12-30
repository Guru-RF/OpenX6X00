/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * TX power through radio.c's supply readings and setting observer, on both boards. And the low battery's power-off
 * and its warning (#500), as the GUI is told them.
 */

#include <assert.h>
#include <stdio.h>

#include "bat_watch.h"
#include "fakes.h"
#include "radio.h"
#include "scheduler.h"
#include "screen_light.h"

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

static int offs, backs, warnings;    /* the power-off started, called off; its warning */

static void low_power(bool low) {
    if (low) {
        offs++;
    } else {
        backs++;
    }
}

static void low_power_warn(void) {
    warnings++;
}

static void told(int off, int back, int warning) {
    assert(offs == off);
    assert(backs == back);
    assert(warnings == warning);
}

/* The readings on battery alone, the base in TX or not */
static void battery_for(uint8_t vbat, bool tx, int ms) {
    supply = (supply_t){.vbat = vbat, .batcap = 80, .tx = tx};
    for (int t = 0; t < ms; t += 400) {
        base_reading();
        clock_add(400);
        gui_run();
    }
}

static void silent_for(int ms) {
    supply.silent = true;
    for (int t = 0; t < ms; t += 400) {
        base_packet();
        clock_add(400);
        gui_run();
    }
}

static void nothing(void *arg) {
    (void)arg;
}

static void low_battery(void) {
    radio_set_low_power_cb(low_power);
    radio_set_low_power_warn_cb(low_power_warn);

    /* FT8 that sags the battery to BAT_LOW, back up after each: the power-off as before, no warning */
    battery_for(BAT_LOW + 8, false, 4000);
    for (int i = 0; i < 4; i++) {
        battery_for(BAT_LOW, true, 12800);
        told(i + 1, i, 0);
        battery_for(BAT_LOW + 8, false, 17200);
        told(i + 1, i + 1, 0);
    }

    /* Still down after it: said, once */
    battery_for(BAT_LOW, true, 12800);
    battery_for(BAT_LOW, false, 8000);
    told(5, 4, 1);
    battery_for(BAT_HIGH, false, 400);
    told(5, 5, 1);

    /* On receive with the power-off. The GUI's queue full: both once there is room again */
    while (scheduler_put(nothing, NULL, 0)) {}
    supply.vbat = BAT_LOW;
    for (int i = 0; i < 5; i++) {
        base_reading();
        clock_add(400);
    }
    gui_run();
    told(5, 5, 1);
    battery_for(BAT_LOW, false, 400);
    told(6, 5, 2);
    battery_for(BAT_HIGH, false, 400);

    /* The base silent with the warning held back: the power-off goes on, so it is said, once */
    battery_for(BAT_LOW, true, 4000);
    told(7, 6, 2);
    silent_for(2800);
    told(7, 6, 2);
    silent_for(12000);
    told(7, 6, 3);
    battery_for(BAT_LOW, false, 4000);
    told(7, 6, 3);
    battery_for(BAT_HIGH, false, 400);
    told(7, 7, 3);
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

    low_battery();
    assert(!fake_errors);
    puts("Low battery on TX and receive OK");

    radio_poweroff();
    assert(radio_get_state() == RADIO_POWEROFF);
#ifdef BOARD_X6200
    assert(backlight_level() == -1);
#else
    assert(backlight_level() >= 0);
#endif
    assert(!fake_errors);
    base_packet();
    assert(radio_get_state() == RADIO_OFF);
    puts("Backlight at power-off OK");
    return 0;
}
