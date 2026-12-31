/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "cfg/cfg_api.h"
#include "network_tx.h"
#include "radio.h"
#include "scheduler.h"
#include "wfview.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static bool claimed;
struct ParamInt {
    int32_t v;
};
static struct ParamInt xit_offset;
ParamInt              *cfg_xit = &xit_offset;
static int32_t         split;
extern bool            stub_tx_refused;

bool scheduler_call(scheduler_fn_t fn, void *arg) {
    fn(arg);
    return true;
}
void scheduler_call_urgent(scheduler_fn_t fn, void *arg) {
    scheduler_call(fn, arg);
}
bool radio_get_ptt(void) {
    return false;
}
int32_t radio_tx_freq(void) {
    return split ? split : cparam_i_get(cfg_fg_freq);
}
bool winlink_busy(void) {
    return false;
}
bool tx_player_claim(void) {
    if (claimed)
        return false;
    claimed = true;
    return true;
}
void tx_player_release(void) {
    claimed = false;
}

/* The clock of all of it, which "skip <ms>" puts forward (the linker's --wrap) */
static atomic_int skipped;
int               __real_clock_gettime(clockid_t id, struct timespec *t);
int               __wrap_clock_gettime(clockid_t id, struct timespec *t);

int __wrap_clock_gettime(clockid_t id, struct timespec *t) {
    int  r  = __real_clock_gettime(id, t);
    long ns = t->tv_nsec + atomic_load(&skipped) % 1000 * 1000000L;

    t->tv_sec += atomic_load(&skipped) / 1000 + ns / 1000000000L;
    t->tv_nsec = ns % 1000000000L;
    return r;
}

int main(void) {
    char         line[128];
    network_tx_t other;
    wfview_init();
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\n")] = 0;
        const char *err           = NULL;
        if (!strcmp(line, "on"))
            err = wfview_set_enabled(true);
        else if (!strcmp(line, "off"))
            err = wfview_set_enabled(false);
        else if (!strncmp(line, "user ", 5))
            err = wfview_set_login(false, line + 5);
        else if (!strncmp(line, "pass ", 5))
            err = wfview_set_login(true, line + 5);
        else if (!strcmp(line, "other"))
            err = network_tx_begin(&other) ? NULL : "busy";
        else if (!strcmp(line, "end"))
            network_tx_end(&other, false);
        else if (!strcmp(line, "claim"))
            err = tx_player_claim() ? NULL : "busy";
        else if (!strcmp(line, "release"))
            tx_player_release();
        else if (!strcmp(line, "refuse"))
            stub_tx_refused = true;
        else if (!strcmp(line, "allow"))
            stub_tx_refused = false;
        else if (!strcmp(line, "split"))
            split = 27000000;
        else if (!strcmp(line, "simplex"))
            split = 0;
        else if (!strcmp(line, "xit"))
            xit_offset.v = -1000;
        else if (!strcmp(line, "zero"))
            xit_offset.v = 0;
        else if (!strncmp(line, "skip ", 5))
            atomic_fetch_add(&skipped, atoi(line + 5));
        else
            return 1;
        puts(err ? err : "ok");
        fflush(stdout);
    }
    return 0;
}
