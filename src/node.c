/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the SvxLink repeater (#193). See node.h.
 *
 *  Its log, without the password or a key in it: /mnt/app_logs/repeater.txt.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "node.h"

#include "board.h"
#include "cfg/cfg_api.h"
#include "cfg/parameter_api.h"
#include "cfg/settings_manager_api.h"
#include "i18n.h"
#include "msg_box.h"
#include "params/params.h"
#include "radio.h"
#include "svx_proto.h"
#include "util.h"
#include "voice_net.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef X6100_NODE_BIN
#define X6100_NODE_BIN "/usr/sbin/x6100-svxnode"
#endif

#define NODE_DIR         BOARD_DATA "/repeater"
#define SIMPLEX_PAUSE_MS 1000       /* between two transmissions, for a station on the frequency to come in; a transmit
                                     * site has none to wait for */

static atomic_int mode;             /* node_mode_t, as chosen. It holds while the session is ours (node_mode) */

/* What the helper said, from the play thread to the screen */
static pthread_mutex_t st_lock = PTHREAD_MUTEX_INITIALIZER;
static svx_state_t     st;
static char            st_ca[NODE_SHA_LEN + 1];         /* the reflector's CA, not confirmed (node_status_t.ca) */
static char            off_why[128];    /* why it is off, for Settings: until the next choice or setting */

/* Any thread. NULL: no reason, it was turned off */
static void keep_why(const char *why) {
    pthread_mutex_lock(&st_lock);
    if (why) {
        snprintf(off_why, sizeof(off_why), "%s: %s", _("Off"), _(why));
    } else {
        off_why[0] = 0;
    }
    pthread_mutex_unlock(&st_lock);
}

/* Any thread. It went off by itself */
static void went_off(const char *why) {
    keep_why(why);
    msg_schedule_long_text_fmt("%s: %s", _("Repeater off"), _(why));
}

/* ---------- the session's side (voice_net.h) ---------- */

/* Any thread. No ID without a transmitting mode: turned to Receive it owes the frequency nothing more */
static void n_cfg(vlink_cfg_t *c) {
    node_mode_t m      = (node_mode_t)atomic_load(&mode);
    int         id_min = param_i_get(cfg_repeater_id_min);

    c->to_rf        = node_to_rf(m);
    c->to_net       = node_to_net(m);
    c->id_on        = c->to_rf && id_min > 0;
    c->id_period_ms = (uint32_t)id_min * 60000u;
    c->limit_ms     = (uint32_t)param_i_get(cfg_repeater_limit) * 1000u;
    c->pause_ms     = m == NODE_SIMPLEX ? SIMPLEX_PAUSE_MS : 0;
}

/* The helper's program: X6100_NODE_BIN in the environment (the PC's tests and screenshots), else the radio's */
static const char *bin(void) {
    const char *b = getenv("X6100_NODE_BIN");

    return b && *b ? b : X6100_NODE_BIN;
}

/* The settings go by their folder: the password is on no command line */
static char *const *n_argv(void) {
    static char  path[256], dir[] = NODE_DIR, call[32];
    static char *argv[] = {path, dir, call, NULL};

    if (access(bin(), X_OK) != 0) return NULL;
    snprintf(path, sizeof(path), "%s", bin());
    snprintf(call, sizeof(call), "%s", params.callsign.x);
    return argv;
}

static void n_reset(void) {
    pthread_mutex_lock(&st_lock);
    svx_proto_init(&st);
    st.conn  = SVX_CONN_CONNECTING;
    st_ca[0] = 0;
    pthread_mutex_unlock(&st_lock);
}

/* A line of the helper's (play thread) */
static void n_line(char *line) {
    char     why[96];
    svx_ev_t ev;

    pthread_mutex_lock(&st_lock);
    if (!strncmp(line, "ca ", 3)) snprintf(st_ca, sizeof(st_ca), "%s", line + 3);   /* svxnode's own line */
    ev = svx_proto_line(&st, line, get_time(), why, sizeof(why));
    if (st.conn == SVX_CONN_CONNECTED) st_ca[0] = 0;        /* with the confirmed one, after all */
    vnet_set_connected(st.conn == SVX_CONN_CONNECTED);
    vnet_set_talker(svx_proto_talker(&st) != NULL);
    pthread_mutex_unlock(&st_lock);

    switch (ev) {
        case SVX_EV_TX_ON:   vnet_talk_event(VNET_TALK_ON, NULL); break;
        case SVX_EV_TX_OFF:  vnet_talk_event(VNET_TALK_OFF, why); break;
        case SVX_EV_REFUSED: vnet_talk_event(VNET_TALK_REFUSED, why); break;
        case SVX_EV_ERROR:
            vnet_gave_up();
            went_off(why);
            break;
        default:             break;
    }
}

/* What the receiver hears, to the talkgroup: the start and the end of an over */
static void n_talk(bool start, bool bt, bool link) {
    (void)bt;
    if (link) vnet_send(start ? "ptt on\n" : "ptt off\n");
}

/* Where the radio is now (GUI thread) */
static void look(node_now_t *n) {
    static char no_tx[112];
    const char *why;

    memset(n, 0, sizeof(*n));
    n->rx_hz    = vnet_rx_freq();
    n->tx_hz    = radio_tx_freq();
    n->key_hz   = radio_key_freq();
    n->rx_xvtr  = cfg_transverter_shift_for(n->rx_hz) != 0;
    n->tx_xvtr  = cfg_transverter_shift_for(n->tx_hz) != 0;
    n->key_xvtr = cfg_transverter_shift_for(n->key_hz) != 0;
    if (!(why = cfg_tx_refusal(n->tx_hz))) why = cfg_tx_refusal(n->key_hz);
    if (why) {
        snprintf(no_tx, sizeof(no_tx), "%s: %s", _("No TX here"), _(why));
        n->no_tx = no_tx;
    }
    n->voice    = vnet_voice_mode();
    n->squelch  = param_i_get(cfg_squelch) > 0;
    n->callsign = params.callsign.x[0] != 0;
    n->id       = param_i_get(cfg_repeater_id_min) > 0;
}

/* Four times a second while it runs: tuned off its bands, or its transmission stopped by the radio, it goes off. The
 * session has unkeyed by then (link_tick looks at the band every 40 ms) */
static void n_tick(void) {
    node_mode_t   m = node_mode();
    node_now_t    now;
    vnet_status_t v;
    const char   *why;

    vnet_status(&node_app, &v);         /* what the session has to say comes on the screen with it */
    if (m == NODE_OFF) return;
    look(&now);
    why = node_band_refusal(m, &now);
    if (!why && v.to_rf_stopped) why = "The radio stopped the transmission";
    if (!why) return;
    node_set_mode(NODE_OFF);
    went_off(why);
}

static const vnet_node_t n_node = {.cfg = n_cfg, .band = node_band};

const vnet_app_t node_app = {
    .name    = N_("Repeater"),
    .net     = "Reflector",
    .badge   = "REPEATER",
    .tag     = "TG",
    .not_yet = "",                      /* the user's own messages: a node has none */
    .node    = &n_node,
    .argv    = n_argv,
    .log     = BOARD_DATA "/app_logs/repeater.txt",
    .reset   = n_reset,
    .line    = n_line,
    .talk    = n_talk,
    .tick    = n_tick,
};

/* ---------- Settings' side ---------- */

node_mode_t node_mode(void) {
    return vnet_current() == &node_app ? (node_mode_t)atomic_load(&mode) : NODE_OFF;
}

/* Why m does not start with the settings as they are */
static const char *refusal(node_mode_t m) {
    node_now_t  now;
    node_conf_t c;

    look(&now);
    node_conf_read(NODE_DIR, &c);
    now.reflector = c.reflector[0] != 0;
    now.talkgroup = c.talkgroup != 0;
    now.call_ok   = node_conf_call_ok(c.callsign[0] ? c.callsign : params.callsign.x);
    return node_refusal(m, &now);
}

const char *node_set_mode(node_mode_t m) {
    node_mode_t was = node_mode();
    const char *why;

    keep_why(NULL);
    if (m == NODE_OFF) {
        atomic_store(&mode, NODE_OFF);          /* no direction from here on, whatever the session still does */
        if (was != NODE_OFF) vnet_disconnect(&node_app);
        return NULL;
    }
    if ((why = refusal(m))) {
        keep_why(why);
        return why;
    }
    atomic_store(&mode, m);
    if (was != NODE_OFF) {
        vnet_link_rearm_rf(&node_app);          /* on the reflector already: the direction alone changes */
    } else if (!vnet_connect(&node_app)) {
        atomic_store(&mode, NODE_OFF);
        keep_why("The repeater's program does not start");
        return "The repeater's program does not start";
    }
    return NULL;
}

void node_settings(node_conf_t *out) {
    node_conf_read(NODE_DIR, out);
}

/* A repeater that is on logs in again with the settings as they are now, or goes off when it cannot */
static void changed(void) {
    node_mode_t m   = node_mode();
    const char *why = NULL;

    keep_why(NULL);
    pthread_mutex_lock(&st_lock);
    st_ca[0] = 0;                           /* what the helper said of it was before the change */
    pthread_mutex_unlock(&st_lock);
    if (m == NODE_OFF || (!(why = refusal(m)) && vnet_connect(&node_app))) return;
    node_set_mode(NODE_OFF);
    went_off(why ? why : "The repeater's program does not start");
}

const char *node_set(node_item_t item, const char *value) {
    const char *why = node_conf_set(NODE_DIR, item, value);

    if (!why) changed();
    return why;
}

static bool pki_dir(char *out, size_t cap) {
    node_conf_t c;
    char        host[NODE_HOST_MAX + 1];
    uint16_t    port;

    node_conf_read(NODE_DIR, &c);
    return node_conf_host(c.reflector, host, &port) && node_conf_pki(NODE_DIR, host, port, out, cap);
}

bool node_ca(char *sha256) {
    char pki[384];

    return pki_dir(pki, sizeof(pki)) && node_conf_ca(pki, sha256);
}

const char *node_confirm_ca(const char *sha256) {
    char        pki[384];
    const char *why = "Set the reflector's address first";

    if (pki_dir(pki, sizeof(pki)) && !(why = node_conf_confirm_ca(pki, sha256))) changed();
    return why;
}

void node_status(node_status_t *out) {
    vnet_status_t       v;
    const svx_talker_t *t;

    memset(out, 0, sizeof(*out));
    out->mode = node_mode();
    if (out->mode != NODE_OFF) vnet_status(&node_app, &v);
    pthread_mutex_lock(&st_lock);
    if (out->mode == NODE_OFF) {
        snprintf(out->text, sizeof(out->text), "%s", off_why);
    } else if (!(out->connected = v.connected)) {
        snprintf(out->text, sizeof(out->text), "%s", _(st.why[0] ? st.why : "connecting"));
        strcpy(out->ca, st_ca);
    } else if ((t = svx_proto_talker(&st))) {
        snprintf(out->text, sizeof(out->text), _("%s talks"), t->call);
    } else {
        snprintf(out->text, sizeof(out->text), _("%s, talkgroup %u"), st.host, (unsigned)st.tg);
    }
    pthread_mutex_unlock(&st_lock);
}
