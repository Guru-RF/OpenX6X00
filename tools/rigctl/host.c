/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Host exercise of the real TCP listener. The test drives the GUI's switch and locks over stdin.
 */
#define _GNU_SOURCE
#include <assert.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>

/* Verify the production bind, then use an ephemeral port on loopback only. */
static int test_bind(int fd, const struct sockaddr *addr, socklen_t len) {
    struct sockaddr_in local = *(const struct sockaddr_in *)addr;
    assert(local.sin_addr.s_addr == htonl(INADDR_ANY) && ntohs(local.sin_port) == 4533);
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    local.sin_port = 0;
    return bind(fd, (struct sockaddr *)&local, len);
}

#define bind test_bind
#include "build/rigctl_server.c"
#undef bind

struct ComputedParamInt { int value; };
static ComputedParamInt dial = {7100000}, mode = {radio_mode_lsb}, width = {2400};
ComputedParamInt *cfg_fg_freq = &dial, *cfg_cur_mode = &mode, *cfg_cur_filter_bw = &width;
ParamInt *cfg_rigctl;
static bool enabled;
static char hold;

int32_t cparam_i_get(const ComputedParamInt *p) { return p->value; }
void cparam_i_set(ComputedParamInt *p, int32_t v) {
    assert(p == &mode);
    p->value = v;
}
void param_i_set(ParamInt *p, int32_t v) {
    assert(p == cfg_rigctl);
    enabled = v;
}
bool cfg_is_valid_hw_freq(int32_t hz) { return hz >= BOARD_HF_MIN_HZ && hz <= BOARD_HF_MAX_HZ; }
int32_t cfg_band_of(int32_t hz) { return hz / 1000000; }
int32_t cfg_band_current(void) { return cfg_band_of(dial.value); }
void main_screen_set_freq(uint64_t hz) { dial.value = hz; }
bool main_screen_freq_locked(void) { return hold == 'f'; }
bool main_screen_mode_locked(void) { return hold == 'm'; }
bool main_screen_band_locked(void) { return hold == 'b'; }
bool backlight_tick(void) { return false; }
uint32_t radio_caps(void) { return hold == '6' ? HW_CAP_SAM_WFM : 0; }
void ctl_get(ctl_info_t *o) { o->kind = hold == 'c' ? CTL_BROWSER : CTL_LOCAL; }
bool ctl_transmitting(void) { return hold == 't'; }
bool radio_get_ptt(void) { return hold == 'p'; }
bool radio_get_modem(void) { return hold == 'a'; }
bool tx_player_busy(void) { return hold == 'd'; }
bool winlink_busy(void) { return hold == 'w'; }

struct lv_timer { void (*fn)(lv_timer_t *); uint32_t ms; };
static lv_timer_t gui;
lv_timer_t *lv_timer_create(void (*fn)(lv_timer_t *), uint32_t ms, void *data) {
    (void)data;
    gui = (lv_timer_t){fn, ms};
    return &gui;
}
void lv_timer_del(lv_timer_t *t) { t->fn = NULL; }

int main(void) {
    struct pollfd input = {.fd = STDIN_FILENO, .events = POLLIN};
    setbuf(stdout, NULL);
    rigctl_server_set_enabled(false);
    for (;;) {
        assert(enabled == (listener >= 0) && enabled == (gui.fn != NULL));
        struct sockaddr_in local = {0};
        socklen_t len = sizeof(local);
        if (enabled && getsockname(listener, (struct sockaddr *)&local, &len) < 0)
            return 1;
        printf("%d\n", ntohs(local.sin_port));
        while (poll(&input, 1, enabled ? (int)gui.ms : -1) == 0)
            gui.fn(&gui);
        int ch = getchar();
        if (ch == EOF)
            return 0;
        if (ch == 'z') {    /* IDLE_MS go by with nothing to read */
            for (int i = 0; i < IDLE_MS / TICK_MS; i++)
                gui.fn(&gui);
            continue;
        }
        if (ch == '+' || ch == '-')
            rigctl_server_set_enabled(ch == '+');
        else
            hold = ch;
    }
}
