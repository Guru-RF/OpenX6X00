"""Offline FT8 WebSocket controls. Run python3 tools/apps_web/ft8_control_test.py.
Build the actual lease and command handlers with a simulated radio and GUI queue.
SPDX-License-Identifier: LGPL-2.1-or-later
"""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

SRC = Path(__file__).resolve().parents[2] / "src"
RADIO = """
enum { RADIO_RX, RADIO_TX, RADIO_ATU_RUN };
int radio_get_state(void);
"""
STUBS = r"""
#include "control_owner.h"
#include "radio.h"
#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ROLE_VIEW, ROLE_OPERATE, ROLE_ADMIN, FT8_RC_STOP };
typedef struct { int sess; uint8_t role; char ip[48]; atomic_uint connection; uint32_t ctl_told; } client_t;
static client_t clients[2];
static struct { uint8_t role; char name[32]; } sessions[] = {{ROLE_OPERATE, "phone"}, {ROLE_ADMIN, "desk"}};
static int nsessions = 2, state, stops, errors;
static pthread_mutex_t sess_mux = PTHREAD_MUTEX_INITIALIZER;
static atomic_bool ft8_resend;
static bool modem, ptt, full, sending, tuning, locked;
#define BOARD_PWR_MIN 0.1f
static float cap = 7.0f, supply = 8.0f, watts;
static float tx_digital_cap(void) { return cap; }
static float cfg_pwr_max_get(void) { return supply; }
static void cfg_pwr_set(float w) { assert(locked); watts = w; }
static bool ext_tune_on(void) { return tuning; }
static void qso_lock(void) { assert(!locked); locked = true; }
static void qso_unlock(void) { assert(locked); locked = false; }
static void (*queued)(void *);
static void *job;

int radio_get_state(void) { return state; }
static bool radio_get_modem(void) { return modem; }
static bool radio_get_ptt(void) { return ptt; }
static void client_textf(client_t *c, const char *msg, ...) {
    (void)c;
    if (!strncmp(msg, "err ", 4)) errors++;
}
static void client_text(client_t *c, const char *msg) { client_textf(c, msg); }
static bool scheduler_put_urgent(void (*fn)(void *), void *arg, size_t n) {
    if (full) return false;
    assert(!queued);
    job = malloc(n);
    assert(job);
    memcpy(job, arg, n);
    queued = fn;
    return true;
}
static bool ft8_window_remote(int cmd, int arg, const void *cell) {
    assert(cmd == FT8_RC_STOP && !arg && !cell);
    stops++;
    return true;
}
"""
TESTS = r"""
static void work(bool accepted) {
    int before = stops;
    assert(queued);
    queued(job);
    free(job);
    queued = NULL;
    assert(stops == before + (int)accepted);
    assert(atomic_exchange(&ft8_resend, false) == accepted);
}
#define WORD(literal) ft8_control_word(c, literal, sizeof(literal) - 1)
int main(void) {
    client_t *c = clients;
    ctl_init();
    const char *bad[] = {NULL, "", "0", "-5", "+5", "05", "1.5", "5W", "101", "1000"};
    for (size_t i = 0; i < sizeof(bad)/sizeof(*bad); i++) assert(!ft8_power_arg(bad[i]));
    assert(ft8_power_arg("1") == 1 && ft8_power_arg("100") == 100);
    assert(remote_power(ft8_power_arg("70")) && watts == 7.0f);
    supply = 5.0f;
    assert(!remote_power(51) && !remote_power(0) && !remote_power(-1));
    assert(remote_power(50) && watts == 5.0f);
    cap = 2.5f;
    assert(!remote_power(26) && remote_power(25) && watts == 2.5f);
    for (int i = 1; i < 32; i++) {
        sending = i & 1;
        modem = i & 2;
        ptt = i & 4;
        tuning = i & 8;
        state = (i & 16) ? RADIO_TX : RADIO_RX;
        assert(!remote_power(1) && !locked && watts == 2.5f);
    }
    state = RADIO_ATU_RUN;
    sending = modem = ptt = tuning = false;
    assert(!remote_power(1) && !locked && watts == 2.5f);
    state = RADIO_RX;
    assert(remote_power(1) && watts == 0.1f);
    assert(!WORD("ft8 stop now") && !WORD("ft8 stop\0cq") && !WORD("ft8 reply 123"));
    assert(!WORD("control handback ") && !WORD("control take") && !WORD("ft8 STOP"));
    assert(WORD("ft8 stop") && WORD("control handback")); /* viewer */
    c->role = ROLE_OPERATE;
    c->sess = -1;
    assert(WORD("ft8 stop") && WORD("control handback")); /* unpaired */
    c->sess = 1;
    assert(WORD("ft8 stop") && WORD("control handback")); /* mismatched role */
    assert(errors == 6 && !queued && ctl_holds(CTL_NONE, 0));
    c->sess = 0;
    assert(WORD("ft8 stop"));
    work(true);
    assert(ctl_holds(CTL_NONE, 0));
    assert(WORD("control handback") && ctl_holds(CTL_BROWSER, 0));
    state = RADIO_TX;
    assert(WORD("ft8 stop"));
    ctl_local_input();
    work(true);
    assert(WORD("control handback") && ctl_holds(CTL_LOCAL, 0));
    assert(WORD("ft8 stop"));
    work(true);
    assert(ctl_holds(CTL_LOCAL, 0));
    state = RADIO_ATU_RUN;
    assert(WORD("control handback") && ctl_holds(CTL_LOCAL, 0));
    state = RADIO_RX;
    modem = true;
    assert(WORD("control handback") && ctl_holds(CTL_LOCAL, 0));
    modem = false;
    ptt = true;
    assert(WORD("control handback") && ctl_holds(CTL_LOCAL, 0));
    ptt = false;
    assert(WORD("ft8 stop") && WORD("control handback"));
    work(true);   /* the same connection regained control before the GUI ran */
    assert(ctl_holds(CTL_BROWSER, 0));
    ctl_kind_t other[] = {CTL_BROWSER, CTL_TCI, CTL_WFVIEW};
    for (size_t k = 0; k < sizeof(other) / sizeof(other[0]); k++) {
        assert(WORD("ft8 stop"));
        assert(ctl_claim(other[k], 1, "other", true));
        work(false);   /* owner changed while queued */
        assert(WORD("control handback") && ctl_holds(other[k], 1));
        assert(WORD("ft8 stop") && !queued);
        ctl_release(other[k], 1);
        assert(WORD("control handback") && ctl_holds(CTL_BROWSER, 0));
    }
    assert(errors == 9);
    assert(WORD("ft8 stop"));
    ctl_release(CTL_BROWSER, 0);
    atomic_fetch_add(&c->connection, 1);
    c->sess = 1;
    c->role = ROLE_ADMIN;
    assert(WORD("control handback"));
    work(false);       /* slot now belongs to a different socket */
    full = true;
    assert(WORD("ft8 stop") && !queued && errors == 10);
    full = false;
    assert(WORD("ft8 stop"));
    work(true);
    return 0;
}
"""


