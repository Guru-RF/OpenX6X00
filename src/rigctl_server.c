/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * OpenX6X00 - Hamlib NET rigctl (#178, #497). No login. Only the active dial and mode can be written.
 * Keep this separate from Pat's rigctld, including its tune rules and its acknowledgements of PTT.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "rigctl_server.h"

#include "board.h"
#include "cfg/cfg_api.h"
#include "control_owner.h"
#include "radio.h"
#include "screen_light.h"
#include "screen_main.h"
#include "tx_player.h"
#include "winlink.h"

#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* Hamlib names and RIG_MODE_* bits. Only offer the modes the base implements. */
static const struct {
    const char *name;
    unsigned    bit;
} modes[] = {
    [radio_mode_lsb]     = {"LSB",    1u << 3},
    [radio_mode_lsb_dig] = {"PKTLSB", 1u << 10},
    [radio_mode_usb]     = {"USB",    1u << 2},
    [radio_mode_usb_dig] = {"PKTUSB", 1u << 11},
    [radio_mode_cw]      = {"CW",     1u << 1},
    [radio_mode_cwr]     = {"CWR",    1u << 7},
    [radio_mode_am]      = {"AM",     1u << 0},
    [radio_mode_nfm]     = {"FM",     1u << 5},
    [radio_mode_sam]     = {"SAM",    1u << 16},
    [radio_mode_wfm]     = {"WFM",    1u << 6},
};

static int last_mode(void) {
    return radio_caps() & HW_CAP_SAM_WFM ? radio_mode_wfm : radio_mode_nfm;
}

/* Hamlib 4.5.5 netrigctl_open reads the fixed part line by line, then key=value lines through "done".
 * One logical VFO (the dial), no TX ranges. The radio keeps its own filter for each mode. */
static int dump_state(char *out, size_t size) {
    unsigned mask = 0;
    for (int i = 0, last = last_mode(); i <= last; i++)
        mask |= modes[i].bit;
    return snprintf(out, size,
                    "1\n2\n1\n"                        /* protocol, model, ITU region */
                    "%d %d 0x%x -1 -1 0x1 0x0\n"      /* common RX range */
                    "0 0 0 0 0 0 0\n"                 /* end RX */
                    "0 0 0 0 0 0 0\n"                 /* end TX */
                    "0x%x 1\n0 0\n"                   /* tuning steps */
                    "0 0\n"                            /* filters */
                    "0\n0\n0\n0\n0\n0\n"              /* RIT, XIT, IF shift, announces, preamp, attenuator */
                    "0\n0\n0\n0\n0\n0\n"              /* get/set functions, levels, parameters */
                    "vfo_ops=0\nptt_type=0\ntargetable_vfo=0\n"
                    "has_get_vfo=0\nhas_set_vfo=0\nhas_get_freq=1\nhas_set_freq=1\ndone\n",
                    BOARD_HF_MIN_HZ, BOARD_HF_MAX_HZ, mask, mask);
}

/* Never take control from another remote, move a transmission or queue a change for later. */
static bool busy(void) {
    ctl_info_t owner;
    ctl_get(&owner);
    return (owner.kind != CTL_NONE && owner.kind != CTL_LOCAL) || ctl_transmitting() || radio_get_ptt() ||
           radio_get_modem() || tx_player_busy() || winlink_busy();
}

static int set_freq(const char *arg) {
    /* NET rigctl sends decimal Hz, e.g. 14074000.000000. Round to the nearest Hz. */
    char *end;
    errno = 0;
    long hz = strtol(arg, &end, 10);
    if (errno || end == arg || hz <= 0 || hz >= INT32_MAX)
        return -1;
    if (*end == '.') {
        end++;
        size_t digits = strspn(end, "0123456789");
        if (!digits)
            return -1;
        hz += *end >= '5';
        end += digits;
    }
    if (*end || !cfg_is_valid_hw_freq(hz))
        return -1;
    if (busy() || main_screen_freq_locked() ||
        ((main_screen_band_locked() || main_screen_mode_locked()) && cfg_band_of(hz) != cfg_band_current()))
        return -9;
    backlight_tick();
    main_screen_set_freq(hz);
    return cparam_i_get(cfg_fg_freq) == hz ? 0 : -9;
}

static int set_mode(const char *name, const char *width) {
    /* Hamlib requires a passband argument (0 = normal, -1 = unchanged). Do not set a filter. */
    char *end;
    errno = 0;
    long bw = strtol(width, &end, 10);
    if (errno || end == width || *end || bw < -1 || bw > INT32_MAX)
        return -1;
    for (int i = 0, last = last_mode(); i <= last; i++) {
        if (strcmp(name, modes[i].name))
            continue;
        if (busy() || main_screen_mode_locked())
            return -9;
        backlight_tick();
        cparam_i_set(cfg_cur_mode, i);
        return cparam_i_get(cfg_cur_mode) == i ? 0 : -9;
    }
    return -1;
}

/* The extended protocol's first line, "get_freq:" or "set_mode: USB 0", as Hamlib 4.5.5's rigctld has it. Refused
 * commands need it too: Ham2K PoLo tells by it which of its questions not to ask again (#497). */
static int heading(char *out, size_t size, const char *cmd, const char *args) {
    static const char *const names[] = {
        ['F'] = "set_freq",      ['f'] = "get_freq",       ['M'] = "set_mode",   ['m'] = "get_mode",
        ['V'] = "set_vfo",       ['v'] = "get_vfo",        ['T'] = "set_ptt",    ['t'] = "get_ptt",
        ['S'] = "set_split_vfo", ['s'] = "get_split_vfo",  ['I'] = "set_split_freq", ['i'] = "get_split_freq",
        ['J'] = "set_rit",       ['j'] = "get_rit",        ['Z'] = "set_xit",    ['z'] = "get_xit",
        ['L'] = "set_level",     ['l'] = "get_level",      ['U'] = "set_func",   ['u'] = "get_func",
        ['b'] = "send_morse",
    };
    const char *name = NULL;
    if (*cmd == '\\')
        name = strcmp(cmd, "\\chk_vfo") ? cmd + 1 : NULL;     /* its answer is one line, without a heading */
    else if (!cmd[1] && (size_t)*cmd < sizeof(names) / sizeof(names[0]))
        name = names[(size_t)*cmd];
    return name ? snprintf(out, size, *args ? "%s: %s\n" : "%s:\n", name, args) : 0;
}

/* One command per line. With a + before it, Hamlib's extended protocol: the heading, a label on each value, RPRT last */
static int answer(char *line, char *out, size_t size, bool *quit) {
    bool ext = *line == '+';
    char *save;
    char *cmd = strtok_r(line + ext, " \t", &save);
    if (!cmd)
        return 0;
    int head = ext ? heading(out, size, cmd, save + strspn(save, " \t")) : 0;
    out += head;    /* a line is at most 128 bytes: it fits */
    size -= head;
    char *a = strtok_r(NULL, " \t", &save);
    char *b = strtok_r(NULL, " \t", &save);
    int rc = -1;    /* RIG_EINVAL */

    if (!strcmp(cmd, "F") || !strcmp(cmd, "\\set_freq")) {
        if (a && !b)
            rc = set_freq(a);
    } else if (!strcmp(cmd, "M") || !strcmp(cmd, "\\set_mode")) {
        if (b && !strtok_r(NULL, " \t", &save))
            rc = set_mode(a, b);
    } else if (!strcmp(cmd, "f") || !strcmp(cmd, "\\get_freq")) {
        if (!a)
            return head + snprintf(out, size, ext ? "Frequency: %d\nRPRT 0\n" : "%d\n", (int)cparam_i_get(cfg_fg_freq));
    } else if (!strcmp(cmd, "m") || !strcmp(cmd, "\\get_mode")) {
        int i = cparam_i_get(cfg_cur_mode);
        if (!a && i >= 0 && i <= last_mode())
            return head + snprintf(out, size, ext ? "Mode: %s\nPassband: %d\nRPRT 0\n" : "%s\n%d\n", modes[i].name,
                                   (int)cparam_i_get(cfg_cur_filter_bw));
    } else if (!strcmp(cmd, "\\chk_vfo") && !a) {
        return snprintf(out, size, ext ? "ChkVFO: 0\n" : "0\n");
    } else if (!strcmp(cmd, "\\dump_state") && !a && !ext) {
        return dump_state(out, size);
    } else if ((!strcmp(cmd, "q") || !strcmp(cmd, "Q") || !strcmp(cmd, "\\quit")) && !a) {
        *quit = true;   /* netrigctl_close waits for the acknowledgement */
        rc = 0;
    } else {
        rc = -11;   /* RIG_ENAVAIL, including t/T, split and all other controls */
    }
    return head + snprintf(out, size, "RPRT %d\n", rc);
}

/* Nonblocking throughout. One command per client per timer tick keeps the GUI responsive even if a
 * client streams requests or stops reading. All parameter access stays on the GUI thread. */
#define CLIENTS 4
#define TICK_MS 20
#define IDLE_MS 30000   /* silent this long, a client may lose its place to a new one */
typedef struct {
    int    fd;
    char   in[128], out[512];
    size_t used, pending;
    bool   quit;
    unsigned idle;  /* ticks since it last sent something or took an answer */
} client_t;

static client_t clients[CLIENTS];
static int listener = -1;
static lv_timer_t *timer;

static bool retry(void) {
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

static bool service(client_t *c) {
    if (!c->pending) {
        char *lf = memchr(c->in, '\n', c->used);
        if (!lf) {
            ssize_t n = recv(c->fd, c->in + c->used, sizeof(c->in) - c->used, 0);
            if (n <= 0)
                return n < 0 && retry();
            c->used += n;
            c->idle = 0;
            lf = memchr(c->in, '\n', c->used);
            if (!lf)
                return c->used < sizeof(c->in);   /* oversized line: never execute its tail */
        }
        size_t taken = lf - c->in + 1;
        if (lf > c->in && lf[-1] == '\r')
            lf--;
        for (char *p = c->in; p < lf; p++)
            if (*p != '\t' && (*p < ' ' || *p > '~'))
                return false;
        *lf = 0;
        /* "POST / HTTP/1.1": a browser. Any web page open on the network can make one send here, and its lines after
         * this one, the page's own among them, would be taken as commands */
        if (strstr(c->in, " HTTP/"))
            return false;
        int n = answer(c->in, c->out, sizeof(c->out), &c->quit);
        if (n < 0 || (size_t)n >= sizeof(c->out))
            return false;
        c->used -= taken;
        memmove(c->in, c->in + taken, c->used);
        c->pending = n;
    }
    if (c->pending) {
        ssize_t n = send(c->fd, c->out, c->pending, MSG_NOSIGNAL);
        if (n <= 0)
            return n < 0 && retry();
        c->pending -= n;
        c->idle = 0;
        memmove(c->out, c->out + n, c->pending);
    }
    return !c->quit || c->pending;
}

/* All places taken. A PC that went away without closing (asleep, out of the WiFi) says nothing more and would keep its
 * place until the switch is turned off: the one silent longest gives way, once silent for IDLE_MS. With a place free
 * nobody is dropped, a logger may be quiet for hours */
static client_t *make_room(void) {
    client_t *c = &clients[0];
    for (int i = 1; i < CLIENTS; i++)
        if (clients[i].idle > c->idle)
            c = &clients[i];
    if (c->idle < IDLE_MS / TICK_MS)
        return NULL;
    close(c->fd);
    c->fd = -1;
    return c;
}

static void tick(lv_timer_t *t) {
    (void)t;
    int fd = accept4(listener, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
    for (int i = 0; i < CLIENTS; i++) {
        client_t *c = &clients[i];
        if (c->fd < 0 && fd >= 0) {
            *c = (client_t){.fd = fd};
            fd = -1;
        }
        if (c->fd < 0)
            continue;
        c->idle++;
        if (!service(c)) {
            close(c->fd);
            c->fd = -1;
        }
    }
    if (fd >= 0) {
        client_t *c = make_room();
        if (c)
            *c = (client_t){.fd = fd};
        else
            close(fd);
    }
}

bool rigctl_server_set_enabled(bool on) {
    if (on == (listener >= 0))
        return true;
    if (on) {
        struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(RIGCTL_PORT),
                                   .sin_addr.s_addr = htonl(INADDR_ANY)};
        int one = 1;
        listener = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (listener >= 0) {
            setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
            if (bind(listener, (struct sockaddr *)&addr, sizeof(addr)) == 0 && listen(listener, CLIENTS) == 0)
                timer = lv_timer_create(tick, TICK_MS, NULL);
        }
        if (!timer) {
            LV_LOG_ERROR("rigctl: cannot listen on TCP %d", RIGCTL_PORT);
            if (listener >= 0)
                close(listener);
            listener = -1;
            param_i_set(cfg_rigctl, false);
            return false;
        }
        for (int i = 0; i < CLIENTS; i++)
            clients[i].fd = -1;
    } else {
        lv_timer_del(timer);
        timer = NULL;
        close(listener);
        listener = -1;
        for (int i = 0; i < CLIENTS; i++)
            if (clients[i].fd >= 0)
                close(clients[i].fd);
    }
    param_i_set(cfg_rigctl, on);
    return true;
}
