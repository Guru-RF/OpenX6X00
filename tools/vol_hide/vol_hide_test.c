// SPDX-License-Identifier: LGPL-2.1-or-later
/* Run the main screen's one-shot timer and VOL control on a stepped LVGL clock. */
#include "screen_main.c"
#include <assert.h>

uint32_t lv_tick_mono_now;
ParamInt *cfg_buttons_hide;
static rotary_t knob;
rotary_t *vol = &knob;
static bool hidden, down, app, editing;
extern cfg_ctrl_t displayed, adjusted;
extern int readouts;

int32_t param_i_get(const ParamInt *p) { return 1; }  /* After 3 s */
bool dialog_is_run(void) { return app; }
rtty_state_t rtty_get_state(void) { return RTTY_OFF; }
bool walkie_on(void) { return false; }
bool keypad_vol_down(void) { return down; }
bool buttons_hidden(void) { return hidden; }
void buttons_hide(bool hide) { hidden = hide; }
void knobs_set_vol_state(bool edit) { editing = edit; }
bool knobs_visible(void) { return !hidden; }
void msg_update_knob(encoder_binds_t k, const char *line, bool edit) {}
void voice_trace(const char *fmt, ...) {}
void voice_say_ctrl(const char *line) {}
bool voice_is_on(void) { return false; }
void voice_say_knob_state(const char *name, bool choosing, const char *line) {}

static void advance(uint32_t ms) {
    lv_tick_mono_now += ms;
    lv_timer_handler();
}

int main(void) {
    lv_init();
    main_screen_buttons_wake();
    vol_set_ctrl(CTRL_RFG);
    advance(2000);
    buttons_keep();
    vol_update(1);
    assert(adjusted == CTRL_RFG);
    advance(2999);
    assert(!hidden && vol_get_ctrl() == CTRL_RFG);

    int before = readouts;
    advance(1);
    assert(hidden && vol_get_ctrl() == CTRL_VOL);
    assert(vol->state == VOL_STATE_EDIT && displayed == CTRL_VOL && editing);
    assert(readouts == before);
    vol_update(1);
    assert(adjusted == CTRL_VOL);

    /* A new choice while hidden stays until the next actual auto-hide. */
    vol_set_ctrl(CTRL_PWR);
    buttons_keep();
    advance(3000);
    vol_update(1);
    assert(adjusted == CTRL_PWR);
    assert(hidden && vol_get_ctrl() == CTRL_PWR);
    main_screen_buttons_wake();
    app = true;
    advance(3000);
    assert(!hidden && vol_get_ctrl() == CTRL_PWR);
    app = false;
    down = true;
    buttons_keep();
    vol_toggle();
    advance(3000);
    assert(hidden && vol_get_ctrl() == CTRL_PWR && vol->state == VOL_STATE_SELECT);
    down = false;

    /* Full-screen views can hide the buttons before the timer expires. */
    main_screen_buttons_wake();
    buttons_hide(true);
    advance(3000);
    assert(vol_get_ctrl() == CTRL_PWR);

    /* Even with Volume selected, a turn must adjust it, not scroll the list. */
    main_screen_buttons_wake();
    vol_set_ctrl(CTRL_VOL);
    vol_toggle();
    assert(vol->state == VOL_STATE_SELECT && !editing);
    advance(3000);
    assert(hidden && vol_get_ctrl() == CTRL_VOL && vol->state == VOL_STATE_EDIT && editing);
    puts("vol_hide: passed");
    return 0;
}
