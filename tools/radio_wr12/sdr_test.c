/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The main screen's receiver selection with a stand-in for the network listener.
 * radio.c, its power hold, PTT and the VFO writes are real, as in carrier_test.c.
 */
#include "fakes.h"
#include "radio.h"
#include "sdr.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define LIST BOARD_DATA "/sdr/receivers.conf"

static sdr_entry_t receiver;
static int32_t tuned;
static bool listening;

void sdr_send(int32_t hz, const char *mode) {
    assert(listening && !strcmp(mode, "USB"));
    tuned = hz;
}

bool sdr_start(const sdr_entry_t *entry, int32_t hz, const char *mode) {
    assert(!listening && !base.ptt && base.pwr == 0 && !base.vox && base.train);
    listening = true;
    receiver = *entry;
    sdr_send(hz, mode);
    return true;
}

void sdr_stop(void) {
    assert(listening && !base.ptt && base.pwr == 0);
    listening = false;
}

int main(void) {
    fake_cfg_init();
    radio_init();
    radio_start();
    gui_run();
    unlink(LIST);
    sdr_load();
    assert(!sdr_selected() && !listening && !sdr_turn(1, 100));
    assert(sdr_count() == 2 && !strcmp(sdr_entry(0)->name, "Radio") && !sdr_delete(0));
    assert(!sdr_configured());
    assert(radio_set_ptt(true) && base.ptt);
    assert(!sdr_select(1, 7074000, "USB"));
    radio_set_ptt(false);
    int writes = base.vfo_writes;
    int remote = 7074000;
    for (int i = 1; i <= 2; i++) {
        assert(sdr_select(i, cparam_i_get(cfg_fg_freq), "USB"));
        assert(sdr_configured());
        assert(receiver.kind == SDR_UBER && !strcmp(receiver.name, i == 1 ? "TEL" : "BTL"));
        assert(!strcmp(receiver.url, i == 1 ? "https://on6ure-tel.tunnel.ubersdr.org/" :
                                             "https://on6ure-btl.tunnel.ubersdr.org/"));
        assert(tuned == remote);  /* comparing receivers keeps the remote frequency */
        remote += i * 100;
        assert(sdr_turn(i, 100) && tuned == remote);
        assert(radio_listen_reason() && radio_ptt_refused(NULL));
        assert(!radio_set_ptt(true) && !radio_get_ptt() && !base.ptt);
        radio_set_modem(true);
        assert(!base.modem && !radio_set_morse_key(true) && !base.key);
        assert(base.vfo_writes == writes && cparam_i_get(cfg_fg_freq) == 7074000);
    }
    assert(sdr_select(0, 0, NULL) && !listening && base.pwr == 5 && base.vox && !base.train);
    assert(!sdr_configured());
    assert(!radio_listen_reason());
    assert(base.vfo_writes == writes && radio_set_ptt(true) && base.ptt);
    radio_set_ptt(false);

    sdr_entry_t tel = *sdr_entry(1);
    assert(sdr_add(&tel) && sdr_configured());
    sdr_load();
    assert(sdr_configured() && sdr_delete(3) && !sdr_configured());
    sdr_load();
    assert(sdr_count() == 2 && !sdr_configured());  /* saved TEL and BTL */

    sdr_entry_t kiwi = {SDR_KIWI, "Club", "http://example.invalid:8073/", "test #42", "ON6URE/P"};
    assert(sdr_add(&kiwi) && sdr_delete(1));
    struct stat st;
    assert(!stat(LIST, &st) && !(st.st_mode & 077));
    sdr_load();
    assert(sdr_count() == 2 && !strcmp(sdr_entry(1)->name, "BTL") && sdr_configured());
    assert(sdr_select(2, 7100000, "USB") && receiver.kind == SDR_KIWI);
    assert(!strcmp(receiver.password, kiwi.password) && !strcmp(receiver.call, kiwi.call));
    assert(sdr_delete(1) && sdr_selected() == 1 && listening);
    assert(sdr_delete(1) && !listening);
    sdr_load();
    assert(!sdr_count() && !sdr_selected() && !sdr_configured());

    /* A saved list from before the marker, with only BTL left. */
    FILE *f = fopen(LIST, "w");
    assert(f);
    fputs("UberSDR\tBTL\thttps://on6ure-btl.tunnel.ubersdr.org/\t\t\n", f);
    assert(!fclose(f));
    sdr_load();
    assert(sdr_count() == 1 && !sdr_configured());
    assert(sdr_delete(1) && sdr_add(&tel));
    sdr_load();
    assert(sdr_count() == 1 && sdr_configured());  /* operator added TEL back */
    unlink(LIST);
    puts("SDR list, remote dial, local VFO and TX hold passed");
    return 0;
}
