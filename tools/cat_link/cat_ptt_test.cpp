/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * The X6200's first CAT PTT on a fresh GUI after the base's post-update power-off (#663).
 * Real cat_init(), CAT thread and scheduler, a pty for DEV USB and a boolean for the radio.
 * Exercise a full ordinary GUI queue (as at startup, #33). The incident log contains
 * neither a CAT trace nor queue depths.
 */

#include "cat.h"
#include "cfg/settings_manager.h"
#include "scheduler.h"
extern "C" {
#include "gui_wake.h"
#include "meter.h"
#include "radio.h"
#include "tx_info.h"
}

#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <pty.h>
#include <unistd.h>
#include <vector>

using bytes = std::vector<uint8_t>;

static std::atomic<bool> wake;
static bool keyed, refuse;
static int  host, presses, releases, pending, failed;

void gui_wake() { wake = true; }
void radio_usb_to_cat() {}
uint32_t radio_caps() { return HW_CAP_SAM_WFM; }
int16_t meter_get_raw_db() { return 0; }
float tx_info_get_alc(bool *) { return 0; }
void tx_info_get(float *p, float *s) { *p = *s = 0; }
radio_state_t radio_get_state() { return keyed ? RADIO_TX : RADIO_RX; }
bool radio_get_ptt() { return keyed; }
bool radio_get_modem() { return false; }

bool radio_set_ptt(bool tx) {
    assert(scheduler_on_gui_thread());
    assert(!pending);    /* releases still run in order */
    if (tx && refuse) return false;
    keyed = tx;
    if (tx) presses++;
    else releases++;
    return true;
}

static void background(void *) { pending--; }

/* Hold the GUI until CAT either queues its request (gui_wake) or answers without running it.
 * With the reserve full too, the GUI has to make room before CAT can post a wake. */
static void request(const char *what, const bytes &cmd, const bytes &answer, bool tx, bool reserve_full = false) {
    bytes req = {0xFE, 0xFE, 0xA4, 0xE0}, resp = {0xFE, 0xFE, 0xE0, 0xA4};
    req.insert(req.end(), cmd.begin(), cmd.end());
    req.push_back(0xFD);
    resp.insert(resp.end(), answer.begin(), answer.end());
    resp.push_back(0xFD);
    wake = false;
    if (write(host, req.data(), req.size()) != (ssize_t)req.size()) _Exit(2);

    bytes got;
    for (int i = 0; i < 500; i++) {
        if (wake || (reserve_full && i > 50 && got.size() == req.size())) scheduler_work();
        pollfd p = {host, POLLIN, 0};
        if (poll(&p, 1, 1) > 0) {
            uint8_t buf[64];
            ssize_t n = read(host, buf, sizeof(buf));
            if (n <= 0) _Exit(2);
            got.insert(got.end(), buf, buf + n);
            if (got.size() > req.size() && got.back() == 0xFD) break;
        }
    }
    bytes expected = req;   /* the echo, then the answer */
    expected.insert(expected.end(), resp.begin(), resp.end());
    if (got != expected || keyed != tx) {
        printf("FAIL %s: PTT %d, received", what, keyed);
        for (auto v : got) printf(" %02x", v);
        printf("\n");
        failed++;
    }
    while (pending) scheduler_work();
}

int main() {
    int  slave;
    char name[128];
    if (openpty(&host, &slave, name, nullptr, nullptr) || setenv("X6100_CAT_DEV", name, 1)) {
        perror("CAT pty");
        return 2;
    }
    scheduler_init();
    cfg_sm.cp_fg_freq.set(14265000);
    cfg_sm.cp_cur_mode.set(radio_mode_usb_dig);
    cat_init();

    const bytes on = {0x1C, 0, 1}, off = {0x1C, 0, 0}, get = {0x1C, 0}, ok = {0xFB}, ng = {0xFA};
    request("Test CAT", {0x03}, {0x03, 0, 0x50, 0x26, 0x14, 0}, false);
    request("first on", on, ok, true);
    request("read TX", get, on, true);
    while (scheduler_put_noargs(background)) pending++;
    request("first off, ordinary queue full", off, ok, false);
    request("read RX", get, off, false);
    request("later on", on, ok, true);
    request("later off", off, ok, false);

    while (scheduler_put_noargs(background)) pending++;
    request("no reserve for on", on, ng, false);
    request("on before full reserve", on, ok, true);
    while (scheduler_put_urgent(background, nullptr, 0)) pending++;
    request("off, reserve full too", off, ok, false, true);

    refuse = true;
    request("refused", on, ng, false);
    refuse = false;
    const char text[] = "TX;T 1\n";
    if (write(host, text, sizeof(text) - 1) != sizeof(text) - 1) _Exit(2);
    request("text on the line", get, off, false);
    request("unknown state", {0x1C, 0, 2}, ng, false);
    request("trailing data", {0x1C, 0, 1, 'X'}, ng, false);
    if (presses != 3 || releases != 3) {
        printf("FAIL %d presses and %d releases\n", presses, releases);
        failed++;
    }
    printf("%s: cat_ptt (%d failed)\n", failed ? "FAIL" : "ok", failed);
    fflush(stdout);
    _Exit(failed ? 1 : 0);   /* cat_init starts a detached thread */
}