def main():
    src = (SRC / "remote_server.c").read_text()

    def section(start, end):
        left = src.index(start)
        return src[left:src.index(end, left)]

    window = (SRC / "ft8_window.c").read_text()
    handlers = (window[window.index("static int digital_max10("):window.index("void ft8_window_status(")] +
                section("static int ft8_power_arg(", '/* "ft8 open|') +
                section("static void ctl_tell(client_t *c) {", "static void role_tell(") +
                section("static bool allowed(", "\n}\n") + "\n}\n" +
                section("/* FT8 Stop is queued", "static void handle_text("))
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        (d / "radio.h").write_text(RADIO)
        (d / "control_owner.c").write_bytes((SRC / "control_owner.c").read_bytes())
        (d / "test.c").write_text(STUBS + handlers + TESTS)
        cc = shlex.split(os.environ.get("CC", "cc"))
        subprocess.run(cc + ["-Wall", "-Wextra", "-Werror", "-std=c11", "-D_POSIX_C_SOURCE=200809L",
                             "-pthread", "-I", str(SRC), "test.c", "control_owner.c", "-lm", "-o", "test"],
                       cwd=d, check=True)
        subprocess.run([str(d / "test")], cwd=d, check=True)
    print("FT8 Stop, handback and power passed")


if __name__ == "__main__":
    main()
