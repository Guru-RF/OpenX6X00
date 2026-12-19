/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of what the headset's play/pause button does as a PTT (src/bt_button.h, Settings >
 *  Bluetooth > BUTTON PTT): one press keys from receive, several seen at once key nothing (#506), a press lets go of a
 *  TX the button keyed with the switch on or off, and of the side key's headset TX with it on; with it off a press does
 *  nothing else. See the Makefile.
 */

#include "bt_button.h"

#include <stdio.h>

static int checks, failed;

static void check(bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAIL %s\n", what);
    }
}

int main(void) {
    /* No press: nothing, whatever the state */
    for (int tx = 0; tx <= 1; tx++)
        for (int by = 0; by <= 1; by++)
            for (int on = 0; on <= 1; on++) check(bt_button_act(0, tx, by, on) == BT_BUTTON_NONE, "no press: nothing");
    check(bt_button_act(-1, false, false, true) == BT_BUTTON_NONE, "a count below zero: nothing");

    /* Receive, BUTTON PTT on */
    check(bt_button_act(1, false, false, true) == BT_BUTTON_KEY, "receive, one press: keys");
    check(bt_button_act(2, false, false, true) == BT_BUTTON_UNSURE,
          "receive, a press to key and one to let go seen at once: nothing keyed");
    check(bt_button_act(3, false, false, true) == BT_BUTTON_UNSURE, "receive, three presses at once: nothing keyed");

    /* Receive, BUTTON PTT off */
    check(bt_button_act(1, false, false, false) == BT_BUTTON_NONE, "off: a press keys nothing");
    check(bt_button_act(2, false, false, false) == BT_BUTTON_NONE, "off: presses key nothing");

    /* On the air through the button */
    check(bt_button_act(1, true, true, true) == BT_BUTTON_STOP, "the button's TX, a press: lets go");
    check(bt_button_act(2, true, true, true) == BT_BUTTON_STOP, "the button's TX, two presses at once: lets go");
    check(bt_button_act(1, true, true, false) == BT_BUTTON_STOP,
          "the button's TX, BUTTON PTT switched off since: a press still lets go");
    check(bt_button_act(3, true, true, false) == BT_BUTTON_STOP, "the button's TX, off since, three presses: lets go");

    /* On the air through the side PTT key, with the headset's mic */
    check(bt_button_act(1, true, false, true) == BT_BUTTON_STOP,
          "the side key's TX, BUTTON PTT on: lets go, as before");
    check(bt_button_act(1, true, false, false) == BT_BUTTON_NONE,
          "the side key's TX, BUTTON PTT off: the press dropped, as before");

    printf("bt_button: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
